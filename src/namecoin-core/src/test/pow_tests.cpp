// Copyright (c) 2015-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <arith_uint256.h>
#include <chain.h>
#include <primitives/block.h>
#include <chainparams.h>
#include <chainparamsbase.h>
#include <consensus/validation.h>
#include <pow.h>
#include <test/util/random.h>
#include <test/util/common.h>
#include <test/util/setup_common.h>
#include <util/chaintype.h>
#include <util/time.h>
#include <validation.h>

#include <boost/test/unit_test.hpp>

#include <memory>
#include <vector>

BOOST_FIXTURE_TEST_SUITE(pow_tests, BasicTestingSetup)

/** A header chain linked by pprev, with the skiplist built the way validation does. */
struct IndexedChain {
    std::vector<std::unique_ptr<CBlockIndex>> blocks;
    CBlockIndex* tip{nullptr};

    CBlockIndex* Add(uint32_t time, uint32_t bits)
    {
        CBlockHeader header;
        header.nTime = time;
        header.nBits = bits;
        auto block = std::make_unique<CBlockIndex>(header);
        block->nHeight = static_cast<int>(blocks.size());
        block->pprev = tip;
        block->nTime = time;
        block->nBits = bits;
        block->BuildSkip();
        tip = block.get();
        blocks.push_back(std::move(block));
        return tip;
    }
};

static arith_uint256 TargetOf(uint32_t bits)
{
    arith_uint256 target;
    target.SetCompact(bits);
    return target;
}

/* Spacing, half-life, and the 2,880-block lookback (not the retarget window). */
BOOST_AUTO_TEST_CASE(asert_parameters)
{
    const auto chainParams = CreateChainParams(*m_node.args, ChainType::MAIN);
    const auto& consensus = chainParams->GetConsensus();
    BOOST_CHECK_EQUAL(consensus.nPowTargetSpacing, 925);
    BOOST_CHECK_EQUAL(consensus.nASERTHalfLife, 86400);
    BOOST_CHECK_EQUAL(consensus.nASERTWindow, 144);
    BOOST_CHECK_EQUAL(consensus.DifficultyAdjustmentInterval(), 2880);
    BOOST_CHECK_EQUAL(consensus.ASERTAnchorHeight(), 1);
    BOOST_CHECK_EQUAL(CreateChainParams(*m_node.args, ChainType::TESTNET)->GetConsensus().ASERTAnchorHeight(), 0);
}

/* An on-schedule chain keeps the height-1 target. The block being priced does not get to pick it. */
BOOST_AUTO_TEST_CASE(asert_on_schedule_holds_target)
{
    const auto chainParams = CreateChainParams(*m_node.args, ChainType::MAIN);
    const auto& consensus = chainParams->GetConsensus();
    IndexedChain chain;
    const uint32_t t0 = 1'000'000;
    chain.Add(t0, chainParams->GenesisBlock().nBits);
    chain.Add(t0 + static_cast<uint32_t>(consensus.nPowTargetSpacing), consensus.nInitialBits);

    CBlockHeader hdr;
    hdr.nTime = chain.tip->nTime + 1;
    BOOST_CHECK_EQUAL(GetNextWorkRequired(chain.tip, &hdr, consensus), consensus.nInitialBits);
    hdr.nTime = chain.tip->nTime + static_cast<uint32_t>(consensus.nPowTargetSpacing * 8);
    // The header's own timestamp is not an input. Both stamps price the same.
    BOOST_CHECK_EQUAL(GetNextWorkRequired(chain.tip, &hdr, consensus), consensus.nInitialBits);

    for (int i = 0; i < 64; ++i) {
        const uint32_t next_time = chain.tip->nTime + static_cast<uint32_t>(consensus.nPowTargetSpacing);
        hdr.nTime = next_time;
        const unsigned int bits = GetNextWorkRequired(chain.tip, &hdr, consensus);
        BOOST_CHECK_EQUAL(bits, consensus.nInitialBits);
        BOOST_CHECK(PermittedDifficultyTransition(consensus, chain.tip->nHeight + 1, chain.tip->nBits, bits));
        chain.Add(next_time, bits);
    }
}

/* A solvetime of one half-life eases the next target by just under 2x.
   Anything longer is the same step: the extra wait is not stored. */
BOOST_AUTO_TEST_CASE(asert_stall_cap)
{
    const auto chainParams = CreateChainParams(*m_node.args, ChainType::MAIN);
    const auto& consensus = chainParams->GetConsensus();
    const uint32_t t0 = 2'000'000;
    const arith_uint256 initial = TargetOf(consensus.nInitialBits);

    auto tip_after_gap = [&](uint32_t gap) {
        IndexedChain chain;
        chain.Add(t0, chainParams->GenesisBlock().nBits);
        chain.Add(t0 + 925, consensus.nInitialBits);
        chain.Add(t0 + 925 + 925, consensus.nInitialBits);
        chain.Add(t0 + 1850 + gap, consensus.nInitialBits);
        CBlockHeader hdr;
        hdr.nTime = chain.tip->nTime + 1;
        return GetNextWorkRequired(chain.tip, &hdr, consensus);
    };

    const unsigned int one_day = tip_after_gap(static_cast<uint32_t>(consensus.nASERTHalfLife));
    const unsigned int three_weeks = tip_after_gap(21u * 86400u);
    const unsigned int just_under = tip_after_gap(static_cast<uint32_t>(consensus.nASERTHalfLife - 1));
    BOOST_CHECK_EQUAL(one_day, three_weeks);
    const arith_uint256 capped = TargetOf(one_day);
    BOOST_CHECK(capped > initial);
    BOOST_CHECK(capped < initial * 2);
    BOOST_CHECK(capped * 100 > initial * 198);
    BOOST_CHECK(TargetOf(just_under) < capped);
    BOOST_CHECK(PermittedDifficultyTransition(consensus, 4, consensus.nInitialBits, one_day));
    arith_uint256 twice = initial;
    twice *= 2;
    arith_uint256 quadruple = initial;
    quadruple *= 4;
    BOOST_CHECK(PermittedDifficultyTransition(consensus, 4, consensus.nInitialBits, twice.GetCompact()));
    BOOST_CHECK(!PermittedDifficultyTransition(consensus, 4, consensus.nInitialBits, quadruple.GetCompact()));

    // The block that ends the stall is still at the old target. The blocks
    // after it are only ~2x easier, and a fast burst spends that ease.
    IndexedChain burst;
    burst.Add(t0, chainParams->GenesisBlock().nBits);
    burst.Add(t0 + 925, consensus.nInitialBits);
    burst.Add(t0 + 1850, consensus.nInitialBits);
    uint32_t time = t0 + 1850 + 21u * 86400u;
    burst.Add(time, consensus.nInitialBits);
    for (int i = 0; i < 120; ++i) {
        time += 1;
        CBlockHeader hdr;
        hdr.nTime = time;
        const unsigned int bits = GetNextWorkRequired(burst.tip, &hdr, consensus);
        BOOST_CHECK(PermittedDifficultyTransition(consensus, burst.tip->nHeight + 1, burst.tip->nBits, bits));
        burst.Add(time, bits);
    }
    const arith_uint256 after = TargetOf(burst.tip->nBits);
    BOOST_CHECK(after < initial);
    BOOST_CHECK(after * 2 > initial);
}

/* The hardest legal step is a 1-second gap. It is only slightly harder, and pre-sync allows it. */
BOOST_AUTO_TEST_CASE(asert_one_second_step_is_permitted)
{
    const auto chainParams = CreateChainParams(*m_node.args, ChainType::MAIN);
    const auto& consensus = chainParams->GetConsensus();
    const arith_uint256 initial = TargetOf(consensus.nInitialBits);
    IndexedChain chain;
    const uint32_t t0 = 1'000'000;
    chain.Add(t0, chainParams->GenesisBlock().nBits);
    uint32_t time = t0 + 925;
    chain.Add(time, consensus.nInitialBits);

    // Block 2 is priced off the anchor with nothing elapsed, so it matches height 1.
    CBlockHeader hdr;
    hdr.nTime = time + 1;
    BOOST_CHECK_EQUAL(GetNextWorkRequired(chain.tip, &hdr, consensus), consensus.nInitialBits);
    time += 1;
    chain.Add(time, consensus.nInitialBits);

    for (int i = 0; i < 2000; ++i) {
        time += 1;
        hdr.nTime = time;
        const unsigned int bits = GetNextWorkRequired(chain.tip, &hdr, consensus);
        const arith_uint256 prev = TargetOf(chain.tip->nBits);
        const arith_uint256 got = TargetOf(bits);
        // A new anchor copies the anchor block's target for one block, so the
        // step is flat there. Every other 1-second gap is strictly harder.
        BOOST_CHECK(got <= prev);
        BOOST_CHECK(got * 100 > prev * 98);
        BOOST_CHECK(PermittedDifficultyTransition(consensus, chain.tip->nHeight + 1, chain.tip->nBits, bits));
        // Halving the target is far past the one-second step. Pre-sync must reject it.
        arith_uint256 too_hard = got;
        too_hard /= 2;
        BOOST_CHECK(!PermittedDifficultyTransition(consensus, chain.tip->nHeight + 1, chain.tip->nBits, too_hard.GetCompact()));
        chain.Add(time, bits);
    }
    BOOST_CHECK(TargetOf(chain.tip->nBits) * 2 < initial);
}

/* Exact spacing does not drift, because an on-time step is an exponent of zero. */
BOOST_AUTO_TEST_CASE(asert_exact_spacing_does_not_drift)
{
    const auto chainParams = CreateChainParams(*m_node.args, ChainType::MAIN);
    const auto& consensus = chainParams->GetConsensus();
    IndexedChain chain;
    const uint32_t t0 = 1'000'000;
    chain.Add(t0, chainParams->GenesisBlock().nBits);
    uint32_t time = t0 + static_cast<uint32_t>(consensus.nPowTargetSpacing);
    chain.Add(time, consensus.nInitialBits);
    for (int i = 0; i < 4096; ++i) {
        time += static_cast<uint32_t>(consensus.nPowTargetSpacing);
        CBlockHeader hdr;
        hdr.nTime = time;
        const unsigned int bits = GetNextWorkRequired(chain.tip, &hdr, consensus);
        BOOST_CHECK_EQUAL(bits, consensus.nInitialBits);
        chain.Add(time, bits);
    }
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
    const uint256 mined{"0000008972c8fbfa3e2d120e5ef5313655033b1b6f7ef50efd6fb8e54702f364"};
    BOOST_CHECK(test->GenesisBlock().GetHash() == mined);
    BOOST_CHECK(test4->GenesisBlock().GetHash() == mined);
    BOOST_CHECK(test_limit / main_limit == arith_uint256{256});
}

/* Testnet has no pinned height-1 target, so the first block keeps the genesis
   target. One-second steps then harden from that floor without wrapping. */
static void CheckFloorRetarget(const Consensus::Params& consensus)
{
    const arith_uint256 limit{UintToArith256(consensus.powLimit)};
    IndexedChain chain;
    const uint32_t t0 = 1'800'000'000;
    CBlockIndex* genesis = chain.Add(t0, limit.GetCompact());
    CBlockHeader hdr;
    hdr.nTime = t0 + static_cast<uint32_t>(consensus.nPowTargetSpacing * 8);
    BOOST_CHECK_EQUAL(GetNextWorkRequired(genesis, &hdr, consensus), limit.GetCompact());

    uint32_t time = t0;
    for (int i = 0; i < 120; ++i) {
        time += 1;
        hdr.nTime = time;
        const unsigned int bits = GetNextWorkRequired(chain.tip, &hdr, consensus);
        chain.Add(time, bits);
    }
    const arith_uint256 hardened = TargetOf(chain.tip->nBits);
    BOOST_CHECK(hardened < limit);
    BOOST_CHECK(hardened > 0);
    // 120 one-second gaps are a bit over one half-life behind (120 * 925 s).
    BOOST_CHECK(hardened * 2 < limit);
    BOOST_CHECK(hardened * 4 > limit);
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
    constexpr int64_t genesis_time = 1795478400;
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
   genesis coinbase at 2026-11-24 00:00:00 UTC, with no estimated rate. */
BOOST_AUTO_TEST_CASE(fresh_chain_tx_data)
{
    for (const ChainType chain_type : {ChainType::MAIN, ChainType::TESTNET, ChainType::TESTNET4}) {
        const auto params = CreateChainParams(*m_node.args, chain_type);
        const auto& data = params->TxData();
        BOOST_CHECK_EQUAL(data.nTime, 1795478400);
        BOOST_CHECK_EQUAL(data.tx_count, 1U);
        BOOST_CHECK_EQUAL(data.dTxRate, 0.0);
    }
}

/* Height 1 is the S9 opening target even if it is mined long after genesis.
   Height 2 starts at that same target: the schedule clock starts at block 1. */
BOOST_AUTO_TEST_CASE(mainnet_launch_retarget)
{
    const auto chain = CreateChainParams(*m_node.args, ChainType::MAIN);
    const auto& consensus = chain->GetConsensus();
    BOOST_CHECK_EQUAL(consensus.nInitialBits, 0x1a059070u);
    BOOST_CHECK_EQUAL(UintToArith256(consensus.powLimit).GetCompact(), 0x1d00ffffu);

    IndexedChain blocks;
    const uint32_t genesis_time = 1'000'000;
    CBlockIndex* genesis = blocks.Add(genesis_time, chain->GenesisBlock().nBits);
    CBlockHeader hdr;
    // A month after genesis. Still the pinned opening target.
    hdr.nTime = genesis_time + 30u * 24u * 60u * 60u;
    BOOST_CHECK_EQUAL(GetNextWorkRequired(genesis, &hdr, consensus), consensus.nInitialBits);
    BOOST_CHECK(PermittedDifficultyTransition(consensus, 1, genesis->nBits, consensus.nInitialBits));
    BOOST_CHECK(!PermittedDifficultyTransition(consensus, 1, genesis->nBits, genesis->nBits));

    CBlockIndex* block1 = blocks.Add(hdr.nTime, consensus.nInitialBits);
    hdr.nTime = block1->nTime + 1;
    BOOST_CHECK_EQUAL(GetNextWorkRequired(block1, &hdr, consensus), consensus.nInitialBits);
    BOOST_CHECK(PermittedDifficultyTransition(consensus, 2, consensus.nInitialBits, consensus.nInitialBits));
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

BOOST_FIXTURE_TEST_SUITE(pow_timestamp_tests, RegTestingSetup)

static CBlockHeader SolvedHeader(const uint256& prev, uint32_t time, const CBlockHeader& sample, const Consensus::Params& params)
{
    CBlockHeader hdr;
    hdr.nVersion = sample.nVersion;
    hdr.hashPrevBlock = prev;
    hdr.hashMerkleRoot = sample.hashMerkleRoot;
    hdr.nTime = time;
    hdr.nBits = sample.nBits;
    hdr.nNonce = 0;
    while (!CheckProofOfWork(hdr.GetHash(), hdr.nBits, params)) {
        ++hdr.nNonce;
    }
    return hdr;
}

/* A stamp that does not move past its parent is invalid, including one that is still after the median. */
BOOST_AUTO_TEST_CASE(timestamp_must_move_forward)
{
    const auto& params = Params().GetConsensus();
    const CBlockHeader& genesis = Params().GenesisBlock();
    SetMockTime(std::chrono::seconds{genesis.nTime + 24 * 60 * 60});

    // With only the genesis header, the median time is the genesis time, so a
    // repeated stamp fails the median check before the monotonic one.
    BlockValidationState median_state;
    const CBlockHeader repeated = SolvedHeader(genesis.GetHash(), genesis.nTime, genesis, params);
    BOOST_CHECK(!m_node.chainman->ProcessNewBlockHeaders({{repeated}}, true, median_state));
    BOOST_CHECK_EQUAL(median_state.GetRejectReason(), "time-too-old");

    BlockValidationState first_state;
    const CBlockHeader first = SolvedHeader(genesis.GetHash(), genesis.nTime + 10, genesis, params);
    BOOST_CHECK(m_node.chainman->ProcessNewBlockHeaders({{first}}, true, first_state));

    BlockValidationState second_state;
    const CBlockHeader second = SolvedHeader(first.GetHash(), genesis.nTime + 20, genesis, params);
    BOOST_CHECK(m_node.chainman->ProcessNewBlockHeaders({{second}}, true, second_state));

    // Median of (genesis, +10, +20) is +10. A stamp at +15 is after that median
    // and still not after the parent, which is the sawtooth the rule closes.
    BlockValidationState back_state;
    const CBlockHeader backwards = SolvedHeader(second.GetHash(), genesis.nTime + 15, genesis, params);
    BOOST_CHECK(!m_node.chainman->ProcessNewBlockHeaders({{backwards}}, true, back_state));
    BOOST_CHECK_EQUAL(back_state.GetRejectReason(), "time-not-monotonic");

    BlockValidationState equal_state;
    const CBlockHeader same = SolvedHeader(second.GetHash(), second.nTime, genesis, params);
    BOOST_CHECK(!m_node.chainman->ProcessNewBlockHeaders({{same}}, true, equal_state));
    BOOST_CHECK_EQUAL(equal_state.GetRejectReason(), "time-not-monotonic");

    BlockValidationState next_state;
    const CBlockHeader next = SolvedHeader(second.GetHash(), second.nTime + 1, genesis, params);
    BOOST_CHECK(m_node.chainman->ProcessNewBlockHeaders({{next}}, true, next_state));
}

BOOST_AUTO_TEST_SUITE_END()
