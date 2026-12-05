// Copyright (c) 2026 The MarsX developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#ifndef BITCOIN_PQ_WITNESS_H
#define BITCOIN_PQ_WITNESS_H

#include <consensus/consensus.h>
#include <crypto/sha256.h>
#include <script/script.h>
#include <uint256.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace pq {

// Scheme identifiers. 0x01 (ML-DSA-44) and 0x02 (ML-DSA-44 + ECDSA) are
// reserved and rejected. Falcon / FN-DSA has no identifier.
inline constexpr uint8_t SCHEME_SLHDSA_SHA2_128S = 0x03;
inline constexpr uint8_t SCHEME_MLDSA65_ECDSA = 0x04;

// FIPS 204 / FIPS 205 pure mode, empty-context would be legal. This context
// is mixed into both post-quantum signatures so they are not valid ML-DSA or
// SLH-DSA signatures for any other protocol. The ECDSA half signs the same
// 32-byte BIP143 sighash and has no context of its own.
inline constexpr char PQ_CONTEXT[] = "MarsX/witv2";
inline constexpr size_t PQ_CONTEXT_LEN = sizeof(PQ_CONTEXT) - 1;

inline constexpr size_t MLDSA65_PUBLICKEY_BYTES = 1952;
inline constexpr size_t MLDSA65_SIGNATURE_BYTES = 3309;
inline constexpr size_t MLDSA65_SECRETKEY_BYTES = 4032;
inline constexpr size_t MLDSA65_SEED_BYTES = 32;
inline constexpr size_t ECDSA_PUBLICKEY_BYTES = 33;
inline constexpr size_t ECDSA_SIG_MIN_BYTES = 71; // strict low-S DER + SIGHASH_ALL
inline constexpr size_t ECDSA_SIG_MAX_BYTES = 73;

inline constexpr size_t SLHDSA_PUBLICKEY_BYTES = 32;
inline constexpr size_t SLHDSA_SIGNATURE_BYTES = 7856;
inline constexpr size_t SLHDSA_SECRETKEY_BYTES = 64;
inline constexpr size_t SLHDSA_SEED_BYTES = 48;

// Largest single witness element this version accepts (the SLH-DSA signature).
// Witness v0 and v1 stay at MAX_SCRIPT_ELEMENT_SIZE (520).
inline constexpr size_t PQ_WITNESS_ELEMENT_MAX = SLHDSA_SIGNATURE_BYTES;

inline constexpr unsigned int PQ_WITNESS_VERSION = 2;

// Non-witness bytes of a segwit input with an empty scriptSig:
// outpoint (36) + scriptSig length (1) + sequence (4).
inline constexpr int64_t PQ_INPUT_NONWITNESS_BYTES = 41;

inline uint256 ProgramHash(uint8_t scheme, std::span<const unsigned char> keys)
{
    uint256 out;
    CSHA256()
        .Write(&scheme, 1)
        .Write(keys.data(), keys.size())
        .Finalize(out.begin());
    return out;
}

inline CScript ScriptForProgram(const uint256& program)
{
    CScript script;
    script << OP_2 << std::vector<unsigned char>(program.begin(), program.end());
    return script;
}

// Exact witness shapes. Anything else is non-canonical and must fail.
inline bool IsCanonicalWitness(const std::vector<std::vector<unsigned char>>& stack)
{
    if (stack.empty() || stack[0].size() != 1) return false;
    const uint8_t scheme = stack[0][0];
    if (scheme == SCHEME_MLDSA65_ECDSA) {
        return stack.size() == 5 &&
               stack[1].size() == MLDSA65_PUBLICKEY_BYTES &&
               stack[2].size() == ECDSA_PUBLICKEY_BYTES &&
               stack[3].size() == MLDSA65_SIGNATURE_BYTES &&
               stack[4].size() >= ECDSA_SIG_MIN_BYTES &&
               stack[4].size() <= ECDSA_SIG_MAX_BYTES;
    }
    if (scheme == SCHEME_SLHDSA_SHA2_128S) {
        return stack.size() == 3 &&
               stack[1].size() == SLHDSA_PUBLICKEY_BYTES &&
               stack[2].size() == SLHDSA_SIGNATURE_BYTES;
    }
    return false;
}

inline int64_t InputWeightFromWitnessBytes(size_t witness_bytes)
{
    return PQ_INPUT_NONWITNESS_BYTES * WITNESS_SCALE_FACTOR + static_cast<int64_t>(witness_bytes);
}

inline int64_t InputVSizeFromWeight(int64_t weight)
{
    return (weight + WITNESS_SCALE_FACTOR - 1) / WITNESS_SCALE_FACTOR;
}

} // namespace pq

#endif
