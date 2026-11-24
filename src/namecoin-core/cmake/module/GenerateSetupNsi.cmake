# Copyright (c) 2023-present The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or https://opensource.org/license/mit/.

function(generate_setup_nsi)
  set(abs_top_srcdir ${PROJECT_SOURCE_DIR})
  set(abs_top_builddir ${PROJECT_BINARY_DIR})
  set(CLIENT_URL ${PROJECT_HOMEPAGE_URL})
  set(CLIENT_TARNAME "marsx")
  set(BITCOIN_WRAPPER_NAME "marsx")
  set(BITCOIN_GUI_NAME "marsx-qt")
  set(BITCOIN_DAEMON_NAME "marsxd")
  set(BITCOIN_CLI_NAME "marsx-cli")
  set(BITCOIN_TX_NAME "marsx-tx")
  set(BITCOIN_WALLET_TOOL_NAME "marsx-wallet")
  set(BITCOIN_TEST_NAME "test_marsx")
  set(EXEEXT ${CMAKE_EXECUTABLE_SUFFIX})
  configure_file(${PROJECT_SOURCE_DIR}/share/setup.nsi.in ${PROJECT_BINARY_DIR}/bitcoin-win64-setup.nsi USE_SOURCE_PERMISSIONS @ONLY)
endfunction()
