// Copyright (c) 2026 The MarsX developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <pq/wallet.h>

#include <crypto/common.h>
#include <crypto/hmac_sha256.h>
#include <support/cleanse.h>

#include <cstring>
#include <string_view>

namespace pq {
namespace {

void Hmac32(std::span<const unsigned char> key, std::string_view label, uint32_t chain, uint32_t index, unsigned char out[32])
{
    CHMAC_SHA256 hmac(key.data(), key.size());
    hmac.Write(reinterpret_cast<const unsigned char*>(label.data()), label.size());
    unsigned char msg[8];
    WriteLE32(msg, chain);
    WriteLE32(msg + 4, index);
    hmac.Write(msg, sizeof(msg));
    hmac.Finalize(out);
}

} // namespace

void WipeHybridKey(HybridKey& key)
{
    if (!key.mldsa_sk.empty()) {
        memory_cleanse(key.mldsa_sk.data(), key.mldsa_sk.size());
        key.mldsa_sk.clear();
    }
    key.ecdsa = CKey();
}

void WipeSlhKey(SlhKey& key)
{
    if (!key.sk.empty()) {
        memory_cleanse(key.sk.data(), key.sk.size());
        key.sk.clear();
    }
}

bool DeriveHybridKey(std::span<const unsigned char> master, uint32_t chain, uint32_t index, HybridKey& out)
{
    if (master.size() != PQ_WALLET_SEED_BYTES) return false;
    unsigned char mldsa_seed[MLDSA65_SEED_BYTES];
    unsigned char ecdsa_seed[32];
    Hmac32(master, "MarsX/pq-wallet/mldsa65/v1", chain, index, mldsa_seed);
    Hmac32(master, "MarsX/pq-wallet/ecdsa/v1", chain, index, ecdsa_seed);
    const bool ok = MakeHybridKey(mldsa_seed, ecdsa_seed, out);
    memory_cleanse(mldsa_seed, sizeof(mldsa_seed));
    memory_cleanse(ecdsa_seed, sizeof(ecdsa_seed));
    if (!ok) WipeHybridKey(out);
    return ok;
}

bool DeriveSlhKey(std::span<const unsigned char> master, uint32_t chain, uint32_t index, SlhKey& out)
{
    if (master.size() != PQ_WALLET_SEED_BYTES) return false;
    static_assert(SLHDSA_SEED_BYTES == 48);
    static_assert(SLHDSA_SEED_BYTES > 32);
    unsigned char seed[SLHDSA_SEED_BYTES];
    unsigned char extra[32];
    Hmac32(master, "MarsX/pq-wallet/slhdsa/v1", chain, index, seed);
    Hmac32(master, "MarsX/pq-wallet/slhdsa-ext/v1", chain, index, extra);
    std::memcpy(seed + 32, extra, SLHDSA_SEED_BYTES - 32);
    memory_cleanse(extra, sizeof(extra));
    const bool ok = MakeSlhKey(std::span<const unsigned char>(seed, sizeof(seed)), out);
    memory_cleanse(seed, sizeof(seed));
    if (!ok) WipeSlhKey(out);
    return ok;
}

bool DeriveHybridPubs(std::span<const unsigned char> master, uint32_t chain, uint32_t index, std::vector<unsigned char>& pubs)
{
    HybridKey key;
    if (!DeriveHybridKey(master, chain, index, key)) return false;
    pubs = key.mldsa_pk;
    pubs.insert(pubs.end(), key.ecdsa_pub.begin(), key.ecdsa_pub.end());
    WipeHybridKey(key);
    return pubs.size() == MLDSA65_PUBLICKEY_BYTES + ECDSA_PUBLICKEY_BYTES;
}

bool DeriveSlhPubs(std::span<const unsigned char> master, uint32_t chain, uint32_t index, std::vector<unsigned char>& pubs)
{
    SlhKey key;
    if (!DeriveSlhKey(master, chain, index, key)) return false;
    pubs = key.pk;
    WipeSlhKey(key);
    return pubs.size() == SLHDSA_PUBLICKEY_BYTES;
}

} // namespace pq
