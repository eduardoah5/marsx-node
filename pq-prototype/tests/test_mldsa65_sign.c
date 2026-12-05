/*
 * Keygen and sign tests for libmldsa65_sign.
 *
 * NIST ML-DSA-65 keyGen: exact public and secret key match.
 * NIST ML-DSA-65 sigGen: exact signature match when the case is deterministic
 * (32 zero bytes of rnd) or when ACVP supplies rnd. Any other case is only
 * checked with a sign-then-verify roundtrip. Every exact signature is also
 * verified with libmldsa65_verify.
 */
#define _POSIX_C_SOURCE 200809L

#include "mldsa65_sign.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LINE_MAX_BYTES 65536u

typedef struct
{
  char kind[16];
  int tg;
  int tc;
  char iface[16];
  char prehash[16];
  int extmu;
  int deterministic;
  char hashalg[32];
  uint8_t *msg;
  size_t msg_len;
  uint8_t *ctx;
  size_t ctx_len;
  uint8_t *sig;
  size_t sig_len;
  uint8_t *mu;
  size_t mu_len;
  uint8_t *ph;
  size_t ph_len;
  uint8_t *sk;
  size_t sk_len;
  uint8_t *pk;
  size_t pk_len;
  uint8_t *seed;
  size_t seed_len;
  uint8_t *rnd;
  size_t rnd_len;
  int saw_msg;
  int saw_ctx;
  int saw_mu;
} Case;

static void die(const char *msg)
{
  fprintf(stderr, "error: %s\n", msg);
  exit(2);
}

static void *xmalloc(size_t n)
{
  void *p = malloc(n == 0u ? 1u : n);
  if (p == NULL)
  {
    die("out of memory");
  }
  return p;
}

static int hex_nibble(char c)
{
  if (c >= '0' && c <= '9')
  {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f')
  {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'F')
  {
    return c - 'A' + 10;
  }
  return -1;
}

static uint8_t *decode_hex(const char *hex, size_t *out_len)
{
  size_t n = strlen(hex);
  size_t i;
  uint8_t *out;
  if ((n % 2u) != 0u)
  {
    die("odd-length hex field");
  }
  *out_len = n / 2u;
  out = xmalloc(*out_len);
  for (i = 0; i < *out_len; i++)
  {
    int hi = hex_nibble(hex[i * 2u]);
    int lo = hex_nibble(hex[i * 2u + 1u]);
    if (hi < 0 || lo < 0)
    {
      die("non-hex digit");
    }
    out[i] = (uint8_t)((hi << 4) | lo);
  }
  return out;
}

static int parse_int_token(const char *s, int *out)
{
  char *end = NULL;
  long v;
  errno = 0;
  v = strtol(s, &end, 10);
  if (errno != 0 || end == s || *end != '\0' || v < -1 || v > 1000000)
  {
    return -1;
  }
  *out = (int)v;
  return 0;
}

static void copy_token(char *dst, size_t dst_len, const char *src)
{
  if (strlen(src) >= dst_len)
  {
    die("token too long");
  }
  memcpy(dst, src, strlen(src) + 1u);
}

static void set_kv(Case *c, const char *key, const char *val)
{
  if (strcmp(key, "tg") == 0)
  {
    if (parse_int_token(val, &c->tg) != 0)
    {
      die("bad tg");
    }
  }
  else if (strcmp(key, "tc") == 0)
  {
    if (parse_int_token(val, &c->tc) != 0)
    {
      die("bad tc");
    }
  }
  else if (strcmp(key, "extmu") == 0)
  {
    if (strcmp(val, "na") == 0)
    {
      c->extmu = -1;
    }
    else if (parse_int_token(val, &c->extmu) != 0 || (c->extmu != 0 && c->extmu != 1))
    {
      die("bad extmu");
    }
  }
  else if (strcmp(key, "deterministic") == 0)
  {
    if (parse_int_token(val, &c->deterministic) != 0 ||
        (c->deterministic != 0 && c->deterministic != 1))
    {
      die("bad deterministic");
    }
  }
  else if (strcmp(key, "iface") == 0)
  {
    copy_token(c->iface, sizeof(c->iface), val);
  }
  else if (strcmp(key, "prehash") == 0)
  {
    copy_token(c->prehash, sizeof(c->prehash), val);
  }
  else if (strcmp(key, "expect") == 0)
  {
    /* sigVer records are ignored by this binary. */
  }
  else
  {
    fprintf(stderr, "error: unknown header key %s\n", key);
    exit(2);
  }
}

static void set_field(Case *c, const char *key, const char *val)
{
  uint8_t *bin;
  size_t len = 0;
  if (strcmp(key, "hashAlg") == 0)
  {
    copy_token(c->hashalg, sizeof(c->hashalg), val);
    return;
  }
  bin = decode_hex(val, &len);
  if (strcmp(key, "pk") == 0)
  {
    c->pk = bin;
    c->pk_len = len;
  }
  else if (strcmp(key, "message") == 0)
  {
    c->msg = bin;
    c->msg_len = len;
    c->saw_msg = 1;
  }
  else if (strcmp(key, "context") == 0)
  {
    c->ctx = bin;
    c->ctx_len = len;
    c->saw_ctx = 1;
  }
  else if (strcmp(key, "signature") == 0)
  {
    c->sig = bin;
    c->sig_len = len;
  }
  else if (strcmp(key, "mu") == 0)
  {
    c->mu = bin;
    c->mu_len = len;
    c->saw_mu = 1;
  }
  else if (strcmp(key, "ph") == 0)
  {
    c->ph = bin;
    c->ph_len = len;
  }
  else if (strcmp(key, "sk") == 0)
  {
    c->sk = bin;
    c->sk_len = len;
  }
  else if (strcmp(key, "seed") == 0)
  {
    c->seed = bin;
    c->seed_len = len;
  }
  else if (strcmp(key, "rnd") == 0)
  {
    c->rnd = bin;
    c->rnd_len = len;
  }
  else
  {
    free(bin);
    fprintf(stderr, "error: unknown field %s\n", key);
    exit(2);
  }
}

static void case_init(Case *c)
{
  memset(c, 0, sizeof(*c));
  c->tg = -1;
  c->tc = -1;
  c->extmu = -1;
  c->deterministic = -1;
}

static void case_free(Case *c)
{
  if (c->sk != NULL)
  {
    memset(c->sk, 0, c->sk_len);
  }
  if (c->seed != NULL)
  {
    memset(c->seed, 0, c->seed_len);
  }
  if (c->rnd != NULL)
  {
    memset(c->rnd, 0, c->rnd_len);
  }
  free(c->msg);
  free(c->ctx);
  free(c->sig);
  free(c->mu);
  free(c->ph);
  free(c->sk);
  free(c->pk);
  free(c->seed);
  free(c->rnd);
}

static Case *load_vectors(const char *path, size_t *out_n)
{
  FILE *fp = fopen(path, "r");
  char *line;
  Case *cases = NULL;
  size_t n = 0;
  size_t cap = 0;
  Case cur;
  int in_case = 0;
  if (fp == NULL)
  {
    fprintf(stderr, "error: cannot open %s\n", path);
    exit(2);
  }
  line = xmalloc(LINE_MAX_BYTES);
  case_init(&cur);
  while (fgets(line, (int)LINE_MAX_BYTES, fp) != NULL)
  {
    size_t len = strlen(line);
    char *eq;
    if (len == LINE_MAX_BYTES - 1u && line[len - 1u] != '\n')
    {
      die("vector line exceeds buffer");
    }
    while (len > 0u && (line[len - 1u] == '\n' || line[len - 1u] == '\r'))
    {
      line[--len] = '\0';
    }
    if (len == 0u || line[0] == '#')
    {
      continue;
    }
    if (!in_case)
    {
      char *save = NULL;
      char *tok = strtok_r(line, " \t", &save);
      if (tok == NULL)
      {
        continue;
      }
      if (strcmp(tok, "SIGVER") == 0)
      {
        /* Skip sigVer records. Their bodies are consumed until end. */
        copy_token(cur.kind, sizeof(cur.kind), tok);
        in_case = 1;
        continue;
      }
      if (strcmp(tok, "SIGGEN") != 0 && strcmp(tok, "KEYGEN") != 0)
      {
        fprintf(stderr, "error: bad record start %s\n", tok);
        exit(2);
      }
      case_init(&cur);
      copy_token(cur.kind, sizeof(cur.kind), tok);
      while ((tok = strtok_r(NULL, " \t", &save)) != NULL)
      {
        char *v = strchr(tok, '=');
        if (v == NULL)
        {
          die("header token missing '='");
        }
        *v = '\0';
        set_kv(&cur, tok, v + 1);
      }
      in_case = 1;
      continue;
    }
    if (strcmp(line, "end") == 0)
    {
      if (strcmp(cur.kind, "SIGVER") != 0)
      {
        if (n == cap)
        {
          cap = cap == 0u ? 32u : cap * 2u;
          cases = realloc(cases, cap * sizeof(Case));
          if (cases == NULL)
          {
            die("out of memory");
          }
        }
        cases[n++] = cur;
      }
      else
      {
        case_free(&cur);
      }
      case_init(&cur);
      in_case = 0;
      continue;
    }
    eq = strchr(line, '=');
    if (eq == NULL)
    {
      die("field missing '='");
    }
    *eq = '\0';
    if (strcmp(cur.kind, "SIGVER") == 0)
    {
      continue;
    }
    set_field(&cur, line, eq + 1);
  }
  if (ferror(fp) || in_case)
  {
    die(in_case ? "truncated vector record" : "read error");
  }
  free(line);
  fclose(fp);
  *out_n = n;
  return cases;
}

static int hash_id(const char *name)
{
  if (strcmp(name, "SHA2-224") == 0)
  {
    return MLDSA65_PREHASH_SHA2_224;
  }
  if (strcmp(name, "SHA2-256") == 0)
  {
    return MLDSA65_PREHASH_SHA2_256;
  }
  if (strcmp(name, "SHA2-384") == 0)
  {
    return MLDSA65_PREHASH_SHA2_384;
  }
  if (strcmp(name, "SHA2-512") == 0)
  {
    return MLDSA65_PREHASH_SHA2_512;
  }
  if (strcmp(name, "SHA2-512/224") == 0)
  {
    return MLDSA65_PREHASH_SHA2_512_224;
  }
  if (strcmp(name, "SHA2-512/256") == 0)
  {
    return MLDSA65_PREHASH_SHA2_512_256;
  }
  if (strcmp(name, "SHA3-224") == 0)
  {
    return MLDSA65_PREHASH_SHA3_224;
  }
  if (strcmp(name, "SHA3-256") == 0)
  {
    return MLDSA65_PREHASH_SHA3_256;
  }
  if (strcmp(name, "SHA3-384") == 0)
  {
    return MLDSA65_PREHASH_SHA3_384;
  }
  if (strcmp(name, "SHA3-512") == 0)
  {
    return MLDSA65_PREHASH_SHA3_512;
  }
  if (strcmp(name, "SHAKE-128") == 0)
  {
    return MLDSA65_PREHASH_SHAKE_128;
  }
  if (strcmp(name, "SHAKE-256") == 0)
  {
    return MLDSA65_PREHASH_SHAKE_256;
  }
  fprintf(stderr, "error: unknown hashAlg %s\n", name);
  exit(2);
}

static bool sign_case(const Case *c, uint8_t *sig, int deterministic, const uint8_t *rnd)
{
  if (strcmp(c->iface, "external") == 0 && strcmp(c->prehash, "pure") == 0)
  {
    if (deterministic)
    {
      return mldsa65_sign_deterministic(sig, MLDSA65_SIGNATURE_BYTES, c->msg, c->msg_len,
                                        c->ctx, c->ctx_len, c->sk, c->sk_len);
    }
    return mldsa65_sign(sig, MLDSA65_SIGNATURE_BYTES, c->msg, c->msg_len, c->ctx,
                        c->ctx_len, rnd, MLDSA65_RND_BYTES, c->sk, c->sk_len);
  }
  if (strcmp(c->iface, "external") == 0 && strcmp(c->prehash, "preHash") == 0)
  {
    if (strcmp(c->hashalg, "SHAKE-256") == 0)
    {
      if (deterministic)
      {
        return mldsa65_sign_prehash_shake256_deterministic(
            sig, MLDSA65_SIGNATURE_BYTES, c->msg, c->msg_len, c->ctx, c->ctx_len, c->sk,
            c->sk_len);
      }
      return mldsa65_sign_prehash_shake256(sig, MLDSA65_SIGNATURE_BYTES, c->msg,
                                           c->msg_len, c->ctx, c->ctx_len, rnd,
                                           MLDSA65_RND_BYTES, c->sk, c->sk_len);
    }
    if (deterministic)
    {
      return mldsa65_sign_prehash_deterministic(sig, MLDSA65_SIGNATURE_BYTES, c->ph,
                                                c->ph_len, c->ctx, c->ctx_len, c->sk,
                                                c->sk_len, hash_id(c->hashalg));
    }
    return mldsa65_sign_prehash(sig, MLDSA65_SIGNATURE_BYTES, c->ph, c->ph_len, c->ctx,
                                c->ctx_len, rnd, MLDSA65_RND_BYTES, c->sk, c->sk_len,
                                hash_id(c->hashalg));
  }
  if (strcmp(c->iface, "internal") == 0 && c->extmu == 1)
  {
    if (deterministic)
    {
      return mldsa65_sign_mu_deterministic(sig, MLDSA65_SIGNATURE_BYTES, c->mu, c->mu_len,
                                           c->sk, c->sk_len);
    }
    return mldsa65_sign_mu(sig, MLDSA65_SIGNATURE_BYTES, c->mu, c->mu_len, rnd,
                           MLDSA65_RND_BYTES, c->sk, c->sk_len);
  }
  if (strcmp(c->iface, "internal") == 0 && c->extmu == 0)
  {
    if (deterministic)
    {
      return mldsa65_sign_internal_message_deterministic(
          sig, MLDSA65_SIGNATURE_BYTES, c->msg, c->msg_len, c->sk, c->sk_len);
    }
    return mldsa65_sign_internal_message(sig, MLDSA65_SIGNATURE_BYTES, c->msg, c->msg_len,
                                         rnd, MLDSA65_RND_BYTES, c->sk, c->sk_len);
  }
  fprintf(stderr, "error: unhandled sigGen tg=%d tc=%d\n", c->tg, c->tc);
  exit(2);
}

static bool verify_produced(const Case *c, const uint8_t *pk, const uint8_t *sig)
{
  if (strcmp(c->iface, "external") == 0 && strcmp(c->prehash, "pure") == 0)
  {
    return mldsa65_verify(pk, MLDSA65_PUBLICKEY_BYTES, c->msg, c->msg_len, sig,
                          MLDSA65_SIGNATURE_BYTES, c->ctx, c->ctx_len);
  }
  if (strcmp(c->iface, "external") == 0 && strcmp(c->prehash, "preHash") == 0)
  {
    if (strcmp(c->hashalg, "SHAKE-256") == 0)
    {
      return mldsa65_verify_prehash_shake256(pk, MLDSA65_PUBLICKEY_BYTES, c->msg,
                                             c->msg_len, sig, MLDSA65_SIGNATURE_BYTES,
                                             c->ctx, c->ctx_len);
    }
    return mldsa65_verify_prehash(pk, MLDSA65_PUBLICKEY_BYTES, c->ph, c->ph_len, sig,
                                  MLDSA65_SIGNATURE_BYTES, c->ctx, c->ctx_len,
                                  hash_id(c->hashalg));
  }
  if (strcmp(c->iface, "internal") == 0 && c->extmu == 1)
  {
    return mldsa65_verify_mu(pk, MLDSA65_PUBLICKEY_BYTES, c->mu, c->mu_len, sig,
                             MLDSA65_SIGNATURE_BYTES);
  }
  if (strcmp(c->iface, "internal") == 0 && c->extmu == 0)
  {
    return mldsa65_verify_internal_message(pk, MLDSA65_PUBLICKEY_BYTES, c->msg,
                                           c->msg_len, sig, MLDSA65_SIGNATURE_BYTES);
  }
  return false;
}

static int g_neg_ran = 0;
static int g_neg_fail = 0;
static int g_rt_ran = 0;
static int g_rt_fail = 0;

static void expect_true(const char *name, bool ok, int *ran, int *fail)
{
  (*ran)++;
  if (!ok)
  {
    fprintf(stderr, "FAIL: %s\n", name);
    (*fail)++;
  }
}

static void expect_false(const char *name, bool ok)
{
  g_neg_ran++;
  if (ok)
  {
    fprintf(stderr, "negative FAIL: %s (accepted)\n", name);
    g_neg_fail++;
  }
}

static int sig_is_zero(const uint8_t *sig)
{
  size_t i;
  for (i = 0; i < MLDSA65_SIGNATURE_BYTES; i++)
  {
    if (sig[i] != 0u)
    {
      return 0;
    }
  }
  return 1;
}

static void run_local(void)
{
  static const uint8_t seed[MLDSA65_SEED_BYTES] = {
      0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a,
      0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15,
      0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f};
  static const uint8_t rnd_a[MLDSA65_RND_BYTES] = {
      0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2a,
      0x2b, 0x2c, 0x2d, 0x2e, 0x2f, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35,
      0x36, 0x37, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f};
  static const uint8_t rnd_b[MLDSA65_RND_BYTES] = {
      0xa0, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa,
      0xab, 0xac, 0xad, 0xae, 0xaf, 0xb0, 0xb1, 0xb2, 0xb3, 0xb4, 0xb5,
      0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xbb, 0xbc, 0xbd, 0xbe, 0xbf};
  static const uint8_t msg[] = "marsx mldsa65 sign roundtrip";
  static const uint8_t ctx[] = "ctx-v1";
  static const uint8_t digest[32] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
                                     17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32};
  uint8_t pk[MLDSA65_PUBLICKEY_BYTES];
  uint8_t pk2[MLDSA65_PUBLICKEY_BYTES];
  uint8_t sk[MLDSA65_SECRETKEY_BYTES];
  uint8_t sk_saved[MLDSA65_SECRETKEY_BYTES];
  uint8_t bad_sk[MLDSA65_SECRETKEY_BYTES];
  uint8_t sig_h[MLDSA65_SIGNATURE_BYTES];
  uint8_t sig_d[MLDSA65_SIGNATURE_BYTES];
  uint8_t sig_b[MLDSA65_SIGNATURE_BYTES];
  uint8_t sig_ph[MLDSA65_SIGNATURE_BYTES];
  uint8_t sig_sh[MLDSA65_SIGNATURE_BYTES];
  uint8_t sig_mu[MLDSA65_SIGNATURE_BYTES];
  uint8_t sig_im[MLDSA65_SIGNATURE_BYTES];
  uint8_t mu[MLDSA65_MU_BYTES];
  uint8_t ctx256[256];
  uint8_t short_seed[31];
  size_t i;
  bool signed_bad;

  memset(ctx256, 0x61, sizeof(ctx256));
  memset(mu, 0x42, sizeof(mu));
  memset(short_seed, 0x11, sizeof(short_seed));

  expect_true("local keygen",
              mldsa65_keypair(pk, sizeof(pk), sk, sizeof(sk), seed, sizeof(seed)),
              &g_rt_ran, &g_rt_fail);
  expect_true("pk_from_sk matches keygen",
              mldsa65_pk_from_sk(pk2, sizeof(pk2), sk, sizeof(sk)) &&
                  memcmp(pk, pk2, sizeof(pk)) == 0,
              &g_rt_ran, &g_rt_fail);
  memcpy(sk_saved, sk, sizeof(sk));

  expect_true(
      "hedged sign",
      mldsa65_sign(sig_h, sizeof(sig_h), msg, sizeof(msg) - 1u, ctx, sizeof(ctx), rnd_a,
                   sizeof(rnd_a), sk, sizeof(sk)),
      &g_rt_ran, &g_rt_fail);
  expect_true("secret key unchanged by sign", memcmp(sk, sk_saved, sizeof(sk)) == 0,
              &g_rt_ran, &g_rt_fail);
  expect_true("hedged verify",
              mldsa65_verify(pk, sizeof(pk), msg, sizeof(msg) - 1u, sig_h, sizeof(sig_h),
                             ctx, sizeof(ctx)),
              &g_rt_ran, &g_rt_fail);
  expect_true("deterministic sign",
              mldsa65_sign_deterministic(sig_d, sizeof(sig_d), msg, sizeof(msg) - 1u, ctx,
                                         sizeof(ctx), sk, sizeof(sk)),
              &g_rt_ran, &g_rt_fail);
  expect_true("deterministic verify",
              mldsa65_verify(pk, sizeof(pk), msg, sizeof(msg) - 1u, sig_d, sizeof(sig_d),
                             ctx, sizeof(ctx)),
              &g_rt_ran, &g_rt_fail);
  expect_true("hedged and deterministic signatures differ",
              memcmp(sig_h, sig_d, sizeof(sig_h)) != 0, &g_rt_ran, &g_rt_fail);
  expect_true(
      "second rnd differs",
      mldsa65_sign(sig_b, sizeof(sig_b), msg, sizeof(msg) - 1u, ctx, sizeof(ctx), rnd_b,
                   sizeof(rnd_b), sk, sizeof(sk)) &&
          memcmp(sig_h, sig_b, sizeof(sig_h)) != 0 &&
          mldsa65_verify(pk, sizeof(pk), msg, sizeof(msg) - 1u, sig_b, sizeof(sig_b), ctx,
                         sizeof(ctx)),
      &g_rt_ran, &g_rt_fail);
  expect_true("empty message and context",
              mldsa65_sign_deterministic(sig_d, sizeof(sig_d), NULL, 0u, NULL, 0u, sk,
                                         sizeof(sk)) &&
                  mldsa65_verify(pk, sizeof(pk), NULL, 0u, sig_d, sizeof(sig_d), NULL, 0u),
              &g_rt_ran, &g_rt_fail);
  expect_true("HashML-DSA SHA2-256",
              mldsa65_sign_prehash(sig_ph, sizeof(sig_ph), digest, sizeof(digest), ctx,
                                   sizeof(ctx), rnd_a, sizeof(rnd_a), sk, sizeof(sk),
                                   MLDSA65_PREHASH_SHA2_256) &&
                  mldsa65_verify_prehash(pk, sizeof(pk), digest, sizeof(digest), sig_ph,
                                         sizeof(sig_ph), ctx, sizeof(ctx),
                                         MLDSA65_PREHASH_SHA2_256),
              &g_rt_ran, &g_rt_fail);
  expect_true("HashML-DSA SHAKE-256",
              mldsa65_sign_prehash_shake256(sig_sh, sizeof(sig_sh), msg, sizeof(msg) - 1u,
                                            ctx, sizeof(ctx), rnd_a, sizeof(rnd_a), sk,
                                            sizeof(sk)) &&
                  mldsa65_verify_prehash_shake256(pk, sizeof(pk), msg, sizeof(msg) - 1u,
                                                  sig_sh, sizeof(sig_sh), ctx, sizeof(ctx)),
              &g_rt_ran, &g_rt_fail);
  expect_true("internal mu roundtrip",
              mldsa65_sign_mu(sig_mu, sizeof(sig_mu), mu, sizeof(mu), rnd_a, sizeof(rnd_a),
                              sk, sizeof(sk)) &&
                  mldsa65_verify_mu(pk, sizeof(pk), mu, sizeof(mu), sig_mu, sizeof(sig_mu)),
              &g_rt_ran, &g_rt_fail);
  expect_true(
      "internal message roundtrip",
      mldsa65_sign_internal_message(sig_im, sizeof(sig_im), msg, sizeof(msg) - 1u, rnd_a,
                                    sizeof(rnd_a), sk, sizeof(sk)) &&
          mldsa65_verify_internal_message(pk, sizeof(pk), msg, sizeof(msg) - 1u, sig_im,
                                          sizeof(sig_im)),
      &g_rt_ran, &g_rt_fail);

  expect_false("seed length 0",
               mldsa65_keypair(pk, sizeof(pk), sk, sizeof(sk), seed, 0u));
  expect_false("seed length 31",
               mldsa65_keypair(pk, sizeof(pk), sk, sizeof(sk), short_seed, sizeof(short_seed)));
  expect_false("seed length 33",
               mldsa65_keypair(pk, sizeof(pk), sk, sizeof(sk), seed, 33u));
  expect_false("NULL seed", mldsa65_keypair(pk, sizeof(pk), sk, sizeof(sk), NULL, 32u));
  expect_false("secret key length 4031",
               mldsa65_sign(sig_h, sizeof(sig_h), msg, sizeof(msg) - 1u, ctx, sizeof(ctx),
                            rnd_a, sizeof(rnd_a), sk, sizeof(sk) - 1u));
  expect_false("NULL secret key",
               mldsa65_sign(sig_h, sizeof(sig_h), msg, sizeof(msg) - 1u, ctx, sizeof(ctx),
                            rnd_a, sizeof(rnd_a), NULL, sizeof(sk)));
  expect_false("rnd length 0",
               mldsa65_sign(sig_h, sizeof(sig_h), msg, sizeof(msg) - 1u, ctx, sizeof(ctx),
                            rnd_a, 0u, sk, sizeof(sk)));
  expect_false("rnd length 31",
               mldsa65_sign(sig_h, sizeof(sig_h), msg, sizeof(msg) - 1u, ctx, sizeof(ctx),
                            rnd_a, 31u, sk, sizeof(sk)));
  expect_false("NULL rnd",
               mldsa65_sign(sig_h, sizeof(sig_h), msg, sizeof(msg) - 1u, ctx, sizeof(ctx),
                            NULL, sizeof(rnd_a), sk, sizeof(sk)));
  expect_false("signature length 3308",
               mldsa65_sign(sig_h, sizeof(sig_h) - 1u, msg, sizeof(msg) - 1u, ctx,
                            sizeof(ctx), rnd_a, sizeof(rnd_a), sk, sizeof(sk)));
  expect_false("NULL signature",
               mldsa65_sign(NULL, sizeof(sig_h), msg, sizeof(msg) - 1u, ctx, sizeof(ctx),
                            rnd_a, sizeof(rnd_a), sk, sizeof(sk)));
  expect_false("NULL message with nonzero length",
               mldsa65_sign(sig_h, sizeof(sig_h), NULL, 1u, ctx, sizeof(ctx), rnd_a,
                            sizeof(rnd_a), sk, sizeof(sk)));
  expect_false("context length 256",
               mldsa65_sign(sig_h, sizeof(sig_h), msg, sizeof(msg) - 1u, ctx256,
                            sizeof(ctx256), rnd_a, sizeof(rnd_a), sk, sizeof(sk)));
  memset(sig_h, 0x5a, sizeof(sig_h));
  expect_false("context length 256 wipes signature",
               mldsa65_sign(sig_h, sizeof(sig_h), msg, sizeof(msg) - 1u, ctx256,
                            sizeof(ctx256), rnd_a, sizeof(rnd_a), sk, sizeof(sk)));
  expect_true("signature buffer zero after rejected sign", sig_is_zero(sig_h), &g_neg_ran,
              &g_neg_fail);
  expect_false("bad prehash id",
               mldsa65_sign_prehash(sig_ph, sizeof(sig_ph), digest, sizeof(digest), ctx,
                                    sizeof(ctx), rnd_a, sizeof(rnd_a), sk, sizeof(sk), 0));
  expect_false("digest length 0",
               mldsa65_sign_prehash(sig_ph, sizeof(sig_ph), digest, 0u, ctx, sizeof(ctx),
                                    rnd_a, sizeof(rnd_a), sk, sizeof(sk),
                                    MLDSA65_PREHASH_SHA2_256));

  /* Byte 128 is the first byte of s1 (after rho || K || tr). The last
   * bytes of t0 can contain unused packing bits, so flipping those does
   * not change the signature. */
  memcpy(bad_sk, sk, sizeof(sk));
  bad_sk[128] = (uint8_t)(bad_sk[128] ^ 0x01u);
  signed_bad = mldsa65_sign(sig_b, sizeof(sig_b), msg, sizeof(msg) - 1u, ctx, sizeof(ctx),
                            rnd_a, sizeof(rnd_a), bad_sk, sizeof(bad_sk));
  if (!signed_bad)
  {
    expect_false("corrupted s1 rejected", false);
  }
  else
  {
    expect_false("corrupted s1 does not verify",
                 mldsa65_verify(pk, sizeof(pk), msg, sizeof(msg) - 1u, sig_b, sizeof(sig_b),
                                ctx, sizeof(ctx)));
  }

  for (i = 0; i < sizeof(sk); i++)
  {
    sk[i] = 0;
    sk_saved[i] = 0;
    bad_sk[i] = 0;
  }
}

int main(int argc, char **argv)
{
  const char *path = argc > 1 ? argv[1] : "testdata/mldsa65_acvp.vec";
  size_t n = 0;
  size_t i;
  Case *cases = load_vectors(path, &n);
  int key_n = 0, key_ok = 0;
  int det_n = 0, det_ok = 0;
  int rnd_n = 0, rnd_ok = 0;
  int other_n = 0, other_ok = 0;
  int rt_n = 0, rt_ok = 0;
  int failed = 0;
  uint8_t sig[MLDSA65_SIGNATURE_BYTES];
  uint8_t pk[MLDSA65_PUBLICKEY_BYTES];
  uint8_t fallback_rnd[MLDSA65_RND_BYTES];

  memset(fallback_rnd, 0x7e, sizeof(fallback_rnd));

  for (i = 0; i < n; i++)
  {
    Case *c = &cases[i];
    if (strcmp(c->kind, "KEYGEN") == 0)
    {
      uint8_t got_pk[MLDSA65_PUBLICKEY_BYTES];
      uint8_t got_sk[MLDSA65_SECRETKEY_BYTES];
      key_n++;
      if (c->seed_len != MLDSA65_SEED_BYTES || c->pk_len != MLDSA65_PUBLICKEY_BYTES ||
          c->sk_len != MLDSA65_SECRETKEY_BYTES)
      {
        die("keyGen record has unexpected sizes");
      }
      if (mldsa65_keypair(got_pk, sizeof(got_pk), got_sk, sizeof(got_sk), c->seed,
                          c->seed_len) &&
          memcmp(got_pk, c->pk, sizeof(got_pk)) == 0 &&
          memcmp(got_sk, c->sk, sizeof(got_sk)) == 0)
      {
        key_ok++;
      }
      else
      {
        fprintf(stderr, "keyGen MISMATCH tg=%d tc=%d\n", c->tg, c->tc);
        failed = 1;
      }
      memset(got_sk, 0, sizeof(got_sk));
    }
    else if (strcmp(c->kind, "SIGGEN") == 0)
    {
      int exact = 0;
      int deterministic = c->deterministic == 1;
      const uint8_t *rnd = NULL;
      bool produced = false;
      if (c->sk == NULL || c->sk_len != MLDSA65_SECRETKEY_BYTES || c->sig == NULL ||
          c->sig_len != MLDSA65_SIGNATURE_BYTES)
      {
        die("sigGen record missing sk or signature");
      }
      if (deterministic)
      {
        det_n++;
        exact = 1;
      }
      else if (c->rnd != NULL && c->rnd_len == MLDSA65_RND_BYTES)
      {
        rnd_n++;
        rnd = c->rnd;
        exact = 1;
      }
      else
      {
        other_n++;
        rnd = fallback_rnd;
        exact = 0;
      }
      produced = sign_case(c, sig, deterministic, rnd);
      if (!produced)
      {
        fprintf(stderr, "sigGen sign failed tg=%d tc=%d\n", c->tg, c->tc);
        failed = 1;
        continue;
      }
      if (exact)
      {
        if (memcmp(sig, c->sig, sizeof(sig)) == 0)
        {
          if (deterministic)
          {
            det_ok++;
          }
          else
          {
            rnd_ok++;
          }
        }
        else
        {
          fprintf(stderr, "sigGen MISMATCH tg=%d tc=%d deterministic=%d\n", c->tg, c->tc,
                  deterministic);
          failed = 1;
          memset(sig, 0, sizeof(sig));
          continue;
        }
      }
      if (!mldsa65_pk_from_sk(pk, sizeof(pk), c->sk, c->sk_len))
      {
        fprintf(stderr, "sigGen pk_from_sk failed tg=%d tc=%d\n", c->tg, c->tc);
        failed = 1;
        memset(sig, 0, sizeof(sig));
        continue;
      }
      rt_n++;
      if (verify_produced(c, pk, sig))
      {
        rt_ok++;
        if (!exact)
        {
          other_ok++;
        }
      }
      else
      {
        fprintf(stderr, "sigGen verify-roundtrip failed tg=%d tc=%d\n", c->tg, c->tc);
        failed = 1;
      }
      memset(sig, 0, sizeof(sig));
    }
    else
    {
      die("unexpected record kind");
    }
  }

  run_local();

  printf("NIST ML-DSA-65 keyGen: %d/%d pk/sk exact\n", key_ok, key_n);
  printf("NIST ML-DSA-65 sigGen deterministic exact: %d/%d\n", det_ok, det_n);
  printf("NIST ML-DSA-65 sigGen rnd exact: %d/%d\n", rnd_ok, rnd_n);
  printf("NIST ML-DSA-65 sigGen other (roundtrip only): %d/%d\n", other_ok, other_n);
  printf("NIST sigGen verify-roundtrip via libmldsa65_verify: %d/%d\n", rt_ok, rt_n);
  printf("Local sign-then-verify roundtrips: %d/%d\n", g_rt_ran - g_rt_fail, g_rt_ran);
  printf("Negative sign tests: %d/%d rejected as expected\n", g_neg_ran - g_neg_fail,
         g_neg_ran);

  if (key_ok != key_n || det_ok != det_n || rnd_ok != rnd_n || other_ok != other_n ||
      rt_ok != rt_n || g_rt_fail != 0 || g_neg_fail != 0)
  {
    failed = 1;
  }
  printf("RESULT: %s\n", failed ? "FAIL" : "PASS");

  for (i = 0; i < n; i++)
  {
    case_free(&cases[i]);
  }
  free(cases);
  return failed ? 1 : 0;
}
