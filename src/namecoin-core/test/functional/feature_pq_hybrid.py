#!/usr/bin/env python3
# Copyright (c) 2026 The MarsX developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Witness v2 ML-DSA-65 + ECDSA hybrid on regtest.

Activates the pq BIP9 deployment, spends a hybrid output, and checks that
P2WPKH and Taproot spends work before and after. Before activation the hybrid
spend is rejected by policy.
"""

from decimal import Decimal

from test_framework.blocktools import COINBASE_MATURITY
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import (
    assert_equal,
    assert_greater_than,
    assert_raises_rpc_error,
)


class PqHybridTest(BitcoinTestFramework):
    def set_test_params(self):
        self.num_nodes = 1
        self.setup_clean_chain = True

    def skip_test_if_missing_module(self):
        self.skip_if_no_wallet()

    def run_test(self):
        node = self.nodes[0]
        genesis_time = node.getblock(node.getblockhash(0))["time"]
        node.setmocktime(genesis_time + 100000)

        info = node.getdeploymentinfo()["deployments"]["pq"]
        assert_equal(info["active"], False)
        assert info["bip9"]["status"] in ("defined", "started")

        self.generate(node, COINBASE_MATURITY + 1)

        wpkh = node.getnewaddress(address_type="bech32")
        tap = node.getnewaddress(address_type="bech32m")
        assert wpkh.startswith("rmarsx1q")
        assert tap.startswith("rmarsx1p")

        pq = node.createpqaddress()
        assert pq["prefix"] == "rmarsx1z"
        assert pq["address"].startswith(pq["prefix"])
        assert_equal(pq["hrp"], "rmarsx")
        assert_equal(pq["witness_version"], 2)
        assert_equal(pq["scheme"], "0x04")
        self.log.info("Regtest hybrid address prefix %s (HRP %s)", pq["prefix"], pq["hrp"])

        pq_txid = self.fund_outputs({wpkh: Decimal("0.2"), tap: Decimal("0.2"), pq["address"]: Decimal("0.2")})

        self.log.info("Legacy spends before activation")
        self.spend_wallet_address(wpkh)
        self.spend_wallet_address(tap)

        self.log.info("Hybrid spend is non-standard before activation")
        raw = self.signed_pq_spend(pq["address"], pq_txid)
        assert_raises_rpc_error(-26, "nonstandard", node.sendrawtransaction, raw["hex"])

        self.log.info("Activate pq by miner signaling")
        saw_params = False
        for _ in range(12):
            dep = node.getdeploymentinfo()["deployments"]["pq"]
            if dep["active"]:
                break
            if dep["bip9"]["status"] == "started":
                assert_equal(dep["bip9"]["bit"], 4)
                assert_equal(dep["bip9"]["statistics"]["period"], 144)
                assert_equal(dep["bip9"]["statistics"]["threshold"], 116)
                saw_params = True
            self.generate(node, 48)
        assert_equal(node.getdeploymentinfo()["deployments"]["pq"]["active"], True)
        assert_equal(saw_params, True)
        self.log.info("pq active at height %d", node.getblockcount())

        wpkh2 = node.getnewaddress(address_type="bech32")
        tap2 = node.getnewaddress(address_type="bech32m")
        self.fund_outputs({wpkh2: Decimal("0.2"), tap2: Decimal("0.2")})
        self.log.info("Legacy spends after activation")
        self.spend_wallet_address(wpkh2)
        self.spend_wallet_address(tap2)

        self.log.info("Hybrid spend after activation")
        # The pre-activation output is still unspent. Re-sign in case the
        # transaction id context is unchanged; the witness commits to this tx.
        signed = self.signed_pq_spend(pq["address"], pq_txid)
        self.log.info(
            "measured hybrid input weight %s vsize %s witness_bytes %s tx vsize %s",
            signed["input_weight"],
            signed["input_vsize"],
            signed["witness_bytes"],
            signed["vsize"],
        )
        assert_greater_than(signed["input_vsize"], 1000)
        txid = node.sendrawtransaction(signed["hex"])
        self.generate(node, 1)
        assert txid in node.getblock(node.getbestblockhash())["tx"]
        assert_equal(node.gettxout(pq_txid, self.pq_vout), None)

    def fund_outputs(self, payments):
        node = self.nodes[0]
        utxos = sorted(node.listunspent(), key=lambda u: -u["amount"])
        assert utxos, "wallet has no mature coins"
        utxo = utxos[0]
        outputs = {addr: Decimal(amt) for addr, amt in payments.items()}
        fee = Decimal("0.0002")
        change = utxo["amount"] - sum(outputs.values(), Decimal(0)) - fee
        assert_greater_than(change, 0)
        outputs[node.getnewaddress(address_type="bech32")] = change
        raw = node.createrawtransaction([{"txid": utxo["txid"], "vout": utxo["vout"]}], outputs)
        signed = node.signrawtransactionwithwallet(raw)
        assert_equal(signed["complete"], True)
        txid = node.sendrawtransaction(signed["hex"])
        self.generate(node, 1)
        return txid

    def pq_output(self, address, txid):
        node = self.nodes[0]
        script = node.validateaddress(address)["scriptPubKey"]
        raw = node.gettransaction(txid)["hex"]
        tx = node.decoderawtransaction(raw)
        for vout in tx["vout"]:
            if vout["scriptPubKey"]["hex"] == script:
                return vout["n"], vout["value"]
        raise AssertionError("hybrid output not found")

    def signed_pq_spend(self, address, txid):
        node = self.nodes[0]
        vout, value = self.pq_output(address, txid)
        self.pq_vout = vout
        dest = node.getnewaddress(address_type="bech32")
        raw = node.createrawtransaction(
            [{"txid": txid, "vout": vout}],
            [{dest: value - Decimal("0.0002")}],
        )
        signed = node.signpqtransaction(raw)
        assert_equal(signed["complete"], True)
        return signed

    def spend_wallet_address(self, address):
        node = self.nodes[0]
        utxos = [u for u in node.listunspent() if u["address"] == address]
        assert utxos, address
        utxo = utxos[0]
        dest = node.getnewaddress(address_type="bech32")
        raw = node.createrawtransaction(
            [{"txid": utxo["txid"], "vout": utxo["vout"]}],
            [{dest: utxo["amount"] - Decimal("0.0002")}],
        )
        signed = node.signrawtransactionwithwallet(raw)
        assert_equal(signed["complete"], True)
        txid = node.sendrawtransaction(signed["hex"])
        self.generate(node, 1)
        return txid


if __name__ == "__main__":
    PqHybridTest(__file__).main()
