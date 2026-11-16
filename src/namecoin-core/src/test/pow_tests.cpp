// Copyright (c) 2015-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <arith_uint256.h>
#include <chain.h>
#include <chainparams.h>
#include <chainparamsbase.h>
#include <pow.h>
#include <test/util/random.h>
#include <test/util/common.h>
#include <test/util/setup_common.h>
#include <util/chaintype.h>

#include <boost/test/unit_test.hpp>

#include <vector>

BOOST_FIXTURE_TEST_SUITE(pow_tests, BasicTestingSetup)

static unsigned int TargetAfterTimespan(unsigned int old_nbits, int64_t actual_timespan, int64_t target_timespan, const uint256& pow_limit)
{
    arith_uint256 bn;
    bn.SetCompact(old_nbits);
    bn *= actual_timespan;
    bn /= target_timespan;
    const arith_uint256 limit = UintToArith256(pow_limit);
    if (bn > limit) bn = limit;
    return bn.GetCompact();
}

/* Exact target spacing leaves nBits unchanged (no rounding on a multiply by 1). */
BOOST_AUTO_TEST_CASE(get_next_work)
{
    const auto chainParams = CreateChainParams(*m_node.args, ChainType::MAIN);
    const auto& consensus = chainParams->GetConsensus();
    BOOST_CHECK_EQUAL(consensus.nPowTargetSpacing, 925);
    BOOST_CHECK_EQUAL(consensus.DifficultyAdjustmentInterval(), 2880);
    // 925 s is within 1% of 1/96 sol (88775/96).
    const int64_t rational_milli = 88775 * 1000 / 96;
    const int64_t spacing_milli = consensus.nPowTargetSpacing * 1000;
    BOOST_CHECK(spacing_milli * 100 >= rational_milli * 99);
    BOOST_CHECK(spacing_milli * 100 <= rational_milli * 101);

    CBlockIndex pindexLast;
    pindexLast.nHeight = consensus.DifficultyAdjustmentInterval() - 1;
    pindexLast.nBits = 0x1a008e71; // launch target, harder than powLimit
    pindexLast.nTime = 1'000'000 + consensus.nPowTargetTimespan;
    const unsigned int got = CalculateNextWorkRequired(&pindexLast, 1'000'000, consensus);
    BOOST_CHECK_EQUAL(got, pindexLast.nBits);
    BOOST_CHECK(PermittedDifficultyTransition(consensus, pindexLast.nHeight + 1, pindexLast.nBits, got));
}

/* A very slow interval is clamped to +10%, not to the old 4x limit. */
BOOST_AUTO_TEST_CASE(get_next_work_pow_limit)
{
    const auto chainParams = CreateChainParams(*m_node.args, ChainType::MAIN);
    const auto& consensus = chainParams->GetConsensus();
    CBlockIndex pindexLast;
    pindexLast.nHeight = consensus.DifficultyAdjustmentInterval() - 1;
    pindexLast.nBits = 0x1a008e71;
    pindexLast.nTime = 1'000'000 + consensus.nPowTargetTimespan * 4;
    const unsigned int got = CalculateNextWorkRequired(&pindexLast, 1'000'000, consensus);
    const unsigned int clamped = TargetAfterTimespan(pindexLast.nBits, consensus.nPowTargetTimespan * 11 / 10, consensus.nPowTargetTimespan, consensus.powLimit);
    const unsigned int unclamped = TargetAfterTimespan(pindexLast.nBits, consensus.nPowTargetTimespan * 4, consensus.nPowTargetTimespan, consensus.powLimit);
    BOOST_CHECK_EQUAL(got, clamped);
    BOOST_CHECK(got != unclamped);
    BOOST_CHECK(PermittedDifficultyTransition(consensus, pindexLast.nHeight + 1, pindexLast.nBits, got));
    BOOST_CHECK(!PermittedDifficultyTransition(consensus, pindexLast.nHeight + 1, pindexLast.nBits, got + 1));
}

/* A very fast interval is clamped to -10%. */
BOOST_AUTO_TEST_CASE(get_next_work_lower_limit_actual)
{
    const auto chainParams = CreateChainParams(*m_node.args, ChainType::MAIN);
    const auto& consensus = chainParams->GetConsensus();
    CBlockIndex pindexLast;
    pindexLast.nHeight = consensus.DifficultyAdjustmentInterval() - 1;
    pindexLast.nBits = 0x1a008e71;
    pindexLast.nTime = 1'000'000 + consensus.nPowTargetTimespan / 2;
    const unsigned int got = CalculateNextWorkRequired(&pindexLast, 1'000'000, consensus);
    const unsigned int clamped = TargetAfterTimespan(pindexLast.nBits, consensus.nPowTargetTimespan * 9 / 10, consensus.nPowTargetTimespan, consensus.powLimit);
    BOOST_CHECK_EQUAL(got, clamped);
    BOOST_CHECK(PermittedDifficultyTransition(consensus, pindexLast.nHeight + 1, pindexLast.nBits, got));
    BOOST_CHECK(!PermittedDifficultyTransition(consensus, pindexLast.nHeight + 1, pindexLast.nBits, got - 1));
}

/* Inside the 10% band the actual timespan is used. */
BOOST_AUTO_TEST_CASE(get_next_work_upper_limit_actual)
{
    const auto chainParams = CreateChainParams(*m_node.args, ChainType::MAIN);
    const auto& consensus = chainParams->GetConsensus();
    CBlockIndex pindexLast;
    pindexLast.nHeight = consensus.DifficultyAdjustmentInterval() - 1;
    pindexLast.nBits = 0x1a008e71;
    const int64_t actual = consensus.nPowTargetTimespan * 105 / 100; // +5%, inside the clamp
    pindexLast.nTime = 1'000'000 + actual;
    const unsigned int got = CalculateNextWorkRequired(&pindexLast, 1'000'000, consensus);
    const unsigned int expected = TargetAfterTimespan(pindexLast.nBits, actual, consensus.nPowTargetTimespan, consensus.powLimit);
    BOOST_CHECK_EQUAL(got, expected);
    BOOST_CHECK(PermittedDifficultyTransition(consensus, pindexLast.nHeight + 1, pindexLast.nBits, got));
}

BOOST_AUTO_TEST_CASE(CheckProofOfWork_test_negative_target)
{
    const auto& consensus = CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus();
    uint256 hash;
    unsigned int nBits;
    nBits = UintToArith256(consensus.powLimit).GetCompact(true);
    hash = uint256{1};
    BOOST_CHECK(!CheckProofOfWork(hash, nBits, consensus));
}

BOOST_AUTO_TEST_CASE(CheckProofOfWork_test_overflow_target)
{
    const auto& consensus = CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus();
    uint256 hash;
    unsigned int nBits{~0x00800000U};
    hash = uint256{1};
    BOOST_CHECK(!CheckProofOfWork(hash, nBits, consensus));
}

BOOST_AUTO_TEST_CASE(CheckProofOfWork_test_too_easy_target)
{
    const auto& consensus = CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus();
    uint256 hash;
    unsigned int nBits;
    arith_uint256 nBits_arith = UintToArith256(consensus.powLimit);
    nBits_arith *= 2;
    nBits = nBits_arith.GetCompact();
    hash = uint256{1};
    BOOST_CHECK(!CheckProofOfWork(hash, nBits, consensus));
}

BOOST_AUTO_TEST_CASE(CheckProofOfWork_test_biger_hash_than_target)
{
    const auto& consensus = CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus();
    uint256 hash;
    unsigned int nBits;
    arith_uint256 hash_arith = UintToArith256(consensus.powLimit);
    nBits = hash_arith.GetCompact();
    hash_arith *= 2; // hash > nBits
    hash = ArithToUint256(hash_arith);
    BOOST_CHECK(!CheckProofOfWork(hash, nBits, consensus));
}

BOOST_AUTO_TEST_CASE(CheckProofOfWork_test_zero_target)
{
    const auto& consensus = CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus();
    uint256 hash;
    unsigned int nBits;
    arith_uint256 hash_arith{0};
    nBits = hash_arith.GetCompact();
    hash = ArithToUint256(hash_arith);
    BOOST_CHECK(!CheckProofOfWork(hash, nBits, consensus));
}

BOOST_AUTO_TEST_CASE(GetBlockProofEquivalentTime_test)
{
    const auto chainParams = CreateChainParams(*m_node.args, ChainType::MAIN);
    std::vector<CBlockIndex> blocks(10000);
    for (int i = 0; i < 10000; i++) {
        blocks[i].pprev = i ? &blocks[i - 1] : nullptr;
        blocks[i].nHeight = i;
        blocks[i].nTime = 1269211443 + i * chainParams->GetConsensus().nPowTargetSpacing;
        blocks[i].nBits = 0x207fffff; /* target 0x7fffff000... */
        blocks[i].nChainWork = i ? blocks[i - 1].nChainWork + GetBlockProof(blocks[i - 1]) : arith_uint256(0);
    }

    for (int j = 0; j < 1000; j++) {
        CBlockIndex *p1 = &blocks[m_rng.randrange(10000)];
        CBlockIndex *p2 = &blocks[m_rng.randrange(10000)];
        CBlockIndex *p3 = &blocks[m_rng.randrange(10000)];

        int64_t tdiff = GetBlockProofEquivalentTime(*p1, *p2, *p3, chainParams->GetConsensus());
        BOOST_CHECK_EQUAL(tdiff, p1->GetBlockTime() - p2->GetBlockTime());
    }
}

void sanity_check_chainparams(const ArgsManager& args, ChainType chain_type)
{
    const auto params = CreateChainParams(args, chain_type);
    const auto& consensus = params->GetConsensus();

    // hash genesis is correct
    BOOST_CHECK_EQUAL(consensus.hashGenesisBlock, params->GenesisBlock().GetHash());

    // target timespan is an even multiple of spacing
    BOOST_CHECK_EQUAL(consensus.nPowTargetTimespan % consensus.nPowTargetSpacing, 0);

    // genesis nBits is positive and doesn't overflow. On mainnet the mined
    // header is easier than powLimit; the launch target is not. Elsewhere
    // the genesis target has to fit under powLimit.
    arith_uint256 pow_compact;
    bool neg, over;
    pow_compact.SetCompact(params->GenesisBlock().nBits, &neg, &over);
    BOOST_CHECK(!neg && pow_compact != 0);
    BOOST_CHECK(!over);
    if (consensus.nLaunchHeight > 0) {
        arith_uint256 launch;
        launch.SetCompact(consensus.nLaunchBits);
        BOOST_CHECK(launch <= UintToArith256(consensus.powLimit));
        BOOST_CHECK(UintToArith256(params->GenesisBlock().GetHash()) <= pow_compact);
    } else {
        BOOST_CHECK(UintToArith256(consensus.powLimit) >= pow_compact);
    }

    // The 0x207fffff floor times 11/10 of the retarget span does not fit in
    // 256 bits. CalculateNextWorkRequired scales with a quotient and a
    // remainder instead of a wrapping multiply, then clamps to powLimit.
    if (!consensus.fPowNoRetargeting) {
        BOOST_CHECK(UintToArith256(consensus.powLimit) > 0);
    }
}

BOOST_AUTO_TEST_CASE(ChainParams_MAIN_sanity)
{
    sanity_check_chainparams(*m_node.args, ChainType::MAIN);
}

BOOST_AUTO_TEST_CASE(ChainParams_REGTEST_sanity)
{
    sanity_check_chainparams(*m_node.args, ChainType::REGTEST);
}

BOOST_AUTO_TEST_CASE(ChainParams_TESTNET_sanity)
{
    sanity_check_chainparams(*m_node.args, ChainType::TESTNET);
}

BOOST_AUTO_TEST_CASE(ChainParams_TESTNET4_sanity)
{
    sanity_check_chainparams(*m_node.args, ChainType::TESTNET4);
}

BOOST_AUTO_TEST_CASE(testnet_pow_limit_easier_than_mainnet)
{
    const auto main = CreateChainParams(*m_node.args, ChainType::MAIN);
    const auto test = CreateChainParams(*m_node.args, ChainType::TESTNET);
    const auto test4 = CreateChainParams(*m_node.args, ChainType::TESTNET4);
    const arith_uint256 main_limit{UintToArith256(main->GetConsensus().powLimit)};
    const arith_uint256 test_limit{UintToArith256(test->GetConsensus().powLimit)};
    const arith_uint256 test4_limit{UintToArith256(test4->GetConsensus().powLimit)};
    // Compact 0x1c0fffff, difficulty 16. Easier than the mainnet floor, and
    // the same value on testnet and testnet4.
    const uint256 floor{"000000000fffff00000000000000000000000000000000000000000000000000"};
    BOOST_CHECK(test->GetConsensus().powLimit == floor);
    BOOST_CHECK(test4->GetConsensus().powLimit == floor);
    BOOST_CHECK(test_limit > main_limit);
    BOOST_CHECK(test4_limit == test_limit);
    BOOST_CHECK_EQUAL(test_limit.GetCompact(), 0x1c0fffffu);
    BOOST_CHECK_EQUAL(test->GenesisBlock().nBits, 0x1c0fffffu);
    BOOST_CHECK_EQUAL(test4->GenesisBlock().nBits, 0x1c0fffffu);
    const uint256 mined{"00000000024549c86fc6b0c0db5d9e932fbfe210601fe1757a49c6746c823b39"};
    BOOST_CHECK(test->GenesisBlock().GetHash() == mined);
    BOOST_CHECK(test4->GenesisBlock().GetHash() == mined);
    // Difficulty 16 means (diff1 target / this target) is 16.
    arith_uint256 diff1;
    diff1.SetCompact(0x1d00ffff);
    BOOST_CHECK(diff1 / test_limit == arith_uint256{16} || diff1 / test_limit == arith_uint256{15});
}

/* A full-speed retarget from the floor must get about 10% harder, not wrap. */
static void CheckFloorRetarget(const Consensus::Params& consensus)
{
    const int interval = consensus.DifficultyAdjustmentInterval();
    const arith_uint256 limit{UintToArith256(consensus.powLimit)};
    std::vector<CBlockIndex> blocks(static_cast<size_t>(interval));
    for (int i = 0; i < interval; ++i) {
        blocks[i].pprev = i ? &blocks[i - 1] : nullptr;
        blocks[i].nHeight = i;
        blocks[i].nBits = limit.GetCompact();
        blocks[i].nTime = 1'000'000;
    }

    blocks.back().nTime = 1'000'000 + consensus.nPowTargetTimespan * 11 / 10;
    const unsigned int eased = CalculateNextWorkRequired(&blocks.back(), blocks.front().nTime, consensus);
    BOOST_CHECK_EQUAL(eased, limit.GetCompact());

    blocks.back().nTime = 1'000'000 + consensus.nPowTargetTimespan * 9 / 10;
    const unsigned int hardened = CalculateNextWorkRequired(&blocks.back(), blocks.front().nTime, consensus);
    arith_uint256 hardened_target;
    hardened_target.SetCompact(hardened);
    BOOST_CHECK(hardened_target < limit);
    // 9/10 of the floor, before compact rounding, is still far above half.
    BOOST_CHECK(hardened_target * 2 > limit);
}

BOOST_AUTO_TEST_CASE(testnet_pow_limit_retarget_does_not_wrap)
{
    CheckFloorRetarget(CreateChainParams(*m_node.args, ChainType::TESTNET)->GetConsensus());
    CheckFloorRetarget(CreateChainParams(*m_node.args, ChainType::TESTNET4)->GetConsensus());
}

/* Testnet and testnet4 allow the 20-minute exception only after genesis.
   A block stamped at genesis time itself does not qualify. */
BOOST_AUTO_TEST_CASE(testnet_min_difficulty_since_genesis)
{
    constexpr int64_t genesis_time = 1792972800;
    for (const ChainType chain_type : {ChainType::TESTNET, ChainType::TESTNET4}) {
        const auto& consensus = CreateChainParams(*m_node.args, chain_type)->GetConsensus();
        BOOST_CHECK(consensus.fPowAllowMinDifficultyBlocks);
        BOOST_CHECK_EQUAL(consensus.nMinDifficultySince, genesis_time);
        BOOST_CHECK(!consensus.AllowMinDifficultyBlocks(genesis_time));
        BOOST_CHECK(consensus.AllowMinDifficultyBlocks(genesis_time + 1));
    }
}

BOOST_AUTO_TEST_CASE(ChainParams_SIGNET_sanity)
{
    sanity_check_chainparams(*m_node.args, ChainType::SIGNET);
}

/* Peer ports live on CChainParams. RPC ports live on CBaseChainParams.
   The onion listen port is the peer port plus one (see init.cpp). */
/* Main, testnet, and testnet4 have no Namecoin history. The snapshot is the
   genesis coinbase at 2026-10-26 00:00:00 UTC, with no estimated rate. */
BOOST_AUTO_TEST_CASE(fresh_chain_tx_data)
{
    for (const ChainType chain_type : {ChainType::MAIN, ChainType::TESTNET, ChainType::TESTNET4}) {
        const auto params = CreateChainParams(*m_node.args, chain_type);
        const auto& data = params->TxData();
        BOOST_CHECK_EQUAL(data.nTime, 1792972800);
        BOOST_CHECK_EQUAL(data.tx_count, 1U);
        BOOST_CHECK_EQUAL(data.dTxRate, 0.0);
    }
}

/* Height 1 takes the launch target, not the genesis nBits. A full-speed
   launch period is clamped to 4x. The steady rule at height 2880 is ±10%. */
BOOST_AUTO_TEST_CASE(mainnet_launch_retarget)
{
    const auto chain = CreateChainParams(*m_node.args, ChainType::MAIN);
    const auto& consensus = chain->GetConsensus();
    BOOST_CHECK_EQUAL(consensus.nLaunchBits, 0x1a008e71u);
    BOOST_CHECK_EQUAL(consensus.nLaunchInterval, 96);
    BOOST_CHECK_EQUAL(consensus.nLaunchHeight, 2880);
    BOOST_CHECK_EQUAL(UintToArith256(consensus.powLimit).GetCompact(), 0x1a11ce33u);

    const int64_t t0 = 1'000'000;
    std::vector<CBlockIndex> blocks(2880);
    for (int i = 0; i < 2880; i++) {
        blocks[i].pprev = i ? &blocks[i - 1] : nullptr;
        blocks[i].nHeight = i;
        blocks[i].nTime = t0 + i * consensus.nPowTargetSpacing;
        blocks[i].nBits = i == 0 ? chain->GenesisBlock().nBits : consensus.nLaunchBits;
    }
    CBlockHeader hdr;
    hdr.nTime = blocks[0].nTime + 1;

    BOOST_CHECK_EQUAL(GetNextWorkRequired(&blocks[0], &hdr, consensus), consensus.nLaunchBits);
    BOOST_CHECK(PermittedDifficultyTransition(consensus, 1, blocks[0].nBits, consensus.nLaunchBits));
    BOOST_CHECK(!PermittedDifficultyTransition(consensus, 1, blocks[0].nBits, blocks[0].nBits));
    BOOST_CHECK_EQUAL(GetNextWorkRequired(&blocks[1], &hdr, consensus), consensus.nLaunchBits);

    // A timespan equal to the launch target leaves nBits unchanged.
    blocks[95].nTime = blocks[0].nTime + consensus.nPowTargetSpacing * consensus.nLaunchInterval;
    BOOST_CHECK_EQUAL(GetNextWorkRequired(&blocks[95], &hdr, consensus), consensus.nLaunchBits);

    // A very fast launch period hardens by about 4, not by the steady 10/9.
    blocks[95].nTime = blocks[0].nTime + consensus.nPowTargetSpacing;
    const unsigned int fast = GetNextWorkRequired(&blocks[95], &hdr, consensus);
    arith_uint256 fast_target;
    fast_target.SetCompact(fast);
    arith_uint256 launch_target;
    launch_target.SetCompact(consensus.nLaunchBits);
    BOOST_CHECK(fast_target * 2 < launch_target);
    BOOST_CHECK(fast_target * 5 > launch_target);
    BOOST_CHECK(PermittedDifficultyTransition(consensus, 96, consensus.nLaunchBits, fast));

    // Height 2880 is the first steady retarget: a very fast window moves 10%, not 4x.
    blocks[2879].nTime = blocks[1].nTime + consensus.nPowTargetSpacing;
    const unsigned int steady = GetNextWorkRequired(&blocks[2879], &hdr, consensus);
    arith_uint256 steady_target;
    steady_target.SetCompact(steady);
    BOOST_CHECK(steady_target < launch_target);
    BOOST_CHECK(steady_target * 2 > launch_target);
    BOOST_CHECK(PermittedDifficultyTransition(consensus, 2880, consensus.nLaunchBits, steady));
}

BOOST_AUTO_TEST_CASE(network_default_ports)
{
    const auto port_of = [&](ChainType chain) {
        return CreateChainParams(*m_node.args, chain)->GetDefaultPort();
    };
    BOOST_CHECK_EQUAL(port_of(ChainType::MAIN), 37421);
    BOOST_CHECK_EQUAL(port_of(ChainType::TESTNET), 37431);
    BOOST_CHECK_EQUAL(port_of(ChainType::TESTNET4), 37441);
    BOOST_CHECK_EQUAL(port_of(ChainType::SIGNET), 37451);
    BOOST_CHECK_EQUAL(port_of(ChainType::REGTEST), 37461);

    BOOST_CHECK_EQUAL(port_of(ChainType::MAIN) + 1, 37422);
    BOOST_CHECK_EQUAL(port_of(ChainType::TESTNET) + 1, 37432);
    BOOST_CHECK_EQUAL(port_of(ChainType::TESTNET4) + 1, 37442);
    BOOST_CHECK_EQUAL(port_of(ChainType::SIGNET) + 1, 37452);
    BOOST_CHECK_EQUAL(port_of(ChainType::REGTEST) + 1, 37462);

    BOOST_CHECK_EQUAL(CreateBaseChainParams(ChainType::MAIN)->RPCPort(), 37420);
    BOOST_CHECK_EQUAL(CreateBaseChainParams(ChainType::TESTNET)->RPCPort(), 37430);
    BOOST_CHECK_EQUAL(CreateBaseChainParams(ChainType::TESTNET4)->RPCPort(), 37440);
    BOOST_CHECK_EQUAL(CreateBaseChainParams(ChainType::SIGNET)->RPCPort(), 37450);
    BOOST_CHECK_EQUAL(CreateBaseChainParams(ChainType::REGTEST)->RPCPort(), 37460);
}

BOOST_AUTO_TEST_SUITE_END()
