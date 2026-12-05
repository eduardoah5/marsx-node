// Copyright (c) 2026 The MarsX developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <bech32.h>
#include <chainparams.h>
#include <consensus/validation.h>
#include <key_io.h>
#include <pq/sign.h>
#include <pq/verify.h>
#include <pq/witness.h>
#include <primitives/transaction.h>
#include <script/interpreter.h>
#include <test/util/setup_common.h>

#include <boost/test/unit_test.hpp>

#include <cstring>
#include <string>
#include <vector>

BOOST_FIXTURE_TEST_SUITE(pq_witness_tests, BasicTestingSetup)

namespace {

struct Spend {
    CTransaction tx;
    CScript script;
    CAmount amount;
    PrecomputedTransactionData txdata;
};

Spend MakeSpend(const CScript& script, const CScriptWitness& witness)
{
    CMutableTransaction mtx;
    mtx.version = 2;
    mtx.vin.resize(1);
    mtx.vin[0].prevout = COutPoint(Txid(), 0);
    mtx.vin[0].nSequence = CTxIn::SEQUENCE_FINAL;
    mtx.vin[0].scriptWitness = witness;
    mtx.vout.resize(1);
    mtx.vout[0].nValue = 50'000'000;
    mtx.vout[0].scriptPubKey = CScript() << OP_TRUE;

    const CAmount amount = 100'000'000;
    std::vector<CTxOut> spent{CTxOut(amount, script)};
    PrecomputedTransactionData txdata;
    txdata.Init(mtx, std::vector<CTxOut>(spent), /*force=*/true);
    return Spend{CTransaction(mtx), script, amount, std::move(txdata)};
}

bool Eval(const Spend& spend, script_verify_flags flags, ScriptError& err)
{
    TransactionSignatureChecker checker(&spend.tx, 0, spend.amount, spend.txdata, MissingDataBehavior::ASSERT_FAIL);
    return VerifyScript(CScript(), spend.script, &spend.tx.vin[0].scriptWitness, flags, checker, &err);
}

uint256 Sighash(const CScript& script, const CAmount amount)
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

} // namespace

BOOST_AUTO_TEST_CASE(hybrid_verifier)
{
    const std::vector<unsigned char> mldsa_seed(pq::MLDSA65_SEED_BYTES, 0x11);
    const std::vector<unsigned char> ecdsa_seed(32, 0x42);
    const std::vector<unsigned char> other_ecdsa(32, 0x77);
    pq::HybridKey key;
    pq::HybridKey other;
    BOOST_REQUIRE(pq::MakeHybridKey(mldsa_seed, ecdsa_seed, key));
    BOOST_REQUIRE(pq::MakeHybridKey(mldsa_seed, other_ecdsa, other));

    const CAmount amount = 100'000'000;
    const uint256 sighash = Sighash(key.script, amount);
    CScriptWitness witness;
    BOOST_REQUIRE(pq::SignHybrid(key, sighash, {}, witness));
    BOOST_CHECK(pq::IsCanonicalWitness(witness.stack));

    Spend good = MakeSpend(key.script, witness);
    const int64_t input_weight = GetTransactionInputWeight(good.tx.vin[0]);
    const int64_t input_vsize = pq::InputVSizeFromWeight(input_weight);
    BOOST_TEST_MESSAGE("hybrid input weight " << input_weight << " vsize " << input_vsize
                       << " ecdsa_sig_bytes " << witness.stack[4].size());
    BOOST_CHECK(input_vsize == 1385 || input_vsize == 1386);

    const script_verify_flags enforce = SCRIPT_VERIFY_P2SH | SCRIPT_VERIFY_WITNESS | SCRIPT_VERIFY_PQ;
    ScriptError err = SCRIPT_ERR_UNKNOWN_ERROR;
    BOOST_CHECK(Eval(good, enforce, err));
    BOOST_CHECK_EQUAL(err, SCRIPT_ERR_OK);

    // Invalid ML-DSA, sizes unchanged.
    {
        CScriptWitness bad = witness;
        bad.stack[3][100] ^= 0x01;
        err = SCRIPT_ERR_OK;
        BOOST_CHECK(!Eval(MakeSpend(key.script, bad), enforce, err));
        BOOST_CHECK_EQUAL(err, SCRIPT_ERR_PQ_VERIFY);
    }

    // Invalid ECDSA: a well-formed signature from a different key.
    {
        CScriptWitness other_witness;
        BOOST_REQUIRE(pq::SignHybrid(other, sighash, {}, other_witness));
        CScriptWitness bad = witness;
        bad.stack[4] = other_witness.stack[4];
        err = SCRIPT_ERR_OK;
        BOOST_CHECK(!Eval(MakeSpend(key.script, bad), enforce, err));
        BOOST_CHECK_EQUAL(err, SCRIPT_ERR_PQ_VERIFY);
    }

    // Wrong scheme id. The stack is otherwise the hybrid shape.
    {
        CScriptWitness bad = witness;
        bad.stack[0] = {0x05};
        err = SCRIPT_ERR_OK;
        BOOST_CHECK(!Eval(MakeSpend(key.script, bad), enforce, err));
        BOOST_CHECK_EQUAL(err, SCRIPT_ERR_PQ_VERIFY);
    }

    // Malleated sizes: short ML-DSA signature, long public key, extra element.
    {
        CScriptWitness bad = witness;
        bad.stack[3].pop_back();
        err = SCRIPT_ERR_OK;
        BOOST_CHECK(!Eval(MakeSpend(key.script, bad), enforce, err));
        BOOST_CHECK_EQUAL(err, SCRIPT_ERR_WITNESS_PROGRAM_WRONG_LENGTH);
    }
    {
        CScriptWitness bad = witness;
        bad.stack[1].push_back(0x00);
        err = SCRIPT_ERR_OK;
        BOOST_CHECK(!Eval(MakeSpend(key.script, bad), enforce, err));
        BOOST_CHECK_EQUAL(err, SCRIPT_ERR_WITNESS_PROGRAM_WRONG_LENGTH);
    }
    {
        CScriptWitness bad = witness;
        bad.stack.push_back({0x00});
        err = SCRIPT_ERR_OK;
        BOOST_CHECK(!Eval(MakeSpend(key.script, bad), enforce, err));
        BOOST_CHECK_EQUAL(err, SCRIPT_ERR_WITNESS_PROGRAM_WRONG_LENGTH);
    }

    // Before activation the same output is anyone-can-spend at consensus.
    const script_verify_flags before = SCRIPT_VERIFY_P2SH | SCRIPT_VERIFY_WITNESS;
    CScriptWitness empty;
    err = SCRIPT_ERR_UNKNOWN_ERROR;
    BOOST_CHECK(Eval(MakeSpend(key.script, empty), before, err));
    BOOST_CHECK_EQUAL(err, SCRIPT_ERR_OK);

    // Mainnet prefix, checked against the Bech32m encoder rather than assumed.
    std::vector<unsigned char> program(key.program.begin(), key.program.end());
    std::vector<unsigned char> data{2};
    ConvertBits<8, 5, true>([&](unsigned char c) { data.push_back(c); }, program.begin(), program.end());
    const std::string mainnet = bech32::Encode(bech32::Encoding::BECH32M, "marsx", data);
    const std::string regtest = bech32::Encode(bech32::Encoding::BECH32M, "rmarsx", data);
    BOOST_CHECK(mainnet.starts_with("marsx1z"));
    BOOST_CHECK(regtest.starts_with("rmarsx1z"));
    const std::string via_node = EncodeDestination(WitnessUnknown(2, program));
    BOOST_CHECK(via_node.starts_with(Params().Bech32HRP() + "1z"));
    BOOST_TEST_MESSAGE("mainnet address prefix marsx1z example " << mainnet.substr(0, 12));
    BOOST_TEST_MESSAGE("regtest address prefix rmarsx1z example " << regtest.substr(0, 14));
}

BOOST_AUTO_TEST_CASE(slhdsa_verifier)
{
    const std::vector<unsigned char> seed(pq::SLHDSA_SEED_BYTES, 0x5a);
    pq::SlhKey key;
    BOOST_REQUIRE(pq::MakeSlhKey(seed, key));
    const CAmount amount = 100'000'000;
    const uint256 sighash = Sighash(key.script, amount);
    CScriptWitness witness;
    BOOST_REQUIRE(pq::SignSlh(key, sighash, {}, witness));

    Spend good = MakeSpend(key.script, witness);
    const int64_t input_weight = GetTransactionInputWeight(good.tx.vin[0]);
    const int64_t input_vsize = pq::InputVSizeFromWeight(input_weight);
    BOOST_TEST_MESSAGE("slh-dsa input weight " << input_weight << " vsize " << input_vsize);
    BOOST_CHECK_EQUAL(input_vsize, 2015);

    const script_verify_flags enforce = SCRIPT_VERIFY_P2SH | SCRIPT_VERIFY_WITNESS | SCRIPT_VERIFY_PQ;
    ScriptError err = SCRIPT_ERR_UNKNOWN_ERROR;
    BOOST_CHECK(Eval(good, enforce, err));
    BOOST_CHECK_EQUAL(err, SCRIPT_ERR_OK);

    CScriptWitness bad = witness;
    bad.stack[2][10] ^= 0x01;
    err = SCRIPT_ERR_OK;
    BOOST_CHECK(!Eval(MakeSpend(key.script, bad), enforce, err));
    BOOST_CHECK_EQUAL(err, SCRIPT_ERR_PQ_VERIFY);

    bad = witness;
    bad.stack[2].push_back(0x00);
    err = SCRIPT_ERR_OK;
    BOOST_CHECK(!Eval(MakeSpend(key.script, bad), enforce, err));
    BOOST_CHECK_EQUAL(err, SCRIPT_ERR_WITNESS_PROGRAM_WRONG_LENGTH);
}

BOOST_AUTO_TEST_SUITE_END()
