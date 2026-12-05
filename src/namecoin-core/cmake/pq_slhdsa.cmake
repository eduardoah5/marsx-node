# Copyright (c) 2026 The MarsX developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or https://opensource.org/license/mit/.
#
# FIPS 205 SLH-DSA-SHA2-128s, from the SPHINCS+ reference on branch bas/fips205.
# Linked into consensus verification and into the node for signing.

set(PQ_SLH_ROOT "${CMAKE_SOURCE_DIR}/../../pq-prototype/third_party/sphincsplus-fips205")

function(add_pq_slhdsa)
  set(ref "${PQ_SLH_ROOT}/ref")
  if(NOT EXISTS "${ref}/sign.c")
    message(FATAL_ERROR "SLH-DSA sources are missing under ${PQ_SLH_ROOT}")
  endif()

  # Rename reference symbols so they do not collide with the rest of the node.
  # Whole identifiers only: crypto_sign_verify is not a prefix of
  # crypto_sign_verify_internal, so each symbol is listed.
  set(slh_renames
    -Drandombytes=slhdsa_randombytes
    -Dsha256=slhdsa_sha256
    -Dsha512=slhdsa_sha512
    -Dsha256_inc_init=slhdsa_sha256_inc_init
    -Dsha256_inc_blocks=slhdsa_sha256_inc_blocks
    -Dsha256_inc_finalize=slhdsa_sha256_inc_finalize
    -Dsha512_inc_init=slhdsa_sha512_inc_init
    -Dsha512_inc_blocks=slhdsa_sha512_inc_blocks
    -Dsha512_inc_finalize=slhdsa_sha512_inc_finalize
    -Dcrypto_sign_secretkeybytes=slhdsa_ref_secretkeybytes
    -Dcrypto_sign_publickeybytes=slhdsa_ref_publickeybytes
    -Dcrypto_sign_bytes=slhdsa_ref_bytes
    -Dcrypto_sign_seedbytes=slhdsa_ref_seedbytes
    -Dcrypto_sign_seed_keypair=slhdsa_ref_seed_keypair
    -Dcrypto_sign_keypair=slhdsa_ref_keypair
    -Dcrypto_sign_signature=slhdsa_ref_signature
    -Dcrypto_sign_signature_derand=slhdsa_ref_signature_derand
    -Dcrypto_sign_signature_internal=slhdsa_ref_signature_internal
    -Dcrypto_sign_verify=slhdsa_ref_verify
    -Dcrypto_sign_verify_internal=slhdsa_ref_verify_internal
    -Dcrypto_sign_signature_prehash=slhdsa_ref_signature_prehash
    -Dcrypto_sign_signature_prehash_derand=slhdsa_ref_signature_prehash_derand
    -Dcrypto_sign_verify_prehash=slhdsa_ref_verify_prehash
    -Dcrypto_sign=slhdsa_ref_crypto_sign
    -Dcrypto_sign_open=slhdsa_ref_open
  )

  add_library(slhdsa_sha2_128s STATIC
    "${ref}/address.c"
    "${ref}/fors.c"
    "${ref}/hash_sha2.c"
    "${ref}/merkle.c"
    "${ref}/randombytes.c"
    "${ref}/sha2.c"
    "${ref}/sign.c"
    "${ref}/thash_sha2_simple.c"
    "${ref}/utils.c"
    "${ref}/utilsx1.c"
    "${ref}/wots.c"
    "${ref}/wotsx1.c"
    "${PQ_SLH_ROOT}/src/slhdsa_sha2_128s.c"
  )
  target_include_directories(slhdsa_sha2_128s
    PUBLIC
      "${PQ_SLH_ROOT}/include"
    PRIVATE
      "${ref}"
  )
  target_compile_definitions(slhdsa_sha2_128s PRIVATE
    PARAMS=sphincs-sha2-128s
    ${slh_renames}
  )
  target_compile_options(slhdsa_sha2_128s PRIVATE
    -O2
    -Wall
    -Wno-unused-parameter
    -Wno-implicit-fallthrough
  )
  set_target_properties(slhdsa_sha2_128s PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
  )
endfunction()
