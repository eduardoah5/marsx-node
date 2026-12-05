/*
 * ML-DSA-65 verify wrapper. The vendored library is compiled into this
 * translation unit with a static API, so the only exported symbols are the
 * mldsa65_verify* functions declared in mldsa65_verify.h.
 *
 * Key generation and signing are compiled out (-DMLD_CONFIG_NO_KEYPAIR_API
 * -DMLD_CONFIG_NO_SIGN_API). Native assembly backends are not included.
 */

#include "mldsa65_verify.h"

/* Snapshot FIPS sizes and pre-hash ids before the amalgamation undefs them. */
#include "src/sign.h"

enum
{
  MLDSA65_IMPL_PK = MLDSA_CRYPTO_PUBLICKEYBYTES,
  MLDSA65_IMPL_SIG = MLDSA_CRYPTO_BYTES,
  MLDSA65_IMPL_MU = MLDSA_CRHBYTES,
  MLDSA65_IMPL_PRE_SHA2_224 = MLD_PREHASH_SHA2_224,
  MLDSA65_IMPL_PRE_SHAKE256 = MLD_PREHASH_SHAKE_256
};

typedef char mldsa65_pk_size_ok
    [(MLDSA65_IMPL_PK == MLDSA65_PUBLICKEY_BYTES) ? 1 : -1];
typedef char mldsa65_sig_size_ok
    [(MLDSA65_IMPL_SIG == MLDSA65_SIGNATURE_BYTES) ? 1 : -1];
typedef char mldsa65_mu_size_ok[(MLDSA65_IMPL_MU == MLDSA65_MU_BYTES) ? 1 : -1];
typedef char mldsa65_prehash_sha2_224_ok
    [(MLDSA65_IMPL_PRE_SHA2_224 == MLDSA65_PREHASH_SHA2_224) ? 1 : -1];
typedef char mldsa65_prehash_shake256_ok
    [(MLDSA65_IMPL_PRE_SHAKE256 == MLDSA65_PREHASH_SHAKE_256) ? 1 : -1];

#include "mldsa_native.c"

static bool pk_ok(const uint8_t *pk, size_t pk_len)
{
  return pk != NULL && pk_len == MLDSA65_PUBLICKEY_BYTES;
}

static bool sig_ok(const uint8_t *sig, size_t sig_len)
{
  return sig != NULL && sig_len == MLDSA65_SIGNATURE_BYTES;
}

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

bool mldsa65_verify(const uint8_t *pk, size_t pk_len, const uint8_t *msg,
                    size_t msg_len, const uint8_t *sig, size_t sig_len,
                    const uint8_t *ctx, size_t ctx_len)
{
  if (!pk_ok(pk, pk_len) || !sig_ok(sig, sig_len) || !buf_ok(msg, msg_len) ||
      !ctx_ok(ctx, ctx_len))
  {
    return false;
  }
  return mldsa_verify(sig, or_null(msg, msg_len), msg_len, or_null(ctx, ctx_len),
                      ctx_len, pk) == 0;
}

bool mldsa65_verify_prehash(const uint8_t *pk, size_t pk_len,
                            const uint8_t *digest, size_t digest_len,
                            const uint8_t *sig, size_t sig_len,
                            const uint8_t *ctx, size_t ctx_len, int prehash_id)
{
  if (!pk_ok(pk, pk_len) || !sig_ok(sig, sig_len) || digest == NULL ||
      digest_len == 0u || !ctx_ok(ctx, ctx_len))
  {
    return false;
  }
  if (prehash_id < MLDSA65_PREHASH_SHA2_224 ||
      prehash_id > MLDSA65_PREHASH_SHAKE_256)
  {
    return false;
  }
  return mldsa_verify_pre_hash_internal(sig, digest, digest_len,
                                        or_null(ctx, ctx_len), ctx_len, pk,
                                        prehash_id) == 0;
}

bool mldsa65_verify_prehash_shake256(const uint8_t *pk, size_t pk_len,
                                     const uint8_t *msg, size_t msg_len,
                                     const uint8_t *sig, size_t sig_len,
                                     const uint8_t *ctx, size_t ctx_len)
{
  if (!pk_ok(pk, pk_len) || !sig_ok(sig, sig_len) || !buf_ok(msg, msg_len) ||
      !ctx_ok(ctx, ctx_len))
  {
    return false;
  }
  return mldsa_verify_pre_hash_shake256(sig, or_null(msg, msg_len), msg_len,
                                        or_null(ctx, ctx_len), ctx_len,
                                        pk) == 0;
}

bool mldsa65_verify_mu(const uint8_t *pk, size_t pk_len, const uint8_t *mu,
                       size_t mu_len, const uint8_t *sig, size_t sig_len)
{
  if (!pk_ok(pk, pk_len) || !sig_ok(sig, sig_len) || mu == NULL ||
      mu_len != MLDSA65_MU_BYTES)
  {
    return false;
  }
  return mldsa_verify_extmu(sig, mu, pk) == 0;
}

bool mldsa65_verify_internal_message(const uint8_t *pk, size_t pk_len,
                                     const uint8_t *msg, size_t msg_len,
                                     const uint8_t *sig, size_t sig_len)
{
  if (!pk_ok(pk, pk_len) || !sig_ok(sig, sig_len) || !buf_ok(msg, msg_len))
  {
    return false;
  }
  return mldsa_verify_internal(sig, or_null(msg, msg_len), msg_len, NULL, 0u, pk,
                               0) == 0;
}
