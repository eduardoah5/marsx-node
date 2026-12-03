/*
 * Standalone ML-DSA-65 (FIPS 204) key generation and signing.
 *
 * This is a separate library from the verifier. libmldsa65_verify.a does not
 * contain these symbols. Nothing here is wired into consensus, policy, the
 * script interpreter, the wallet, or any network.
 *
 * Secret-key handling
 * -------------------
 * The secret key is 4,032 bytes and the seed is 32 bytes. Both stay in
 * caller-owned buffers. This library does not allocate them, does not copy
 * them into a longer-lived store, and does not wipe the caller's secret key
 * or seed on success (the caller still needs them). On keygen failure the
 * public-key and secret-key outputs are wiped.
 *
 * Signing temporaries (the expanded secret polynomials, the domain-separation
 * prefix, and the rejection-sampling scratch) are wiped before return, inside
 * the vendored implementation and again here for the prefix this wrapper
 * builds. A failed sign wipes the signature output when that buffer is the
 * full 3,309 bytes.
 *
 * Randomness
 * ----------
 * The library draws no randomness. mldsa65_sign is the hedged FIPS 204
 * ML-DSA.Sign: the caller passes a fresh 32-byte rnd. mldsa65_sign_deterministic
 * is the deterministic variant and uses 32 zero bytes, which FIPS 204 warns
 * is weaker against fault injection. All-zero rnd is not a stand-in for a
 * missing RNG.
 *
 * The portable C backend aims at secret-independent branches and memory
 * access, but it assumes constant-time 32-bit multiplication and it can still
 * leave secrets on the stack. See pq-prototype/README.md.
 */

#ifndef MLDSA65_SIGN_H
#define MLDSA65_SIGN_H

#include "mldsa65_verify.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MLDSA65_SEED_BYTES 32u
#define MLDSA65_SECRETKEY_BYTES 4032u
#define MLDSA65_RND_BYTES 32u

/* Deterministic ML-DSA.KeyGen_internal from a 32-byte seed. */
bool mldsa65_keypair(uint8_t *pk, size_t pk_len, uint8_t *sk, size_t sk_len,
                     const uint8_t *seed, size_t seed_len);

/*
 * Recompute the public key from a secret key and check the packed secret
 * (coefficient bounds and the stored tr / t0). Returns false if the secret
 * key is not a well-formed ML-DSA-65 key. Does not wipe sk.
 */
bool mldsa65_pk_from_sk(uint8_t *pk, size_t pk_len, const uint8_t *sk,
                        size_t sk_len);

/*
 * Hedged ML-DSA.Sign (FIPS 204 Algorithm 2) with an explicit 32-byte rnd.
 * Context longer than 255 bytes is rejected. msg and ctx may be NULL when
 * their lengths are 0.
 */
bool mldsa65_sign(uint8_t *sig, size_t sig_len, const uint8_t *msg,
                  size_t msg_len, const uint8_t *ctx, size_t ctx_len,
                  const uint8_t *rnd, size_t rnd_len, const uint8_t *sk,
                  size_t sk_len);

/* Deterministic ML-DSA.Sign: rnd is 32 zero bytes. */
bool mldsa65_sign_deterministic(uint8_t *sig, size_t sig_len, const uint8_t *msg,
                                size_t msg_len, const uint8_t *ctx, size_t ctx_len,
                                const uint8_t *sk, size_t sk_len);

/* HashML-DSA.Sign given an already computed digest. rnd is 32 bytes. */
bool mldsa65_sign_prehash(uint8_t *sig, size_t sig_len, const uint8_t *digest,
                          size_t digest_len, const uint8_t *ctx, size_t ctx_len,
                          const uint8_t *rnd, size_t rnd_len, const uint8_t *sk,
                          size_t sk_len, int prehash_id);

bool mldsa65_sign_prehash_deterministic(uint8_t *sig, size_t sig_len,
                                        const uint8_t *digest, size_t digest_len,
                                        const uint8_t *ctx, size_t ctx_len,
                                        const uint8_t *sk, size_t sk_len,
                                        int prehash_id);

/* HashML-DSA.Sign with SHAKE-256. The message is hashed inside the library. */
bool mldsa65_sign_prehash_shake256(uint8_t *sig, size_t sig_len,
                                   const uint8_t *msg, size_t msg_len,
                                   const uint8_t *ctx, size_t ctx_len,
                                   const uint8_t *rnd, size_t rnd_len,
                                   const uint8_t *sk, size_t sk_len);

bool mldsa65_sign_prehash_shake256_deterministic(uint8_t *sig, size_t sig_len,
                                                 const uint8_t *msg, size_t msg_len,
                                                 const uint8_t *ctx, size_t ctx_len,
                                                 const uint8_t *sk, size_t sk_len);

/*
 * Internal sign of a caller-supplied 64-byte mu
 * (ACVP signatureInterface=internal, externalMu=true).
 */
bool mldsa65_sign_mu(uint8_t *sig, size_t sig_len, const uint8_t *mu,
                     size_t mu_len, const uint8_t *rnd, size_t rnd_len,
                     const uint8_t *sk, size_t sk_len);

bool mldsa65_sign_mu_deterministic(uint8_t *sig, size_t sig_len,
                                   const uint8_t *mu, size_t mu_len,
                                   const uint8_t *sk, size_t sk_len);

/*
 * Internal sign of a raw message with an empty domain-separation prefix
 * (ACVP signatureInterface=internal, externalMu=false).
 */
bool mldsa65_sign_internal_message(uint8_t *sig, size_t sig_len,
                                   const uint8_t *msg, size_t msg_len,
                                   const uint8_t *rnd, size_t rnd_len,
                                   const uint8_t *sk, size_t sk_len);

bool mldsa65_sign_internal_message_deterministic(uint8_t *sig, size_t sig_len,
                                                 const uint8_t *msg, size_t msg_len,
                                                 const uint8_t *sk, size_t sk_len);

#ifdef __cplusplus
}
#endif

#endif /* MLDSA65_SIGN_H */
