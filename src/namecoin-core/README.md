MarsX Core
==========

MarsX is a SHA-256 proof-of-work cryptocurrency. Native blocks hash their
own header. AuxPoW blocks hash a Bitcoin parent header against the same
target. Block timestamps are UTC Unix time, and the supply is a fixed
1,000,000 MarsX with issuance ending in 2051. Through height 64,127 a
node refuses a reorg deeper than 10 blocks. The limit then grows to 2,016
over the next 4,032 blocks and turns off. Launch checkpoints pin block
hashes below height 64,128.

MarsX Core is the reference node and wallet. It is forked from Namecoin Core
`nc31.1` (based on Bitcoin Core 31.1), with all Namecoin name features removed.

What is MarsX?
--------------

- **Proof of work:** SHA-256d. Native miners grind the header nonce.
  Bitcoin miners can merge-mine through AuxPoW (`createauxblock` /
  `submitauxblock`, chain id `0x4D58`). Native blocks stay valid. The
  parent hash is checked against this chain's ASERT target. AuxPoW starts
  at height 1,344. Through height 64,127 a node will not reorganize more
  than 10 blocks; the limit then tapers up and turns off at height 68,160.
- **Block spacing:** 925 seconds (15 minutes, 25 seconds). Timestamps are UTC Unix time.
- **Difficulty:** every block, at most 4×. Mainnet height 1 is compact
  `0x1a059070` (one Antminer S9, about 14 TH/s, at the 925 s spacing).
  Mainnet powLimit is difficulty 1 (`0x1d00ffff`). Testnet and testnet4 are
  `0x1e00ffff`. Genesis was re-mined for the version-4 header.
- **Supply:** 1,000,000 MarsX, issued over 5 eras of 170,000 blocks each
  (1.74985, 1.39988, 1.11990400, 0.89592320 and 0.71673856 per block; the
  final reward block, height 850,000, adds a 9.72080 bonus). Reward blocks
  are heights 1..850,000. Genesis does not count. After that, miners earn fees only.
- **Units:** ticker `MarsX`, 8 decimal places, confirmed. 1 MarsX = 100,000,000 solcents. One solcent is 1e-8 MarsX, the same size as Bitcoin's satoshi. The Qt unit label is solcent.
- **Addresses:** Bech32. Each network has its own human-readable part, confirmed
  22 October 2026: mainnet `marsx` (`marsx1...`), testnet `tmarsx` (`tmarsx1...`),
  testnet4 `t4marsx` (`t4marsx1...`), signet `smarsx` (`smarsx1...`), and
  regtest `rmarsx` (`rmarsx1...`). Taproot is active from genesis. Legacy
  Base58, if used, is mainnet pubkey `k...` (version 107), script `J...`
  (43), WIF `4...` / `F...` (95), extended keys `Mpub` / `Mprv`. Testnet and
  testnet4 are pubkey `W...` (73), script `h...` (100), WIF `4...` / `G...`
  (102), extended keys `tmxb` / `tmxv`. Signet and regtest use that same
  testnet set. Bech32 addresses are unchanged.
- **Genesis:** timestamp `1795478400` (2026-11-24 00:00 UTC), message
  `11/24/2026 Mars doesn't care if you're ready`. The genesis coinbase is unspendable.
- **Soft-fork signaling:** stock BIP9 miner signaling only (whitepaper section 10). The window is 1,344 blocks (14 days, 9 hours, 20 minutes) and the threshold is 1,076 (80%; regtest 116 of 144). Stake votes approve a proposal and never force activation. A failed deployment leaves the proposal approved but inactive. A passed-but-inactive proposal can be redeployed after one 1,344-block window past its BIP9 timeout, and only while that approval is in force. If the deployment has not reached `locked_in` within 26,880 blocks after the approval vote closes, the approval expires. If miners activate a change that a substantial share of nodes do not run, the chain can split.
- **Upgrade delivery:** manual, confirmed 23 October 2026. A passed proposal does not update nodes. Operators choose to download and upgrade after they see the vote result. There is no auto-update. Activation still requires that miner signaling (whitepaper section 10).
- **Failed-vote cooldown:** 480 blocks (5 days, 3 hours, 20 minutes), confirmed. This is the only 480-block cooldown, and it follows a failed vote. It applies to the release hash and to the same parameter or rule with the same new value. Editing the description or a byte of the code does not reset it. A materially different value or rule can be submitted at any time with a new deposit.
- **Proposal deposit:** a coin lock on each live proposal, confirmed 23 October 2026. This reverses the 22 October 2026 decision that the deposit was none. The amount is the greater of 1 MarsX and one block subsidy at the submission height (1.74985 MarsX in era 1, 1.39988 in era 2, and 1.11990400 in era 3; 1 MarsX from era 4 and after issuance ends). The 9.72080 bonus at height 850,000 does not count. The deposit is locked from submission. A standard proposal is refunded in full, as is a fast-track proposal that passes qualification. If a fast-track proposal fails qualification, half the deposit is burned to a provably unspendable output and half is returned after the 480-block cooldown (5 days, 3 hours, 20 minutes) that follows the proposal's last vote. A full refund unlocks after that same cooldown. A person may submit more than one standard proposal by locking a deposit for each. An address may have only one pending fast-track proposal.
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
  during the first 1,344 blocks (14 days, 9 hours, 20 minutes). `4d61727358.com` (hex ASCII of "MarsX") is a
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

Eduardo is the sole miner for 1,344 blocks after launch (14 days, 9 hours,
20 minutes at 925 seconds), confirmed 22 October 2026. Other miners can join after
that. Consensus does not restrict who can mine. The window is launch policy:
he keeps the node address private and leaves seeds disabled until then, then
shares the address and enables seeds.

Origin and License
------------------

MarsX Core is a fork of [Namecoin Core](https://github.com/namecoin/namecoin-core) `nc31.1`, which is derived from [Bitcoin Core](https://github.com/bitcoin/bitcoin). The Namecoin developers and the Bitcoin Core developers are the original authors of that code.

MarsX Core is released under the MIT license, the same license as Namecoin Core and Bitcoin Core. Both upstream projects are MIT. This project is not GPL. See [COPYING](COPYING). That file keeps the Bitcoin Core copyright lines Namecoin Core shipped. A MarsX developers line is added alongside them and does not replace them.
