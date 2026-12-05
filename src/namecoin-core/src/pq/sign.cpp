// Copyright (c) 2026 The MarsX developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <pq/sign.h>

#include <pq/witness.h>
#include <random.h>
#include <support/cleanse.h>

#include <mldsa65_sign.h>
#include <slhdsa_sha2_128s.h>

#include <mutex>
#include <unordered_map>

namespace pq {
namespace {

std::mutex g_keys_mutex;
std::unordered_map<std::string, HybridKey> g_hybrid;
std::unordered_map<std::string, SlhKey> g_slh;

std::string ScriptKey(const CScript& script)
{
    return std::string(reinterpret_cast<const char*>(script.data()), script.size());
}

const unsigned char* Context()
{
    return reinterpret_cast<const unsigned char*>(PQ_CONTEXT);
}

} // namespace

bool MakeHybridKey(std::span<const unsigned char> mldsa_seed, std::span<const unsigned char> ecdsa_seed, HybridKey& out)
{
    if (mldsa_seed.size() != MLDSA65_SEED_BYTES || ecdsa_seed.size() != 32) return false;
    out.mldsa_pk.assign(MLDSA65_PUBLICKEY_BYTES, 0);
    out.mldsa_sk.assign(MLDSA65_SECRETKEY_BYTES, 0);
    if (!mldsa65_keypair(out.mldsa_pk.data(), out.mldsa_pk.size(), out.mldsa_sk.data(), out.mldsa_sk.size(), mldsa_seed.data(), mldsa_seed.size())) {
        memory_cleanse(out.mldsa_sk.data(), out.mldsa_sk.size());
        return false;
    }
    out.ecdsa.Set(ecdsa_seed.begin(), ecdsa_seed.end(), true);
    if (!out.ecdsa.IsValid()) return false;
    out.ecdsa_pub = out.ecdsa.GetPubKey();
    if (!out.ecdsa_pub.IsValid() || !out.ecdsa_pub.IsCompressed() || out.ecdsa_pub.size() != ECDSA_PUBLICKEY_BYTES) return false;

    std::vector<unsigned char> keys;
    keys.reserve(out.mldsa_pk.size() + out.ecdsa_pub.size());
    keys.insert(keys.end(), out.mldsa_pk.begin(), out.mldsa_pk.end());
    keys.insert(keys.end(), out.ecdsa_pub.begin(), out.ecdsa_pub.end());
    out.program = ProgramHash(SCHEME_MLDSA65_ECDSA, keys);
    out.script = ScriptForProgram(out.program);
    return true;
}

bool MakeSlhKey(std::span<const unsigned char> seed, SlhKey& out)
{
    if (seed.size() != SLHDSA_SEED_BYTES) return false;
    out.pk.assign(SLHDSA_PUBLICKEY_BYTES, 0);
    out.sk.assign(SLHDSA_SECRETKEY_BYTES, 0);
    if (slhdsa_sha2_128s_seed_keypair(out.pk.data(), out.sk.data(), seed.data()) != 0) {
        memory_cleanse(out.sk.data(), out.sk.size());
        return false;
    }
    out.program = ProgramHash(SCHEME_SLHDSA_SHA2_128S, out.pk);
    out.script = ScriptForProgram(out.program);
    return true;
}

bool SignHybrid(const HybridKey& key, const uint256& sighash, std::span<const unsigned char> rnd, CScriptWitness& witness)
{
    std::vector<unsigned char> mldsa_sig(MLDSA65_SIGNATURE_BYTES);
    bool signed_ok = false;
    if (rnd.size() == 32) {
        signed_ok = mldsa65_sign(mldsa_sig.data(), mldsa_sig.size(), sighash.begin(), sighash.size(), Context(), PQ_CONTEXT_LEN, rnd.data(), rnd.size(), key.mldsa_sk.data(), key.mldsa_sk.size());
    } else if (rnd.empty()) {
        signed_ok = mldsa65_sign_deterministic(mldsa_sig.data(), mldsa_sig.size(), sighash.begin(), sighash.size(), Context(), PQ_CONTEXT_LEN, key.mldsa_sk.data(), key.mldsa_sk.size());
    }
    if (!signed_ok) return false;

    std::vector<unsigned char> ecdsa_sig;
    if (!key.ecdsa.Sign(sighash, ecdsa_sig)) return false;
    ecdsa_sig.push_back(static_cast<unsigned char>(SIGHASH_ALL));

    witness.stack.clear();
    witness.stack.push_back({SCHEME_MLDSA65_ECDSA});
    witness.stack.push_back(key.mldsa_pk);
    witness.stack.emplace_back(key.ecdsa_pub.begin(), key.ecdsa_pub.end());
    witness.stack.push_back(std::move(mldsa_sig));
    witness.stack.push_back(std::move(ecdsa_sig));
    return true;
}

bool SignSlh(const SlhKey& key, const uint256& sighash, std::span<const unsigned char> addrnd, CScriptWitness& witness)
{
    if (!addrnd.empty() && addrnd.size() != 16) return false;
    std::vector<unsigned char> sig(SLHDSA_SIGNATURE_BYTES);
    size_t siglen = 0;
    const uint8_t* rnd_ptr = addrnd.empty() ? nullptr : addrnd.data();
    if (slhdsa_sha2_128s_sign(sig.data(), &siglen, sighash.begin(), sighash.size(), Context(), PQ_CONTEXT_LEN, key.sk.data(), rnd_ptr) != 0) {
        return false;
    }
    if (siglen != SLHDSA_SIGNATURE_BYTES) return false;
    witness.stack.clear();
    witness.stack.push_back({SCHEME_SLHDSA_SHA2_128S});
    witness.stack.push_back(key.pk);
    witness.stack.push_back(std::move(sig));
    return true;
}

void RememberHybrid(HybridKey key)
{
    const std::string id = ScriptKey(key.script);
    std::lock_guard<std::mutex> lock(g_keys_mutex);
    g_hybrid.insert_or_assign(id, std::move(key));
}

void RememberSlh(SlhKey key)
{
    const std::string id = ScriptKey(key.script);
    std::lock_guard<std::mutex> lock(g_keys_mutex);
    g_slh.insert_or_assign(id, std::move(key));
}

void ForgetKeys()
{
    std::lock_guard<std::mutex> lock(g_keys_mutex);
    g_hybrid.clear();
    g_slh.clear();
}

bool SignStored(CMutableTransaction& tx, const std::vector<CTxOut>& spent, std::string& error)
{
    if (spent.size() != tx.vin.size()) {
        error = "prevout list does not match inputs";
        return false;
    }
    PrecomputedTransactionData txdata;
    std::vector<CTxOut> spent_copy = spent;
    txdata.Init(tx, std::move(spent_copy), /*force=*/true);

    std::lock_guard<std::mutex> lock(g_keys_mutex);
    for (size_t i = 0; i < tx.vin.size(); ++i) {
        const CScript& script = spent[i].scriptPubKey;
        const std::string id = ScriptKey(script);
        const auto hybrid = g_hybrid.find(id);
        const auto slh = g_slh.find(id);
        if (hybrid == g_hybrid.end() && slh == g_slh.end()) {
            continue;
        }
        const uint256 sighash = SignatureHash(script, tx, static_cast<unsigned int>(i), SIGHASH_ALL, spent[i].nValue, SigVersion::WITNESS_V0, &txdata);
        // Hedged ML-DSA needs randomness from the caller. SignStored is the
        // RPC path: draw it here so the keystore API stays free of the RNG.
        // SLH-DSA uses deterministic signing on this path. The hybrid uses a
        // fresh 32-byte rnd (hedged ML-DSA).
        bool ok = false;
        if (hybrid != g_hybrid.end()) {
            unsigned char rnd[32];
            GetStrongRandBytes(std::span<unsigned char>(rnd, sizeof(rnd)));
            ok = SignHybrid(hybrid->second, sighash, rnd, tx.vin[i].scriptWitness);
            memory_cleanse(rnd, sizeof(rnd));
        } else {
            ok = SignSlh(slh->second, sighash, {}, tx.vin[i].scriptWitness);
        }
        if (!ok) {
            error = "post-quantum signing failed";
            return false;
        }
        tx.vin[i].scriptSig.clear();
    }
    return true;
}

} // namespace pq
