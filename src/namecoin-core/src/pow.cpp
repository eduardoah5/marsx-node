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

/** Height the ASERT skiplist jumps to. Same rule as CBlockIndex::GetAncestor. */
static int SkipHeight(int height)
{
    if (height < 2) return 0;
    auto invert_lowest_one = [](int n) { return n & (n - 1); };
    return (height & 1) ? invert_lowest_one(invert_lowest_one(height - 1)) + 1 : invert_lowest_one(height);
}

/**
 * Ancestor lookup that returns null on a broken chain instead of asserting.
 * Validation always links headers back to genesis; fuzz inputs sometimes do not.
 */
static const CBlockIndex* FindAncestor(const CBlockIndex* pindex, int height)
{
    if (pindex == nullptr || height > pindex->nHeight || height < 0) return nullptr;
    int height_walk = pindex->nHeight;
    while (height_walk > height) {
        const int height_skip = SkipHeight(height_walk);
        const int height_skip_prev = SkipHeight(height_walk - 1);
        const bool use_skip = pindex->pskip != nullptr &&
                              pindex->pskip->nHeight == height_skip &&
                              (height_skip == height ||
                               (height_skip > height && !(height_skip_prev < height_skip - 2 &&
                                                          height_skip_prev >= height)));
        if (use_skip) {
            pindex = pindex->pskip;
            height_walk = height_skip;
        } else {
            if (pindex->pprev == nullptr || pindex->pprev->nHeight != height_walk - 1) return nullptr;
            pindex = pindex->pprev;
            --height_walk;
        }
    }
    return pindex;
}

/**
 * ASERT target, integer form of Bitcoin Cash aserti3-2d.
 *
 *   next = anchor * 2^((time_diff - spacing * height_diff) / half_life)
 *
 * time_diff and height_diff are measured from the anchor block itself, so an
 * on-schedule chain (each step equal to the spacing) keeps the anchor target.
 * The cubic approximation of 2^(fraction) is the one specified for aserti3-2d.
 * Relative error of that cubic on [0, 1) is under 0.013%.
 *
 * Clamps to [1, powLimit]. A stalled chain falls to powLimit and stops there.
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

unsigned int GetNextWorkRequired(const CBlockIndex* pindexLast, const CBlockHeader *pblock, const Consensus::Params& params)
{
    assert(pindexLast != nullptr);
    if (params.fPowNoRetargeting)
        return pindexLast->nBits;

    const unsigned int nProofOfWorkLimit = UintToArith256(params.powLimit).GetCompact();
    const int next_height = pindexLast->nHeight + 1;

    // Testnet only: a block that is late, or stamped before its parent,
    // drops to the easiest target. pblock is null in some unit-test callers.
    // The parent-stamp case cannot occur on a chain that enforces monotonic
    // timestamps; the late-block case is how a public test chain is restarted
    // after a stall.
    if (pblock && params.AllowMinDifficultyBlocks(pblock->GetBlockTime())) {
        if (pblock->GetBlockTime() < pindexLast->GetBlockTime())
            return nProofOfWorkLimit;
        if (pblock->GetBlockTime() > pindexLast->GetBlockTime() + params.nPowTargetSpacing * 2)
            return nProofOfWorkLimit;
    }

    // Height 1 uses the solo opening target when one is set. Genesis itself
    // may be easier, so the first block a miner finds is the launch difficulty.
    // The ASERT schedule is anchored at this block, not at genesis, so a launch
    // that happens after the genesis timestamp does not open the target.
    if (next_height == 1 && params.nInitialBits != 0)
        return params.nInitialBits;

    const int anchor_height = params.ASERTAnchorHeight();
    const CBlockIndex* anchor = FindAncestor(pindexLast, anchor_height);
    if (anchor == nullptr) {
        // Detached header (fuzz). Do not invent a target.
        return pindexLast->nBits;
    }

    arith_uint256 ref;
    bool negative = false;
    bool overflow = false;
    ref.SetCompact(anchor->nBits, &negative, &overflow);
    const arith_uint256 limit = UintToArith256(params.powLimit);
    if (negative || overflow || ref == 0 || ref > limit) {
        return pindexLast->nBits;
    }

    // The block being priced does not choose its own target. Only the parent
    // timestamp counts, so grinding nTime cannot make the block in hand easier.
    const int64_t time_diff = pindexLast->GetBlockTime() - anchor->GetBlockTime();
    const int64_t height_diff = int64_t{pindexLast->nHeight} - anchor->nHeight;
    if (height_diff < 0) return pindexLast->nBits;

    const arith_uint256 next = CalculateASERT(ref, params.nPowTargetSpacing, time_diff, height_diff, limit, params.nASERTHalfLife);
    return next.GetCompact();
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
    // Testnet may jump to the floor for one late block and then snap back to
    // the ASERT target. Header pre-sync cannot see that exception's timestamp,
    // so it does not try to bound the step.
    if (params.fPowAllowMinDifficultyBlocks) return true;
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
    if (observed > pow_limit) return false;

    // Header pre-sync does not check proof of work, so a claimed target that
    // is much harder than the previous header inflates apparent chainwork.
    // On a monotonic clock the hardest ASERT step is a 1-second gap, about
    // 0.75% with a one-day half-life. One percent covers that step plus the
    // cubic approximation. Easier targets are allowed all the way to
    // powLimit: a stalled chain has to be able to fall, and an easier target
    // does not inflate work.
    const arith_uint256 min_target = (old_target * 99) / 100;
    return observed >= min_target;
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
