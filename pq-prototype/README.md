# ML-DSA-65 verifier and signer prototype

Standalone FIPS 204 ML-DSA-65 signature verification and signing. It is not
part of the node build and it does not change consensus, script validation,
policy, the wallet, ports, emission, or governance. `docs/whitepaper.md` is
unchanged. Nothing here is active on any network.

Two static libraries:

- `libmldsa65_verify.a` is verify-only. Key generation and signing are compiled
  out, and `make test` rejects the archive if those symbols appear.
- `libmldsa65_sign.a` is key generation and signing. Verification is compiled
  out of this archive. The sign tests link both libraries so a signature can
  be checked by the verifier.

## Library

[mldsa-native](https://github.com/pq-code-package/mldsa-native) **v2.1.0**,
commit `c9999d77599a9f0f0281ad745ad59a83f177b22c` (2026-11-26).

PQClean's ML-DSA code is the other obvious source, but PQClean was retired in
August 2026 and now points at mldsa-native. mldsa-native is the maintained
portable implementation (used by liboqs and AWS-LC), with C code checked by
CBMC and the assembly backends proved with HOL Light. This prototype vendors
only the portable C backend. The AArch64, x86_64, and RISC-V assembly trees
are not included, and the native-backend switches are left off. License:
Apache-2.0 OR ISC OR MIT (`third_party/mldsa-native/LICENSE`).

The verify archive exports five verify functions and nothing else. A test-only
translation unit, linked only into `test_mldsa65_verify`, still expands keys
so that binary can cross-check sigGen and keyGen without the sign library.

## Verify API

`include/mldsa65_verify.h`

```c
bool mldsa65_verify(const uint8_t *pk, size_t pk_len,
                    const uint8_t *msg, size_t msg_len,
                    const uint8_t *sig, size_t sig_len,
                    const uint8_t *ctx, size_t ctx_len);
```

This is FIPS 204 Algorithm 3, ML-DSA.Verify (external, pure). The call returns
false unless `pk_len` is 1,952, `sig_len` is 3,309, and `ctx_len` is at most
255. A wrong length is rejected before the library reads the buffers.

The header also exposes HashML-DSA.Verify and the ACVP internal interface
(`mldsa65_verify_prehash`, `mldsa65_verify_prehash_shake256`,
`mldsa65_verify_mu`, `mldsa65_verify_internal_message`). Those exist so the
official sigVer file can be run in full. They are still verify-only.

## Sign API

`include/mldsa65_sign.h`

```c
bool mldsa65_keypair(uint8_t *pk, size_t pk_len, uint8_t *sk, size_t sk_len,
                     const uint8_t *seed, size_t seed_len);

bool mldsa65_sign(uint8_t *sig, size_t sig_len, const uint8_t *msg,
                  size_t msg_len, const uint8_t *ctx, size_t ctx_len,
                  const uint8_t *rnd, size_t rnd_len, const uint8_t *sk,
                  size_t sk_len);

bool mldsa65_sign_deterministic(uint8_t *sig, size_t sig_len,
                                const uint8_t *msg, size_t msg_len,
                                const uint8_t *ctx, size_t ctx_len,
                                const uint8_t *sk, size_t sk_len);
```

`mldsa65_keypair` is FIPS 204 KeyGen_internal: a 32-byte seed expands to a
1,952-byte public key and a 4,032-byte secret key. `mldsa65_sign` is hedged
ML-DSA.Sign (Algorithm 2). This build draws no randomness; the caller passes a
32-byte `rnd`. `mldsa65_sign_deterministic` uses 32 zero bytes, which is the
FIPS 204 deterministic variant. HashML-DSA.Sign (digest and SHAKE-256) and the
ACVP internal interface are included the same way, each with a deterministic
twin.

The secret key and seed stay in caller-owned buffers. The library wipes its
own signing temporaries and the domain-separation prefix it builds. A failed
sign wipes a full-size signature buffer. It does not wipe the caller's secret
key on success. `mldsa65_pk_from_sk` checks a secret key and recomputes the
public key.

## NIST vectors

Official ACVP files from [usnistgov/ACVP-Server](https://github.com/usnistgov/ACVP-Server)
commit `c719d09ba78c58c8a2083f0967c23fafb2e088bc` (`RELEASE/v1.1.0.44`,
2026-12-01):

- `gen-val/json-files/ML-DSA-sigVer-FIPS204/`
- `gen-val/json-files/ML-DSA-sigGen-FIPS204/`
- `gen-val/json-files/ML-DSA-keyGen-FIPS204/`

`testdata/mldsa65_acvp.vec` keeps every ML-DSA-65 case from those files.
SHA-256 sums of the upstream JSON and of the trimmed file are in
`testdata/PROVENANCE.md`. Regenerate with `python3 scripts/prepare_vectors.py`.

HashML-DSA cases other than SHAKE-256 store a `ph` digest computed with
Python hashlib from the official message. That is the same split mldsa-native's
ACVP client uses: the digest is an input to `verify_pre_hash_internal`, and
SHAKE-256 is hashed inside the library.

## Node build

The node does not link these libraries unless CMake is configured with
`-DWITH_PQ_MLDSA=ON`. The option defaults off. With it off, no PQ source is
compiled. With it on, `marsxd` still does not link them: only `test_marsx`
does, through `src/pq/mldsa65.{h,cpp}`. The verify archive is checked for sign
and keygen symbols during that build (`scripts/check_verify_symbols.sh`).

```bash
cmake -S src/namecoin-core -B build -DWITH_PQ_MLDSA=ON
cmake --build build --target test_marsx
ctest --test-dir build -R pq_mldsa65_tests
```

## Build and test

From this directory:

```bash
make test
```

`make` builds `build/libmldsa65_verify.a`, `build/libmldsa65_sign.a`, and both
test binaries.
`make test-asan` rebuilds with AddressSanitizer and UndefinedBehaviorSanitizer.
If `cc` is clang and the compiler-rt sanitizer archive is not installed, run
`make test-asan CC=gcc`. Needs a C compiler, binutils (`nm`, `ar`), and
Python 3 only to regenerate vectors.

## Result against this vector pin

```
NIST ML-DSA-65 sigVer: 60/60 matched (expected pass 12, expected fail 48)
  external pure: 15/15
  external preHash: 15/15
  internal externalMu: 15/15
  internal message: 15/15
NIST ML-DSA-65 sigGen cross-check: 120/120 verified
NIST ML-DSA-65 keyGen cross-check: 25/25 matched
Negative tests: 20/20 rejected as expected

NIST ML-DSA-65 keyGen: 25/25 pk/sk exact
NIST ML-DSA-65 sigGen deterministic exact: 60/60
NIST ML-DSA-65 sigGen rnd exact: 60/60
NIST ML-DSA-65 sigGen other (roundtrip only): 0/0
NIST sigGen verify-roundtrip via libmldsa65_verify: 120/120
Local sign-then-verify roundtrips: 14/14
Negative sign tests: 18/18 rejected as expected
```

The 48 expected sigVer failures are NIST's invalid signatures, not harness
errors. The 20 verifier negative tests are local: wrong public-key and
signature lengths (0, 1951, 1953, 3308, 3310), NULL pointers, a 256-byte
context, flipped bits in the signature, public key, and message, a different
public key, an empty message, an all-zero signature, an all-zero public key,
and an empty context on a signature that was made with a context.

Every official sigGen case is either deterministic or carries `rnd`, so all
120 signatures are compared byte for byte and then checked with the verifier.
The signer negative tests cover short and NULL seeds, secret keys, rnd, and
signatures, a 256-byte context (the signature buffer is wiped), a bad pre-hash
id, and a secret key whose `s1` byte was flipped.

## Caveats

- Prototype only. Not a CMVP certificate, and not reviewed for consensus use.
- Portable C only. The upstream assembly backends are faster and are not in
  this tree.
- Verification rejects a context longer than 255 bytes, as FIPS 204 requires.
  There is no message-length cap.
- The libraries allocate working buffers on the stack (on the order of 40 KB
  for ML-DSA-65 verify, and more for signing).
- The portable C backend is written for secret-independent branches and
  memory access, and upstream checks that with valgrind. It assumes
  constant-time 32-bit multiplication, which some CPUs do not provide. A
  compiler can still spill secrets or turn a wipe into a dead store if it
  can see that the buffer is unused; the vendored wipe uses a compiler
  barrier. Stack contents are not a guaranteed erase. This is not a
  side-channel-hardened deployment, and the assembly backends (which upstream
  proves constant-time) are not in this tree.
- Hedged signing needs a fresh 32-byte `rnd` from the caller. The deterministic
  variant (all-zero `rnd`) is what FIPS 204 warns is easier to fault.
  Rejection sampling can take a variable number of attempts; that count is not
  treated as a secret, and the coefficients themselves are not branched on.
- `mldsa65_test_keypair` and `mldsa65_test_pk_from_sk` are test-only copies
  used by the verifier binary. They are not in `libmldsa65_verify.a`. The
  sign library has its own `mldsa65_keypair` and `mldsa65_pk_from_sk`.
