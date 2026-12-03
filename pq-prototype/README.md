# ML-DSA-65 verifier prototype

Standalone FIPS 204 ML-DSA-65 signature verifier. It is not part of the node
build and it does not change consensus, script validation, policy, the wallet,
ports, emission, or governance. `docs/whitepaper.md` is unchanged. Nothing
here is active on any network.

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

The public library exports five verify functions and nothing else. Key
generation and signing are compiled out of `libmldsa65_verify.a`. A second
translation unit, linked only into the test binary, turns key generation back
on so the NIST keyGen and sigGen files can be cross-checked.

## API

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

## Build and test

From this directory:

```bash
make test
```

`make` builds `build/libmldsa65_verify.a` and `build/test_mldsa65_verify`.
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
```

The 48 expected sigVer failures are NIST's invalid signatures, not harness
errors. The 20 negative tests are local: wrong public-key and signature
lengths (0, 1951, 1953, 3308, 3310), NULL pointers, a 256-byte context, flipped
bits in the signature, public key, and message, a different public key, an
empty message, an all-zero signature, an all-zero public key, and an empty
context on a signature that was made with a context.

## Caveats

- Prototype only. Not a CMVP certificate, and not reviewed for consensus use.
- Portable C only. The upstream assembly backends are faster and are not in
  this tree.
- Verification rejects a context longer than 255 bytes, as FIPS 204 requires.
  There is no message-length cap.
- The static library allocates its working buffers on the stack (on the order
  of 40 KB for ML-DSA-65 verify).
- `mldsa65_test_keypair` and `mldsa65_test_pk_from_sk` are test-only. They are
  how sigGen signatures get a public key (the ACVP sigGen response contains
  the signature but not the public key) and how the 25 keyGen vectors are
  checked. They are not in `libmldsa65_verify.a`.
