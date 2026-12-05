// Copyright (c) 2026 The MarsX developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#ifndef BITCOIN_PQ_SIGN_H
#define BITCOIN_PQ_SIGN_H

#include <pq/witness.h>
#include <key.h>
#include <primitives/transaction.h>
#include <script/interpreter.h>

#include <span>
#include <string>

namespace pq {

struct HybridKey {
    CKey ecdsa;
    CPubKey ecdsa_pub;
    std::vector<unsigned char> mldsa_pk;
    std::vector<unsigned char> mldsa_sk;
    uint256 program;
    CScript script;
};

struct SlhKey {
    std::vector<unsigned char> pk;
    std::vector<unsigned char> sk;
    uint256 program;
    CScript script;
};

// Seeds are 32 bytes (ML-DSA and ECDSA) or 48 bytes (SLH-DSA). The secret
// material stays in the returned struct. Callers that log must not print it.
[[nodiscard]] bool MakeHybridKey(std::span<const unsigned char> mldsa_seed, std::span<const unsigned char> ecdsa_seed, HybridKey& out);
[[nodiscard]] bool MakeSlhKey(std::span<const unsigned char> seed, SlhKey& out);

// rnd empty selects deterministic ML-DSA. A 32-byte rnd selects the hedged
// FIPS 204 path. SLH-DSA uses addrnd the same way (empty means deterministic).
[[nodiscard]] bool SignHybrid(const HybridKey& key, const uint256& sighash, std::span<const unsigned char> rnd, CScriptWitness& witness);
[[nodiscard]] bool SignSlh(const SlhKey& key, const uint256& sighash, std::span<const unsigned char> addrnd, CScriptWitness& witness);

// Process-local keystore. Keys are not written to the wallet database.
void RememberHybrid(HybridKey key);
void RememberSlh(SlhKey key);
// Drop process-local keys while the node is still shutting down, so their
// destructors do not run after the allocator is gone.
void ForgetKeys();

// Sign every input whose prevout script is one this process created.
// spent must be aligned with tx.vin. Returns false and sets error otherwise.
[[nodiscard]] bool SignStored(CMutableTransaction& tx, const std::vector<CTxOut>& spent, std::string& error);

} // namespace pq

#endif
