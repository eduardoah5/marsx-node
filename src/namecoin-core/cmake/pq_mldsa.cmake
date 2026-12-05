# Copyright (c) 2026 The MarsX developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or https://opensource.org/license/mit/.
#
# Opt-in ML-DSA-65 libraries. Included only when WITH_PQ_MLDSA is ON.
# These targets are not linked into marsxd, marsx-cli, or the consensus
# library. The unit test executable is the only node binary that links them.

set(PQ_MLDSA_ROOT "${CMAKE_SOURCE_DIR}/../../pq-prototype")
set(PQ_MLDSA_VEC "${PQ_MLDSA_ROOT}/testdata/mldsa65_acvp.vec")

function(add_pq_mldsa)
  if(NOT EXISTS "${PQ_MLDSA_ROOT}/src/mldsa65_verify.c")
    message(FATAL_ERROR "WITH_PQ_MLDSA is ON but ${PQ_MLDSA_ROOT} is missing the ML-DSA sources.")
  endif()
  if(NOT EXISTS "${PQ_MLDSA_VEC}")
    message(FATAL_ERROR "WITH_PQ_MLDSA is ON but the NIST vector file is missing: ${PQ_MLDSA_VEC}")
  endif()

  set(pq_includes
    "${PQ_MLDSA_ROOT}/include"
    "${PQ_MLDSA_ROOT}/src"
    "${PQ_MLDSA_ROOT}/third_party/mldsa-native"
  )
  set(pq_cflags
    -O2
    -std=c99
    -Wall
    -Wextra
    -Wpedantic
    -Werror
    -Wno-long-long
    -Wno-unknown-pragmas
    -Wno-unused-command-line-argument
  )

  add_library(mldsa65_verify STATIC
    "${PQ_MLDSA_ROOT}/src/mldsa65_verify.c"
  )
  target_include_directories(mldsa65_verify PRIVATE ${pq_includes})
  target_compile_definitions(mldsa65_verify PRIVATE
    MLD_CONFIG_FILE="mldsa65_config.h"
    MLD_CONFIG_PARAMETER_SET=65
    MLD_CONFIG_NO_KEYPAIR_API
    MLD_CONFIG_NO_SIGN_API
  )
  target_compile_options(mldsa65_verify PRIVATE ${pq_cflags})
  set_target_properties(mldsa65_verify PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED ON
    EXCLUDE_FROM_ALL OFF
  )
  add_custom_command(TARGET mldsa65_verify POST_BUILD
    COMMAND /bin/sh "${PQ_MLDSA_ROOT}/scripts/check_verify_symbols.sh" "$<TARGET_FILE:mldsa65_verify>"
    VERBATIM
    COMMENT "Checking libmldsa65_verify.a exports no sign or keygen symbols"
  )

  add_library(mldsa65_sign STATIC
    "${PQ_MLDSA_ROOT}/src/mldsa65_sign.c"
  )
  target_include_directories(mldsa65_sign PRIVATE ${pq_includes})
  target_compile_definitions(mldsa65_sign PRIVATE
    MLD_CONFIG_FILE="mldsa65_config.h"
    MLD_CONFIG_PARAMETER_SET=65
    MLD_CONFIG_NO_VERIFY_API
  )
  target_compile_options(mldsa65_sign PRIVATE ${pq_cflags})
  set_target_properties(mldsa65_sign PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED ON
  )

  add_library(pq_mldsa65 STATIC
    pq/mldsa65.cpp
  )
  target_link_libraries(pq_mldsa65
    PRIVATE
      core_interface
      mldsa65_verify
      mldsa65_sign
  )
  target_include_directories(pq_mldsa65
    PUBLIC
      $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    PRIVATE
      "${PQ_MLDSA_ROOT}/include"
  )
endfunction()
