#!/usr/bin/env python3
# Copyright (c) 2026 The MarsX developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Merge-mined blocks signal DEPLOYMENT_PQ (bit 4) on regtest.

A period of aux blocks whose base version is 4 does not count. A period of
aux templates, which carry bit 4 in the base version, moves pq from started
through locked_in to active.
"""

from test_framework.blocktools import (
    create_block,
    create_coinbase,
)
from test_framework.messages import (
    CHAIN_ID,
    VERSION_AUXPOW,
)
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import assert_equal
from test_framework.auxpow_testing import mineAuxpowBlock


PERIOD = 144
PQ_BIT = 4
BASE_VERSION = 4


def aux_version(base):
    return (CHAIN_ID << 16) | VERSION_AUXPOW | base


class AuxpowVersionBitsTest(BitcoinTestFramework):
    def set_test_params(self):
        self.num_nodes = 1
        self.setup_clean_chain = True

    def skip_test_if_missing_module(self):
        self.skip_if_no_wallet()

    def run_test(self):
        node = self.nodes[0]
        addr = node.getnewaddress()

        # createauxblock waits until the kernel tip notification is set.
        # Connecting one block during startup does that. Height 11 is still
        # inside the first 144-block period, so pq is not signalling yet.
        self.generatetoaddress(node, 10, addr)
        self.log.info("An aux template before start does not set bit 4")
        first = mineAuxpowBlock(node, addr)
        assert_equal(node.getblockcount(), 11)
        first_block = node.getblock(first)
        assert "auxpow" in first_block
        assert_equal(first_block["version"], aux_version(BASE_VERSION))
        assert_equal(first_block["version"] & 0xFF, BASE_VERSION)

        self.generatetoaddress(node, PERIOD - 1 - node.getblockcount(), addr)
        assert_equal(node.getblockcount(), PERIOD - 1)
        dep = self.pq(node)
        assert_equal(dep["bip9"]["status"], "defined")
        assert_equal(dep["bip9"]["status_next"], "started")
        assert_equal(dep["active"], False)

        self.log.info("Non-signalling aux blocks do not count")
        self.mine_nonsignalling_aux(node, PERIOD)
        assert_equal(node.getblockcount(), 2 * PERIOD - 1)
        quiet = node.getblock(node.getbestblockhash())
        assert "auxpow" in quiet
        assert_equal(quiet["version"], aux_version(BASE_VERSION))
        dep = self.pq(node)
        assert_equal(dep["bip9"]["status"], "started")
        assert_equal(dep["bip9"]["bit"], PQ_BIT)
        assert_equal(dep["bip9"]["statistics"]["period"], PERIOD)
        assert_equal(dep["bip9"]["statistics"]["threshold"], 116)
        assert_equal(dep["bip9"]["statistics"]["count"], 0)
        assert_equal(dep["bip9"]["statistics"]["elapsed"], PERIOD)
        assert_equal(dep["bip9"]["signalling"], "-" * PERIOD)
        assert_equal(dep["bip9"]["status_next"], "started")

        self.log.info("Aux templates signal bit 4 and lock pq in")
        signalled = mineAuxpowBlock(node, addr)
        signal_block = node.getblock(signalled)
        assert "auxpow" in signal_block
        assert_equal(signal_block["version"], aux_version(BASE_VERSION | (1 << PQ_BIT)))
        assert_equal(signal_block["version"] & (1 << PQ_BIT), 1 << PQ_BIT)
        for _ in range(PERIOD - 1):
            mineAuxpowBlock(node, addr)
        assert_equal(node.getblockcount(), 3 * PERIOD - 1)
        dep = self.pq(node)
        assert_equal(dep["bip9"]["status"], "started")
        assert_equal(dep["bip9"]["statistics"]["count"], PERIOD)
        assert_equal(dep["bip9"]["signalling"], "#" * PERIOD)
        assert_equal(dep["bip9"]["status_next"], "locked_in")
        assert_equal(dep["active"], False)

        mineAuxpowBlock(node, addr)
        assert_equal(node.getblockcount(), 3 * PERIOD)
        dep = self.pq(node)
        assert_equal(dep["bip9"]["status"], "locked_in")
        assert_equal(dep["active"], False)
        locked_version = node.getblock(node.getbestblockhash())["version"]
        assert_equal(locked_version & 0xFF, BASE_VERSION | (1 << PQ_BIT))

        self.log.info("The next period activates pq")
        self.generatetoaddress(node, PERIOD, addr)
        assert_equal(node.getblockcount(), 4 * PERIOD)
        dep = self.pq(node)
        assert_equal(dep["bip9"]["status"], "active")
        assert_equal(dep["active"], True)

    def pq(self, node):
        return node.getdeploymentinfo()["deployments"]["pq"]

    def mine_nonsignalling_aux(self, node, count):
        for _ in range(count):
            tip = node.getblock(node.getbestblockhash())
            height = tip["height"] + 1
            block = create_block(int(tip["hash"], 16), create_coinbase(height), tip["time"] + 1)
            block.nVersion = BASE_VERSION
            block.mark_auxpow()
            block.attach_auxpow(grind=True)
            assert_equal(block.nVersion, aux_version(BASE_VERSION))
            reason = node.submitblock(block.serialize().hex())
            assert_equal(reason, None)


if __name__ == "__main__":
    AuxpowVersionBitsTest(__file__).main()
