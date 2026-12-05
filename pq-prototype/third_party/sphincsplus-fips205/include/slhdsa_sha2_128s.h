#ifndef SLHDSA_SHA2_128S_H
#define SLHDSA_SHA2_128S_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SLHDSA_SHA2_128S_PUBLICKEY_BYTES 32u
#define SLHDSA_SHA2_128S_SECRETKEY_BYTES 64u
#define SLHDSA_SHA2_128S_SIGNATURE_BYTES 7856u
#define SLHDSA_SHA2_128S_SEED_BYTES 48u

/* Returns 0 on success. seed must be SLHDSA_SHA2_128S_SEED_BYTES. */
int slhdsa_sha2_128s_seed_keypair(uint8_t *pk, uint8_t *sk, const uint8_t *seed);

/* FIPS 205 pure SLH-DSA.Sign. addrnd NULL selects the deterministic path
 * (PK.seed is used as addrnd). ctx longer than 255 bytes is rejected.
 * Returns 0 on success and writes SLHDSA_SHA2_128S_SIGNATURE_BYTES. */
int slhdsa_sha2_128s_sign(uint8_t *sig, size_t *siglen,
                          const uint8_t *m, size_t mlen,
                          const uint8_t *ctx, size_t ctxlen,
                          const uint8_t *sk,
                          const uint8_t *addrnd);

/* Returns 0 on success. A wrong signature length is rejected. */
int slhdsa_sha2_128s_verify(const uint8_t *sig, size_t siglen,
                            const uint8_t *m, size_t mlen,
                            const uint8_t *ctx, size_t ctxlen,
                            const uint8_t *pk);

#ifdef __cplusplus
}
#endif

#endif
