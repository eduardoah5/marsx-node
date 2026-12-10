// Copyright (c) 2026 The MarsX developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <chain.h>
#include <coins.h>
#include <consensus/validation.h>
#include <core_io.h>
#include <crypto/hex_base.h>
#include <key_io.h>
#include <node/context.h>
#include <policy/policy.h>
#include <pq/sign.h>
#include <pq/witness.h>
#include <primitives/transaction.h>
#include <script/interpreter.h>
#include <script/script_error.h>
#include <random.h>
#include <rpc/server.h>
#include <rpc/server_util.h>
#include <rpc/util.h>
#include <script/solver.h>
#include <validation.h>
#include <support/cleanse.h>
#include <univalue.h>
#include <util/strencodings.h>

#include <span>
#include <string>

using node::NodeContext;

namespace {

void InputErrorToJSON(const CTxIn& txin, UniValue& errors, const std::string& message)
{
    UniValue entry(UniValue::VOBJ);
    entry.pushKV("txid", txin.prevout.hash.ToString());
    entry.pushKV("vout", txin.prevout.n);
    UniValue witness(UniValue::VARR);
    for (const auto& item : txin.scriptWitness.stack) {
        witness.push_back(HexStr(item));
    }
    entry.pushKV("witness", std::move(witness));
    entry.pushKV("scriptSig", HexStr(txin.scriptSig));
    entry.pushKV("sequence", txin.nSequence);
    entry.pushKV("error", message);
    errors.push_back(std::move(entry));
}

bool IsPqWitnessV2(const CScript& script)
{
    int version = 0;
    std::vector<unsigned char> program;
    return script.IsWitnessProgram(version, program) && version == static_cast<int>(pq::PQ_WITNESS_VERSION) && program.size() == 32;
}

UniValue PqAddressResult(const CScript& script, const uint256& program, uint8_t scheme, const std::string& scheme_name)
{
    int version = 0;
    std::vector<unsigned char> prog;
    if (!script.IsWitnessProgram(version, prog)) {
        throw JSONRPCError(RPC_INTERNAL_ERROR, "post-quantum script is not a witness program");
    }
    const std::string address = EncodeDestination(WitnessUnknown(version, prog));
    const std::string hrp = Params().Bech32HRP();
    const std::string prefix = hrp + "1z";
    if (address.substr(0, prefix.size()) != prefix) {
        throw JSONRPCError(RPC_INTERNAL_ERROR, "Bech32m encoder did not produce the witness v2 prefix");
    }

    UniValue out(UniValue::VOBJ);
    out.pushKV("address", address);
    out.pushKV("hrp", hrp);
    out.pushKV("prefix", prefix);
    out.pushKV("witness_version", version);
    out.pushKV("scheme", strprintf("0x%02x", scheme));
    out.pushKV("scheme_name", scheme_name);
    out.pushKV("program", program.GetHex());
    out.pushKV("scriptPubKey", HexStr(std::as_bytes(std::span{script.data(), script.size()})));
    return out;
}

RPCHelpMan createpqaddress()
{
    return RPCHelpMan{
        "createpqaddress",
        "Create a witness version 2 address and keep its key in this process.\n"
        "\nThe default scheme is the ML-DSA-65 + ECDSA hybrid. \"slh-dsa\" creates\n"
        "an SLH-DSA-SHA2-128s backup address. The private key is not returned and\n"
        "is not written to the wallet. It is forgotten when the process exits.\n"
        "\nDo not send mainnet coins to these addresses until the pq deployment is\n"
        "active. Before activation a miner can spend a witness v2 output without\n"
        "a signature.\n",
        {
            {"scheme", RPCArg::Type::STR, RPCArg::Default{"hybrid"}, "\"hybrid\" (ML-DSA-65 + ECDSA) or \"slh-dsa\""},
        },
        RPCResult{
            RPCResult::Type::OBJ, "", "",
            {
                {RPCResult::Type::STR, "address", "Bech32m witness v2 address"},
                {RPCResult::Type::STR, "hrp", "human-readable part used by the encoder"},
                {RPCResult::Type::STR, "prefix", "hrp + \"1z\", checked against the address"},
                {RPCResult::Type::NUM, "witness_version", "witness version (2)"},
                {RPCResult::Type::STR, "scheme", "scheme id byte"},
                {RPCResult::Type::STR, "scheme_name", "hybrid or slh-dsa"},
                {RPCResult::Type::STR_HEX, "program", "32-byte witness program"},
                {RPCResult::Type::STR_HEX, "scriptPubKey", "output script"},
            }
        },
        RPCExamples{
            HelpExampleCli("createpqaddress", "")
            + HelpExampleCli("createpqaddress", "slh-dsa")
            + HelpExampleRpc("createpqaddress", "")
        },
        [&](const RPCHelpMan& self, const JSONRPCRequest& request) -> UniValue
        {
            const std::string scheme{self.Arg<std::string_view>("scheme")};
            if (scheme == "hybrid" || scheme == "mldsa65-ecdsa") {
                unsigned char mldsa_seed[pq::MLDSA65_SEED_BYTES];
                unsigned char ecdsa_seed[32];
                GetStrongRandBytes(std::span<unsigned char>(mldsa_seed, sizeof(mldsa_seed)));
                GetStrongRandBytes(std::span<unsigned char>(ecdsa_seed, sizeof(ecdsa_seed)));
                pq::HybridKey key;
                const bool ok = pq::MakeHybridKey(mldsa_seed, ecdsa_seed, key);
                memory_cleanse(mldsa_seed, sizeof(mldsa_seed));
                memory_cleanse(ecdsa_seed, sizeof(ecdsa_seed));
                if (!ok) throw JSONRPCError(RPC_INTERNAL_ERROR, "hybrid key generation failed");
                const UniValue result = PqAddressResult(key.script, key.program, pq::SCHEME_MLDSA65_ECDSA, "hybrid");
                pq::RememberHybrid(std::move(key));
                return result;
            }
            if (scheme == "slh-dsa" || scheme == "slhdsa") {
                unsigned char seed[pq::SLHDSA_SEED_BYTES];
                // GetStrongRandBytes rejects requests longer than 32 bytes.
                static_assert(pq::SLHDSA_SEED_BYTES > 32);
                static_assert(pq::SLHDSA_SEED_BYTES <= 64);
                GetStrongRandBytes(std::span<unsigned char>(seed, 32));
                GetStrongRandBytes(std::span<unsigned char>(seed + 32, pq::SLHDSA_SEED_BYTES - 32));
                pq::SlhKey key;
                const bool ok = pq::MakeSlhKey(seed, key);
                memory_cleanse(seed, sizeof(seed));
                if (!ok) throw JSONRPCError(RPC_INTERNAL_ERROR, "SLH-DSA key generation failed");
                const UniValue result = PqAddressResult(key.script, key.program, pq::SCHEME_SLHDSA_SHA2_128S, "slh-dsa");
                pq::RememberSlh(std::move(key));
                return result;
            }
            throw JSONRPCError(RPC_INVALID_PARAMETER, "scheme must be \"hybrid\" or \"slh-dsa\"");
        },
    };
}

RPCHelpMan signpqtransaction()
{
    return RPCHelpMan{
        "signpqtransaction",
        "Sign witness version 2 inputs whose keys were created by createpqaddress in this process.\n"
        "Other inputs are left unchanged. The private key is not accepted as an argument and is not returned.\n"
        "complete is true only when every input is fully signed.\n",
        {
            {"hexstring", RPCArg::Type::STR_HEX, RPCArg::Optional::NO, "The transaction hex"},
        },
        RPCResult{
            RPCResult::Type::OBJ, "", "",
            {
                {RPCResult::Type::STR_HEX, "hex", "The transaction, with any post-quantum inputs this process could sign"},
                {RPCResult::Type::BOOL, "complete", "true only when every input is fully signed"},
                {RPCResult::Type::NUM, "weight", "transaction weight"},
                {RPCResult::Type::NUM, "vsize", "transaction virtual size"},
                {RPCResult::Type::NUM, "input_weight", /*optional=*/true, "weight of the first signed post-quantum input, including its witness"},
                {RPCResult::Type::NUM, "input_vsize", /*optional=*/true, "virtual size of that input"},
                {RPCResult::Type::NUM, "witness_bytes", /*optional=*/true, "serialized witness stack bytes of that input"},
                {RPCResult::Type::ARR, "errors", /*optional=*/true, "Inputs that are still unsigned or only partially signed",
                {
                    {RPCResult::Type::OBJ, "", "",
                    {
                        {RPCResult::Type::STR_HEX, "txid", "The hash of the referenced, previous transaction"},
                        {RPCResult::Type::NUM, "vout", "The index of the output spent by this input"},
                        {RPCResult::Type::ARR, "witness", "",
                        {
                            {RPCResult::Type::STR_HEX, "witness", ""},
                        }},
                        {RPCResult::Type::STR_HEX, "scriptSig", "The hex-encoded signature script"},
                        {RPCResult::Type::NUM, "sequence", "Script sequence number"},
                        {RPCResult::Type::STR, "error", "Verification or signing error related to the input"},
                    }},
                }},
            }
        },
        RPCExamples{
            HelpExampleCli("signpqtransaction", "\"hex\"")
            + HelpExampleRpc("signpqtransaction", "\"hex\"")
        },
        [&](const RPCHelpMan& self, const JSONRPCRequest& request) -> UniValue
        {
            CMutableTransaction mtx;
            const std::string hex{self.Arg<std::string_view>("hexstring")};
            if (!DecodeHexTx(mtx, hex, /*try_no_witness=*/true, /*try_witness=*/true)) {
                throw JSONRPCError(RPC_DESERIALIZATION_ERROR, "TX decode failed");
            }

            const NodeContext& node = EnsureAnyNodeContext(request.context);
            ChainstateManager& chainman = EnsureChainman(node);
            std::vector<CTxOut> spent(mtx.vin.size());
            {
                LOCK(cs_main);
                CCoinsViewCache& view = chainman.ActiveChainstate().CoinsTip();
                for (size_t i = 0; i < mtx.vin.size(); ++i) {
                    const Coin& coin = view.AccessCoin(mtx.vin[i].prevout);
                    if (coin.IsSpent()) {
                        throw JSONRPCError(RPC_INVALID_PARAMETER, "Input is not available");
                    }
                    spent[i] = coin.out;
                }
            }

            std::string error;
            if (!pq::SignStored(mtx, spent, error)) {
                throw JSONRPCError(RPC_WALLET_ERROR, error);
            }

            PrecomputedTransactionData txdata;
            txdata.Init(mtx, std::vector<CTxOut>(spent), /*force=*/true);

            UniValue errors(UniValue::VARR);
            int signed_index = -1;
            for (size_t i = 0; i < mtx.vin.size(); ++i) {
                const bool pq_input = IsPqWitnessV2(spent[i].scriptPubKey);
                const script_verify_flags flags = pq_input ? (STANDARD_SCRIPT_VERIFY_FLAGS | SCRIPT_VERIFY_PQ) : STANDARD_SCRIPT_VERIFY_FLAGS;
                ScriptError serror = SCRIPT_ERR_OK;
                const bool ok = VerifyScript(mtx.vin[i].scriptSig, spent[i].scriptPubKey, &mtx.vin[i].scriptWitness, flags, MutableTransactionSignatureChecker(&mtx, static_cast<unsigned int>(i), spent[i].nValue, txdata, MissingDataBehavior::FAIL), &serror);
                if (ok) {
                    if (pq_input && signed_index < 0) signed_index = static_cast<int>(i);
                    continue;
                }
                std::string message = ScriptErrorString(serror);
                if (pq_input && mtx.vin[i].scriptWitness.stack.empty()) {
                    message = "Input not signed";
                }
                InputErrorToJSON(mtx.vin[i], errors, message);
            }

            const CTransaction tx(mtx);
            UniValue result(UniValue::VOBJ);
            result.pushKV("hex", EncodeHexTx(tx));
            result.pushKV("complete", errors.empty());
            result.pushKV("weight", GetTransactionWeight(tx));
            result.pushKV("vsize", GetVirtualTransactionSize(tx));
            if (signed_index >= 0) {
                const int64_t input_weight = GetTransactionInputWeight(tx.vin[signed_index]);
                result.pushKV("input_weight", input_weight);
                result.pushKV("input_vsize", pq::InputVSizeFromWeight(input_weight));
                result.pushKV("witness_bytes", GetSerializeSize(tx.vin[signed_index].scriptWitness.stack));
            }
            if (!errors.empty()) {
                result.pushKV("errors", std::move(errors));
            }
            return result;
        },
    };
}

} // namespace

void RegisterPqRPCCommands(CRPCTable& t)
{
    static const CRPCCommand commands[]{
        {"rawtransactions", &createpqaddress},
        {"rawtransactions", &signpqtransaction},
    };
    for (const auto& c : commands) {
        t.appendCommand(c.name, &c);
    }
}
