#!/usr/bin/env python3
# Copyright (c) 2026 The MarsX developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Launch checkpoints reject a heavier chain that forks below the pin.

A fresh node is given the honest block hash at height 8. A longer chain
that diverges at height 3 is not adopted at or past that height.
"""

from test_framework.blocktools import (
    create_block,
    create_coinbase,
)
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import (
    assert_equal,
)


CHECKPOINT_HEIGHT = 8


class CheckpointTest(BitcoinTestFramework):
    def set_test_params(self):
        self.num_nodes = 2
        self.setup_clean_chain = True

    def skip_test_if_missing_module(self):
        self.skip_if_no_wallet()

    def run_test(self):
        node = self.nodes[0]
        fresh = self.nodes[1]
        addr = node.getnewaddress()

        self.disconnect_nodes(0, 1)
        self.generatetoaddress(node, 16, addr, sync_fun=self.no_op)
        honest_tip = node.getbestblockhash()
        checkpoint = node.getblockhash(CHECKPOINT_HEIGHT)

        self.log.info("Restart the second node with the height-8 checkpoint")
        self.restart_node(1, extra_args=[f"-testcheckpoint={CHECKPOINT_HEIGHT}:{checkpoint}"])
        assert_equal(fresh.getblockcount(), 0)

        self.log.info("A heavier chain that forks below the checkpoint is rejected at the pin")
        fork_height = 3
        for height in range(1, fork_height + 1):
            fresh.submitblock(node.getblock(node.getblockhash(height), 0))
        assert_equal(fresh.getblockcount(), fork_height)
        alt = self.alt_chain(node, fork_height=fork_height, length=20)
        pin = alt[CHECKPOINT_HEIGHT - fork_height - 1]
        rejected = None
        for block in alt:
            result = fresh.submitblock(block.serialize().hex())
            if block.hash_hex == pin.hash_hex:
                rejected = result
        assert_equal(rejected, "checkpoint-mismatch")
        assert fresh.getblockcount() < CHECKPOINT_HEIGHT
        assert fresh.getbestblockhash() != alt[-1].hash_hex

        self.log.info("The honest chain, which contains the checkpoint, is accepted")
        for height in range(1, 17):
            raw = node.getblock(node.getblockhash(height), 0)
            fresh.submitblock(raw)
        assert_equal(fresh.getbestblockhash(), honest_tip)
        assert_equal(fresh.getblockhash(CHECKPOINT_HEIGHT), checkpoint)

    def alt_chain(self, node, fork_height, length):
        tip = int(node.getblockhash(fork_height), 16)
        stamp = node.getblock(node.getblockhash(fork_height))["time"] + 1
        blocks = []
        for height in range(fork_height + 1, fork_height + 1 + length):
            block = create_block(tip, create_coinbase(height), stamp)
            block.solve()
            blocks.append(block)
            tip = block.hash_int
            stamp += 1
        return blocks


if __name__ == "__main__":
    CheckpointTest(__file__).main()
