// Copyright (c) 2026 The MarsX developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#ifndef BITCOIN_PQ_WALLET_H
#define BITCOIN_PQ_WALLET_H

#include <pq/sign.h>

#include <cstdint>
#include <span>
#include <vector>

namespace pq {

// Master seed for a ranged pqh()/pqs() descriptor. The seed is stored only as
// wallet ciphertext. Descriptor strings carry a public id, never this seed.
inline constexpr size_t PQ_WALLET_SEED_BYTES = 32;

// How many unused receive indexes a post-quantum descriptor keeps. ML-DSA-65
// and SLH-DSA key generation is too expensive to fill the default 1000-key pool.
inline constexpr unsigned int PQ_DESCRIPTOR_KEYPOOL = 4;

// Derive the public key material for descriptor index `index` on chain
// `chain` (0 external, 1 internal). Hybrid pubs are ML-DSA-65 public key
// (1952) followed by the compressed ECDSA public key (33). SLH-DSA pubs are
// the 32-byte public key. Secrets are wiped before return.
[[nodiscard]] bool DeriveHybridPubs(std::span<const unsigned char> master, uint32_t chain, uint32_t index, std::vector<unsigned char>& pubs);
[[nodiscard]] bool DeriveSlhPubs(std::span<const unsigned char> master, uint32_t chain, uint32_t index, std::vector<unsigned char>& pubs);

// Same derivation, keeping the signing key. Callers must Wipe the result.
[[nodiscard]] bool DeriveHybridKey(std::span<const unsigned char> master, uint32_t chain, uint32_t index, HybridKey& out);
[[nodiscard]] bool DeriveSlhKey(std::span<const unsigned char> master, uint32_t chain, uint32_t index, SlhKey& out);

void WipeHybridKey(HybridKey& key);
void WipeSlhKey(SlhKey& key);

} // namespace pq

#endif
