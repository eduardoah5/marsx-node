// Copyright (c) 2009-2010 Satoshi Nakamoto
// Copyright (c) 2009-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_CONSENSUS_AMOUNT_H
#define BITCOIN_CONSENSUS_AMOUNT_H

#include <cstdint>

/** Amount in satoshis (Can be negative) */
typedef int64_t CAmount;

/** The amount of base units in one MarsX. Eight decimal places. */
static constexpr CAmount COIN = 100000000;

/** No amount larger than this (in base units) is valid.
 *
 * MarsX caps the money supply at 1,000,000 MarsX. The issuance schedule is
 * constructed to sum to exactly this value, so MAX_MONEY is both the sanity
 * check and the supply cap. It is consensus-critical.
 */
static constexpr CAmount MAX_MONEY = 1000000 * COIN;

/**
 * MarsX issuance. Five eras of 170,000 blocks, then zero.
 *
 * Genesis (height 0) does not count. Reward blocks are heights 1..850,000.
 * Era 1 is 1..170,000, era 2 is 170,001..340,000, era 3 is 340,001..510,000,
 * era 4 is 510,001..680,000, and era 5 is 680,001..850,000. The 9.72080 bonus
 * is paid at height 850,000. The genesis coinbase stays unspendable and is
 * not part of this sum.
 */
static constexpr int MARSX_SUBSIDY_ERA_LENGTH = 170000;
static constexpr int MARSX_SUBSIDY_ERA_COUNT = 5;
static constexpr int MARSX_SUBSIDY_BLOCK_COUNT = MARSX_SUBSIDY_ERA_LENGTH * MARSX_SUBSIDY_ERA_COUNT;
static constexpr CAmount MARSX_ERA_SUBSIDY[MARSX_SUBSIDY_ERA_COUNT] = {
    174985000, // 1.74985
    139988000, // 1.39988
    111990400, // 1.11990400
    89592320,  // 0.89592320
    71673856,  // 0.71673856
};
/** Added on top of the era-5 reward at height 850,000. 9.72080 MarsX. */
static constexpr CAmount MARSX_FINAL_BLOCK_BONUS = 972080000;

inline CAmount MarsXBlockSubsidy(int nHeight)
{
    // Height 0 is genesis and is not a reward block. Heights above 850,000 pay 0.
    if (nHeight <= 0 || nHeight > MARSX_SUBSIDY_BLOCK_COUNT) return 0;
    const int era = (nHeight - 1) / MARSX_SUBSIDY_ERA_LENGTH;
    CAmount subsidy = MARSX_ERA_SUBSIDY[era];
    if (nHeight == MARSX_SUBSIDY_BLOCK_COUNT) subsidy += MARSX_FINAL_BLOCK_BONUS;
    return subsidy;
}
inline bool MoneyRange(const CAmount& nValue) { return (nValue >= 0 && nValue <= MAX_MONEY); }

#endif // BITCOIN_CONSENSUS_AMOUNT_H
