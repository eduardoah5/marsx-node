#define _POSIX_C_SOURCE 200809L

/*
 * Runs every trimmed NIST ACVP ML-DSA-65 sigVer vector, then sigGen and
 * keyGen cross-checks, then local negative tests.
 *
 * Vector file format (one record per case, '#' comments ignored):
 *
 *   SIGVER tg=3 tc=31 expect=0 iface=external prehash=pure extmu=na
 *   pk=HEX
 *   message=HEX
 *   context=HEX
 *   signature=HEX
 *   hashAlg=NAME
 *   ph=HEX
 *   end
 *
 * SIGGEN records have the same body plus sk= and deterministic=.
 * KEYGEN records carry seed=, pk=, and sk=.
 */
#include "mldsa65_verify.h"
#include "mldsa65_test_keys.h"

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
  int expect;
  char iface[16];
  char prehash[16];
  int extmu;
  int deterministic;
  char hashalg[32];
  uint8_t *pk;
  size_t pk_len;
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
  uint8_t *seed;
  size_t seed_len;
  uint8_t *rnd;
  size_t rnd_len;
  int saw_msg;
  int saw_ctx;
  int saw_mu;
  int saw_ph;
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
  else if (strcmp(key, "expect") == 0)
  {
    if (parse_int_token(val, &c->expect) != 0 || (c->expect != 0 && c->expect != 1))
    {
      die("bad expect");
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
    if (strlen(val) >= sizeof(c->iface))
    {
      die("iface too long");
    }
    memcpy(c->iface, val, strlen(val) + 1u);
  }
  else if (strcmp(key, "prehash") == 0)
  {
    if (strlen(val) >= sizeof(c->prehash))
    {
      die("prehash too long");
    }
    memcpy(c->prehash, val, strlen(val) + 1u);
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
    if (strlen(val) >= sizeof(c->hashalg))
    {
      die("hashAlg too long");
    }
    memcpy(c->hashalg, val, strlen(val) + 1u);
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
    c->saw_ph = 1;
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
  c->expect = -1;
  c->extmu = -1;
  c->deterministic = -1;
}

static void case_free(Case *c)
{
  free(c->pk);
  free(c->msg);
  free(c->ctx);
  free(c->sig);
  free(c->mu);
  free(c->ph);
  free(c->sk);
  free(c->seed);
  free(c->rnd);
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

static bool verify_case(const Case *c, const uint8_t *pk)
{
  if (strcmp(c->iface, "external") == 0 && strcmp(c->prehash, "pure") == 0)
  {
    return mldsa65_verify(pk, c->pk_len, c->msg, c->msg_len, c->sig, c->sig_len,
                          c->ctx, c->ctx_len);
  }
  if (strcmp(c->iface, "external") == 0 && strcmp(c->prehash, "preHash") == 0)
  {
    if (strcmp(c->hashalg, "SHAKE-256") == 0)
    {
      return mldsa65_verify_prehash_shake256(pk, c->pk_len, c->msg, c->msg_len,
                                             c->sig, c->sig_len, c->ctx,
                                             c->ctx_len);
    }
    return mldsa65_verify_prehash(pk, c->pk_len, c->ph, c->ph_len, c->sig,
                                  c->sig_len, c->ctx, c->ctx_len,
                                  hash_id(c->hashalg));
  }
  if (strcmp(c->iface, "internal") == 0 && c->extmu == 1)
  {
    return mldsa65_verify_mu(pk, c->pk_len, c->mu, c->mu_len, c->sig, c->sig_len);
  }
  if (strcmp(c->iface, "internal") == 0 && c->extmu == 0)
  {
    return mldsa65_verify_internal_message(pk, c->pk_len, c->msg, c->msg_len, c->sig,
                                           c->sig_len);
  }
  fprintf(stderr, "error: unhandled case tg=%d tc=%d iface=%s prehash=%s extmu=%d\n",
          c->tg, c->tc, c->iface, c->prehash, c->extmu);
  exit(2);
}

static void require_lens(const Case *c, int is_sig)
{
  if (c->pk == NULL || c->pk_len != MLDSA65_PUBLICKEY_BYTES)
  {
    fprintf(stderr, "error: tg=%d tc=%d public key is not %u bytes\n", c->tg, c->tc,
            (unsigned)MLDSA65_PUBLICKEY_BYTES);
    exit(2);
  }
  if (is_sig && (c->sig == NULL || c->sig_len != MLDSA65_SIGNATURE_BYTES))
  {
    fprintf(stderr, "error: tg=%d tc=%d signature is not %u bytes\n", c->tg, c->tc,
            (unsigned)MLDSA65_SIGNATURE_BYTES);
    exit(2);
  }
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
      if (strcmp(tok, "SIGVER") != 0 && strcmp(tok, "SIGGEN") != 0 &&
          strcmp(tok, "KEYGEN") != 0)
      {
        fprintf(stderr, "error: bad record start %s\n", tok);
        exit(2);
      }
      case_init(&cur);
      if (strlen(tok) >= sizeof(cur.kind))
      {
        die("kind too long");
      }
      memcpy(cur.kind, tok, strlen(tok) + 1u);
      while ((tok = strtok_r(NULL, " \t", &save)) != NULL)
      {
        char *k = tok;
        char *v = strchr(tok, '=');
        if (v == NULL)
        {
          die("header token missing '='");
        }
        *v = '\0';
        v++;
        set_kv(&cur, k, v);
      }
      in_case = 1;
      continue;
    }
    if (strcmp(line, "end") == 0)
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
    set_field(&cur, line, eq + 1);
  }
  if (ferror(fp))
  {
    die("read error");
  }
  if (in_case)
  {
    die("truncated vector record");
  }
  free(line);
  fclose(fp);
  *out_n = n;
  return cases;
}

static int g_neg_ran = 0;
static int g_neg_fail = 0;

static void expect_reject(const char *name, bool accepted)
{
  g_neg_ran++;
  if (accepted)
  {
    fprintf(stderr, "negative FAIL: %s (verifier accepted)\n", name);
    g_neg_fail++;
  }
}

static uint8_t *clone_buf(const uint8_t *p, size_t n)
{
  uint8_t *o = xmalloc(n);
  if (n > 0u)
  {
    memcpy(o, p, n);
  }
  return o;
}

static void run_negative(const Case *base, const Case *other_pk)
{
  uint8_t *sig;
  uint8_t *pk;
  uint8_t *ctx256;
  uint8_t zeros_sig[MLDSA65_SIGNATURE_BYTES];
  uint8_t zeros_pk[MLDSA65_PUBLICKEY_BYTES];
  uint8_t long_pk[MLDSA65_PUBLICKEY_BYTES + 1u];
  uint8_t long_sig[MLDSA65_SIGNATURE_BYTES + 1u];

  sig = clone_buf(base->sig, base->sig_len);
  pk = clone_buf(base->pk, base->pk_len);
  ctx256 = xmalloc(256u);
  memset(ctx256, 0x61, 256u);
  memset(zeros_sig, 0, sizeof(zeros_sig));
  memset(zeros_pk, 0, sizeof(zeros_pk));
  memset(long_pk, 0x11, sizeof(long_pk));
  memset(long_sig, 0x22, sizeof(long_sig));
  memcpy(long_pk, base->pk, base->pk_len);
  memcpy(long_sig, base->sig, base->sig_len);

  expect_reject("pk length 0",
                mldsa65_verify(base->pk, 0u, base->msg, base->msg_len, base->sig,
                               base->sig_len, base->ctx, base->ctx_len));
  expect_reject("pk length 1951",
                mldsa65_verify(base->pk, MLDSA65_PUBLICKEY_BYTES - 1u, base->msg,
                               base->msg_len, base->sig, base->sig_len, base->ctx,
                               base->ctx_len));
  expect_reject("pk length 1953",
                mldsa65_verify(long_pk, MLDSA65_PUBLICKEY_BYTES + 1u, base->msg,
                               base->msg_len, base->sig, base->sig_len, base->ctx,
                               base->ctx_len));
  expect_reject("sig length 0",
                mldsa65_verify(base->pk, base->pk_len, base->msg, base->msg_len,
                               base->sig, 0u, base->ctx, base->ctx_len));
  expect_reject("sig length 3308",
                mldsa65_verify(base->pk, base->pk_len, base->msg, base->msg_len,
                               base->sig, MLDSA65_SIGNATURE_BYTES - 1u, base->ctx,
                               base->ctx_len));
  expect_reject("sig length 3310",
                mldsa65_verify(base->pk, base->pk_len, base->msg, base->msg_len,
                               long_sig, MLDSA65_SIGNATURE_BYTES + 1u, base->ctx,
                               base->ctx_len));
  expect_reject("NULL pk",
                mldsa65_verify(NULL, base->pk_len, base->msg, base->msg_len, base->sig,
                               base->sig_len, base->ctx, base->ctx_len));
  expect_reject("NULL sig",
                mldsa65_verify(base->pk, base->pk_len, base->msg, base->msg_len, NULL,
                               base->sig_len, base->ctx, base->ctx_len));
  expect_reject("NULL message with nonzero length",
                mldsa65_verify(base->pk, base->pk_len, NULL, 1u, base->sig,
                               base->sig_len, base->ctx, base->ctx_len));
  expect_reject("NULL context with nonzero length",
                mldsa65_verify(base->pk, base->pk_len, base->msg, base->msg_len,
                               base->sig, base->sig_len, NULL, 1u));
  expect_reject("context length 256",
                mldsa65_verify(base->pk, base->pk_len, base->msg, base->msg_len,
                               base->sig, base->sig_len, ctx256, 256u));

  sig[0] = (uint8_t)(sig[0] ^ 0x01u);
  expect_reject("flipped bit in signature",
                mldsa65_verify(base->pk, base->pk_len, base->msg, base->msg_len, sig,
                               base->sig_len, base->ctx, base->ctx_len));
  sig[0] = (uint8_t)(sig[0] ^ 0x01u);
  sig[base->sig_len - 1u] = (uint8_t)(sig[base->sig_len - 1u] ^ 0x80u);
  expect_reject("flipped bit at end of signature",
                mldsa65_verify(base->pk, base->pk_len, base->msg, base->msg_len, sig,
                               base->sig_len, base->ctx, base->ctx_len));

  pk[0] = (uint8_t)(pk[0] ^ 0x01u);
  expect_reject("flipped bit in public key",
                mldsa65_verify(pk, base->pk_len, base->msg, base->msg_len, base->sig,
                               base->sig_len, base->ctx, base->ctx_len));

  if (other_pk == NULL || memcmp(other_pk->pk, base->pk, base->pk_len) == 0)
  {
    die("need a different public key for the wrong-pk test");
  }
  expect_reject("wrong public key",
                mldsa65_verify(other_pk->pk, other_pk->pk_len, base->msg, base->msg_len,
                               base->sig, base->sig_len, base->ctx, base->ctx_len));

  if (base->msg_len == 0u)
  {
    die("base vector message is empty; cannot test empty-message rejection");
  }
  expect_reject("empty message",
                mldsa65_verify(base->pk, base->pk_len, NULL, 0u, base->sig,
                               base->sig_len, base->ctx, base->ctx_len));
  expect_reject("all-zero signature",
                mldsa65_verify(base->pk, base->pk_len, base->msg, base->msg_len,
                               zeros_sig, sizeof(zeros_sig), base->ctx, base->ctx_len));
  expect_reject("all-zero public key",
                mldsa65_verify(zeros_pk, sizeof(zeros_pk), base->msg, base->msg_len,
                               base->sig, base->sig_len, base->ctx, base->ctx_len));
  if (base->ctx_len == 0u)
  {
    die("base vector context is empty; cannot test empty-context rejection");
  }
  expect_reject("empty context",
                mldsa65_verify(base->pk, base->pk_len, base->msg, base->msg_len,
                               base->sig, base->sig_len, NULL, 0u));

  /* A flipped message bit must also fail. Included with the flipped-bit set. */
  if (base->msg_len > 0u)
  {
    uint8_t *msg = clone_buf(base->msg, base->msg_len);
    msg[0] = (uint8_t)(msg[0] ^ 0x01u);
    expect_reject("flipped bit in message",
                  mldsa65_verify(base->pk, base->pk_len, msg, base->msg_len, base->sig,
                                 base->sig_len, base->ctx, base->ctx_len));
    free(msg);
  }

  free(sig);
  free(pk);
  free(ctx256);
}

static const char *bucket_name(const Case *c)
{
  if (strcmp(c->iface, "external") == 0 && strcmp(c->prehash, "pure") == 0)
  {
    return "external pure";
  }
  if (strcmp(c->iface, "external") == 0 && strcmp(c->prehash, "preHash") == 0)
  {
    return "external preHash";
  }
  if (strcmp(c->iface, "internal") == 0 && c->extmu == 1)
  {
    return "internal externalMu";
  }
  if (strcmp(c->iface, "internal") == 0 && c->extmu == 0)
  {
    return "internal message";
  }
  return "other";
}

int main(int argc, char **argv)
{
  const char *path = argc > 1 ? argv[1] : "testdata/mldsa65_acvp.vec";
  size_t n = 0;
  size_t i;
  Case *cases = load_vectors(path, &n);
  int sigver_n = 0, sigver_ok = 0, sigver_exp_pass = 0, sigver_exp_fail = 0;
  int siggen_n = 0, siggen_ok = 0;
  int keygen_n = 0, keygen_ok = 0;
  int buckets_n[4] = {0, 0, 0, 0};
  int buckets_ok[4] = {0, 0, 0, 0};
  const char *bucket_labels[4] = {"external pure", "external preHash",
                                  "internal externalMu", "internal message"};
  const Case *base = NULL;
  const Case *other = NULL;
  int failed = 0;

  if (n == 0u)
  {
    die("no vectors loaded");
  }

  for (i = 0; i < n; i++)
  {
    Case *c = &cases[i];
    if (strcmp(c->kind, "SIGVER") == 0)
    {
      bool got;
      int b;
      const char *name;
      sigver_n++;
      require_lens(c, 1);
      if (c->expect != 0 && c->expect != 1)
      {
        die("sigVer record missing expect");
      }
      got = verify_case(c, c->pk);
      if (c->expect == 1)
      {
        sigver_exp_pass++;
      }
      else
      {
        sigver_exp_fail++;
      }
      name = bucket_name(c);
      for (b = 0; b < 4; b++)
      {
        if (strcmp(name, bucket_labels[b]) == 0)
        {
          buckets_n[b]++;
          if ((got ? 1 : 0) == c->expect)
          {
            buckets_ok[b]++;
          }
        }
      }
      if ((got ? 1 : 0) == c->expect)
      {
        sigver_ok++;
      }
      else
      {
        fprintf(stderr,
                "sigVer MISMATCH tg=%d tc=%d (%s): expected %s, verifier returned %s\n",
                c->tg, c->tc, name, c->expect ? "pass" : "fail",
                got ? "pass" : "fail");
        failed = 1;
      }
      if (base == NULL && c->expect == 1 && strcmp(c->iface, "external") == 0 &&
          strcmp(c->prehash, "pure") == 0 && c->msg_len > 0u && c->ctx_len > 0u)
      {
        base = c;
      }
    }
    else if (strcmp(c->kind, "SIGGEN") == 0)
    {
      uint8_t pk[MLDSA65_TEST_PUBLICKEY_BYTES];
      bool got;
      siggen_n++;
      if (c->sk == NULL || c->sk_len != MLDSA65_TEST_SECRETKEY_BYTES || c->sig == NULL)
      {
        die("sigGen record missing sk or signature");
      }
      if (!mldsa65_test_pk_from_sk(pk, c->sk))
      {
        fprintf(stderr, "sigGen pk_from_sk failed tg=%d tc=%d\n", c->tg, c->tc);
        failed = 1;
        continue;
      }
      /* The prompt has no public key. Install the derived one for the checker. */
      c->pk = clone_buf(pk, sizeof(pk));
      c->pk_len = sizeof(pk);
      require_lens(c, 1);
      got = verify_case(c, c->pk);
      if (got)
      {
        siggen_ok++;
      }
      else
      {
        fprintf(stderr, "sigGen REJECT tg=%d tc=%d (%s deterministic=%d)\n", c->tg,
                c->tc, bucket_name(c), c->deterministic);
        failed = 1;
      }
    }
    else if (strcmp(c->kind, "KEYGEN") == 0)
    {
      uint8_t pk[MLDSA65_TEST_PUBLICKEY_BYTES];
      uint8_t sk[MLDSA65_TEST_SECRETKEY_BYTES];
      keygen_n++;
      if (c->seed == NULL || c->seed_len != MLDSA65_TEST_SEED_BYTES ||
          c->pk_len != MLDSA65_TEST_PUBLICKEY_BYTES ||
          c->sk_len != MLDSA65_TEST_SECRETKEY_BYTES)
      {
        die("keyGen record has unexpected sizes");
      }
      if (!mldsa65_test_keypair(pk, sk, c->seed) ||
          memcmp(pk, c->pk, sizeof(pk)) != 0 || memcmp(sk, c->sk, sizeof(sk)) != 0)
      {
        fprintf(stderr, "keyGen MISMATCH tg=%d tc=%d\n", c->tg, c->tc);
        failed = 1;
      }
      else
      {
        keygen_ok++;
      }
    }
    else
    {
      die("unknown record kind");
    }
  }

  if (base == NULL)
  {
    die("no passing external-pure vector to base negative tests on");
  }
  for (i = 0; i < n; i++)
  {
    if (strcmp(cases[i].kind, "SIGVER") == 0 && cases[i].pk != NULL &&
        cases[i].pk_len == base->pk_len &&
        memcmp(cases[i].pk, base->pk, base->pk_len) != 0)
    {
      other = &cases[i];
      break;
    }
  }
  run_negative(base, other);

  printf("NIST ML-DSA-65 sigVer: %d/%d matched (expected pass %d, expected fail %d)\n",
         sigver_ok, sigver_n, sigver_exp_pass, sigver_exp_fail);
  for (i = 0; i < 4u; i++)
  {
    printf("  %s: %d/%d\n", bucket_labels[i], buckets_ok[i], buckets_n[i]);
  }
  printf("NIST ML-DSA-65 sigGen cross-check: %d/%d verified\n", siggen_ok, siggen_n);
  printf("NIST ML-DSA-65 keyGen cross-check: %d/%d matched\n", keygen_ok, keygen_n);
  printf("Negative tests: %d/%d rejected as expected\n", g_neg_ran - g_neg_fail,
         g_neg_ran);
  if (sigver_ok != sigver_n || siggen_ok != siggen_n || keygen_ok != keygen_n ||
      g_neg_fail != 0)
  {
    failed = 1;
  }
  if (failed)
  {
    printf("RESULT: FAIL\n");
  }
  else
  {
    printf("RESULT: PASS\n");
  }

  for (i = 0; i < n; i++)
  {
    case_free(&cases[i]);
  }
  free(cases);
  return failed ? 1 : 0;
}
