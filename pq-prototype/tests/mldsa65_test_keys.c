/*
 * Test-only key generation. This translation unit enables the keypair API
 * and disables sign and verify. It is not part of libmldsa65_verify.
 */
#include "mldsa65_test_keys.h"

/* Snapshot sizes before the amalgamation undefs them. */
#include "src/params.h"

enum
{
  MLDSA65_IMPL_PK = MLDSA_CRYPTO_PUBLICKEYBYTES,
  MLDSA65_IMPL_SK = MLDSA_CRYPTO_SECRETKEYBYTES,
  MLDSA65_IMPL_SEED = MLDSA_SEEDBYTES
};

typedef char mldsa65_test_pk_ok
    [(MLDSA65_IMPL_PK == MLDSA65_TEST_PUBLICKEY_BYTES) ? 1 : -1];
typedef char mldsa65_test_sk_ok
    [(MLDSA65_IMPL_SK == MLDSA65_TEST_SECRETKEY_BYTES) ? 1 : -1];
typedef char mldsa65_test_seed_ok
    [(MLDSA65_IMPL_SEED == MLDSA65_TEST_SEED_BYTES) ? 1 : -1];

#include "mldsa_native.c"

bool mldsa65_test_keypair(uint8_t pk[MLDSA65_TEST_PUBLICKEY_BYTES],
                          uint8_t sk[MLDSA65_TEST_SECRETKEY_BYTES],
                          const uint8_t seed[MLDSA65_TEST_SEED_BYTES])
{
  if (pk == NULL || sk == NULL || seed == NULL)
  {
    return false;
  }
  return mldsa_keypair_internal(pk, sk, seed) == 0;
}

bool mldsa65_test_pk_from_sk(uint8_t pk[MLDSA65_TEST_PUBLICKEY_BYTES],
                             const uint8_t sk[MLDSA65_TEST_SECRETKEY_BYTES])
{
  if (pk == NULL || sk == NULL)
  {
    return false;
  }
  return mldsa_pk_from_sk(pk, sk) == 0;
}
