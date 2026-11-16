// Copyright (c) 2010 Satoshi Nakamoto
// Copyright (c) 2009-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <kernel/chainparams.h>

#include <chainparamsseeds.h>
#include <consensus/amount.h>
#include <consensus/merkle.h>
#include <consensus/params.h>
#include <crypto/hex_base.h>
#include <hash.h>
#include <kernel/messagestartchars.h>
#include <primitives/block.h>
#include <primitives/transaction.h>
#include <script/interpreter.h>
#include <script/script.h>
#include <uint256.h>
#include <util/chaintype.h>
#include <util/log.h>
#include <util/strencodings.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <map>
#include <span>
#include <utility>

using namespace util::hex_literals;

static CBlock CreateGenesisBlock(const CScript& genesisInputScript, const CScript& genesisOutputScript, uint32_t nTime, uint32_t nNonce, uint32_t nBits, int32_t nVersion, const CAmount& genesisReward)
{
    CMutableTransaction txNew;
    txNew.version = 1;
    txNew.vin.resize(1);
    txNew.vout.resize(1);
    txNew.vin[0].scriptSig = genesisInputScript;
    txNew.vout[0].nValue = genesisReward;
    txNew.vout[0].scriptPubKey = genesisOutputScript;

    CBlock genesis;
    genesis.nTime    = nTime;
    genesis.nBits    = nBits;
    genesis.nNonce   = nNonce;
    genesis.nVersion = nVersion;
    genesis.vtx.push_back(MakeTransactionRef(std::move(txNew)));
    genesis.hashPrevBlock.SetNull();
    genesis.hashMerkleRoot = BlockMerkleRoot(genesis);
    return genesis;
}

/**
 * MarsX genesis, shared by every network. nBits and nonce differ.
 *
 * Timestamp 1792972800 is 2026-10-26 00:00:00 UTC. The coinbase message is
 * "10/26/2026 Mars doesn't care if you're ready". scriptSig starts with OP_0
 * (BIP34 height 0) so a later buried-deployment height of 0 does not force a
 * re-mine. The genesis coinbase is unspendable (confirmed): the output is
 * OP_RETURN, and ConnectBlock skips the genesis transaction. Genesis does
 * not count toward the 850,000 reward blocks (confirmed). The coinbase value
 * below stays the era-1 amount so the genesis hash does not change.
 * GetBlockSubsidy(0) is 0; this output is not a reward-schedule payment.
 *
 * nVersion is base version 4 with confirmed AuxPoW chain id 0x4D58.
 * The top 16 bits stay 0x4D58 (0x4D580004).
 */
static constexpr uint32_t MARSX_GENESIS_TIME = 1792972800;
static constexpr int32_t MARSX_GENESIS_VERSION = 0x4D580004;

static CBlock CreateMarsXGenesisBlock(uint32_t nBits, uint32_t nNonce, bool withExtraNonce = false, uint32_t extraNonce = 0)
{
    const char* pszTimestamp = "10/26/2026 Mars doesn't care if you're ready";
    const std::vector<unsigned char> msg((const unsigned char*)pszTimestamp, (const unsigned char*)pszTimestamp + strlen(pszTimestamp));
    CScript genesisInputScript = CScript() << OP_0 << msg;
    // Difficulty 16 does not fit in the 32-bit nonce. Testnet pushes a
    // 4-byte extra nonce after the message. Mainnet passes none, so its
    // header stays the one already mined.
    if (withExtraNonce) {
        unsigned char extra[4];
        extra[0] = static_cast<unsigned char>(extraNonce);
        extra[1] = static_cast<unsigned char>(extraNonce >> 8);
        extra[2] = static_cast<unsigned char>(extraNonce >> 16);
        extra[3] = static_cast<unsigned char>(extraNonce >> 24);
        genesisInputScript << std::span<const unsigned char>{extra, 4};
    }
    const CScript genesisOutputScript = CScript() << OP_RETURN << msg;
    return CreateGenesisBlock(genesisInputScript, genesisOutputScript, MARSX_GENESIS_TIME, nNonce, nBits, MARSX_GENESIS_VERSION, MARSX_ERA_SUBSIDY[0]);
}

/**
 * Main network on which people trade goods and services.
 */
class CMainParams : public CChainParams {
public:
    CMainParams() {
        m_chain_type = ChainType::MAIN;
        consensus.signet_blocks = false;
        consensus.signet_challenge.clear();
        // Buried deployments are active from genesis. BIP34Hash stays null,
        // so the BIP30 exception does not apply.
        consensus.BIP16Height = 0;
        consensus.BIP34Height = 0;
        consensus.BIP34Hash = uint256{};
        consensus.BIP65Height = 0;
        consensus.BIP66Height = 0;
        consensus.CSVHeight = 0;
        consensus.SegwitHeight = 0;
        consensus.MinBIP9WarningHeight = 0;
        // Floor at compact 0x1a11ce33, difficulty ~942,237 (about 4.4 TH/s
        // for a 925 s block). 32 times easier than the launch target below.
        // A CPU cannot mine it. A small ASIC can, if the opening hashrate
        // is below the starting guess and the launch retarget has to fall.
        consensus.powLimit = uint256{"00000000000011ce330000000000000000000000000000000000000000000000"};
        // Starting target for heights 1..2879: compact 0x1a008e71, difficulty
        // ~30,152,060. One 140 TH/s miner expects a block in 925 seconds.
        // Retarget every 96 blocks with a 4x clamp until height 2880, then
        // the confirmed 2,880-block ±10% rule. Genesis nBits stays 0x1d00ffff.
        consensus.nLaunchBits = 0x1a008e71;
        consensus.nLaunchInterval = 96;
        consensus.nLaunchHeight = 2880;
        // 925 s is the confirmed integer spacing. It stands in for 1/96 sol
        // (88775/96 ~ 924.74 s). Retarget every 2,880 blocks, clamped to ±10%.
        consensus.nPowTargetTimespan = 925 * 2880;
        consensus.nPowTargetSpacing = 925;
        consensus.fPowAllowMinDifficultyBlocks = false;
        consensus.enforce_BIP94 = false;
        consensus.fPowNoRetargeting = false;
        // Bit 13 is in the free range 9-15. Bit 8 is AuxPoW; bits 16-31 are the chain id.
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].bit = 13;
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].nStartTime = Consensus::BIP9Deployment::NEVER_ACTIVE;
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].nTimeout = Consensus::BIP9Deployment::NO_TIMEOUT;
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].min_activation_height = 0; // No activation delay
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].threshold = 1076; // 80% of 1,344, rounded up from 1,075.2. Confirmed.
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].period = 1344; // 14 sols at 96 blocks per sol. Confirmed.

        // Taproot (BIPs 340-342) is active from genesis on every MarsX network.
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].bit = 2;
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].nStartTime = Consensus::BIP9Deployment::ALWAYS_ACTIVE;
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].nTimeout = Consensus::BIP9Deployment::NO_TIMEOUT;
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].min_activation_height = 0; // No activation delay
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].threshold = 1076; // 80% of 1,344, rounded up from 1,075.2. Confirmed.
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].period = 1344; // 14 sols at 96 blocks per sol. Confirmed.

        // No Namecoin checkpoint. A new chain has no minimum work and no
        // assumed-valid block.
        consensus.nMinimumChainWork = uint256{};
        consensus.defaultAssumeValid = uint256{};

        consensus.nAuxpowChainId = Consensus::Params::MARSX_AUXPOW_CHAIN_ID;
        consensus.nAuxpowStartHeight = 0;
        consensus.fStrictChainId = true;
        // No standalone blocks. Genesis is the only header without AuxPoW.
        consensus.nLegacyBlocksBefore = 0;

        // Mainnet message start. Eduardo confirmed ASCII "MARS".
        pchMessageStart[0] = 0x4d;
        pchMessageStart[1] = 0x41;
        pchMessageStart[2] = 0x52;
        pchMessageStart[3] = 0x53;
        // Mainnet P2P port. Replaces Litecoin's 9333. The default onion
        // port is this value plus one (37422). RPC is 37420.
        nDefaultPort = 37421;
        nPruneAfterHeight = 100000;
        m_assumed_blockchain_size = 9;
        m_assumed_chain_state_size = 1;

        genesis = CreateMarsXGenesisBlock(0x1d00ffff, 3675410845u);
        consensus.hashGenesisBlock = genesis.GetHash();
        assert(consensus.hashGenesisBlock == uint256{"00000000ae2920dc45fb93bece076f9c17479e6c8210e5260abb76599fe9821b"});
        assert(genesis.hashMerkleRoot == uint256{"4efc4bcabad2b6f1dca9898fd0aaabfff91b4e69f3d1096f5268f1d4162483d5"});

        // Mainnet DNS seed. The hostname still needs a DNS record and a running
        // seeder before it returns peers. 4d61727358.com (hex ASCII of "MarsX")
        // is a reserved backup domain owned by Eduardo and is not a seed.
        vSeeds.emplace_back("seed.marsx2051.com.");

        base58Prefixes[PUBKEY_ADDRESS] = std::vector<unsigned char>(1,52);
        base58Prefixes[SCRIPT_ADDRESS] = std::vector<unsigned char>(1,13);
        base58Prefixes[SECRET_KEY] =     std::vector<unsigned char>(1,180);
        /* FIXME: Update these below.  */
        base58Prefixes[EXT_PUBLIC_KEY] = {0x04, 0x88, 0xB2, 0x1E};
        base58Prefixes[EXT_SECRET_KEY] = {0x04, 0x88, 0xAD, 0xE4};

        // Mainnet addresses are Bech32/Bech32m and start with marsx1.
        // The other networks are tmarsx, t4marsx, smarsx, and rmarsx.
        // No two networks share an HRP.
        bech32_hrp = "marsx";

        // MarsX seed nodes TBD — add here. An empty generated array is a
        // zero-length array, and std::begin/end on it does not compile.
        vFixedSeeds.clear();

        fDefaultConsistencyChecks = false;
        m_is_mockable_chain = false;

        m_assumeutxo_data = {};

        // New chain. At genesis (2026-10-26 00:00:00 UTC) the only transaction
        // is the coinbase, and there is no later rate to estimate.
        chainTxData = ChainTxData{
            .nTime    = MARSX_GENESIS_TIME,
            .tx_count = 1,
            .dTxRate  = 0,
        };

        // Generated by headerssync-params.py on 2026-02-25.
        m_headers_sync_params = HeadersSyncParams{
            .commitment_period = 641,
            .redownload_buffer_size = 15218, // 15218/641 = ~23.7 commitments
        };

    }

};

/**
 * Testnet (v3): public test network which is reset from time to time.
 */
class CTestNetParams : public CChainParams {
public:
    CTestNetParams() {
        m_chain_type = ChainType::TESTNET;
        consensus.signet_blocks = false;
        consensus.signet_challenge.clear();
        // Buried deployments are active from genesis.
        consensus.BIP16Height = 0;
        consensus.BIP34Height = 0;
        consensus.BIP34Hash = uint256{};
        consensus.BIP65Height = 0;
        consensus.BIP66Height = 0;
        consensus.CSVHeight = 0;
        consensus.SegwitHeight = 0;
        consensus.MinBIP9WarningHeight = 0;
        // Minimum difficulty 0x1c0fffff (difficulty 16). Replaces the
        // 0x207fffff floor. Genesis is mined at the same nBits.
        consensus.powLimit = uint256{"000000000fffff00000000000000000000000000000000000000000000000000"};
        // 925 s is the confirmed integer spacing. It stands in for 1/96 sol
        // (88775/96 ~ 924.74 s). Retarget every 2,880 blocks, clamped to ±10%.
        consensus.nPowTargetTimespan = 925 * 2880;
        consensus.nPowTargetSpacing = 925;
        consensus.fPowAllowMinDifficultyBlocks = true;
        // Min-difficulty blocks are allowed only after genesis
        // (2026-10-26 00:00:00 UTC). The Namecoin date 15 Mar 2014 is gone.
        consensus.nMinDifficultySince = MARSX_GENESIS_TIME;
        consensus.fPowNoRetargeting = false;
        // Bit 13 is in the free range 9-15. Bit 8 is AuxPoW; bits 16-31 are the chain id.
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].bit = 13;
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].nStartTime = Consensus::BIP9Deployment::NEVER_ACTIVE;
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].nTimeout = Consensus::BIP9Deployment::NO_TIMEOUT;
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].min_activation_height = 0; // No activation delay
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].threshold = 1076; // 80% of 1,344, rounded up from 1,075.2. Confirmed.
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].period = 1344; // 14 sols at 96 blocks per sol. Confirmed.

        // Taproot (BIPs 340-342) is active from genesis on every MarsX network.
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].bit = 2;
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].nStartTime = Consensus::BIP9Deployment::ALWAYS_ACTIVE;
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].nTimeout = Consensus::BIP9Deployment::NO_TIMEOUT;
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].min_activation_height = 0; // No activation delay
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].threshold = 1076; // 80% of 1,344, rounded up from 1,075.2. Confirmed.
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].period = 1344; // 14 sols at 96 blocks per sol. Confirmed.

        consensus.nMinimumChainWork = uint256{};
        consensus.defaultAssumeValid = uint256{};

        consensus.nAuxpowStartHeight = 0;
        consensus.nAuxpowChainId = Consensus::Params::MARSX_AUXPOW_CHAIN_ID;
        consensus.fStrictChainId = true;
        consensus.nLegacyBlocksBefore = 0;

        // TBD: ASCII "MART". Must stay distinct from mainnet "MARS".
        pchMessageStart[0] = 0x4d;
        pchMessageStart[1] = 0x41;
        pchMessageStart[2] = 0x52;
        pchMessageStart[3] = 0x54;
        // Testnet P2P port. Replaces 19333, which sat next to Litecoin's
        // testnet RPC 19332. The default onion port is this value plus one (37432).
        nDefaultPort = 37431;
        nPruneAfterHeight = 1000;
        m_assumed_blockchain_size = 1;
        m_assumed_chain_state_size = 1;

        // Mined at 0x1c0fffff. The 32-bit nonce is not enough at difficulty
        // 16, so the coinbase scriptSig pushes extra nonce 6 after the
        // timestamp message. Same header as testnet4.
        genesis = CreateMarsXGenesisBlock(0x1c0fffff, 1560517447u, true, 6u);
        consensus.hashGenesisBlock = genesis.GetHash();
        assert(consensus.hashGenesisBlock == uint256{"00000000024549c86fc6b0c0db5d9e932fbfe210601fe1757a49c6746c823b39"});
        assert(genesis.hashMerkleRoot == uint256{"9f04ba7dd21f28ec70d52a4e13e9506695862c3b811ce751b3f195084c5b00c8"});

        vFixedSeeds.clear();
        vSeeds.clear();
        // Testnet DNS seed. The hostname still needs a DNS record and a running seeder.
        vSeeds.emplace_back("testnet-seed.marsx2051.com.");

        base58Prefixes[PUBKEY_ADDRESS] = std::vector<unsigned char>(1,111);
        base58Prefixes[SCRIPT_ADDRESS] = std::vector<unsigned char>(1,196);
        base58Prefixes[SECRET_KEY] =     std::vector<unsigned char>(1,239);
        /* FIXME: Update these below.  */
        base58Prefixes[EXT_PUBLIC_KEY] = {0x04, 0x35, 0x87, 0xCF};
        base58Prefixes[EXT_SECRET_KEY] = {0x04, 0x35, 0x83, 0x94};

        // Testnet (the "test" chain) addresses start with tmarsx1.
        // Eduardo confirmed this HRP on 22 October 2026.
        bech32_hrp = "tmarsx";

        // MarsX seed nodes TBD — add here.
        vFixedSeeds.clear();

        fDefaultConsistencyChecks = false;
        m_is_mockable_chain = false;

        m_assumeutxo_data = {};

        // New chain. Same genesis snapshot as mainnet: one coinbase, no rate.
        chainTxData = ChainTxData{
            .nTime    = MARSX_GENESIS_TIME,
            .tx_count = 1,
            .dTxRate  = 0,
        };

        // Generated by headerssync-params.py on 2026-02-25.
        m_headers_sync_params = HeadersSyncParams{
            .commitment_period = 673,
            .redownload_buffer_size = 14460, // 14460/673 = ~21.5 commitments
        };
    }

};

/**
 * Testnet (v4): public test network which is reset from time to time.
 */
class CTestNet4Params : public CChainParams {
public:
    CTestNet4Params() {
        m_chain_type = ChainType::TESTNET4;
        consensus.signet_blocks = false;
        consensus.signet_challenge.clear();
        consensus.BIP16Height = 0;
        consensus.BIP34Height = 0;
        consensus.BIP34Hash = uint256{};
        consensus.BIP65Height = 0;
        consensus.BIP66Height = 0;
        consensus.CSVHeight = 0;
        consensus.SegwitHeight = 0;
        consensus.MinBIP9WarningHeight = 0;
        // Same minimum difficulty as testnet: compact 0x1c0fffff.
        consensus.powLimit = uint256{"000000000fffff00000000000000000000000000000000000000000000000000"};
        // 925 s is the confirmed integer spacing. It stands in for 1/96 sol
        // (88775/96 ~ 924.74 s). Retarget every 2,880 blocks, clamped to ±10%.
        consensus.nPowTargetTimespan = 925 * 2880;
        consensus.nPowTargetSpacing = 925;
        consensus.fPowAllowMinDifficultyBlocks = true;
        consensus.enforce_BIP94 = true;
        consensus.fPowNoRetargeting = false;
        consensus.nAuxpowStartHeight = 0;
        consensus.nAuxpowChainId = Consensus::Params::MARSX_AUXPOW_CHAIN_ID;
        consensus.fStrictChainId = true;
        consensus.nLegacyBlocksBefore = 0;
        // Same cutoff as testnet: blocks at or before genesis time do not
        // get the minimum-difficulty exception.
        consensus.nMinDifficultySince = MARSX_GENESIS_TIME;

        // Bit 13 is in the free range 9-15. Bit 8 is AuxPoW; bits 16-31 are the chain id.
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].bit = 13;
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].nStartTime = Consensus::BIP9Deployment::NEVER_ACTIVE;
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].nTimeout = Consensus::BIP9Deployment::NO_TIMEOUT;
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].min_activation_height = 0; // No activation delay
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].threshold = 1076; // 80% of 1,344, rounded up from 1,075.2. Confirmed.
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].period = 1344; // 14 sols at 96 blocks per sol. Confirmed.

        // Deployment of Taproot (BIPs 340-342)
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].bit = 2;
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].nStartTime = Consensus::BIP9Deployment::ALWAYS_ACTIVE;
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].nTimeout = Consensus::BIP9Deployment::NO_TIMEOUT;
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].min_activation_height = 0; // No activation delay
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].threshold = 1076; // 80% of 1,344, rounded up from 1,075.2. Confirmed.
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].period = 1344; // 14 sols at 96 blocks per sol. Confirmed.

        consensus.nMinimumChainWork = uint256{};
        consensus.defaultAssumeValid = uint256{};

        // TBD: ASCII "MARU". Must stay distinct from mainnet "MARS".
        pchMessageStart[0] = 0x4d;
        pchMessageStart[1] = 0x41;
        pchMessageStart[2] = 0x52;
        pchMessageStart[3] = 0x55;
        // Testnet4 P2P port. The default onion port is this value plus one (37442).
        nDefaultPort = 37441;
        nPruneAfterHeight = 1000;
        m_assumed_blockchain_size = 31;
        m_assumed_chain_state_size = 2;

        // Same mined header as testnet: nBits 0x1c0fffff, extra nonce 6.
        genesis = CreateMarsXGenesisBlock(0x1c0fffff, 1560517447u, true, 6u);
        consensus.hashGenesisBlock = genesis.GetHash();
        assert(consensus.hashGenesisBlock == uint256{"00000000024549c86fc6b0c0db5d9e932fbfe210601fe1757a49c6746c823b39"});
        assert(genesis.hashMerkleRoot == uint256{"9f04ba7dd21f28ec70d52a4e13e9506695862c3b811ce751b3f195084c5b00c8"});

        vFixedSeeds.clear();
        vSeeds.clear();
        // Testnet4 uses the same DNS seed as testnet. The hostname still needs
        // a DNS record and a running seeder.
        vSeeds.emplace_back("testnet-seed.marsx2051.com.");

        base58Prefixes[PUBKEY_ADDRESS] = std::vector<unsigned char>(1,111);
        base58Prefixes[SCRIPT_ADDRESS] = std::vector<unsigned char>(1,196);
        base58Prefixes[SECRET_KEY] =     std::vector<unsigned char>(1,239);
        base58Prefixes[EXT_PUBLIC_KEY] = {0x04, 0x35, 0x87, 0xCF};
        base58Prefixes[EXT_SECRET_KEY] = {0x04, 0x35, 0x83, 0x94};

        // Testnet4 addresses start with t4marsx1.
        // Eduardo confirmed this HRP on 22 October 2026.
        bech32_hrp = "t4marsx";

        // MarsX seed nodes TBD — add here.
        vFixedSeeds.clear();

        fDefaultConsistencyChecks = false;
        m_is_mockable_chain = false;

        m_assumeutxo_data = {};

        // New chain. Same genesis snapshot as mainnet: one coinbase, no rate.
        chainTxData = ChainTxData{
            .nTime    = MARSX_GENESIS_TIME,
            .tx_count = 1,
            .dTxRate  = 0,
        };

        // Generated by headerssync-params.py on 2026-02-25.
        m_headers_sync_params = HeadersSyncParams{
            .commitment_period = 606,
            .redownload_buffer_size = 16092, // 16092/606 = ~26.6 commitments
        };
    }

};

/**
 * Signet: test network with an additional consensus parameter (see BIP325).
 */
class SigNetParams : public CChainParams {
public:
    explicit SigNetParams(const SigNetOptions& options)
    {
        std::vector<uint8_t> bin;
        vFixedSeeds.clear();
        vSeeds.clear(); // Signet has no MarsX DNS seed.

        if (!options.challenge) {
            // Default MarsX signet challenge: 1-of-2 bare multisig, BIP325.
            // Public keys only. The script contains no text.
            // 036abdb95b080502ee2d4e564fdb7e1d08c011d8ca58dc450263791485109c5061
            // 02d1df615947433506e044d9c3a5af5ad386a460d98a5dd4009b96a068a075a2db
            bin = "5121036abdb95b080502ee2d4e564fdb7e1d08c011d8ca58dc450263791485109c50612102d1df615947433506e044d9c3a5af5ad386a460d98a5dd4009b96a068a075a2db52ae"_hex_v_u8;
            // No default seeds and no assumevalid from the previous challenge.
            // MarsX seed nodes TBD — add here.

            consensus.nMinimumChainWork = uint256{};
            consensus.defaultAssumeValid = uint256{};
            m_assumed_blockchain_size = 0;
            m_assumed_chain_state_size = 0;
            chainTxData = ChainTxData{
                0,
                0,
                0,
            };
        } else {
            bin = *options.challenge;
            consensus.nMinimumChainWork = uint256{};
            consensus.defaultAssumeValid = uint256{};
            m_assumed_blockchain_size = 0;
            m_assumed_chain_state_size = 0;
            chainTxData = ChainTxData{
                0,
                0,
                0,
            };
            LogInfo("Signet with challenge %s", HexStr(bin));
        }

        if (options.seeds) {
            vSeeds = *options.seeds;
        }

        m_chain_type = ChainType::SIGNET;
        consensus.signet_blocks = true;
        consensus.signet_challenge.assign(bin.begin(), bin.end());
        consensus.BIP16Height = 0;
        consensus.BIP34Height = 0;
        consensus.BIP34Hash = uint256{};
        consensus.BIP65Height = 0;
        consensus.BIP66Height = 0;
        consensus.CSVHeight = 0;
        consensus.SegwitHeight = 0;
        // 925 s is the confirmed integer spacing. It stands in for 1/96 sol
        // (88775/96 ~ 924.74 s). Retarget every 2,880 blocks, clamped to ±10%.
        consensus.nPowTargetTimespan = 925 * 2880;
        consensus.nPowTargetSpacing = 925;
        consensus.fPowAllowMinDifficultyBlocks = false;
        consensus.enforce_BIP94 = false;
        consensus.fPowNoRetargeting = false;
        consensus.MinBIP9WarningHeight = 0;
        consensus.powLimit = uint256{"00000377ae000000000000000000000000000000000000000000000000000000"};
        // Bit 13 is in the free range 9-15. Bit 8 is AuxPoW; bits 16-31 are the chain id.
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].bit = 13;
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].nStartTime = Consensus::BIP9Deployment::NEVER_ACTIVE;
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].nTimeout = Consensus::BIP9Deployment::NO_TIMEOUT;
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].min_activation_height = 0; // No activation delay
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].threshold = 1076; // 80% of 1,344, rounded up from 1,075.2. Confirmed.
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].period = 1344; // 14 sols at 96 blocks per sol. Confirmed.

        // Activation of Taproot (BIPs 340-342)
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].bit = 2;
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].nStartTime = Consensus::BIP9Deployment::ALWAYS_ACTIVE;
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].nTimeout = Consensus::BIP9Deployment::NO_TIMEOUT;
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].min_activation_height = 0; // No activation delay
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].threshold = 1076; // 80% of 1,344, rounded up from 1,075.2. Confirmed.
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].period = 1344; // 14 sols at 96 blocks per sol. Confirmed.

        consensus.nAuxpowStartHeight = 0;
        consensus.nAuxpowChainId = Consensus::Params::MARSX_AUXPOW_CHAIN_ID;
        consensus.fStrictChainId = true;
        consensus.nLegacyBlocksBefore = 0;

        // Message start is the first 4 bytes of sha256d(serialized signet
        // challenge), so each challenge gets its own magic. marsxd -signet logs
        // "Signet derived magic (message start): 49be89f4" for this default.
        // That is 49 be 89 f4. It does not match mainnet "MARS" or the
        // testnet/testnet4/regtest placeholders. TBD: a fixed MARS-family
        // signet magic, if wanted, would replace this derivation and make
        // every custom signet share one magic.
        HashWriter h{};
        h << consensus.signet_challenge;
        uint256 hash = h.GetHash();
        std::copy_n(hash.begin(), 4, pchMessageStart.begin());
        assert((pchMessageStart != MessageStartChars{0x4d, 0x41, 0x52, 0x53}));
        assert((pchMessageStart != MessageStartChars{0x4d, 0x41, 0x52, 0x54}));
        assert((pchMessageStart != MessageStartChars{0x4d, 0x41, 0x52, 0x55}));
        assert((pchMessageStart != MessageStartChars{0x4d, 0x41, 0x52, 0x52}));

        // Signet P2P port. The default onion port is this value plus one (37452).
        nDefaultPort = 37451;
        nPruneAfterHeight = 1000;

        genesis = CreateMarsXGenesisBlock(0x1e0377ae, 18901717u);
        consensus.hashGenesisBlock = genesis.GetHash();
        assert(consensus.hashGenesisBlock == uint256{"0000032d5b4eff5d863dbb9e0373d12977d4690ffbec5a83f887c35211f21770"});
        assert(genesis.hashMerkleRoot == uint256{"4efc4bcabad2b6f1dca9898fd0aaabfff91b4e69f3d1096f5268f1d4162483d5"});

        m_assumeutxo_data = {};

        base58Prefixes[PUBKEY_ADDRESS] = std::vector<unsigned char>(1,111);
        base58Prefixes[SCRIPT_ADDRESS] = std::vector<unsigned char>(1,196);
        base58Prefixes[SECRET_KEY] =     std::vector<unsigned char>(1,239);
        base58Prefixes[EXT_PUBLIC_KEY] = {0x04, 0x35, 0x87, 0xCF};
        base58Prefixes[EXT_SECRET_KEY] = {0x04, 0x35, 0x83, 0x94};

        // Signet addresses start with smarsx1.
        // Eduardo confirmed this HRP on 22 October 2026.
        bech32_hrp = "smarsx";

        fDefaultConsistencyChecks = false;
        m_is_mockable_chain = false;

        // Generated by headerssync-params.py on 2026-02-25.
        m_headers_sync_params = HeadersSyncParams{
            .commitment_period = 620,
            .redownload_buffer_size = 15724, // 15724/620 = ~25.4 commitments
        };
    }

};

/**
 * Regression test: intended for private networks only. Has minimal difficulty to ensure that
 * blocks can be found instantly.
 */
class CRegTestParams : public CChainParams
{
public:
    explicit CRegTestParams(const RegTestOptions& opts)
    {
        m_chain_type = ChainType::REGTEST;
        consensus.signet_blocks = false;
        consensus.signet_challenge.clear();
        consensus.BIP16Height = 0;
        consensus.BIP34Height = 0; // Always active unless overridden
        consensus.BIP65Height = 0;  // Always active unless overridden
        consensus.BIP66Height = 0;  // Always active unless overridden
        consensus.CSVHeight = 0;    // Always active unless overridden
        consensus.SegwitHeight = 0; // Always active unless overridden
        consensus.MinBIP9WarningHeight = 0;
        consensus.powLimit = uint256{"7fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff"};
        // Same 925 s spacing as the other networks. Regtest does not retarget.
        consensus.nPowTargetTimespan = 925 * 2880;
        consensus.nPowTargetSpacing = 925;
        consensus.fPowAllowMinDifficultyBlocks = true;
        consensus.nMinDifficultySince = 0;
        consensus.enforce_BIP94 = opts.enforce_bip94;
        consensus.fPowNoRetargeting = true;

        // Bit 13 is in the free range 9-15. Bit 8 is AuxPoW; bits 16-31 are the chain id.
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].bit = 13;
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].nStartTime = 0;
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].nTimeout = Consensus::BIP9Deployment::NO_TIMEOUT;
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].min_activation_height = 0; // No activation delay
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].threshold = 116; // 80% of 144
        consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY].period = 144; // Faster than normal for regtest (144 instead of 2016)

        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].bit = 2;
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].nStartTime = Consensus::BIP9Deployment::ALWAYS_ACTIVE;
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].nTimeout = Consensus::BIP9Deployment::NO_TIMEOUT;
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].min_activation_height = 0; // No activation delay
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].threshold = 116; // 80% of 144
        consensus.vDeployments[Consensus::DEPLOYMENT_TAPROOT].period = 144;

        consensus.nMinimumChainWork = uint256{};
        consensus.defaultAssumeValid = uint256{};

        consensus.nAuxpowStartHeight = 0;
        consensus.nAuxpowChainId = Consensus::Params::MARSX_AUXPOW_CHAIN_ID;
        consensus.fStrictChainId = true;
        consensus.nLegacyBlocksBefore = 0;

        // TBD: ASCII "MARR". Must stay distinct from mainnet "MARS".
        pchMessageStart[0] = 0x4d;
        pchMessageStart[1] = 0x41;
        pchMessageStart[2] = 0x52;
        pchMessageStart[3] = 0x52;
        // Regtest P2P port. Replaces 19443, which is Litecoin regtest's RPC
        // port. The default onion port is this value plus one (37462).
        nDefaultPort = 37461;
        nPruneAfterHeight = opts.fastprune ? 100 : 1000;
        m_assumed_blockchain_size = 0;
        m_assumed_chain_state_size = 0;

        for (const auto& [dep, height] : opts.activation_heights) {
            switch (dep) {
            case Consensus::BuriedDeployment::DEPLOYMENT_P2SH:
                consensus.BIP16Height = int{height};
                break;
            case Consensus::BuriedDeployment::DEPLOYMENT_SEGWIT:
                consensus.SegwitHeight = int{height};
                break;
            case Consensus::BuriedDeployment::DEPLOYMENT_HEIGHTINCB:
                consensus.BIP34Height = int{height};
                break;
            case Consensus::BuriedDeployment::DEPLOYMENT_DERSIG:
                consensus.BIP66Height = int{height};
                break;
            case Consensus::BuriedDeployment::DEPLOYMENT_CLTV:
                consensus.BIP65Height = int{height};
                break;
            case Consensus::BuriedDeployment::DEPLOYMENT_CSV:
                consensus.CSVHeight = int{height};
                break;
            }
        }

        for (const auto& [deployment_pos, version_bits_params] : opts.version_bits_parameters) {
            consensus.vDeployments[deployment_pos].nStartTime = version_bits_params.start_time;
            consensus.vDeployments[deployment_pos].nTimeout = version_bits_params.timeout;
            consensus.vDeployments[deployment_pos].min_activation_height = version_bits_params.min_activation_height;
        }

        genesis = CreateMarsXGenesisBlock(0x207fffff, 0);
        consensus.hashGenesisBlock = genesis.GetHash();
        assert(consensus.hashGenesisBlock == uint256{"338887375bb0655f5bab1c86dc5484da1f0b1d3ae27323dd4b7c85378bde59ae"});
        assert(genesis.hashMerkleRoot == uint256{"4efc4bcabad2b6f1dca9898fd0aaabfff91b4e69f3d1096f5268f1d4162483d5"});

        vFixedSeeds.clear(); // MarsX seed nodes TBD — add here.
        vSeeds.clear();
        // Regtest keeps this placeholder. It is not a MarsX DNS seed.
        vSeeds.emplace_back("dummySeed.invalid.");

        fDefaultConsistencyChecks = true;
        m_is_mockable_chain = true;

        // No shipped assumeutxo snapshot. Regtest can still load one once a
        // height is configured here.
        m_assumeutxo_data = {};

        chainTxData = ChainTxData{
            .nTime = 0,
            .tx_count = 0,
            .dTxRate = 0.001, // Set a non-zero rate to make it testable
        };

        base58Prefixes[PUBKEY_ADDRESS] = std::vector<unsigned char>(1,111);
        base58Prefixes[SCRIPT_ADDRESS] = std::vector<unsigned char>(1,196);
        base58Prefixes[SECRET_KEY] =     std::vector<unsigned char>(1,239);
        base58Prefixes[EXT_PUBLIC_KEY] = {0x04, 0x35, 0x87, 0xCF};
        base58Prefixes[EXT_SECRET_KEY] = {0x04, 0x35, 0x83, 0x94};

        // Regtest addresses start with rmarsx1.
        // Eduardo confirmed this HRP on 22 October 2026.
        bech32_hrp = "rmarsx";

        // Copied from Testnet4.
        m_headers_sync_params = HeadersSyncParams{
            .commitment_period = 275,
            .redownload_buffer_size = 7017, // 7017/275 = ~25.5 commitments
        };
    }

};

std::unique_ptr<const CChainParams> CChainParams::SigNet(const SigNetOptions& options)
{
    return std::make_unique<const SigNetParams>(options);
}

std::unique_ptr<const CChainParams> CChainParams::RegTest(const RegTestOptions& options)
{
    return std::make_unique<const CRegTestParams>(options);
}

std::unique_ptr<const CChainParams> CChainParams::Main()
{
    return std::make_unique<const CMainParams>();
}

std::unique_ptr<const CChainParams> CChainParams::TestNet()
{
    return std::make_unique<const CTestNetParams>();
}

std::unique_ptr<const CChainParams> CChainParams::TestNet4()
{
    return std::make_unique<const CTestNet4Params>();
}

std::vector<int> CChainParams::GetAvailableSnapshotHeights() const
{
    std::vector<int> heights;
    heights.reserve(m_assumeutxo_data.size());

    for (const auto& data : m_assumeutxo_data) {
        heights.emplace_back(data.height);
    }
    return heights;
}

std::optional<ChainType> GetNetworkForMagic(const MessageStartChars& message)
{
    const auto mainnet_msg = CChainParams::Main()->MessageStart();
    const auto testnet_msg = CChainParams::TestNet()->MessageStart();
    const auto testnet4_msg = CChainParams::TestNet4()->MessageStart();
    const auto regtest_msg = CChainParams::RegTest({})->MessageStart();
    const auto signet_msg = CChainParams::SigNet({})->MessageStart();

    if (std::ranges::equal(message, mainnet_msg)) {
        return ChainType::MAIN;
    } else if (std::ranges::equal(message, testnet_msg)) {
        return ChainType::TESTNET;
    } else if (std::ranges::equal(message, testnet4_msg)) {
        return ChainType::TESTNET4;
    } else if (std::ranges::equal(message, regtest_msg)) {
        return ChainType::REGTEST;
    } else if (std::ranges::equal(message, signet_msg)) {
        return ChainType::SIGNET;
    }
    return std::nullopt;
}
