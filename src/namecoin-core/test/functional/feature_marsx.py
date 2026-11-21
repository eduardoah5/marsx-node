#!/usr/bin/env python3
# Copyright (c) 2026 The MarsX developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""MarsX consensus behavior that can be checked on regtest.

Blocks are solo-mined. CBlock.solve grinds the header nonce. No parent chain is involved.

Regtest sets fPowNoRetargeting, so this test checks that difficulty does
not move. Mainnet, testnet, and testnet4 retarget every block, clamped to 4x.
The opening mainnet target is one Antminer S9 at the 925 s spacing.

These decisions are documentation only. The node does not enforce them,
so this test does not look for a rule:
- failed-vote cooldown is 480 blocks (5 days, 3 hours, 20 minutes)
- grace after a passed force vote is 672 blocks (7 days, 4 hours, 40 minutes)
- a proposal deposit is none
- launch is exactly one node
"""

from decimal import Decimal

from test_framework.address import program_to_witness
from test_framework.blocktools import (
    COINBASE_MATURITY,
    create_block,
    create_coinbase,
    marsx_subsidy,
    MARSX_ERA_SUBSIDY,
    MARSX_FINAL_BLOCK_BONUS,
    MARSX_SUBSIDY_BLOCK_COUNT,
)
from test_framework.messages import (
    COIN,
)
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import (
    assert_equal,
    assert_raises_rpc_error,
)


# Confirmed retarget parameters. Regtest does not apply them.
MARSX_POW_SPACING = 925
MARSX_POW_INTERVAL = 2880
MARSX_POW_TIMESPAN = MARSX_POW_SPACING * MARSX_POW_INTERVAL
ERA1 = Decimal("1.74985000")
GENESIS_COINBASE = ERA1  # serialized era-1 amount; not a reward-schedule payment


class MarsXConsensusTest(BitcoinTestFramework):
    def set_test_params(self):
        self.num_nodes = 2
        self.setup_clean_chain = True

    def skip_test_if_missing_module(self):
        self.skip_if_no_wallet()

    def run_test(self):
        self.log.info("Issuance schedule, including the bonus at height 850,000")
        self.check_subsidy_schedule()

        self.log.info("Eight decimal places and regtest / mainnet address prefixes")
        self.check_amounts_and_hrp()

        node = self.nodes[0]
        self.log.info("Genesis is a normal header")
        genesis = node.getblock(node.getblockhash(0), 2)
        assert_equal(genesis["height"], 0)
        assert "auxpow" not in genesis
        assert_equal(genesis["tx"][0]["vout"][0]["value"], GENESIS_COINBASE)
        assert_equal(genesis["tx"][0]["vout"][0]["scriptPubKey"]["type"], "nulldata")
        assert_equal(marsx_subsidy(0), 0)

        # The genesis timestamp is 2026-10-26. Once the wall clock is later
        # than that, a tip at genesis time is inside the initial-block-download
        # window and is not announced, so the second node never sees height 1.
        # Park both nodes on the genesis clock before the first block.
        for n in self.nodes:
            n.setmocktime(1792972800 + 2)

        self.log.info("Height 1 is accepted with header proof of work")
        tip = node.getblock(node.getbestblockhash())
        bare = create_block(int(tip["hash"], 16), create_coinbase(tip["height"] + 1), tip["time"] + 1)
        assert not bare.is_auxpow()
        bare.solve()
        assert_equal(node.submitblock(bare.serialize().hex()), None)
        self.check_block_reward(node, 1, ERA1)

        self.log.info("Two regtest nodes sync")
        self.sync_all()
        assert_equal(self.nodes[1].getblockcount(), self.nodes[0].getblockcount())
        assert_equal(self.nodes[1].getbestblockhash(), self.nodes[0].getbestblockhash())
        # Later blocks should carry the wall clock, so the tip leaves IBD
        # and wallet transactions are announced.
        for n in self.nodes:
            n.setmocktime(0)

        self.log.info("Coinbase maturity is 100 confirmations")
        self.check_coinbase_maturity()

        self.log.info("Regtest difficulty does not retarget (mainnet moves every block, at most 4x)")
        self.check_regtest_no_retarget()

        self.log.info("generatetoaddress extends the chain without a parent header")
        self.check_solo_mine()

    def check_subsidy_schedule(self):
        assert_equal(MARSX_POW_SPACING, 925)
        assert_equal(MARSX_POW_INTERVAL, 2880)
        assert_equal(MARSX_POW_TIMESPAN, 925 * 2880)
        # 2,880-block timespan is the getblocktemplate lookback, not the retarget.
        assert_equal(MARSX_POW_TIMESPAN * 9 // 10, 2_397_600)
        assert_equal(MARSX_POW_TIMESPAN * 11 // 10, 2_930_400)

        assert_equal(marsx_subsidy(0), 0)
        assert_equal(marsx_subsidy(1), MARSX_ERA_SUBSIDY[0])
        assert_equal(marsx_subsidy(170_000), MARSX_ERA_SUBSIDY[0])
        assert_equal(marsx_subsidy(170_001), MARSX_ERA_SUBSIDY[1])
        assert_equal(marsx_subsidy(340_000), MARSX_ERA_SUBSIDY[1])
        assert_equal(marsx_subsidy(340_001), MARSX_ERA_SUBSIDY[2])
        assert_equal(marsx_subsidy(510_000), MARSX_ERA_SUBSIDY[2])
        assert_equal(marsx_subsidy(510_001), MARSX_ERA_SUBSIDY[3])
        assert_equal(marsx_subsidy(680_000), MARSX_ERA_SUBSIDY[3])
        assert_equal(marsx_subsidy(680_001), MARSX_ERA_SUBSIDY[4])
        assert_equal(marsx_subsidy(849_999), MARSX_ERA_SUBSIDY[4])
        assert_equal(marsx_subsidy(850_000), MARSX_ERA_SUBSIDY[4] + MARSX_FINAL_BLOCK_BONUS)
        assert_equal(marsx_subsidy(850_001), 0)
        assert_equal(MARSX_SUBSIDY_BLOCK_COUNT, 850_000)

        total = sum(marsx_subsidy(height) for height in range(0, 850_002))
        assert_equal(total, 1_000_000 * COIN)

    def check_amounts_and_hrp(self):
        assert_equal(COIN, 100_000_000)
        # Eight decimal places: the era-1 reward is an integer number of base units.
        assert_equal(int(ERA1 * COIN), MARSX_ERA_SUBSIDY[0])
        assert ERA1.as_tuple().exponent >= -8

        regtest_addr = self.nodes[0].getnewaddress()
        assert regtest_addr.startswith("rmarsx1")
        main_addr = program_to_witness(0, "11" * 20, main=True)
        assert main_addr.startswith("marsx1")
        # Regtest does not treat a mainnet marsx1 address as valid.
        assert_equal(self.nodes[0].validateaddress(main_addr)["isvalid"], False)

    def check_block_reward(self, node, height, expected):
        block = node.getblock(node.getblockhash(height), 2)
        assert "auxpow" not in block
        assert_equal(block["tx"][0]["vout"][0]["value"], expected)

    def check_regtest_no_retarget(self):
        node = self.nodes[0]
        bits_before = node.getblock(node.getbestblockhash())["bits"]
        # A gap far outside ±10% of the 2,664,000 s timespan must not move regtest bits.
        stamp = node.getblock(node.getbestblockhash())["time"] + MARSX_POW_TIMESPAN * 4
        for n in self.nodes:
            n.setmocktime(stamp)
        self.generate(node, 4)
        self.sync_all()
        for height in range(1, node.getblockcount() + 1):
            assert_equal(node.getblock(node.getblockhash(height))["bits"], bits_before)
        assert_equal(self.nodes[1].getbestblockhash(), node.getbestblockhash())

    def check_coinbase_maturity(self):
        node = self.nodes[0]
        other = self.nodes[1]
        # Height 1 paid an anyone-can-spend coinbase, so the wallet is empty.
        assert_equal(node.getbalance(), 0)
        miner = node.getnewaddress()
        dest = other.getnewaddress()
        block_hash = self.generatetoaddress(node, 1, miner)[0]
        coinbase_txid = node.getblock(block_hash)["tx"][0]
        self.sync_all()
        assert_equal(node.gettransaction(coinbase_txid)["confirmations"], 1)
        assert_equal(node.getbalance(), 0)
        assert_raises_rpc_error(-6, "Insufficient funds", node.sendtoaddress, dest, Decimal("0.1"))

        # 100 confirmations is still immature. The next block makes it spendable.
        self.generatetoaddress(node, COINBASE_MATURITY - 1, miner)
        self.sync_all()
        assert_equal(node.gettransaction(coinbase_txid)["confirmations"], COINBASE_MATURITY)
        assert_equal(node.getbalance(), 0)
        self.generatetoaddress(node, 1, miner)
        self.sync_all()
        assert_equal(node.gettransaction(coinbase_txid)["confirmations"], COINBASE_MATURITY + 1)
        assert_equal(node.getbalance(), ERA1)
        txid = node.sendtoaddress(dest, Decimal("0.1"))
        self.sync_all()
        assert_equal(other.getrawmempool(), [txid])

    def check_solo_mine(self):
        node = self.nodes[0]
        assert_raises_rpc_error(-32601, "Method not found", node.createauxblock, node.getnewaddress())
        addr = node.getnewaddress()
        block_hash = self.generatetoaddress(node, 1, addr)[0]
        self.sync_all()
        assert_equal(self.nodes[1].getbestblockhash(), block_hash)
        mined = self.nodes[1].getblock(block_hash)
        assert "auxpow" not in mined


if __name__ == "__main__":
    MarsXConsensusTest(__file__).main()
