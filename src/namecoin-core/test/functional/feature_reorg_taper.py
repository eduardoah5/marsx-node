#!/usr/bin/env python3
# Copyright (c) 2026 The MarsX developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""The reorg limit stays flat, then grows, then turns off.

Regtest overrides, so the numbers are small:
- flat limit 2 below height 8
- linear toward 6 across the next 8 blocks
- off at height 16

At tip 13 the limit is 4, so a 5-block reorg is refused. At tip 16 the
rule is off and a deeper reorg is accepted.
"""

from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import (
    assert_equal,
)


class ReorgTaperTest(BitcoinTestFramework):
    def set_test_params(self):
        self.num_nodes = 2
        self.setup_clean_chain = True
        args = [
            "-maxreorgdepth=2",
            "-reorgfinalityheight=8",
            "-reorgtaperblocks=8",
            "-reorgdepthceiling=6",
        ]
        self.extra_args = [list(args), list(args)]

    def skip_test_if_missing_module(self):
        self.skip_if_no_wallet()

    def run_test(self):
        node = self.nodes[0]
        other = self.nodes[1]
        addr = node.getnewaddress()
        other_addr = other.getnewaddress()

        self.generatetoaddress(node, 8, addr)
        self.sync_all()
        assert_equal(node.getblockcount(), 8)

        self.log.info("Inside the taper, a reorg deeper than the grown limit is refused")
        self.disconnect_nodes(0, 1)
        kept = self.generatetoaddress(node, 5, addr, sync_fun=self.no_op)[-1]
        competing = self.generatetoaddress(other, 6, other_addr, sync_fun=self.no_op)[-1]
        # Tip 13, progressed 5, limit = 2 + (6 - 2) * 5 / 8 = 4. Depth is 5.
        assert_equal(node.getblockcount(), 13)
        self.connect_nodes(0, 1)
        self.wait_until(lambda: self.tip_status(node, competing) in ("valid-fork", "valid-headers"))
        assert_equal(node.getbestblockhash(), kept)
        warnings = node.getnetworkinfo()["warnings"]
        assert any("Refused to reorganize" in warning for warning in warnings)

        self.log.info("Once the tip reaches the end of the taper, the same fork is allowed")
        self.disconnect_nodes(0, 1)
        self.generatetoaddress(node, 16 - node.getblockcount(), addr, sync_fun=self.no_op)
        assert_equal(node.getblockcount(), 16)
        extra = node.getblockcount() - other.getblockcount() + 1
        heavier = self.generatetoaddress(other, extra, other_addr, sync_fun=self.no_op)[-1]
        self.connect_nodes(0, 1)
        self.sync_blocks()
        assert_equal(node.getbestblockhash(), heavier)
        assert_equal(other.getbestblockhash(), heavier)

    def tip_status(self, node, blockhash):
        for tip in node.getchaintips():
            if tip["hash"] == blockhash:
                return tip["status"]
        return None


if __name__ == "__main__":
    ReorgTaperTest(__file__).main()
