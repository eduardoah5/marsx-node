#!/usr/bin/env python3
# Copyright (c) 2026 The MarsX developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""AuxPoW stays off until height 1,344, including when regtest is told to use that height.

Native blocks are accepted on both sides of the boundary.
"""

from test_framework.blocktools import (
    create_block,
    create_coinbase,
)
from test_framework.messages import (
    CHAIN_ID,
)
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import (
    assert_equal,
)
from test_framework.auxpow_testing import mineAuxpowBlock


ACTIVATION = 1344


class AuxpowActivationTest(BitcoinTestFramework):
    def set_test_params(self):
        self.num_nodes = 1
        self.setup_clean_chain = True
        self.extra_args = [[f"-auxpowstartheight={ACTIVATION}"]]

    def skip_test_if_missing_module(self):
        self.skip_if_no_wallet()

    def run_test(self):
        node = self.nodes[0]
        addr = node.getnewaddress()

        self.log.info("An aux block at height 1 is rejected")
        self.mine_aux(node, "auxpow-inactive")
        assert_equal(node.getblockcount(), 0)

        self.log.info("Native blocks stop on the block before the last pre-activation height")
        # AuxPoW is allowed at height 1,344 (nHeight < nAuxpowStartHeight rejects
        # earlier blocks). The block mined on top of 1,342 is height 1,343.
        self.generatetoaddress(node, ACTIVATION - 2, addr)
        assert_equal(node.getblockcount(), ACTIVATION - 2)

        self.log.info("AuxPoW is still inactive on the last block before 1,344")
        self.mine_aux(node, "auxpow-inactive")
        assert_equal(node.getblockcount(), ACTIVATION - 2)

        self.generatetoaddress(node, 1, addr)
        assert_equal(node.getblockcount(), ACTIVATION - 1)
        assert "auxpow" not in node.getblock(node.getbestblockhash())

        self.log.info("The block at height 1,344 may be merge-mined")
        info = node.createauxblock(addr)
        assert_equal(info["chainid"], CHAIN_ID)
        assert_equal(info["height"], ACTIVATION)
        aux_hash = mineAuxpowBlock(node, addr)
        assert_equal(node.getblockcount(), ACTIVATION)
        assert_equal(node.getbestblockhash(), aux_hash)
        assert "auxpow" in node.getblock(aux_hash)

        self.log.info("A native block is still accepted after activation")
        native = self.generatetoaddress(node, 1, addr)[0]
        assert "auxpow" not in node.getblock(native)

    def mine_aux(self, node, result):
        tip = node.getblock(node.getbestblockhash())
        block = create_block(int(tip["hash"], 16), create_coinbase(tip["height"] + 1), tip["time"] + 1)
        block.mark_auxpow()
        block.attach_auxpow(grind=True)
        assert_equal(node.submitblock(block.serialize().hex()), result)


if __name__ == "__main__":
    AuxpowActivationTest(__file__).main()
