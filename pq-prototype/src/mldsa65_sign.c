/*
 * ML-DSA-65 sign / keygen wrapper. Compiled as its own translation unit with
 * the verify API removed, so libmldsa65_sign.a does not export verify symbols
 * and libmldsa65_verify.a is untouched.
 *
 * Randomized signing that draws bytes internally is compiled out
 * (MLD_CONFIG_NO_RANDOMIZED_API). Every signature takes the caller's rnd.
 */

#include "mldsa65_sign.h"

#include <string.h>

/* Snapshot sizes before the amalgamation undefs them. */
#include "src/sign.h"

enum
{
  MLDSA65_IMPL_PK = MLDSA_CRYPTO_PUBLICKEYBYTES,
  MLDSA65_IMPL_SK = MLDSA_CRYPTO_SECRETKEYBYTES,
  MLDSA65_IMPL_SIG = MLDSA_CRYPTO_BYTES,
  MLDSA65_IMPL_SEED = MLDSA_SEEDBYTES,
  MLDSA65_IMPL_RND = MLDSA_RNDBYTES,
  MLDSA65_IMPL_MU = MLDSA_CRHBYTES,
  MLDSA65_IMPL_PRE_NONE = MLD_PREHASH_NONE,
  MLDSA65_IMPL_PRE_SHA2_224 = MLD_PREHASH_SHA2_224,
  MLDSA65_IMPL_PRE_SHAKE256 = MLD_PREHASH_SHAKE_256,
  MLDSA65_IMPL_PREFIX_MAX = MLD_DOMAIN_SEPARATION_MAX_BYTES
};

typedef char mldsa65_sign_pk_ok[(MLDSA65_IMPL_PK == MLDSA65_PUBLICKEY_BYTES) ? 1 : -1];
typedef char mldsa65_sign_sk_ok[(MLDSA65_IMPL_SK == MLDSA65_SECRETKEY_BYTES) ? 1 : -1];
typedef char mldsa65_sign_sig_ok[(MLDSA65_IMPL_SIG == MLDSA65_SIGNATURE_BYTES) ? 1 : -1];
typedef char mldsa65_sign_seed_ok[(MLDSA65_IMPL_SEED == MLDSA65_SEED_BYTES) ? 1 : -1];
typedef char mldsa65_sign_rnd_ok[(MLDSA65_IMPL_RND == MLDSA65_RND_BYTES) ? 1 : -1];
typedef char mldsa65_sign_mu_ok[(MLDSA65_IMPL_MU == MLDSA65_MU_BYTES) ? 1 : -1];
typedef char mldsa65_sign_pre_ok
    [(MLDSA65_IMPL_PRE_SHA2_224 == MLDSA65_PREHASH_SHA2_224) ? 1 : -1];
typedef char mldsa65_sign_shake_ok
    [(MLDSA65_IMPL_PRE_SHAKE256 == MLDSA65_PREHASH_SHAKE_256) ? 1 : -1];

#include "mldsa_native.c"

static bool buf_ok(const uint8_t *buf, size_t len)
{
  return len == 0u || buf != NULL;
}

static bool ctx_ok(const uint8_t *ctx, size_t ctx_len)
{
  return ctx_len <= MLDSA65_CONTEXT_MAX_BYTES && buf_ok(ctx, ctx_len);
}

static const uint8_t *or_null(const uint8_t *buf, size_t len)
{
  return len == 0u ? NULL : buf;
}

static void wipe(void *ptr, size_t len)
{
  if (ptr != NULL && len > 0u)
  {
    mld_zeroize(ptr, len);
  }
}

static void wipe_sig(uint8_t *sig, size_t sig_len)
{
  if (sig != NULL && sig_len == MLDSA65_SIGNATURE_BYTES)
  {
    mld_zeroize(sig, sig_len);
  }
}

bool mldsa65_keypair(uint8_t *pk, size_t pk_len, uint8_t *sk, size_t sk_len,
                     const uint8_t *seed, size_t seed_len)
{
  if (pk == NULL || pk_len != MLDSA65_PUBLICKEY_BYTES || sk == NULL ||
      sk_len != MLDSA65_SECRETKEY_BYTES || seed == NULL ||
      seed_len != MLDSA65_SEED_BYTES)
  {
    return false;
  }
  if (mldsa_keypair_internal(pk, sk, seed) != 0)
  {
    wipe(pk, pk_len);
    wipe(sk, sk_len);
    return false;
  }
  return true;
}

bool mldsa65_pk_from_sk(uint8_t *pk, size_t pk_len, const uint8_t *sk,
                        size_t sk_len)
{
  if (pk == NULL || pk_len != MLDSA65_PUBLICKEY_BYTES || sk == NULL ||
      sk_len != MLDSA65_SECRETKEY_BYTES)
  {
    return false;
  }
  if (mldsa_pk_from_sk(pk, sk) != 0)
  {
    wipe(pk, pk_len);
    return false;
  }
  return true;
}

bool mldsa65_sign(uint8_t *sig, size_t sig_len, const uint8_t *msg,
                  size_t msg_len, const uint8_t *ctx, size_t ctx_len,
                  const uint8_t *rnd, size_t rnd_len, const uint8_t *sk,
                  size_t sk_len)
{
  uint8_t pre[MLDSA65_IMPL_PREFIX_MAX];
  size_t pre_len;
  int rc;

  if (sig == NULL || sig_len != MLDSA65_SIGNATURE_BYTES || !buf_ok(msg, msg_len) ||
      !ctx_ok(ctx, ctx_len) || rnd == NULL || rnd_len != MLDSA65_RND_BYTES ||
      sk == NULL || sk_len != MLDSA65_SECRETKEY_BYTES)
  {
    wipe_sig(sig, sig_len);
    return false;
  }

  pre_len = mldsa_prepare_domain_separation_prefix(
      pre, NULL, 0u, or_null(ctx, ctx_len), ctx_len, MLDSA65_IMPL_PRE_NONE);
  if (pre_len == 0u)
  {
    wipe(pre, sizeof(pre));
    wipe_sig(sig, sig_len);
    return false;
  }

  rc = mldsa_signature_internal(sig, or_null(msg, msg_len), msg_len, pre, pre_len,
                                rnd, sk, 0);
  wipe(pre, sizeof(pre));
  if (rc != 0)
  {
    wipe_sig(sig, sig_len);
    return false;
  }
  return true;
}

bool mldsa65_sign_deterministic(uint8_t *sig, size_t sig_len, const uint8_t *msg,
                                size_t msg_len, const uint8_t *ctx, size_t ctx_len,
                                const uint8_t *sk, size_t sk_len)
{
  uint8_t rnd[MLDSA65_RND_BYTES];
  bool ok;
  memset(rnd, 0, sizeof(rnd));
  ok = mldsa65_sign(sig, sig_len, msg, msg_len, ctx, ctx_len, rnd, sizeof(rnd), sk,
                    sk_len);
  wipe(rnd, sizeof(rnd));
  return ok;
}

bool mldsa65_sign_prehash(uint8_t *sig, size_t sig_len, const uint8_t *digest,
                          size_t digest_len, const uint8_t *ctx, size_t ctx_len,
                          const uint8_t *rnd, size_t rnd_len, const uint8_t *sk,
                          size_t sk_len, int prehash_id)
{
  int rc;
  if (sig == NULL || sig_len != MLDSA65_SIGNATURE_BYTES || digest == NULL ||
      digest_len == 0u || !ctx_ok(ctx, ctx_len) || rnd == NULL ||
      rnd_len != MLDSA65_RND_BYTES || sk == NULL ||
      sk_len != MLDSA65_SECRETKEY_BYTES ||
      prehash_id < MLDSA65_PREHASH_SHA2_224 ||
      prehash_id > MLDSA65_PREHASH_SHAKE_256)
  {
    wipe_sig(sig, sig_len);
    return false;
  }
  rc = mldsa_signature_pre_hash_internal(sig, digest, digest_len,
                                         or_null(ctx, ctx_len), ctx_len, rnd, sk,
                                         prehash_id);
  if (rc != 0)
  {
    wipe_sig(sig, sig_len);
    return false;
  }
  return true;
}

bool mldsa65_sign_prehash_deterministic(uint8_t *sig, size_t sig_len,
                                        const uint8_t *digest, size_t digest_len,
                                        const uint8_t *ctx, size_t ctx_len,
                                        const uint8_t *sk, size_t sk_len,
                                        int prehash_id)
{
  uint8_t rnd[MLDSA65_RND_BYTES];
  bool ok;
  memset(rnd, 0, sizeof(rnd));
  ok = mldsa65_sign_prehash(sig, sig_len, digest, digest_len, ctx, ctx_len, rnd,
                            sizeof(rnd), sk, sk_len, prehash_id);
  wipe(rnd, sizeof(rnd));
  return ok;
}

bool mldsa65_sign_prehash_shake256(uint8_t *sig, size_t sig_len,
                                   const uint8_t *msg, size_t msg_len,
                                   const uint8_t *ctx, size_t ctx_len,
                                   const uint8_t *rnd, size_t rnd_len,
                                   const uint8_t *sk, size_t sk_len)
{
  int rc;
  if (sig == NULL || sig_len != MLDSA65_SIGNATURE_BYTES || !buf_ok(msg, msg_len) ||
      !ctx_ok(ctx, ctx_len) || rnd == NULL || rnd_len != MLDSA65_RND_BYTES ||
      sk == NULL || sk_len != MLDSA65_SECRETKEY_BYTES)
  {
    wipe_sig(sig, sig_len);
    return false;
  }
  rc = mldsa_signature_pre_hash_shake256(sig, or_null(msg, msg_len), msg_len,
                                         or_null(ctx, ctx_len), ctx_len, rnd, sk);
  if (rc != 0)
  {
    wipe_sig(sig, sig_len);
    return false;
  }
  return true;
}

bool mldsa65_sign_prehash_shake256_deterministic(uint8_t *sig, size_t sig_len,
                                                 const uint8_t *msg, size_t msg_len,
                                                 const uint8_t *ctx, size_t ctx_len,
                                                 const uint8_t *sk, size_t sk_len)
{
  uint8_t rnd[MLDSA65_RND_BYTES];
  bool ok;
  memset(rnd, 0, sizeof(rnd));
  ok = mldsa65_sign_prehash_shake256(sig, sig_len, msg, msg_len, ctx, ctx_len, rnd,
                                     sizeof(rnd), sk, sk_len);
  wipe(rnd, sizeof(rnd));
  return ok;
}

bool mldsa65_sign_mu(uint8_t *sig, size_t sig_len, const uint8_t *mu,
                     size_t mu_len, const uint8_t *rnd, size_t rnd_len,
                     const uint8_t *sk, size_t sk_len)
{
  int rc;
  if (sig == NULL || sig_len != MLDSA65_SIGNATURE_BYTES || mu == NULL ||
      mu_len != MLDSA65_MU_BYTES || rnd == NULL || rnd_len != MLDSA65_RND_BYTES ||
      sk == NULL || sk_len != MLDSA65_SECRETKEY_BYTES)
  {
    wipe_sig(sig, sig_len);
    return false;
  }
  rc = mldsa_signature_internal(sig, mu, mu_len, NULL, 0u, rnd, sk, 1);
  if (rc != 0)
  {
    wipe_sig(sig, sig_len);
    return false;
  }
  return true;
}

bool mldsa65_sign_mu_deterministic(uint8_t *sig, size_t sig_len,
                                   const uint8_t *mu, size_t mu_len,
                                   const uint8_t *sk, size_t sk_len)
{
  uint8_t rnd[MLDSA65_RND_BYTES];
  bool ok;
  memset(rnd, 0, sizeof(rnd));
  ok = mldsa65_sign_mu(sig, sig_len, mu, mu_len, rnd, sizeof(rnd), sk, sk_len);
  wipe(rnd, sizeof(rnd));
  return ok;
}

bool mldsa65_sign_internal_message(uint8_t *sig, size_t sig_len,
                                   const uint8_t *msg, size_t msg_len,
                                   const uint8_t *rnd, size_t rnd_len,
                                   const uint8_t *sk, size_t sk_len)
{
  int rc;
  if (sig == NULL || sig_len != MLDSA65_SIGNATURE_BYTES || !buf_ok(msg, msg_len) ||
      rnd == NULL || rnd_len != MLDSA65_RND_BYTES || sk == NULL ||
      sk_len != MLDSA65_SECRETKEY_BYTES)
  {
    wipe_sig(sig, sig_len);
    return false;
  }
  rc = mldsa_signature_internal(sig, or_null(msg, msg_len), msg_len, NULL, 0u, rnd,
                                sk, 0);
  if (rc != 0)
  {
    wipe_sig(sig, sig_len);
    return false;
  }
  return true;
}

bool mldsa65_sign_internal_message_deterministic(uint8_t *sig, size_t sig_len,
                                                 const uint8_t *msg, size_t msg_len,
                                                 const uint8_t *sk, size_t sk_len)
{
  uint8_t rnd[MLDSA65_RND_BYTES];
  bool ok;
  memset(rnd, 0, sizeof(rnd));
  ok = mldsa65_sign_internal_message(sig, sig_len, msg, msg_len, rnd, sizeof(rnd),
                                     sk, sk_len);
  wipe(rnd, sizeof(rnd));
  return ok;
}
