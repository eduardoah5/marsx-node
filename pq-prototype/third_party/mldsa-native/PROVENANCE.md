# Vendored mldsa-native

Portable C sources for ML-DSA (FIPS 204), used only by the standalone
verifier in this directory.

- Project: https://github.com/pq-code-package/mldsa-native
- Release: v2.1.0
- Commit: `c9999d77599a9f0f0281ad745ad59a83f177b22c`
- Commit date: 2026-11-26
- License: Apache-2.0 OR ISC OR MIT (see `LICENSE`)

What is included:

- `mldsa_native.c`, `mldsa_native.h`
- `src/` portable C sources, including the bundled FIPS 202 implementation

What is intentionally omitted:

- `src/native/` and `src/fips202/native/` (AArch64, x86_64, RV32, Armv8.1-M
  assembly). The build does not set `MLD_CONFIG_USE_NATIVE_BACKEND_ARITH` or
  `MLD_CONFIG_USE_NATIVE_BACKEND_FIPS202`, so those files are not referenced.

The integration config lives outside this tree, at `src/mldsa65_config.h`.
It is the v2.1.0 monolithic example config with the parameter set set to 65,
both API qualifiers set to `static`, and the randomized API disabled. No
vendored source file is patched.
