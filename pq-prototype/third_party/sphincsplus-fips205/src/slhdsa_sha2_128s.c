#include "slhdsa_sha2_128s.h"

#include "api.h"

#include <assert.h>

_Static_assert(CRYPTO_PUBLICKEYBYTES == SLHDSA_SHA2_128S_PUBLICKEY_BYTES, "SLH-DSA-SHA2-128s public key size");
_Static_assert(CRYPTO_SECRETKEYBYTES == SLHDSA_SHA2_128S_SECRETKEY_BYTES, "SLH-DSA-SHA2-128s secret key size");
_Static_assert(CRYPTO_BYTES == SLHDSA_SHA2_128S_SIGNATURE_BYTES, "SLH-DSA-SHA2-128s signature size");
_Static_assert(CRYPTO_SEEDBYTES == SLHDSA_SHA2_128S_SEED_BYTES, "SLH-DSA-SHA2-128s seed size");

int slhdsa_sha2_128s_seed_keypair(uint8_t *pk, uint8_t *sk, const uint8_t *seed)
{
    return crypto_sign_seed_keypair(pk, sk, seed);
}

int slhdsa_sha2_128s_sign(uint8_t *sig, size_t *siglen,
                          const uint8_t *m, size_t mlen,
                          const uint8_t *ctx, size_t ctxlen,
                          const uint8_t *sk,
                          const uint8_t *addrnd)
{
    return crypto_sign_signature_derand(sig, siglen, m, mlen, ctx, ctxlen, sk, addrnd);
}

int slhdsa_sha2_128s_verify(const uint8_t *sig, size_t siglen,
                            const uint8_t *m, size_t mlen,
                            const uint8_t *ctx, size_t ctxlen,
                            const uint8_t *pk)
{
    return crypto_sign_verify(sig, siglen, m, mlen, ctx, ctxlen, pk);
}
