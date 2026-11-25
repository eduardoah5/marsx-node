#!/usr/bin/env python3
# Copyright (c) 2026 The MarsX developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""AuxPoW acceptance and the launch-period reorg limit.

Regtest overrides:
- -auxpowstartheight=4 so a merge-mined block is rejected before that
  height and accepted once the tip reaches it. Native blocks stay valid
  on both sides of the boundary.
- -maxreorgdepth=2, -reorgfinalityheight=30, and -reorgtaperblocks=0 so a
  3-block reorg is refused while the tip is below height 30 and accepted
  once the tip reaches it. The taper is covered by feature_reorg_taper.py.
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


AUXPOW_START = 4
MAX_REORG = 2
FINALITY_HEIGHT = 30


class AuxpowFinalityTest(BitcoinTestFramework):
    def set_test_params(self):
        self.num_nodes = 2
        self.setup_clean_chain = True
        args = [
            f"-auxpowstartheight={AUXPOW_START}",
            f"-maxreorgdepth={MAX_REORG}",
            f"-reorgfinalityheight={FINALITY_HEIGHT}",
            "-reorgtaperblocks=0",
        ]
        self.extra_args = [args[:], args[:]]

    def skip_test_if_missing_module(self):
        self.skip_if_no_wallet()

    def run_test(self):
        node = self.nodes[0]
        other = self.nodes[1]
        addr = node.getnewaddress()
        # Distinct coinbases, so two nodes that start from the same tip do not
        # grind out the same header and turn a "reorg" into a plain extension.
        other_addr = other.getnewaddress()

        self.log.info("AuxPoW before the start height is rejected; a native block is not")
        self.mine_aux_manually(node, chain_id=CHAIN_ID, result="auxpow-inactive")
        assert_equal(node.getblockcount(), 0)
        native = self.generatetoaddress(node, 1, addr)[0]
        assert_equal(node.getblockcount(), 1)
        assert "auxpow" not in node.getblock(native)
        # Heights 1..3 are still before the start. One more native block keeps
        # the chain on solo proof of work.
        self.generatetoaddress(node, AUXPOW_START - 2, addr)
        assert_equal(node.getblockcount(), AUXPOW_START - 1)
        self.sync_all()

        self.log.info("An aux-mined block is accepted once AuxPoW is active")
        info = node.createauxblock(addr)
        assert_equal(info["chainid"], CHAIN_ID)
        assert_equal(info["height"], AUXPOW_START)
        aux_hash = mineAuxpowBlock(node, addr)
        assert_equal(node.getbestblockhash(), aux_hash)
        aux_block = node.getblock(aux_hash)
        assert "auxpow" in aux_block
        assert_equal(aux_block["version"] & 0x100, 0x100)
        assert_equal(aux_block["version"] // 0x10000, CHAIN_ID)
        self.sync_all()

        self.log.info("A native block is still accepted after an aux block")
        native_after = self.generatetoaddress(node, 1, addr)[0]
        assert "auxpow" not in node.getblock(native_after)
        self.sync_all()
        assert_equal(other.getbestblockhash(), native_after)

        self.log.info("An aux block with the wrong chain id is rejected")
        tip_hash = node.getbestblockhash()
        self.mine_aux_manually(node, chain_id=2, result="bad-auxpow-chainid")
        assert_equal(node.getbestblockhash(), tip_hash)

        self.log.info("A reorg of one block is allowed inside the launch window")
        self.disconnect_nodes(0, 1)
        self.generatetoaddress(node, 1, addr, sync_fun=self.no_op)
        winner = self.generatetoaddress(other, 2, other_addr, sync_fun=self.no_op)[-1]
        self.connect_nodes(0, 1)
        self.sync_blocks()
        assert_equal(node.getbestblockhash(), winner)
        assert node.getblockcount() < FINALITY_HEIGHT

        self.log.info("A deeper reorg is refused, and the node warns")
        self.disconnect_nodes(0, 1)
        kept = self.generatetoaddress(node, MAX_REORG + 1, addr, sync_fun=self.no_op)[-1]
        competing = self.generatetoaddress(other, MAX_REORG + 2, other_addr, sync_fun=self.no_op)[-1]
        assert node.getblockcount() < FINALITY_HEIGHT
        self.connect_nodes(0, 1)
        self.wait_until(lambda: self.tip_status(node, competing) in ("valid-fork", "valid-headers"))
        assert_equal(node.getbestblockhash(), kept)
        warnings = node.getnetworkinfo()["warnings"]
        assert any("Refused to reorganize" in warning for warning in warnings)

        self.log.info("The same depth is accepted once the launch window has ended")
        self.disconnect_nodes(0, 1)
        short = FINALITY_HEIGHT - node.getblockcount()
        assert short > 0
        self.generatetoaddress(node, short, addr, sync_fun=self.no_op)
        assert_equal(node.getblockcount(), FINALITY_HEIGHT)
        extra = node.getblockcount() - other.getblockcount() + 1
        assert extra > 0
        self.generatetoaddress(other, extra, other_addr, sync_fun=self.no_op)
        assert other.getblockcount() > node.getblockcount()
        # The fork is still deeper than the limit. The window is what changed.
        assert node.getblockcount() - self.fork_depth_floor(node, other) > MAX_REORG
        self.connect_nodes(0, 1)
        self.sync_blocks()
        assert_equal(node.getbestblockhash(), other.getbestblockhash())
        assert_equal(node.getblockcount(), other.getblockcount())

    def mine_aux_manually(self, node, chain_id, result):
        tip = node.getblock(node.getbestblockhash())
        block = create_block(int(tip["hash"], 16), create_coinbase(tip["height"] + 1), tip["time"] + 1)
        block.mark_auxpow()
        block.set_chain_id(chain_id)
        block.attach_auxpow(grind=True)
        assert_equal(node.submitblock(block.serialize().hex()), result)

    def tip_status(self, node, blockhash):
        for tip in node.getchaintips():
            if tip["hash"] == blockhash:
                return tip["status"]
        return None

    def fork_depth_floor(self, node, other):
        """Height of the last block the two tips still share."""
        node_hash = node.getbestblockhash()
        other_hash = other.getbestblockhash()
        node_height = node.getblockcount()
        other_height = other.getblockcount()
        while node_hash != other_hash:
            if node_height > other_height:
                node_height -= 1
                node_hash = node.getblockheader(node_hash)["previousblockhash"]
            else:
                other_height -= 1
                other_hash = other.getblockheader(other_hash)["previousblockhash"]
        return node_height


if __name__ == "__main__":
    AuxpowFinalityTest(__file__).main()
