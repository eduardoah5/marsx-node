// Copyright (c) 2009-2010 Satoshi Nakamoto
// Copyright (c) 2009-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <pow.h>

#include <arith_uint256.h>
#include <chain.h>
#include <primitives/block.h>
#include <uint256.h>
#include <util/check.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <limits>

/** Floor of value * numerator / denominator.
 *
 * numerator and denominator are retarget timespans. At the 0x207fffff floor,
 * value * numerator does not fit in 256 bits, and a wrapping multiply would
 * retarget to a nonsense target. Split out the remainder so the result matches
 * the full product whenever that product fits, and return the maximum 256-bit
 * value when it does not (the caller then clamps to powLimit).
 */
static arith_uint256 MulDiv(const arith_uint256& value, int64_t numerator, int64_t denominator)
{
    assert(numerator > 0 && denominator > 0);
    assert(static_cast<uint64_t>(numerator) <= 0xffffffffu);
    assert(static_cast<uint64_t>(denominator) <= 0xffffffffu);
    const uint32_t num = static_cast<uint32_t>(numerator);
    const arith_uint256 den{static_cast<uint32_t>(denominator)};
    const arith_uint256 quot = value / den;
    arith_uint256 rem = value;
    rem -= quot * den;
    const arith_uint256 max_u256{~arith_uint256{0}};
    if (quot > max_u256 / arith_uint256{num}) {
        return max_u256;
    }
    arith_uint256 result = quot;
    result *= num;
    arith_uint256 extra = rem;
    extra *= num;
    extra /= den;
    result += extra;
    return result;
}

/**
 * One exponential ASERT step, integer form of Bitcoin Cash aserti3-2d.
 *
 *   next = ref * 2^((time_diff - spacing * height_diff) / half_life)
 *
 * Consensus calls this once per block with height_diff = 1 and a solvetime
 * that has already been clamped. The cubic approximation of 2^(fraction) is
 * the one specified for aserti3-2d. Relative error of that cubic on [0, 1)
 * is under 0.013%. Clamps to [1, powLimit].
 */
static arith_uint256 CalculateASERT(const arith_uint256& ref_target, int64_t spacing, int64_t time_diff, int64_t height_diff, const arith_uint256& pow_limit, int64_t half_life)
{
    assert(ref_target > 0 && ref_target <= pow_limit);
    // Room for ref_target * factor, with factor < 2^17. Testnet's powLimit is
    // just under 2^232; mainnet's is just under 2^224.
    assert((pow_limit >> 232) == 0);
    assert(height_diff >= 0);
    assert(half_life > 0);
    // Arithmetic right shift of a negative int64 is required below. C++20
    // defines it; this locks the assumption in on every compiler we use.
    static_assert(int64_t{-1} >> 1 == int64_t{-1}, "ASERT needs arithmetic right shift");

    const __int128 elapsed = static_cast<__int128>(time_diff) - static_cast<__int128>(spacing) * height_diff;
    __int128 exponent_wide = (elapsed * 65536) / half_life;
    if (exponent_wide > std::numeric_limits<int64_t>::max()) exponent_wide = std::numeric_limits<int64_t>::max();
    if (exponent_wide < std::numeric_limits<int64_t>::min()) exponent_wide = std::numeric_limits<int64_t>::min();
    const int64_t exponent = static_cast<int64_t>(exponent_wide);

    int64_t shifts = exponent >> 16;
    const auto frac = static_cast<uint16_t>(exponent);
    assert(exponent == shifts * 65536 + frac);

    // 2^(frac/65536) ≈ 1 + 0.695502049*x + 0.2262698*x^2 + 0.0782318*x^3
    // for x in [0, 1). factor is that value scaled by 65536, so it lies in
    // [65536, 131072).
    const uint32_t factor = 65536 + static_cast<uint32_t>((
        (195766423245049ull * frac
         + 971821376ull * frac * frac
         + 5127ull * frac * frac * frac
         + (1ull << 47)) >> 48));

    arith_uint256 next = ref_target * factor;
    shifts -= 16;
    if (shifts > 256) {
        return pow_limit;
    }
    if (shifts < -256) {
        return arith_uint256{1};
    }
    if (shifts <= 0) {
        next >>= static_cast<unsigned int>(-shifts);
    } else {
        const auto shifted = next << static_cast<unsigned int>(shifts);
        if ((shifted >> static_cast<unsigned int>(shifts)) != next) {
            return pow_limit;
        }
        next = shifted;
    }

    if (next == 0) {
        next = arith_uint256{1};
    } else if (next > pow_limit) {
        next = pow_limit;
    }
    return next;
}

/**
 * Compact encoding rounded to nearest, not truncated.
 *
 * GetCompact drops the bits under the 24-bit mantissa, which is always
 * toward a harder target. A relative retarget stores that encoding and
 * feeds it into the next block, so the bias would accumulate. Rounding to
 * nearest makes the per-block error symmetric. An exact mantissa is unchanged.
 */
static uint32_t ToCompactRounded(arith_uint256 value, const arith_uint256& pow_limit)
{
    if (value == 0) {
        value = arith_uint256{1};
    }
    if (value > pow_limit) {
        value = pow_limit;
    }

    const uint32_t truncated = value.GetCompact();
    arith_uint256 floor_target;
    floor_target.SetCompact(truncated);
    if (floor_target >= value) {
        return truncated;
    }

    const uint32_t mantissa = truncated & 0x007fffffu;
    const uint32_t size = truncated >> 24;
    uint32_t raised = truncated + 1;
    unsigned int shift = 0;
    if (size > 3) {
        shift = 8u * (size - 3);
    }
    if (mantissa == 0x007fffffu) {
        // The mantissa cannot grow into the sign bit. The next representable
        // target is one unit at this scale, encoded with the next size.
        if (size >= 0xffu) {
            return truncated;
        }
        raised = ((size + 1) << 24) | 0x008000u;
    }

    arith_uint256 step{1};
    if (shift > 0) {
        step <<= shift;
    }
    const arith_uint256 err = value - floor_target;
    // Round half away from the harder target. err < step, so this is half-up.
    if ((err << 1) < step) {
        return truncated;
    }
    arith_uint256 raised_target;
    raised_target.SetCompact(raised);
    if (raised_target == 0 || raised_target > pow_limit) {
        return pow_limit.GetCompact();
    }
    return raised;
}

unsigned int GetNextWorkRequired(const CBlockIndex* pindexLast, const CBlockHeader *pblock, const Consensus::Params& params)
{
    assert(pindexLast != nullptr);
    if (params.fPowNoRetargeting)
        return pindexLast->nBits;

    (void)pblock;
    const int next_height = pindexLast->nHeight + 1;

    // Height 1 uses the solo opening target when one is set. Genesis itself
    // may be easier, so the first block a miner finds is the launch difficulty.
    if (next_height == 1 && params.nInitialBits != 0)
        return params.nInitialBits;

    // Schedule starts at height 1 on mainnet and at genesis elsewhere.
    // The anchor repeats every nASERTWindow blocks after that start.
    const int base = params.nInitialBits != 0 ? 1 : 0;
    if (pindexLast->nHeight < base || params.nASERTWindow <= 0)
        return pindexLast->nBits;
    const int anchor_height = base + ((pindexLast->nHeight - base) / params.nASERTWindow) * params.nASERTWindow;
    const int steps = pindexLast->nHeight - anchor_height;

    // Sum clamped solvetimes from the anchor up to the tip. A gap longer
    // than one half-life is forgotten, so a stall slips the timeline instead
    // of being stored as a backlog of easy blocks. Honest gaps never hit
    // the cap, and the sum is then just the endpoint difference: absolute
    // ASERT from this anchor.
    const CBlockIndex* anchor = pindexLast;
    int64_t sum_dt = 0;
    for (int i = 0; i < steps; ++i) {
        if (anchor->pprev == nullptr)
            return pindexLast->nBits;
        int64_t dt = anchor->GetBlockTime() - anchor->pprev->GetBlockTime();
        if (dt < 1) {
            dt = 1;
        }
        if (dt > params.nASERTHalfLife) {
            dt = params.nASERTHalfLife;
        }
        sum_dt += dt;
        anchor = anchor->pprev;
    }

    arith_uint256 ref;
    bool negative = false;
    bool overflow = false;
    ref.SetCompact(anchor->nBits, &negative, &overflow);
    const arith_uint256 limit = UintToArith256(params.powLimit);
    if (negative || overflow || ref == 0 || ref > limit) {
        return pindexLast->nBits;
    }

    const arith_uint256 next = CalculateASERT(ref, params.nPowTargetSpacing, sum_dt, steps, limit, params.nASERTHalfLife);
    return ToCompactRounded(next, limit);
}

unsigned int CalculateNextWorkRequired(const CBlockIndex* pindexLast, int64_t nFirstBlockTime, const Consensus::Params& params, bool launch)
{
    if (params.fPowNoRetargeting)
        return pindexLast->nBits;

    // Not the consensus retarget. Consensus prices every block with ASERT in
    // GetNextWorkRequired. This remains for the legacy timespan helper.
    (void)launch;
    const int64_t target_timespan = params.nPowTargetTimespan;
    int64_t nActualTimespan = pindexLast->GetBlockTime() - nFirstBlockTime;
    const int64_t nMinTimespan = target_timespan * 9 / 10;
    const int64_t nMaxTimespan = target_timespan * 11 / 10;
    if (nActualTimespan < nMinTimespan)
        nActualTimespan = nMinTimespan;
    if (nActualTimespan > nMaxTimespan)
        nActualTimespan = nMaxTimespan;

    // Retarget
    const arith_uint256 bnPowLimit = UintToArith256(params.powLimit);
    arith_uint256 bnNew;

    // Special difficulty rule for Testnet4
    if (params.enforce_BIP94) {
        // Here we use the first block of the difficulty period. This way
        // the real difficulty is always preserved in the first block as
        // it is not allowed to use the min-difficulty exception.
        int nHeightFirst = pindexLast->nHeight - (params.DifficultyAdjustmentInterval()-1);
        const CBlockIndex* pindexFirst = pindexLast->GetAncestor(nHeightFirst);
        bnNew.SetCompact(pindexFirst->nBits);
    } else {
        bnNew.SetCompact(pindexLast->nBits);
    }

    bnNew = MulDiv(bnNew, nActualTimespan, target_timespan);

    if (bnNew > bnPowLimit)
        bnNew = bnPowLimit;

    return bnNew.GetCompact();
}

bool PermittedDifficultyTransition(const Consensus::Params& params, int64_t height, uint32_t old_nbits, uint32_t new_nbits)
{
    if (params.fPowNoRetargeting) return old_nbits == new_nbits;
    if (height == 1 && params.nInitialBits != 0) return new_nbits == params.nInitialBits;

    bool negative = false;
    bool overflow = false;
    arith_uint256 old_target;
    old_target.SetCompact(old_nbits, &negative, &overflow);
    if (negative || overflow || old_target == 0) return false;
    arith_uint256 observed;
    observed.SetCompact(new_nbits, &negative, &overflow);
    if (negative || overflow || observed == 0) return false;
    const arith_uint256 pow_limit = UintToArith256(params.powLimit);
    if (observed > pow_limit || old_target > pow_limit) return false;

    // Header pre-sync does not check proof of work. A harder target inflates
    // claimed work. The hardest legal step is a 1-second gap, about 0.75%.
    // One percent covers the cubic and compact rounding. The easiest legal
    // step credits one half-life of solvetime, just under 2x.
    const arith_uint256 min_target = (old_target * 99) / 100;
    if (observed < min_target) return false;

    arith_uint256 max_target = old_target << 1;
    if (max_target < old_target || max_target > pow_limit) {
        max_target = pow_limit;
    }
    return observed <= max_target;
}

// Bypasses the actual proof of work check during fuzz testing with a simplified validation checking whether
// the most significant bit of the last byte of the hash is set.
bool CheckProofOfWork(uint256 hash, unsigned int nBits, const Consensus::Params& params)
{
    if (EnableFuzzDeterminism()) return (hash.data()[31] & 0x80) == 0;
    return CheckProofOfWorkImpl(hash, nBits, params);
}

std::optional<arith_uint256> DeriveTarget(unsigned int nBits, const uint256 pow_limit)
{
    bool fNegative;
    bool fOverflow;
    arith_uint256 bnTarget;

    bnTarget.SetCompact(nBits, &fNegative, &fOverflow);

    // Check range
    if (fNegative || bnTarget == 0 || fOverflow || bnTarget > UintToArith256(pow_limit))
        return {};

    return bnTarget;
}

bool CheckProofOfWorkImpl(uint256 hash, unsigned int nBits, const Consensus::Params& params)
{
    auto bnTarget{DeriveTarget(nBits, params.powLimit)};
    if (!bnTarget) return false;

    // Check proof of work matches claimed amount
    if (UintToArith256(hash) > bnTarget)
        return false;

    return true;
}
