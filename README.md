# MarsX

MarsX is a planned Bitcoin Core fork with a fixed supply of exactly 1,000,000 MarsX. This repository holds the settled parameters and the MarsX node. The node is the Namecoin Core import described under [Origin and License](#origin-and-license).

**Status: pre-alpha, skeleton only.**

The full settled specification is in [docs/SPEC.md](docs/SPEC.md).

## Parameters

- Binaries: `marsxd`, `marsx-cli`, `marsx-qt`
- Data directory: `~/.marsx`
- Config file: `marsx.conf`
- User agent: `/MarsX:10.26.2026/` (confirmed)
- Supply: exactly 1,000,000 MarsX. Reward blocks are heights 1..850,000 (confirmed). The 9.72080 bonus is paid at height 850,000. Genesis does not count, and its coinbase stays unspendable. Issuance ends in 2051, about 24.9 years after launch.
- Block interval: 925 seconds (15 minutes, 25 seconds), confirmed. Block timestamps are UTC Unix time, with the median of the previous 11 blocks and a 2-hour future limit.
- Difficulty: moves every block, by at most 4×. Mainnet height 1 opens at compact nBits `0x1a059070` (one Antminer S9 at about 14 TH/s and the 925 s spacing). The easiest mainnet target is difficulty 1 (`0x1d00ffff`). Testnet and testnet4 are `0x1e00ffff`, which a CPU can mine. The 2,880-block figure is a lookback for template time, not the retarget window.
- Proof of work: double SHA-256 of the block header, mined by this chain's own miners from genesis. AuxPoW merge-mining is not valid. A solo SHA-256 chain is exposed to rented-hashpower 51% attacks.
- Blocks: 1 MB raw / 4,000,000 weight units. Coinbase maturity is 100 blocks (about 25.7 hours).
- Addresses: Bech32 and Bech32m. Human-readable parts are confirmed and distinct per network: mainnet `marsx` (`marsx1...`), testnet `tmarsx` (`tmarsx1...`), testnet4 `t4marsx` (`t4marsx1...`), signet `smarsx` (`smarsx1...`), regtest `rmarsx` (`rmarsx1...`). The ticker `MarsX` is confirmed. Amounts use 8 decimal places, confirmed (1 MarsX = 100,000,000 solcents; one solcent is 1e-8 MarsX, the same size as Bitcoin's satoshi).
- Launch: 26 October 2026. Genesis timestamp `1792972800` (2026-10-26 00:00:00 UTC). Who runs the first nodes is Satoshi-style, exactly one node at launch (confirmed, 22 October 2026). At launch there is exactly one node, Eduardo's own machine. No additional seed nodes run by anyone else on day one. Others may join later by choosing to run nodes; no one assigned. Eduardo is the sole miner for 1,344 blocks after launch (14 days, 9 hours, 20 minutes at 925 seconds), confirmed 22 October 2026. Other miners can join after that. Consensus does not restrict who can mine. The window is launch policy: he keeps the node address private and leaves seeds disabled until then, then shares the address and enables seeds.
- Governance: after a failed vote, the same proposal waits 480 blocks (5 days, 3 hours, 20 minutes) before it can be submitted again. That cooldown is confirmed. It replaces the earlier suggestion of no waiting period. Submitting a proposal requires a coin deposit, confirmed 23 October 2026. This reverses the 22 October 2026 decision that the deposit was none. The coins stay locked while the proposal is live and are returned whether it passes or fails. The deposit is the spam limit, in place of a one-entry-per-person ban. A person may submit more than one proposal by locking a deposit for each. The amount equals one block subsidy at the submission height (1.74985 MarsX in era 1 through 0.71673856 in era 5). The coins unlock after the 480-block cooldown (5 days, 3 hours, 20 minutes) that follows the vote's end, not when the vote ends. After height 850,000 the subsidy is 0, so what the deposit is then, and whether the 9.72080 bonus at height 850,000 counts as one block reward, are open. When a proposal passes, operators download and upgrade to the release themselves. There is no auto-update. Version-bit signaling, the coin-stake fallback, the 192-block wait (2 days, 1 hour, 20 minutes), and the 672-block grace (7 days, 4 hours, 40 minutes) stay confirmed. Whether manual delivery replaces version-bit activation inside the upgraded software is open.

Node source is [`src/namecoin-core/`](src/namecoin-core/README.md). See [Origin and License](#origin-and-license). DNS seeds are `seed.marsx2051.com` (mainnet) and `testnet-seed.marsx2051.com` (testnet and testnet4). The crawler setup is in [src/namecoin-core/contrib/seeder/README.md](src/namecoin-core/contrib/seeder/README.md). Seeds stay unpublished during the first 1,344 blocks (14 days, 9 hours, 20 minutes). `4d61727358.com` is a reserved backup domain owned by Eduardo and is not an active seed. The default signet challenge is the 1-of-2 script in [docs/SPEC.md](docs/SPEC.md). Network magic is confirmed: mainnet `4D415253` (MARS), testnet `4D415254` (MART), testnet4 `4D415255` (MARU), regtest `4D415252` (MARR), and signet `49BE89F4` (derived from that challenge). Network ports replace the Litecoin-overlapping defaults: mainnet P2P 37421 / RPC 37420, testnet 37431 / 37430, testnet4 37441 / 37440, signet 37451 / 37450, and regtest 37461 / 37460. The onion port is the peer port plus one.

## Origin and License

MarsX Core is a fork of [Namecoin Core](https://github.com/namecoin/namecoin-core) `nc31.1`, which is derived from [Bitcoin Core](https://github.com/bitcoin/bitcoin). The Namecoin developers and the Bitcoin Core developers are the original authors of that code.

MarsX Core is released under the MIT license, the same license as Namecoin Core and Bitcoin Core. Both upstream projects are MIT. This project is not GPL. The node license, including the Bitcoin Core copyright lines Namecoin Core shipped, is [src/namecoin-core/COPYING](src/namecoin-core/COPYING). A MarsX developers line is added there and is not a replacement. The documentation in this repository is under [LICENSE](LICENSE), also MIT.
