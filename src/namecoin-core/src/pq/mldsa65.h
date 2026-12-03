// Copyright (c) 2026 The MarsX developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#ifndef BITCOIN_PQ_MLDSA65_H
#define BITCOIN_PQ_MLDSA65_H

#include <cstddef>
#include <cstdint>
#include <span>

// Opt-in ML-DSA-65 wrapper. Compiled only when WITH_PQ_MLDSA=ON.
// Not linked into marsxd, consensus, policy, or the wallet.
// Lengths are the FIPS 204 ML-DSA-65 sizes.

namespace pq {

inline constexpr std::size_t MLDSA65_PUBLICKEY_BYTES = 1952;
inline constexpr std::size_t MLDSA65_SIGNATURE_BYTES = 3309;
inline constexpr std::size_t MLDSA65_SECRETKEY_BYTES = 4032;
inline constexpr std::size_t MLDSA65_SEED_BYTES = 32;
inline constexpr std::size_t MLDSA65_RND_BYTES = 32;
inline constexpr std::size_t MLDSA65_MU_BYTES = 64;
inline constexpr std::size_t MLDSA65_CONTEXT_MAX_BYTES = 255;

inline constexpr int MLDSA65_PREHASH_SHA2_224 = 1;
inline constexpr int MLDSA65_PREHASH_SHA2_256 = 2;
inline constexpr int MLDSA65_PREHASH_SHA2_384 = 3;
inline constexpr int MLDSA65_PREHASH_SHA2_512 = 4;
inline constexpr int MLDSA65_PREHASH_SHA2_512_224 = 5;
inline constexpr int MLDSA65_PREHASH_SHA2_512_256 = 6;
inline constexpr int MLDSA65_PREHASH_SHA3_224 = 7;
inline constexpr int MLDSA65_PREHASH_SHA3_256 = 8;
inline constexpr int MLDSA65_PREHASH_SHA3_384 = 9;
inline constexpr int MLDSA65_PREHASH_SHA3_512 = 10;
inline constexpr int MLDSA65_PREHASH_SHAKE_128 = 11;
inline constexpr int MLDSA65_PREHASH_SHAKE_256 = 12;

[[nodiscard]] bool mldsa65_verify(std::span<const std::uint8_t> pk,
                                  std::span<const std::uint8_t> msg,
                                  std::span<const std::uint8_t> sig,
                                  std::span<const std::uint8_t> ctx);

[[nodiscard]] bool mldsa65_verify_prehash(std::span<const std::uint8_t> pk,
                                          std::span<const std::uint8_t> digest,
                                          std::span<const std::uint8_t> sig,
                                          std::span<const std::uint8_t> ctx,
                                          int prehash_id);

[[nodiscard]] bool mldsa65_verify_prehash_shake256(std::span<const std::uint8_t> pk,
                                                   std::span<const std::uint8_t> msg,
                                                   std::span<const std::uint8_t> sig,
                                                   std::span<const std::uint8_t> ctx);

[[nodiscard]] bool mldsa65_verify_mu(std::span<const std::uint8_t> pk,
                                     std::span<const std::uint8_t> mu,
                                     std::span<const std::uint8_t> sig);

[[nodiscard]] bool mldsa65_verify_internal_message(std::span<const std::uint8_t> pk,
                                                   std::span<const std::uint8_t> msg,
                                                   std::span<const std::uint8_t> sig);

[[nodiscard]] bool mldsa65_keypair(std::span<std::uint8_t> pk,
                                   std::span<std::uint8_t> sk,
                                   std::span<const std::uint8_t> seed);

[[nodiscard]] bool mldsa65_pk_from_sk(std::span<std::uint8_t> pk,
                                      std::span<const std::uint8_t> sk);

[[nodiscard]] bool mldsa65_sign(std::span<std::uint8_t> sig,
                                std::span<const std::uint8_t> msg,
                                std::span<const std::uint8_t> ctx,
                                std::span<const std::uint8_t> rnd,
                                std::span<const std::uint8_t> sk);

[[nodiscard]] bool mldsa65_sign_deterministic(std::span<std::uint8_t> sig,
                                              std::span<const std::uint8_t> msg,
                                              std::span<const std::uint8_t> ctx,
                                              std::span<const std::uint8_t> sk);

[[nodiscard]] bool mldsa65_sign_prehash(std::span<std::uint8_t> sig,
                                        std::span<const std::uint8_t> digest,
                                        std::span<const std::uint8_t> ctx,
                                        std::span<const std::uint8_t> rnd,
                                        std::span<const std::uint8_t> sk,
                                        int prehash_id);

[[nodiscard]] bool mldsa65_sign_prehash_deterministic(std::span<std::uint8_t> sig,
                                                      std::span<const std::uint8_t> digest,
                                                      std::span<const std::uint8_t> ctx,
                                                      std::span<const std::uint8_t> sk,
                                                      int prehash_id);

[[nodiscard]] bool mldsa65_sign_prehash_shake256(std::span<std::uint8_t> sig,
                                                 std::span<const std::uint8_t> msg,
                                                 std::span<const std::uint8_t> ctx,
                                                 std::span<const std::uint8_t> rnd,
                                                 std::span<const std::uint8_t> sk);

[[nodiscard]] bool mldsa65_sign_prehash_shake256_deterministic(std::span<std::uint8_t> sig,
                                                               std::span<const std::uint8_t> msg,
                                                               std::span<const std::uint8_t> ctx,
                                                               std::span<const std::uint8_t> sk);

[[nodiscard]] bool mldsa65_sign_mu(std::span<std::uint8_t> sig,
                                   std::span<const std::uint8_t> mu,
                                   std::span<const std::uint8_t> rnd,
                                   std::span<const std::uint8_t> sk);

[[nodiscard]] bool mldsa65_sign_mu_deterministic(std::span<std::uint8_t> sig,
                                                 std::span<const std::uint8_t> mu,
                                                 std::span<const std::uint8_t> sk);

[[nodiscard]] bool mldsa65_sign_internal_message(std::span<std::uint8_t> sig,
                                                 std::span<const std::uint8_t> msg,
                                                 std::span<const std::uint8_t> rnd,
                                                 std::span<const std::uint8_t> sk);

[[nodiscard]] bool mldsa65_sign_internal_message_deterministic(std::span<std::uint8_t> sig,
                                                               std::span<const std::uint8_t> msg,
                                                               std::span<const std::uint8_t> sk);

} // namespace pq

#endif // BITCOIN_PQ_MLDSA65_H
