// Copyright (c) 2009-2010 Satoshi Nakamoto
// Copyright (c) 2009-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_CONSENSUS_PARAMS_H
#define BITCOIN_CONSENSUS_PARAMS_H

#include <script/verify_flags.h>
#include <uint256.h>

#include <array>
#include <chrono>
#include <limits>
#include <map>
#include <vector>

namespace Consensus {

/**
 * A buried deployment is one where the height of the activation has been hardcoded into
 * the client implementation long after the consensus change has activated. See BIP 90.
 */
enum BuriedDeployment : int16_t {
    // buried deployments get negative values to avoid overlap with DeploymentPos
    DEPLOYMENT_HEIGHTINCB = std::numeric_limits<int16_t>::min(),
    DEPLOYMENT_P2SH,
    DEPLOYMENT_CLTV,
    DEPLOYMENT_DERSIG,
    DEPLOYMENT_CSV,
    DEPLOYMENT_SEGWIT,
};
constexpr bool ValidDeployment(BuriedDeployment dep) { return dep <= DEPLOYMENT_SEGWIT; }

enum DeploymentPos : uint16_t {
    DEPLOYMENT_TESTDUMMY,
    DEPLOYMENT_TAPROOT, // Deployment of Schnorr/Taproot (BIPs 340-342)
    DEPLOYMENT_PQ, // Witness v2 ML-DSA-65 + ECDSA hybrid, with SLH-DSA as scheme 0x03
    // NOTE: Also add new deployments to VersionBitsDeploymentInfo in deploymentinfo.cpp
    MAX_VERSION_BITS_DEPLOYMENTS
};
constexpr bool ValidDeployment(DeploymentPos dep) { return dep < MAX_VERSION_BITS_DEPLOYMENTS; }

/**
 * Struct for each individual consensus rule change using BIP9.
 */
struct BIP9Deployment {
    /** Bit position to select the particular bit in nVersion. */
    int bit{28};
    /** Start MedianTime for version bits miner confirmation. Can be a date in the past */
    int64_t nStartTime{NEVER_ACTIVE};
    /** Timeout/expiry MedianTime for the deployment attempt. */
    int64_t nTimeout{NEVER_ACTIVE};
    /** If lock in occurs, delay activation until at least this block
     *  height.  Note that activation will only occur on a retarget
     *  boundary.
     */
    int min_activation_height{0};
    /** Period of blocks to check signalling in (usually retarget period, ie params.DifficultyAdjustmentInterval()) */
    uint32_t period{2016};
    /**
     * Minimum blocks including miner confirmation of the total of 2016 blocks in a retargeting period,
     * which is also used for BIP9 deployments.
     * Examples: 1916 for 95%, 1512 for testchains.
     */
    uint32_t threshold{1916};

    /** Constant for nTimeout very far in the future. */
    static constexpr int64_t NO_TIMEOUT = std::numeric_limits<int64_t>::max();

    /** Special value for nStartTime indicating that the deployment is always active.
     *  This is useful for testing, as it means tests don't need to deal with the activation
     *  process (which takes at least 3 BIP9 intervals). Only tests that specifically test the
     *  behaviour during activation cannot use this. */
    static constexpr int64_t ALWAYS_ACTIVE = -1;

    /** Special value for nStartTime indicating that the deployment is never active.
     *  This is useful for integrating the code changes for a new feature
     *  prior to deploying it on some or all networks. */
    static constexpr int64_t NEVER_ACTIVE = -2;
};

/**
 * Parameters that influence chain consensus.
 */
struct Params {
    uint256 hashGenesisBlock;
    /**
     * Hashes of blocks that
     * - are known to be consensus valid, and
     * - buried in the chain, and
     * - fail if the default script verify flags are applied.
     */
    std::map<uint256, script_verify_flags> script_flag_exceptions;
    /** Block height at with BIP16 becomes active */
    int BIP16Height;
    /** Block height and hash at which BIP34 becomes active */
    int BIP34Height;
    uint256 BIP34Hash;
    /** Block height at which BIP65 becomes active */
    int BIP65Height;
    /** Block height at which BIP66 becomes active */
    int BIP66Height;
    /** Block height at which CSV (BIP68, BIP112 and BIP113) becomes active */
    int CSVHeight;
    /** Block height at which Segwit (BIP141, BIP143 and BIP147) becomes active.
     * Note that segwit v0 script rules are enforced on all blocks except the
     * BIP 16 exception blocks. */
    int SegwitHeight;
    /** Don't warn about unknown BIP 9 activations below this height.
     * This prevents us from warning about the CSV and segwit activations. */
    int MinBIP9WarningHeight;
    std::array<BIP9Deployment,MAX_VERSION_BITS_DEPLOYMENTS> vDeployments;
    /** Proof of work parameters */
    uint256 powLimit;
    /**
     * Compact nBits required at height 1. 0 means "start from the genesis
     * header". Mainnet sets this to the solo opening target (one S9 at the
     * 925 s spacing). That block is the ASERT anchor: later targets are
     * priced from its timestamp and nBits, so a launch after the genesis
     * time does not open the target by itself.
     */
    uint32_t nInitialBits{0};
    /**
     * ASERT half-life in seconds, and the most solvetime one block may
     * credit. A gap longer than this is forgotten instead of stored as
     * backlog. One day: a block can get just under 2x easier, and no more.
     * Steady hashrate still settles over a few days.
     */
    int64_t nASERTHalfLife{86400};
    /**
     * Blocks between ASERT anchors. 144 is a day and a half at 925 s.
     * Inside a window the schedule is absolute, so honest spacing stays
     * unbiased. The solvetime cap still forgets a stall before the next anchor.
     */
    int nASERTWindow{144};
    bool fPowAllowMinDifficultyBlocks;
    int64_t nMinDifficultySince;
    /**
      * Enforce BIP94 timewarp attack mitigation. On testnet4 this also enforces
      * the block storm mitigation.
      */
    bool enforce_BIP94;
    bool fPowNoRetargeting;
    int64_t nPowTargetSpacing;
    int64_t nPowTargetTimespan;
    std::chrono::seconds PowTargetSpacing() const
    {
        return std::chrono::seconds{nPowTargetSpacing};
    }
    int64_t DifficultyAdjustmentInterval() const { return nPowTargetTimespan / nPowTargetSpacing; }
    /** Block the ASERT schedule is measured from. Mainnet uses height 1. */
    int ASERTAnchorHeight() const { return nInitialBits != 0 ? 1 : 0; }
    /** The best chain should have at least this much work */
    uint256 nMinimumChainWork;
    /** By default assume that the signatures in ancestors of this block are valid */
    uint256 defaultAssumeValid;

    /**
     * If true, witness commitments contain a payload equal to a Bitcoin Script solution
     * to the signet challenge. See BIP325.
     */
    bool signet_blocks{false};
    std::vector<uint8_t> signet_challenge;

    int DeploymentHeight(BuriedDeployment dep) const
    {
        switch (dep) {
        case DEPLOYMENT_P2SH:
            return BIP16Height;
        case DEPLOYMENT_HEIGHTINCB:
            return BIP34Height;
        case DEPLOYMENT_CLTV:
            return BIP65Height;
        case DEPLOYMENT_DERSIG:
            return BIP66Height;
        case DEPLOYMENT_CSV:
            return CSVHeight;
        case DEPLOYMENT_SEGWIT:
            return SegwitHeight;
        } // no default case, so the compiler can warn about missing cases
        return std::numeric_limits<int>::max();
    }

    /**
     * AuxPoW chain id. 0x4D58 is 19800, the ASCII bytes "MX". It is stored in
     * an auxpow header as nVersion / (1 << 16) and checked on those headers.
     * Native headers do not carry it, so BIP9 version bits stay intact on
     * solo blocks. The id is not Namecoin's 1, Dogecoin's 98 (0x62),
     * Elastos's 1224, Syscoin's 4096 (0x1000), or Arrekta's 0x0D07.
     * It fits in the 15 bits of the version field above the auxpow flag.
     */
    static constexpr int32_t MARSX_AUXPOW_CHAIN_ID{0x4D58};

    /** Chain id written into auxpow block versions and checked on them. */
    int32_t nAuxpowChainId;
    /**
     * First height at which an auxpow block is valid. Native blocks stay
     * valid at every height. Mainnet, testnet, testnet4, and signet use
     * 1344, the end of the founder-only launch window. Regtest stays 0 and
     * can be moved with -auxpowstartheight. Genesis itself is a native
     * header.
     */
    int nAuxpowStartHeight;
    /** Reject an auxpow whose parent header carries this chain's id. */
    bool fStrictChainId;
    int nLegacyBlocksBefore; // 0 rejects version-1 blocks; -1 would allow them at every height

    /**
     * Node policy, not a block-validity rule. While the active tip is below
     * this height the node refuses a reorg deeper than nMaxReorgDepth.
     * 64128 matches the guardian period (heights 0 through 64127). From this
     * height the limit grows linearly across nReorgTaperBlocks until it
     * reaches nReorgDepthCeiling, then the rule turns off. 0 disables the
     * whole rule (regtest).
     */
    int nReorgFinalityHeight{64128};
    /** Reorg limit, in blocks, through the end of the guardian period. */
    int nMaxReorgDepth{10};
    /**
     * Number of blocks after nReorgFinalityHeight over which the reorg limit
     * grows from nMaxReorgDepth to nReorgDepthCeiling. The rule is off once
     * the tip reaches nReorgFinalityHeight + nReorgTaperBlocks. 0 ends the
     * rule at nReorgFinalityHeight with no taper.
     */
    int nReorgTaperBlocks{4032};
    /** Reorg limit at the end of the taper, just before the rule turns off. */
    int nReorgDepthCeiling{2016};
    /**
     * Launch checkpoints are not enforced at or after this height. Same
     * boundary as the guardian period.
     */
    static constexpr int LAUNCH_CHECKPOINT_SUNSET{64128};


    /**
     * Check whether or not minimum difficulty blocks are allowed
     * with the given time stamp.
     * @param nBlockTime Time of the block with minimum difficulty.
     * @return True if it is allowed to have minimum difficulty.
     */
    bool AllowMinDifficultyBlocks(int64_t nBlockTime) const
    {
        if (!fPowAllowMinDifficultyBlocks)
            return false;
        return nBlockTime > nMinDifficultySince;
    }

    /**
     * Check whether or not to allow legacy blocks at the given height.
     * @param nHeight Height of the block to check.
     * @return True if it is allowed to have a legacy version.
     */
    bool AllowLegacyBlocks(unsigned nHeight) const
    {
        if (nLegacyBlocksBefore < 0)
            return true;
        return static_cast<int> (nHeight) < nLegacyBlocksBefore;
    }

};

} // namespace Consensus

#endif // BITCOIN_CONSENSUS_PARAMS_H
