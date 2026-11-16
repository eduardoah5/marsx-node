MarsX Core
==========

MarsX is a SHA-256 proof-of-work cryptocurrency that is merge-mined with
Bitcoin through AuxPoW. Its block time is based on the Martian day (sol),
and it has a fixed supply of 1,000,000 MarsX with issuance ending in 2051.

MarsX Core is the reference node and wallet. It is forked from Namecoin Core
`nc31.1` (based on Bitcoin Core 31.1), with all Namecoin name features removed.

What is MarsX?
--------------

- **Proof of work:** SHA-256. Every block after genesis must carry a valid
  AuxPoW header with Bitcoin as the parent chain. Standalone mining is not allowed.
- **AuxPoW chain ID:** `0x4D58` (ASCII "MX")
- **Block spacing:** 925 seconds (about 1/96 sol, roughly 15.4 minutes)
- **Difficulty retarget:** every 2,880 blocks, with at most a ±10% change.
  Testnet and testnet4 minimum difficulty is compact nBits `0x1c0fffff`. Mainnet opens at `0x1a008e71` (floor `0x1a11ce33`) with a 96-block 4x launch retarget through height 2879. The mainnet genesis header is unchanged.
  Genesis hashes are unchanged. Mainnet starting difficulty is still open.
- **Supply:** 1,000,000 MarsX, issued over 5 eras of 170,000 blocks each
  (1.74985, 1.39988, 1.11990400, 0.89592320 and 0.71673856 per block; the
  final reward block, height 850,000, adds a 9.72080 bonus). Reward blocks
  are heights 1..850,000. Genesis does not count. After that, miners earn fees only.
- **Units:** ticker `MarsX`, 8 decimal places, confirmed. 1 MarsX = 100,000,000 solcents. One solcent is 1e-8 MarsX, the same size as Bitcoin's satoshi. The Qt unit label is solcent.
- **Addresses:** Bech32. Each network has its own human-readable part, confirmed
  22 October 2026: mainnet `marsx` (`marsx1...`), testnet `tmarsx` (`tmarsx1...`),
  testnet4 `t4marsx` (`t4marsx1...`), signet `smarsx` (`smarsx1...`), and
  regtest `rmarsx` (`rmarsx1...`). Taproot is active from genesis.
- **Genesis:** timestamp `1792972800` (Oct 26, 2026 00:00 UTC), message
  `10/26/2026 Mars doesn't care if you're ready`. The genesis coinbase is unspendable.
- **Soft-fork signaling:** a window of 1,344 blocks (14 sols) with an 80% threshold. The coin-stake fallback, the 2-sol wait, and the 7-sol grace stay confirmed.
- **Upgrade delivery:** manual, confirmed 23 October 2026. Operators download and upgrade after they see the vote result. There is no auto-update. Whether that also replaces version-bit activation inside the upgraded software is open.
- **Failed-vote cooldown:** 5 sols (480 blocks), confirmed. The same proposal waits that long before it can be submitted again.
- **Proposal deposit:** a coin lock on each live proposal, confirmed 23 October 2026. This reverses the 22 October 2026 decision that the deposit was none. The amount equals one block subsidy at the submission height (1.74985 MarsX in era 1 through 0.71673856 in era 5). The coins unlock after the 5-sol (480-block) cooldown that follows the vote's end, not when the vote ends, and they are returned whether the proposal passes or fails. After height 850,000 the subsidy is 0, so what the deposit is then, and whether the 9.72080 bonus at height 850,000 counts as one block reward, are open. A person may submit more than one proposal by locking a deposit for each.
- **Network:** user agent `/MarsX:10.26.2026/`. Magic bytes are confirmed
  and already in the code: mainnet `4D415253` (ASCII "MARS"), testnet
  `4D415254` ("MART"), testnet4 `4D415255` ("MARU"), regtest `4D415252`
  ("MARR"), and signet `49BE89F4` (derived from the signet challenge).
  Ports replace the Litecoin-overlapping defaults: mainnet P2P 37421 / RPC 37420 (onion 37422),
  testnet 37431 / 37430 (onion 37432), testnet4 37441 / 37440 (onion 37442),
  signet 37451 / 37450 (onion 37452), regtest 37461 / 37460 (onion 37462).
- **DNS seed:** mainnet `seed.marsx2051.com`; testnet and testnet4
  `testnet-seed.marsx2051.com`. Records and the crawler are documented in
  [contrib/seeder/README.md](contrib/seeder/README.md). Seeds stay unpublished
  during the 14-sol solo period. `4d61727358.com` (hex ASCII of "MarsX") is a
  reserved backup domain owned by Eduardo and is not an active seed.
- **Blocks:** 1 MB base size, 4M weight units, coinbase maturity 100 blocks

The full consensus and governance specification is in [docs/SPEC.md](../../docs/SPEC.md).

Building (Windows via WSL2 Ubuntu)
----------------------------------

```
wsl --install -d Ubuntu
sudo apt install build-essential cmake pkgconf python3 libevent-dev libboost-dev libsqlite3-dev capnproto libcapnp-dev
cmake -B build
cmake --build build -j2
```

Add the Qt 6 development packages if you want the `marsx-qt` GUI. The first
build takes 30–60 minutes and needs about 10–15 GB of disk. See
[docs/BUILD-WSL2.md](../../docs/BUILD-WSL2.md) for details.

Running
-------

```
./build/bin/marsxd -daemon
./build/bin/marsx-cli getblockchaininfo
```

Data lives in `~/.marsx`, and the config file is `marsx.conf`.

Development Status
------------------

MarsX is pre-launch. The code is under active development on the
`marsx-adaptation` branch. Testnet and signet parameters may still change.

Who runs the first nodes is Satoshi-style, exactly one node at launch
(confirmed, 22 October 2026). At launch there is exactly one node, Eduardo's
own machine. No additional seed nodes run by anyone else on day one. Others
may join later by choosing to run nodes; no one assigned.

Eduardo is the sole miner for 14 sols after launch (1,344 blocks, about 14.4
days at 925 seconds), confirmed 22 October 2026. Other miners can join after
that. Consensus does not restrict who can mine. The window is launch policy:
he keeps the node address private and leaves seeds disabled until then, then
shares the address and enables seeds.

License
-------

MarsX Core is released under the terms of the MIT license. See
[COPYING](COPYING) for details. It includes code from Bitcoin Core and
Namecoin Core, which are also MIT licensed.
