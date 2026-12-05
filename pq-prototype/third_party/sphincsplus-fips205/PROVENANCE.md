# Vendored SPHINCS+ reference (SLH-DSA-SHA2-128s)

Portable C reference for FIPS 205 SLH-DSA-SHA2-128s. Used as the backup
scheme (scheme id `0x03`) in the witness version 2 soft fork. The default
spend is the ML-DSA-65 + ECDSA hybrid, which is a different library.

- Project: https://github.com/sphincs/sphincsplus
- Branch: `bas/fips205`
- Commit: `ef36d20ff3588324ad69f844507b8217f008f35a`
- Commit date: 2026-05-13
- License: `(LicenseRef-SPHINCS-PLUS-Public-Domain OR CC0-1.0 OR 0BSD OR MIT-0) AND MIT`
  (see `LICENSE` and `LICENSES/`)

Parameter set compiled in: `sphincs-sha2-128s` with the simple thash, which
is SLH-DSA-SHA2-128s. Public key 32 bytes, signature 7,856 bytes, seed 48
bytes, secret key 64 bytes.

What is included: the `ref/` C sources for that parameter set only (SHA2-128s
simple). Haraka, SHAKE, AVX2, and the AArch64 trees are not included.

The public wrapper is `include/slhdsa_sha2_128s.h`. The build renames the
reference's `sha256`/`sha512`/`randombytes`/`crypto_sign_*` symbols so they
do not collide with the rest of the node. No vendored algorithm source is
otherwise patched. Signing uses the FIPS 205 deterministic path
(`addrnd == NULL`) or a caller-supplied `addrnd`; key generation uses the
seeded API.
