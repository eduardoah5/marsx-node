// Copyright (c) 2026 The MarsX developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#ifndef BITCOIN_PQ_VERIFY_H
#define BITCOIN_PQ_VERIFY_H

#include <script/script_error.h>
#include <uint256.h>

#include <vector>

namespace pq {

// Witness stack for a 32-byte witness v2 program. Sizes are checked before
// any signature verification. Returns true only when the program equals
// SHA256(scheme || keys) and every required signature verifies over sighash.
bool CheckWitness(const std::vector<std::vector<unsigned char>>& stack,
                  const std::vector<unsigned char>& program,
                  const uint256& sighash,
                  ScriptError* serror);

} // namespace pq

#endif
