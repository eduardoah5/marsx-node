/*
 * Test-only key helpers. Compiled into the test binary, not into
 * libmldsa65_verify. Used to check NIST keyGen vectors and to derive a
 * public key from a sigGen secret key before verifying that signature.
 */
#ifndef MLDSA65_TEST_KEYS_H
#define MLDSA65_TEST_KEYS_H

#include <stdbool.h>
#include <stdint.h>

#define MLDSA65_TEST_SEED_BYTES 32u
#define MLDSA65_TEST_PUBLICKEY_BYTES 1952u
#define MLDSA65_TEST_SECRETKEY_BYTES 4032u

bool mldsa65_test_keypair(uint8_t pk[MLDSA65_TEST_PUBLICKEY_BYTES],
                          uint8_t sk[MLDSA65_TEST_SECRETKEY_BYTES],
                          const uint8_t seed[MLDSA65_TEST_SEED_BYTES]);

bool mldsa65_test_pk_from_sk(uint8_t pk[MLDSA65_TEST_PUBLICKEY_BYTES],
                             const uint8_t sk[MLDSA65_TEST_SECRETKEY_BYTES]);

#endif
