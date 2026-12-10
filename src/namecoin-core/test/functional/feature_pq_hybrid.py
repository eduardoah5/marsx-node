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
import hashlib
import sqlite3

from test_framework.blocktools import COINBASE_MATURITY
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import (
    assert_equal,
    assert_greater_than,
    assert_raises_rpc_error,
)

# createpqaddress returns only these public fields. A secret key would show up
# as another name or as a much longer hex string (ML-DSA-65 secret is 4032 bytes).
PUBLIC_PQ_FIELDS = {
    "address",
    "hrp",
    "prefix",
    "witness_version",
    "scheme",
    "scheme_name",
    "program",
    "scriptPubKey",
}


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
        self.assert_key_not_in_rpc_or_wallet(pq)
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
        # The pre-activation output is still unspent. One input stays unsigned
        # until its key is applied; complete is true only after both are signed.
        signed = self.mixed_spend(pq["address"], pq_txid)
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

        self.log.info("createpqaddress does not return or store a private key")
        self.assert_key_not_persisted()

    def wallet_backup_digest(self, filename):
        """Hash wallet records. The live database is exclusively locked, and a
        raw backup file changes when SQLite rewrites an unchanged page."""
        path = self.nodes[0].datadir_path / filename
        self.nodes[0].backupwallet(str(path))
        con = sqlite3.connect(f"file:{path}?mode=ro", uri=True)
        try:
            rows = con.execute("SELECT key, value FROM main").fetchall()
        finally:
            con.close()
        digest = hashlib.sha256()
        blob = bytearray()
        for key, value in sorted(rows, key=lambda row: row[0]):
            digest.update(len(key).to_bytes(4, "little"))
            digest.update(key)
            digest.update(len(value).to_bytes(4, "little"))
            digest.update(value)
            blob += key + value
        return digest.hexdigest(), len(rows), bytes(blob)

    def assert_key_not_in_rpc_or_wallet(self, result):
        """The RPC result is public data, and the wallet does not own the address."""
        assert_equal(set(result), PUBLIC_PQ_FIELDS)
        assert_equal(len(result["program"]), 64)
        assert len(result["scriptPubKey"]) <= 80
        assert len(result["address"]) < 120
        for value in result.values():
            if isinstance(value, str):
                assert len(value) < 200
        info = self.nodes[0].getaddressinfo(result["address"])
        assert_equal(info["ismine"], False)
        assert_equal(info["iswatchonly"], False)

    def assert_key_not_persisted(self):
        """A new address leaves the wallet unchanged, and a restart cannot sign it.

        Shutdown clears the in-memory key. If it had been written to the wallet,
        signpqtransaction would still succeed after restart.
        """
        node = self.nodes[0]
        before_desc = node.listdescriptors(True)
        before_digest, before_count, _ = self.wallet_backup_digest("pq-wallet-before.dat")
        created = [node.createpqaddress(), node.createpqaddress("slh-dsa")]
        for result in created:
            self.assert_key_not_in_rpc_or_wallet(result)
        assert_equal(node.listdescriptors(True), before_desc)
        after_digest, after_count, after_blob = self.wallet_backup_digest("pq-wallet-after.dat")
        assert_equal(after_count, before_count)
        assert_equal(after_digest, before_digest)
        for result in created:
            assert result["address"].encode() not in after_blob
            assert bytes.fromhex(result["program"]) not in after_blob

        held = created[0]
        txid = self.fund_outputs({held["address"]: Decimal("0.2")})
        vout, value = self.pq_output(held["address"], txid)
        dest = node.getnewaddress(address_type="bech32")
        raw = node.createrawtransaction(
            [{"txid": txid, "vout": vout}],
            [{dest: value - Decimal("0.0002")}],
        )
        self.restart_node(0)
        node = self.nodes[0]
        signed = node.signpqtransaction(raw)
        assert_equal(signed["complete"], False)
        assert_equal(signed["errors"][0]["error"], "Input not signed")
        # The wallet does not apply witness v2 rules, so its complete flag can
        # be true for an unsigned input. The witness itself must still be empty.
        wallet_signed = node.signrawtransactionwithwallet(raw)
        decoded = node.decoderawtransaction(wallet_signed["hex"])
        assert "txinwitness" not in decoded["vin"][0] or decoded["vin"][0]["txinwitness"] == []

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
        assert "errors" not in signed
        return signed

    def mixed_spend(self, address, txid):
        """Spend a hybrid output together with a wallet output.

        signpqtransaction leaves the wallet input unsigned, so complete is
        false until signrawtransactionwithwallet has signed that input too.
        """
        node = self.nodes[0]
        vout, value = self.pq_output(address, txid)
        self.pq_vout = vout
        wpkh = node.getnewaddress(address_type="bech32")
        self.fund_outputs({wpkh: Decimal("0.2")})
        wutxos = [u for u in node.listunspent() if u["address"] == wpkh]
        assert_equal(len(wutxos), 1)
        wutxo = wutxos[0]
        dest = node.getnewaddress(address_type="bech32")
        inputs = [
            {"txid": txid, "vout": vout},
            {"txid": wutxo["txid"], "vout": wutxo["vout"]},
        ]
        raw = node.createrawtransaction(
            inputs,
            [{dest: value + wutxo["amount"] - Decimal("0.0004")}],
        )
        partial = node.signpqtransaction(raw)
        assert_equal(partial["complete"], False)
        unsigned = [
            err for err in partial["errors"]
            if err["txid"] == wutxo["txid"] and err["vout"] == wutxo["vout"]
        ]
        assert_equal(len(unsigned), 1)
        assert_equal(
            [err for err in partial["errors"] if err["txid"] == txid and err["vout"] == vout],
            [],
        )
        rejected = node.testmempoolaccept([partial["hex"]])[0]
        assert_equal(rejected["allowed"], False)

        prev = [{
            "txid": txid,
            "vout": vout,
            "scriptPubKey": node.validateaddress(address)["scriptPubKey"],
            "amount": value,
        }]
        # The wallet signs the legacy input. It does not apply witness v2
        # rules, so its own complete flag is not the check we care about.
        wallet_signed = node.signrawtransactionwithwallet(raw, prev)
        signed = node.signpqtransaction(wallet_signed["hex"])
        assert_equal(signed["complete"], True)
        assert "errors" not in signed
        accepted = node.testmempoolaccept([signed["hex"]])[0]
        assert_equal(accepted["allowed"], True)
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
