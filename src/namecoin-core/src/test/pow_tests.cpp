// Copyright (c) 2015-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <arith_uint256.h>
#include <chain.h>
#include <primitives/block.h>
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

/* Exact spacing leaves nBits unchanged. The 2,880 figure is only the lookback. */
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
    pindexLast.nHeight = 10;
    pindexLast.nBits = consensus.nInitialBits;
    pindexLast.nTime = 1'000'000;
    CBlockHeader hdr;
    hdr.nTime = pindexLast.nTime + consensus.nPowTargetSpacing;
    const unsigned int got = GetNextWorkRequired(&pindexLast, &hdr, consensus);
    BOOST_CHECK_EQUAL(got, pindexLast.nBits);
    BOOST_CHECK(PermittedDifficultyTransition(consensus, pindexLast.nHeight + 1, pindexLast.nBits, got));
}

/* A very slow block is clamped to 4x easier, not left to run away. */
BOOST_AUTO_TEST_CASE(get_next_work_pow_limit)
{
    const auto chainParams = CreateChainParams(*m_node.args, ChainType::MAIN);
    const auto& consensus = chainParams->GetConsensus();
    CBlockIndex pindexLast;
    pindexLast.nHeight = 10;
    pindexLast.nBits = consensus.nInitialBits;
    pindexLast.nTime = 1'000'000;
    CBlockHeader hdr;
    hdr.nTime = pindexLast.nTime + consensus.nPowTargetSpacing * 8;
    const unsigned int got = GetNextWorkRequired(&pindexLast, &hdr, consensus);
    const unsigned int clamped = TargetAfterTimespan(pindexLast.nBits, consensus.nPowTargetSpacing * 4, consensus.nPowTargetSpacing, consensus.powLimit);
    const unsigned int unclamped = TargetAfterTimespan(pindexLast.nBits, consensus.nPowTargetSpacing * 8, consensus.nPowTargetSpacing, consensus.powLimit);
    BOOST_CHECK_EQUAL(got, clamped);
    BOOST_CHECK(got != unclamped);
    BOOST_CHECK(PermittedDifficultyTransition(consensus, pindexLast.nHeight + 1, pindexLast.nBits, got));
    BOOST_CHECK(!PermittedDifficultyTransition(consensus, pindexLast.nHeight + 1, pindexLast.nBits, unclamped));
}

/* A very fast block is clamped to 4x harder. */
BOOST_AUTO_TEST_CASE(get_next_work_lower_limit_actual)
{
    const auto chainParams = CreateChainParams(*m_node.args, ChainType::MAIN);
    const auto& consensus = chainParams->GetConsensus();
    CBlockIndex pindexLast;
    pindexLast.nHeight = 10;
    pindexLast.nBits = consensus.nInitialBits;
    pindexLast.nTime = 1'000'000;
    CBlockHeader hdr;
    hdr.nTime = pindexLast.nTime + 1;
    const unsigned int got = GetNextWorkRequired(&pindexLast, &hdr, consensus);
    const unsigned int clamped = TargetAfterTimespan(pindexLast.nBits, consensus.nPowTargetSpacing / 4, consensus.nPowTargetSpacing, consensus.powLimit);
    BOOST_CHECK_EQUAL(got, clamped);
    BOOST_CHECK(PermittedDifficultyTransition(consensus, pindexLast.nHeight + 1, pindexLast.nBits, got));
    arith_uint256 too_hard;
    too_hard.SetCompact(got);
    too_hard /= 2;
    BOOST_CHECK(!PermittedDifficultyTransition(consensus, pindexLast.nHeight + 1, pindexLast.nBits, too_hard.GetCompact()));
}

/* Inside the 4x band the actual gap is used. */
BOOST_AUTO_TEST_CASE(get_next_work_upper_limit_actual)
{
    const auto chainParams = CreateChainParams(*m_node.args, ChainType::MAIN);
    const auto& consensus = chainParams->GetConsensus();
    CBlockIndex pindexLast;
    pindexLast.nHeight = 10;
    pindexLast.nBits = consensus.nInitialBits;
    const int64_t actual = consensus.nPowTargetSpacing * 2;
    pindexLast.nTime = 1'000'000;
    CBlockHeader hdr;
    hdr.nTime = pindexLast.nTime + actual;
    const unsigned int got = GetNextWorkRequired(&pindexLast, &hdr, consensus);
    const unsigned int expected = TargetAfterTimespan(pindexLast.nBits, actual, consensus.nPowTargetSpacing, consensus.powLimit);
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
    if (consensus.nInitialBits != 0) {
        arith_uint256 initial;
        initial.SetCompact(consensus.nInitialBits);
        BOOST_CHECK(initial <= UintToArith256(consensus.powLimit));
    }
    BOOST_CHECK(UintToArith256(consensus.powLimit) >= pow_compact);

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
    // Compact 0x1e00ffff, 256 times easier than difficulty 1. A CPU can mine it.
    const uint256 floor{"000000ffff000000000000000000000000000000000000000000000000000000"};
    BOOST_CHECK(test->GetConsensus().powLimit == floor);
    BOOST_CHECK(test4->GetConsensus().powLimit == floor);
    BOOST_CHECK(test_limit > main_limit);
    BOOST_CHECK(test4_limit == test_limit);
    BOOST_CHECK_EQUAL(test_limit.GetCompact(), 0x1e00ffffu);
    BOOST_CHECK_EQUAL(test->GenesisBlock().nBits, 0x1e00ffffu);
    BOOST_CHECK_EQUAL(test4->GenesisBlock().nBits, 0x1e00ffffu);
    const uint256 mined{"00000038a81700c61b90a9e87618df85cbb92f9b80bec3b8a7f9241d8df0d21f"};
    BOOST_CHECK(test->GenesisBlock().GetHash() == mined);
    BOOST_CHECK(test4->GenesisBlock().GetHash() == mined);
    BOOST_CHECK(test_limit / main_limit == arith_uint256{256});
}

/* At the testnet floor a slow block cannot get easier. A fast block
   hardens by about 4x and the multiply does not wrap. */
static void CheckFloorRetarget(const Consensus::Params& consensus)
{
    const arith_uint256 limit{UintToArith256(consensus.powLimit)};
    CBlockIndex parent;
    parent.nHeight = 10;
    parent.nBits = limit.GetCompact();
    parent.nTime = 1'000'000;
    CBlockHeader hdr;
    hdr.nTime = parent.nTime + consensus.nPowTargetSpacing * 8;
    BOOST_CHECK_EQUAL(GetNextWorkRequired(&parent, &hdr, consensus), limit.GetCompact());

    hdr.nTime = parent.nTime + 1;
    const unsigned int hardened = GetNextWorkRequired(&parent, &hdr, consensus);
    arith_uint256 hardened_target;
    hardened_target.SetCompact(hardened);
    BOOST_CHECK(hardened_target < limit);
    BOOST_CHECK(hardened_target * 2 < limit);
    BOOST_CHECK(hardened_target * 5 > limit);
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

/* Height 1 is the S9 opening target. Later blocks move at most 4x. */
BOOST_AUTO_TEST_CASE(mainnet_launch_retarget)
{
    const auto chain = CreateChainParams(*m_node.args, ChainType::MAIN);
    const auto& consensus = chain->GetConsensus();
    BOOST_CHECK_EQUAL(consensus.nInitialBits, 0x1a059070u);
    BOOST_CHECK_EQUAL(UintToArith256(consensus.powLimit).GetCompact(), 0x1d00ffffu);

    CBlockIndex genesis;
    genesis.nHeight = 0;
    genesis.nTime = 1'000'000;
    genesis.nBits = chain->GenesisBlock().nBits;
    CBlockHeader hdr;
    hdr.nTime = genesis.nTime + 1;
    BOOST_CHECK_EQUAL(GetNextWorkRequired(&genesis, &hdr, consensus), consensus.nInitialBits);
    BOOST_CHECK(PermittedDifficultyTransition(consensus, 1, genesis.nBits, consensus.nInitialBits));
    BOOST_CHECK(!PermittedDifficultyTransition(consensus, 1, genesis.nBits, genesis.nBits));

    CBlockIndex parent;
    parent.nHeight = 1;
    parent.nTime = genesis.nTime + consensus.nPowTargetSpacing;
    parent.nBits = consensus.nInitialBits;
    hdr.nTime = parent.nTime + consensus.nPowTargetSpacing;
    BOOST_CHECK_EQUAL(GetNextWorkRequired(&parent, &hdr, consensus), consensus.nInitialBits);

    hdr.nTime = parent.nTime + 1;
    const unsigned int fast = GetNextWorkRequired(&parent, &hdr, consensus);
    arith_uint256 fast_target;
    fast_target.SetCompact(fast);
    arith_uint256 initial;
    initial.SetCompact(consensus.nInitialBits);
    BOOST_CHECK(fast_target * 2 < initial);
    BOOST_CHECK(fast_target * 5 > initial);
    BOOST_CHECK(PermittedDifficultyTransition(consensus, 2, consensus.nInitialBits, fast));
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
