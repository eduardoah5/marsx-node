#!/usr/bin/env python3
# Copyright (c) 2018-present The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Test the deriveaddresses rpc call."""
from test_framework.test_framework import BitcoinTestFramework
from test_framework.descriptors import descsum_create
from test_framework.util import assert_equal, assert_raises_rpc_error

class DeriveaddressesTest(BitcoinTestFramework):
    def set_test_params(self):
        self.num_nodes = 1

    def run_test(self):
        assert_raises_rpc_error(-5, "Missing checksum", self.nodes[0].deriveaddresses, "a")

        descriptor = "wpkh(tmxvR5a1ajtL7B3XiT65wEYMkR7335EF6rnfkm7o4AZ4kpqD2NwSukfYAskLkqYQH8waSeTk78dWC2cw6csSsBu2dTW8oz754bjs8i57ZhsAvNP/1/1/0)#pcfggu6y"
        address = "rmarsx1qjqmxmkpmxt80xz4y3746zgt0q3u3ferrdkuh5j"
        assert_equal(self.nodes[0].deriveaddresses(descriptor), [address])

        descriptor = descriptor[:-9]
        assert_raises_rpc_error(-5, "Missing checksum", self.nodes[0].deriveaddresses, descriptor)

        descriptor_pubkey = "wpkh(tmxbWnyZwF678tGCzqBL71GtaevvmoTdG1DNG7ww2o4M7KkgHWuKs5trfABXqJHdNPRrk2sCJA7vXukQT1QoTzsRjQoyLefBjK8qBiHqkM72qFp/1/1/0)#5p29e79v"
        address = "rmarsx1qjqmxmkpmxt80xz4y3746zgt0q3u3ferrdkuh5j"
        assert_equal(self.nodes[0].deriveaddresses(descriptor_pubkey), [address])

        ranged_descriptor = "wpkh(tmxvR5a1ajtL7B3XiT65wEYMkR7335EF6rnfkm7o4AZ4kpqD2NwSukfYAskLkqYQH8waSeTk78dWC2cw6csSsBu2dTW8oz754bjs8i57ZhsAvNP/1/1/*)#utvm4lu4"
        assert_equal(self.nodes[0].deriveaddresses(ranged_descriptor, [1, 2]), ["rmarsx1qhku5rq7jz8ulufe2y6fkcpnlvpsta7rqfk595z", "rmarsx1qpgptk2gvshyl0s9lqshsmx932l9ccsv2xh2ryx"])
        assert_equal(self.nodes[0].deriveaddresses(ranged_descriptor, 2), [address, "rmarsx1qhku5rq7jz8ulufe2y6fkcpnlvpsta7rqfk595z", "rmarsx1qpgptk2gvshyl0s9lqshsmx932l9ccsv2xh2ryx"])

        ranged_descriptor = descsum_create("wpkh(tmxvR5a1ajtL7B3XiT65wEYMkR7335EF6rnfkm7o4AZ4kpqD2NwSukfYAskLkqYQH8waSeTk78dWC2cw6csSsBu2dTW8oz754bjs8i57ZhsAvNP/1/<0;1>/*)")
        assert_equal(self.nodes[0].deriveaddresses(ranged_descriptor, [1, 2]), [["rmarsx1q7c8mdmdktrzs8xgpjmqw90tjn65j5a3ywv55g4", "rmarsx1qs6n37uzu0v0qfzf0r0csm0dwa7prc0v5q7d8af"], ["rmarsx1qhku5rq7jz8ulufe2y6fkcpnlvpsta7rqfk595z", "rmarsx1qpgptk2gvshyl0s9lqshsmx932l9ccsv2xh2ryx"]])

        assert_raises_rpc_error(-8, "Range should not be specified for an un-ranged descriptor", self.nodes[0].deriveaddresses, descsum_create("wpkh(tmxvR5a1ajtL7B3XiT65wEYMkR7335EF6rnfkm7o4AZ4kpqD2NwSukfYAskLkqYQH8waSeTk78dWC2cw6csSsBu2dTW8oz754bjs8i57ZhsAvNP/1/1/0)"), [0, 2])

        assert_raises_rpc_error(-8, "Range must be specified for a ranged descriptor", self.nodes[0].deriveaddresses, descsum_create("wpkh(tmxvR5a1ajtL7B3XiT65wEYMkR7335EF6rnfkm7o4AZ4kpqD2NwSukfYAskLkqYQH8waSeTk78dWC2cw6csSsBu2dTW8oz754bjs8i57ZhsAvNP/1/1/*)"))

        assert_raises_rpc_error(-8, "End of range is too high", self.nodes[0].deriveaddresses, descsum_create("wpkh(tmxvR5a1ajtL7B3XiT65wEYMkR7335EF6rnfkm7o4AZ4kpqD2NwSukfYAskLkqYQH8waSeTk78dWC2cw6csSsBu2dTW8oz754bjs8i57ZhsAvNP/1/1/*)"), 10000000000)

        assert_raises_rpc_error(-8, "Range is too large", self.nodes[0].deriveaddresses, descsum_create("wpkh(tmxvR5a1ajtL7B3XiT65wEYMkR7335EF6rnfkm7o4AZ4kpqD2NwSukfYAskLkqYQH8waSeTk78dWC2cw6csSsBu2dTW8oz754bjs8i57ZhsAvNP/1/1/*)"), [1000000000, 2000000000])

        assert_raises_rpc_error(-8, "Range specified as [begin,end] must not have begin after end", self.nodes[0].deriveaddresses, descsum_create("wpkh(tmxvR5a1ajtL7B3XiT65wEYMkR7335EF6rnfkm7o4AZ4kpqD2NwSukfYAskLkqYQH8waSeTk78dWC2cw6csSsBu2dTW8oz754bjs8i57ZhsAvNP/1/1/*)"), [2, 0])

        assert_raises_rpc_error(-8, "Range should be greater or equal than 0", self.nodes[0].deriveaddresses, descsum_create("wpkh(tmxvR5a1ajtL7B3XiT65wEYMkR7335EF6rnfkm7o4AZ4kpqD2NwSukfYAskLkqYQH8waSeTk78dWC2cw6csSsBu2dTW8oz754bjs8i57ZhsAvNP/1/1/*)"), [-1, 0])

        combo_descriptor = descsum_create("combo(tmxvR5a1ajtL7B3XiT65wEYMkR7335EF6rnfkm7o4AZ4kpqD2NwSukfYAskLkqYQH8waSeTk78dWC2cw6csSsBu2dTW8oz754bjs8i57ZhsAvNP/1/1/0)")
        assert_equal(self.nodes[0].deriveaddresses(combo_descriptor), ["WbpZPMG1AUTbv3s8tzMh2Wcd4e1qoTZtKq", address, "hbULQr4A5WpQANDgU3QggzPkdKDFApr2Ps"])

        # P2PK does not have a valid address
        assert_raises_rpc_error(-5, "Descriptor does not have a corresponding address", self.nodes[0].deriveaddresses, descsum_create("pk(tmxvR5a1ajtL7B3XiT65wEYMkR7335EF6rnfkm7o4AZ4kpqD2NwSukfYAskLkqYQH8waSeTk78dWC2cw6csSsBu2dTW8oz754bjs8i57ZhsAvNP)"))

        # Before #26275, bitcoind would crash when deriveaddresses was
        # called with derivation index 2147483647, which is the maximum
        # positive value of a signed int32, and - currently - the
        # maximum value that the deriveaddresses bitcoin RPC call
        # accepts as derivation index.
        assert_equal(self.nodes[0].deriveaddresses(descsum_create("wpkh(tmxvR5a1ajtL7B3XiT65wEYMkR7335EF6rnfkm7o4AZ4kpqD2NwSukfYAskLkqYQH8waSeTk78dWC2cw6csSsBu2dTW8oz754bjs8i57ZhsAvNP/1/1/*)"), [2147483647, 2147483647]), ["rmarsx1qtzs23vgzpreks5gtygwxf8tv5rldxvvsc2qz0w"])

        hardened_without_privkey_descriptor = descsum_create("wpkh(tmxbWnyZwF678tGCzqBL71GtaevvmoTdG1DNG7ww2o4M7KkgHWuKs5trfABXqJHdNPRrk2sCJA7vXukQT1QoTzsRjQoyLefBjK8qBiHqkM72qFp/1'/1/0)")
        assert_raises_rpc_error(-5, "Cannot derive script without private keys", self.nodes[0].deriveaddresses, hardened_without_privkey_descriptor)

        bare_multisig_descriptor = descsum_create("multi(1,tmxbWnyZwF678tGCzqBL71GtaevvmoTdG1DNG7ww2o4M7KkgHWuKs5trfABXqJHdNPRrk2sCJA7vXukQT1QoTzsRjQoyLefBjK8qBiHqkM72qFp/1/1/0,tmxbWnyZwF678tGCzqBL71GtaevvmoTdG1DNG7ww2o4M7KkgHWuKs5trfABXqJHdNPRrk2sCJA7vXukQT1QoTzsRjQoyLefBjK8qBiHqkM72qFp/1/1/1)")
        assert_raises_rpc_error(-5, "Descriptor does not have a corresponding address", self.nodes[0].deriveaddresses, bare_multisig_descriptor)

if __name__ == '__main__':
    DeriveaddressesTest(__file__).main()
