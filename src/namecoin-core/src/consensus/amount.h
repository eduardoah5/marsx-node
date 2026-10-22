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
 * The 850,000th reward block (height 849,999) also pays MARSX_FINAL_BLOCK_BONUS.
 *
 * The genesis coinbase is unspendable (confirmed). This schedule still counts
 * height 0, the genesis block, as the first era-1 block. Whether that count
 * is the settled reading of the 850,000 reward blocks stays open.
 * Genesis is not added to the UTXO set. GetBlockSubsidy still returns the
 * era-1 amount, and the unit test sums the function.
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
/** Added on top of the era-5 reward on the 850,000th block. 9.72080 MarsX. */
static constexpr CAmount MARSX_FINAL_BLOCK_BONUS = 972080000;

inline CAmount MarsXBlockSubsidy(int nHeight)
{
    if (nHeight < 0 || nHeight >= MARSX_SUBSIDY_BLOCK_COUNT) return 0;
    CAmount subsidy = MARSX_ERA_SUBSIDY[nHeight / MARSX_SUBSIDY_ERA_LENGTH];
    if (nHeight == MARSX_SUBSIDY_BLOCK_COUNT - 1) subsidy += MARSX_FINAL_BLOCK_BONUS;
    return subsidy;
}
inline bool MoneyRange(const CAmount& nValue) { return (nValue >= 0 && nValue <= MAX_MONEY); }

#endif // BITCOIN_CONSENSUS_AMOUNT_H
