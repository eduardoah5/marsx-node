/*
 * Standalone ML-DSA-65 (FIPS 204) signature verifier.
 *
 * This is a prototype. It is not wired into consensus, policy, the script
 * interpreter, the wallet, or any network behavior. Lengths are the FIPS 204
 * ML-DSA-65 sizes: a 1,952-byte public key and a 3,309-byte signature.
 *
 * mldsa65_verify is FIPS 204 Algorithm 3 (ML-DSA.Verify), the external pure
 * interface. The other functions cover the rest of the NIST ACVP sigVer
 * surface (HashML-DSA and the internal interface). They are still verify-only.
 */

#ifndef MLDSA65_VERIFY_H
#define MLDSA65_VERIFY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MLDSA65_PUBLICKEY_BYTES 1952u
#define MLDSA65_SIGNATURE_BYTES 3309u
#define MLDSA65_MU_BYTES 64u
#define MLDSA65_CONTEXT_MAX_BYTES 255u

/* HashML-DSA pre-hash identifiers. Numeric values match mldsa-native
 * v2.1.0 MLD_PREHASH_* so the vendored library selects the FIPS 204 OID. */
#define MLDSA65_PREHASH_SHA2_224 1
#define MLDSA65_PREHASH_SHA2_256 2
#define MLDSA65_PREHASH_SHA2_384 3
#define MLDSA65_PREHASH_SHA2_512 4
#define MLDSA65_PREHASH_SHA2_512_224 5
#define MLDSA65_PREHASH_SHA2_512_256 6
#define MLDSA65_PREHASH_SHA3_224 7
#define MLDSA65_PREHASH_SHA3_256 8
#define MLDSA65_PREHASH_SHA3_384 9
#define MLDSA65_PREHASH_SHA3_512 10
#define MLDSA65_PREHASH_SHAKE_128 11
#define MLDSA65_PREHASH_SHAKE_256 12

/*
 * Verify a pure ML-DSA-65 signature (FIPS 204 Algorithm 3).
 *
 * Returns true only when pk_len is 1,952, sig_len is 3,309, ctx_len is at
 * most 255, the pointers are consistent with those lengths, and the signature
 * is valid for msg under ctx. A wrong length is rejected before the library
 * is called. msg and ctx may be NULL when their lengths are 0.
 */
bool mldsa65_verify(const uint8_t *pk, size_t pk_len, const uint8_t *msg,
                    size_t msg_len, const uint8_t *sig, size_t sig_len,
                    const uint8_t *ctx, size_t ctx_len);

/*
 * HashML-DSA.Verify (FIPS 204 Algorithm 5) given an already computed digest.
 * digest_len must be the output size of prehash_id (32 for SHAKE-128 and 64
 * for SHAKE-256). Returns false on a bad length, an unknown prehash_id, or
 * an invalid signature.
 */
bool mldsa65_verify_prehash(const uint8_t *pk, size_t pk_len,
                            const uint8_t *digest, size_t digest_len,
                            const uint8_t *sig, size_t sig_len,
                            const uint8_t *ctx, size_t ctx_len, int prehash_id);

/*
 * HashML-DSA.Verify with SHAKE-256. The message is hashed inside the library
 * (SHAKE-256, 64 bytes) before the signature check.
 */
bool mldsa65_verify_prehash_shake256(const uint8_t *pk, size_t pk_len,
                                     const uint8_t *msg, size_t msg_len,
                                     const uint8_t *sig, size_t sig_len,
                                     const uint8_t *ctx, size_t ctx_len);

/*
 * Internal verification of a caller-supplied 64-byte mu
 * (ACVP signatureInterface=internal, externalMu=true).
 */
bool mldsa65_verify_mu(const uint8_t *pk, size_t pk_len, const uint8_t *mu,
                       size_t mu_len, const uint8_t *sig, size_t sig_len);

/*
 * Internal verification of a raw message with an empty domain-separation
 * prefix (ACVP signatureInterface=internal, externalMu=false).
 * mu is computed as SHAKE256(SHAKE256(pk) || msg). There is no context.
 */
bool mldsa65_verify_internal_message(const uint8_t *pk, size_t pk_len,
                                     const uint8_t *msg, size_t msg_len,
                                     const uint8_t *sig, size_t sig_len);

#ifdef __cplusplus
}
#endif

#endif /* MLDSA65_VERIFY_H */
