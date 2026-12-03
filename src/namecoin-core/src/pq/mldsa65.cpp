// Copyright (c) 2026 The MarsX developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <mldsa65_sign.h>
#include <mldsa65_verify.h>

static constexpr auto kPublicKeyBytes = MLDSA65_PUBLICKEY_BYTES;
static constexpr auto kSignatureBytes = MLDSA65_SIGNATURE_BYTES;
static constexpr auto kSecretKeyBytes = MLDSA65_SECRETKEY_BYTES;
static constexpr auto kSeedBytes = MLDSA65_SEED_BYTES;
static constexpr auto kRndBytes = MLDSA65_RND_BYTES;
static constexpr auto kMuBytes = MLDSA65_MU_BYTES;
static constexpr auto kContextMaxBytes = MLDSA65_CONTEXT_MAX_BYTES;
static constexpr auto kPrehashSha2_224 = MLDSA65_PREHASH_SHA2_224;
static constexpr auto kPrehashShake256 = MLDSA65_PREHASH_SHAKE_256;

// The C headers publish these as macros. Drop them before the C++ header,
// which uses the same names as constexpr values.
#undef MLDSA65_PUBLICKEY_BYTES
#undef MLDSA65_SIGNATURE_BYTES
#undef MLDSA65_MU_BYTES
#undef MLDSA65_CONTEXT_MAX_BYTES
#undef MLDSA65_PREHASH_SHA2_224
#undef MLDSA65_PREHASH_SHA2_256
#undef MLDSA65_PREHASH_SHA2_384
#undef MLDSA65_PREHASH_SHA2_512
#undef MLDSA65_PREHASH_SHA2_512_224
#undef MLDSA65_PREHASH_SHA2_512_256
#undef MLDSA65_PREHASH_SHA3_224
#undef MLDSA65_PREHASH_SHA3_256
#undef MLDSA65_PREHASH_SHA3_384
#undef MLDSA65_PREHASH_SHA3_512
#undef MLDSA65_PREHASH_SHAKE_128
#undef MLDSA65_PREHASH_SHAKE_256
#undef MLDSA65_SEED_BYTES
#undef MLDSA65_SECRETKEY_BYTES
#undef MLDSA65_RND_BYTES

#include <pq/mldsa65.h>

static_assert(pq::MLDSA65_PUBLICKEY_BYTES == kPublicKeyBytes);
static_assert(pq::MLDSA65_SIGNATURE_BYTES == kSignatureBytes);
static_assert(pq::MLDSA65_SECRETKEY_BYTES == kSecretKeyBytes);
static_assert(pq::MLDSA65_SEED_BYTES == kSeedBytes);
static_assert(pq::MLDSA65_RND_BYTES == kRndBytes);
static_assert(pq::MLDSA65_MU_BYTES == kMuBytes);
static_assert(pq::MLDSA65_CONTEXT_MAX_BYTES == kContextMaxBytes);
static_assert(pq::MLDSA65_PREHASH_SHA2_224 == kPrehashSha2_224);
static_assert(pq::MLDSA65_PREHASH_SHAKE_256 == kPrehashShake256);

namespace pq {
namespace {

const std::uint8_t* Ptr(std::span<const std::uint8_t> bytes)
{
    return bytes.empty() ? nullptr : bytes.data();
}

} // namespace

bool mldsa65_verify(std::span<const std::uint8_t> pk,
                    std::span<const std::uint8_t> msg,
                    std::span<const std::uint8_t> sig,
                    std::span<const std::uint8_t> ctx)
{
    return ::mldsa65_verify(Ptr(pk), pk.size(), Ptr(msg), msg.size(), Ptr(sig), sig.size(), Ptr(ctx), ctx.size());
}

bool mldsa65_verify_prehash(std::span<const std::uint8_t> pk,
                            std::span<const std::uint8_t> digest,
                            std::span<const std::uint8_t> sig,
                            std::span<const std::uint8_t> ctx,
                            int prehash_id)
{
    return ::mldsa65_verify_prehash(Ptr(pk), pk.size(), Ptr(digest), digest.size(), Ptr(sig), sig.size(), Ptr(ctx), ctx.size(), prehash_id);
}

bool mldsa65_verify_prehash_shake256(std::span<const std::uint8_t> pk,
                                     std::span<const std::uint8_t> msg,
                                     std::span<const std::uint8_t> sig,
                                     std::span<const std::uint8_t> ctx)
{
    return ::mldsa65_verify_prehash_shake256(Ptr(pk), pk.size(), Ptr(msg), msg.size(), Ptr(sig), sig.size(), Ptr(ctx), ctx.size());
}

bool mldsa65_verify_mu(std::span<const std::uint8_t> pk,
                       std::span<const std::uint8_t> mu,
                       std::span<const std::uint8_t> sig)
{
    return ::mldsa65_verify_mu(Ptr(pk), pk.size(), Ptr(mu), mu.size(), Ptr(sig), sig.size());
}

bool mldsa65_verify_internal_message(std::span<const std::uint8_t> pk,
                                     std::span<const std::uint8_t> msg,
                                     std::span<const std::uint8_t> sig)
{
    return ::mldsa65_verify_internal_message(Ptr(pk), pk.size(), Ptr(msg), msg.size(), Ptr(sig), sig.size());
}

bool mldsa65_keypair(std::span<std::uint8_t> pk,
                     std::span<std::uint8_t> sk,
                     std::span<const std::uint8_t> seed)
{
    return ::mldsa65_keypair(pk.data(), pk.size(), sk.data(), sk.size(), Ptr(seed), seed.size());
}

bool mldsa65_pk_from_sk(std::span<std::uint8_t> pk, std::span<const std::uint8_t> sk)
{
    return ::mldsa65_pk_from_sk(pk.data(), pk.size(), Ptr(sk), sk.size());
}

bool mldsa65_sign(std::span<std::uint8_t> sig,
                  std::span<const std::uint8_t> msg,
                  std::span<const std::uint8_t> ctx,
                  std::span<const std::uint8_t> rnd,
                  std::span<const std::uint8_t> sk)
{
    return ::mldsa65_sign(sig.data(), sig.size(), Ptr(msg), msg.size(), Ptr(ctx), ctx.size(), Ptr(rnd), rnd.size(), Ptr(sk), sk.size());
}

bool mldsa65_sign_deterministic(std::span<std::uint8_t> sig,
                                std::span<const std::uint8_t> msg,
                                std::span<const std::uint8_t> ctx,
                                std::span<const std::uint8_t> sk)
{
    return ::mldsa65_sign_deterministic(sig.data(), sig.size(), Ptr(msg), msg.size(), Ptr(ctx), ctx.size(), Ptr(sk), sk.size());
}

bool mldsa65_sign_prehash(std::span<std::uint8_t> sig,
                          std::span<const std::uint8_t> digest,
                          std::span<const std::uint8_t> ctx,
                          std::span<const std::uint8_t> rnd,
                          std::span<const std::uint8_t> sk,
                          int prehash_id)
{
    return ::mldsa65_sign_prehash(sig.data(), sig.size(), Ptr(digest), digest.size(), Ptr(ctx), ctx.size(), Ptr(rnd), rnd.size(), Ptr(sk), sk.size(), prehash_id);
}

bool mldsa65_sign_prehash_deterministic(std::span<std::uint8_t> sig,
                                        std::span<const std::uint8_t> digest,
                                        std::span<const std::uint8_t> ctx,
                                        std::span<const std::uint8_t> sk,
                                        int prehash_id)
{
    return ::mldsa65_sign_prehash_deterministic(sig.data(), sig.size(), Ptr(digest), digest.size(), Ptr(ctx), ctx.size(), Ptr(sk), sk.size(), prehash_id);
}

bool mldsa65_sign_prehash_shake256(std::span<std::uint8_t> sig,
                                   std::span<const std::uint8_t> msg,
                                   std::span<const std::uint8_t> ctx,
                                   std::span<const std::uint8_t> rnd,
                                   std::span<const std::uint8_t> sk)
{
    return ::mldsa65_sign_prehash_shake256(sig.data(), sig.size(), Ptr(msg), msg.size(), Ptr(ctx), ctx.size(), Ptr(rnd), rnd.size(), Ptr(sk), sk.size());
}

bool mldsa65_sign_prehash_shake256_deterministic(std::span<std::uint8_t> sig,
                                                 std::span<const std::uint8_t> msg,
                                                 std::span<const std::uint8_t> ctx,
                                                 std::span<const std::uint8_t> sk)
{
    return ::mldsa65_sign_prehash_shake256_deterministic(sig.data(), sig.size(), Ptr(msg), msg.size(), Ptr(ctx), ctx.size(), Ptr(sk), sk.size());
}

bool mldsa65_sign_mu(std::span<std::uint8_t> sig,
                     std::span<const std::uint8_t> mu,
                     std::span<const std::uint8_t> rnd,
                     std::span<const std::uint8_t> sk)
{
    return ::mldsa65_sign_mu(sig.data(), sig.size(), Ptr(mu), mu.size(), Ptr(rnd), rnd.size(), Ptr(sk), sk.size());
}

bool mldsa65_sign_mu_deterministic(std::span<std::uint8_t> sig,
                                   std::span<const std::uint8_t> mu,
                                   std::span<const std::uint8_t> sk)
{
    return ::mldsa65_sign_mu_deterministic(sig.data(), sig.size(), Ptr(mu), mu.size(), Ptr(sk), sk.size());
}

bool mldsa65_sign_internal_message(std::span<std::uint8_t> sig,
                                   std::span<const std::uint8_t> msg,
                                   std::span<const std::uint8_t> rnd,
                                   std::span<const std::uint8_t> sk)
{
    return ::mldsa65_sign_internal_message(sig.data(), sig.size(), Ptr(msg), msg.size(), Ptr(rnd), rnd.size(), Ptr(sk), sk.size());
}

bool mldsa65_sign_internal_message_deterministic(std::span<std::uint8_t> sig,
                                                 std::span<const std::uint8_t> msg,
                                                 std::span<const std::uint8_t> sk)
{
    return ::mldsa65_sign_internal_message_deterministic(sig.data(), sig.size(), Ptr(msg), msg.size(), Ptr(sk), sk.size());
}

} // namespace pq
