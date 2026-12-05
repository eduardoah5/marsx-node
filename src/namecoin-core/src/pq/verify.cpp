// Copyright (c) 2026 The MarsX developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <pq/verify.h>

#include <pq/witness.h>
#include <pubkey.h>
#include <script/interpreter.h>

#include <mldsa65_verify.h>
#include <slhdsa_sha2_128s.h>

#include <cstring>

namespace pq {
namespace {

bool Fail(ScriptError* serror, ScriptError code)
{
    if (serror) *serror = code;
    return false;
}

bool Ok(ScriptError* serror)
{
    if (serror) *serror = SCRIPT_ERR_OK;
    return true;
}

bool VerifyEcdsa(const std::vector<unsigned char>& sig_with_type, const std::vector<unsigned char>& pubkey_bytes, const uint256& sighash, ScriptError* serror)
{
    if (!CheckSignatureEncoding(sig_with_type, SCRIPT_VERIFY_DERSIG | SCRIPT_VERIFY_LOW_S | SCRIPT_VERIFY_STRICTENC, serror)) {
        return false;
    }
    if (sig_with_type.back() != SIGHASH_ALL) {
        return Fail(serror, SCRIPT_ERR_SIG_HASHTYPE);
    }
    CPubKey pubkey(pubkey_bytes.begin(), pubkey_bytes.end());
    if (!pubkey.IsCompressed()) {
        return Fail(serror, SCRIPT_ERR_WITNESS_PUBKEYTYPE);
    }
    std::vector<unsigned char> der(sig_with_type.begin(), sig_with_type.end() - 1);
    if (!pubkey.Verify(sighash, der)) {
        return Fail(serror, SCRIPT_ERR_PQ_VERIFY);
    }
    return true;
}

bool KeysMatchProgram(uint8_t scheme, const std::vector<unsigned char>& keys, const std::vector<unsigned char>& program, ScriptError* serror)
{
    const uint256 got = ProgramHash(scheme, keys);
    if (program.size() != got.size() || std::memcmp(got.begin(), program.data(), got.size()) != 0) {
        return Fail(serror, SCRIPT_ERR_WITNESS_PROGRAM_MISMATCH);
    }
    return true;
}

} // namespace

bool CheckWitness(const std::vector<std::vector<unsigned char>>& stack, const std::vector<unsigned char>& program, const uint256& sighash, ScriptError* serror)
{
    if (program.size() != 32) {
        return Fail(serror, SCRIPT_ERR_WITNESS_PROGRAM_WRONG_LENGTH);
    }
    if (stack.empty() || stack[0].size() != 1) {
        return Fail(serror, SCRIPT_ERR_WITNESS_PROGRAM_WRONG_LENGTH);
    }
    for (const auto& elem : stack) {
        if (elem.size() > PQ_WITNESS_ELEMENT_MAX) {
            return Fail(serror, SCRIPT_ERR_WITNESS_PROGRAM_WRONG_LENGTH);
        }
    }

    const uint8_t scheme = stack[0][0];
    const unsigned char* ctx = reinterpret_cast<const unsigned char*>(PQ_CONTEXT);

    if (scheme == SCHEME_MLDSA65_ECDSA) {
        if (!IsCanonicalWitness(stack)) {
            return Fail(serror, SCRIPT_ERR_WITNESS_PROGRAM_WRONG_LENGTH);
        }
        std::vector<unsigned char> keys;
        keys.reserve(MLDSA65_PUBLICKEY_BYTES + ECDSA_PUBLICKEY_BYTES);
        keys.insert(keys.end(), stack[1].begin(), stack[1].end());
        keys.insert(keys.end(), stack[2].begin(), stack[2].end());
        if (!KeysMatchProgram(scheme, keys, program, serror)) return false;
        // ECDSA is the cheaper check. Both must succeed. A failure of either
        // rejects the spend; the ECDSA half does not protect against a quantum
        // attacker.
        if (!VerifyEcdsa(stack[4], stack[2], sighash, serror)) return false;
        if (!mldsa65_verify(stack[1].data(), stack[1].size(), sighash.begin(), sighash.size(), stack[3].data(), stack[3].size(), ctx, PQ_CONTEXT_LEN)) {
            return Fail(serror, SCRIPT_ERR_PQ_VERIFY);
        }
        return Ok(serror);
    }

    if (scheme == SCHEME_SLHDSA_SHA2_128S) {
        if (!IsCanonicalWitness(stack)) {
            return Fail(serror, SCRIPT_ERR_WITNESS_PROGRAM_WRONG_LENGTH);
        }
        if (!KeysMatchProgram(scheme, stack[1], program, serror)) return false;
        if (slhdsa_sha2_128s_verify(stack[2].data(), stack[2].size(), sighash.begin(), sighash.size(), ctx, PQ_CONTEXT_LEN, stack[1].data()) != 0) {
            return Fail(serror, SCRIPT_ERR_PQ_VERIFY);
        }
        return Ok(serror);
    }

    return Fail(serror, SCRIPT_ERR_PQ_VERIFY);
}

} // namespace pq
