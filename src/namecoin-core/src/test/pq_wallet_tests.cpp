// Copyright (c) 2026 The MarsX developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <pq/verify.h>
#include <pq/wallet.h>
#include <primitives/transaction.h>
#include <script/interpreter.h>
#include <test/util/setup_common.h>

#include <boost/test/unit_test.hpp>

#include <algorithm>
#include <vector>

BOOST_FIXTURE_TEST_SUITE(pq_wallet_tests, BasicTestingSetup)

static uint256 Sighash(const CScript& script, const CAmount amount)
{
    CMutableTransaction mtx;
    mtx.version = 2;
    mtx.vin.resize(1);
    mtx.vin[0].prevout = COutPoint(Txid(), 0);
    mtx.vin[0].nSequence = CTxIn::SEQUENCE_FINAL;
    mtx.vout.resize(1);
    mtx.vout[0].nValue = 50'000'000;
    mtx.vout[0].scriptPubKey = CScript() << OP_TRUE;
    std::vector<CTxOut> spent{CTxOut(amount, script)};
    PrecomputedTransactionData txdata;
    txdata.Init(mtx, std::move(spent), /*force=*/true);
    return SignatureHash(script, mtx, 0, SIGHASH_ALL, amount, SigVersion::WITNESS_V0, &txdata);
}

static bool Verifies(const CScript& script, const CScriptWitness& witness, const CAmount amount)
{
    CMutableTransaction mtx;
    mtx.version = 2;
    mtx.vin.resize(1);
    mtx.vin[0].prevout = COutPoint(Txid(), 0);
    mtx.vin[0].scriptWitness = witness;
    mtx.vout.resize(1);
    mtx.vout[0].nValue = 50'000'000;
    mtx.vout[0].scriptPubKey = CScript() << OP_TRUE;
    std::vector<CTxOut> spent{CTxOut(amount, script)};
    PrecomputedTransactionData txdata;
    txdata.Init(mtx, std::vector<CTxOut>(spent), /*force=*/true);
    const CTransaction tx(mtx);
    TransactionSignatureChecker checker(&tx, 0, amount, txdata, MissingDataBehavior::ASSERT_FAIL);
    ScriptError err = SCRIPT_ERR_UNKNOWN_ERROR;
    const script_verify_flags flags = SCRIPT_VERIFY_P2SH | SCRIPT_VERIFY_WITNESS | SCRIPT_VERIFY_PQ;
    return VerifyScript(CScript(), script, &tx.vin[0].scriptWitness, flags, checker, &err) && err == SCRIPT_ERR_OK;
}

BOOST_AUTO_TEST_CASE(derive_hybrid_is_stable_and_signs)
{
    const std::vector<unsigned char> seed(pq::PQ_WALLET_SEED_BYTES, 0x5a);
    pq::HybridKey a;
    pq::HybridKey b;
    BOOST_REQUIRE(pq::DeriveHybridKey(seed, 0, 0, a));
    BOOST_REQUIRE(pq::DeriveHybridKey(seed, 0, 0, b));
    BOOST_CHECK(a.script == b.script);
    BOOST_CHECK(a.mldsa_pk == b.mldsa_pk);

    pq::HybridKey other;
    BOOST_REQUIRE(pq::DeriveHybridKey(seed, 0, 1, other));
    BOOST_CHECK(other.script != a.script);
    pq::HybridKey change;
    BOOST_REQUIRE(pq::DeriveHybridKey(seed, 1, 0, change));
    BOOST_CHECK(change.script != a.script);

    std::vector<unsigned char> pubs;
    BOOST_REQUIRE(pq::DeriveHybridPubs(seed, 0, 0, pubs));
    BOOST_CHECK_EQUAL(pubs.size(), pq::MLDSA65_PUBLICKEY_BYTES + pq::ECDSA_PUBLICKEY_BYTES);
    BOOST_CHECK(std::equal(a.mldsa_pk.begin(), a.mldsa_pk.end(), pubs.begin()));

    const CAmount amount = 100'000'000;
    CScriptWitness witness;
    BOOST_REQUIRE(pq::SignHybrid(a, Sighash(a.script, amount), {}, witness));
    BOOST_CHECK(Verifies(a.script, witness, amount));
    pq::WipeHybridKey(a);
    pq::WipeHybridKey(b);
    pq::WipeHybridKey(other);
    pq::WipeHybridKey(change);
    BOOST_CHECK(a.mldsa_sk.empty());
}

BOOST_AUTO_TEST_CASE(derive_slh_signs)
{
    const std::vector<unsigned char> seed(pq::PQ_WALLET_SEED_BYTES, 0xa5);
    pq::SlhKey key;
    BOOST_REQUIRE(pq::DeriveSlhKey(seed, 0, 0, key));
    std::vector<unsigned char> pubs;
    BOOST_REQUIRE(pq::DeriveSlhPubs(seed, 0, 0, pubs));
    BOOST_CHECK(pubs == key.pk);

    const CAmount amount = 100'000'000;
    CScriptWitness witness;
    BOOST_REQUIRE(pq::SignSlh(key, Sighash(key.script, amount), {}, witness));
    BOOST_CHECK(Verifies(key.script, witness, amount));
    pq::WipeSlhKey(key);
    BOOST_CHECK(key.sk.empty());
}

BOOST_AUTO_TEST_SUITE_END()
