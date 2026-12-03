#!/bin/sh
# Fail if the ML-DSA-65 verify archive exports key generation or signing.
# Used by pq-prototype/GNUmakefile and by the node build when WITH_PQ_MLDSA=ON.
set -eu
if [ "$#" -ne 1 ]; then
  echo "usage: $0 libmldsa65_verify.a" >&2
  exit 2
fi
lib=$1
if nm -g --defined-only "$lib" | grep -E ' (keypair|signature|sign_|pk_from_sk)$'; then
  echo "error: $lib exports a sign or keygen symbol" >&2
  exit 1
fi
nm -g --defined-only "$lib" | grep -q ' mldsa65_verify$'
if nm -g --defined-only "$lib" | grep -E ' mldsa65_(sign|keypair|pk_from_sk)'; then
  echo "error: $lib exports mldsa65_sign, mldsa65_keypair, or mldsa65_pk_from_sk" >&2
  exit 1
fi
