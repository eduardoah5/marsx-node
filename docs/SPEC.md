# MarsX specification

Status: **pre-alpha.** This document is the settled MarsX spec in one place. It is a design record. This repository contains the node source under [`src/namecoin-core/`](../src/namecoin-core/).

MarsX is a planned fork of the current stable Bitcoin Core release. Binaries, paths, and the user agent are:

| Item | Value |
| --- | --- |
| Name | MarsX |
| Binaries | `marsxd`, `marsx-cli`, `marsx-qt` |
| Data directory | `~/.marsx` |
| Config file | `marsx.conf` |
| User agent | `/MarsX:10.26.2026/` (confirmed) |

Amounts below are MarsX unless marked as base units. Consensus amounts are integer base units only (see [Addresses and units](#addresses-and-units)).

## Consensus and timing

- Target block spacing is 925 seconds (15 minutes, 25 seconds), confirmed.
- Block timestamps are UTC Unix time. A block must be strictly later than its parent, later than the median time of the previous 11 blocks, and no more than 2 hours ahead of the node clock. The parent rule is what stops a miner from stamping ahead and then stamping back. There is no separate clock and no conversion between time systems.
- Difficulty is ASERT with a one-day half-life. Each solvetime counts at most one day, and the schedule is re-anchored every 144 blocks, so a longer stall delays issuance instead of becoming a backlog of easy blocks. The earlier 2,880-block window (30 days, 20 hours) and the 90–110% clamp are not the consensus rule. See [Proof of work](#proof-of-work).
- Launch is 24 November 2026, 00:00:00 UTC. Issuance runs until 2051, about 24.9 years after launch.
- The guardian period is 64,128 blocks (686 days, 13 hours, 20 minutes).

## Issuance

The supply cap is exactly 1,000,000 MarsX. Issuance is five eras of 170,000 reward blocks each, for 850,000 reward blocks. After those blocks the subsidy is 0. Miners keep all transaction fees, and fees are their sole income after 2051.

Per-block rewards and the settled era totals:

| Era | Reward blocks | Reward per block | Settled era total |
| --- | ---: | ---: | ---: |
| 1 | 170,000 | 1.74985 | 297,474.50 |
| 2 | 170,000 | 1.39988 | 237,979.60 |
| 3 | 170,000 | 1.11990400 | 190,383.68 |
| 4 | 170,000 | 0.89592320 | 152,306.94 |
| 5 | 170,000 | 0.71673856 | 121,845.56 |

The exact sum of the five era rewards, counted in integer base units, is **999,990.27920** MarsX. In the table above, the era-4 and era-5 totals are those products rounded to the hundredth of a MarsX (152,306.94 and 121,845.56). The final reward block adds a **9.72080** MarsX bonus. 999,990.27920 + 9.72080 = 1,000,000 exactly.

Integer base units are authoritative. 1 MarsX = 100,000,000 base units. The era rewards convert as follows, and each era total is `reward × 170,000`:

| Era | Base units per block | Exact era total (base units) | Exact era total (MarsX) |
| --- | ---: | ---: | ---: |
| 1 | 174,985,000 | 29,747,450,000,000 | 297,474.50000000 |
| 2 | 139,988,000 | 23,797,960,000,000 | 237,979.60000000 |
| 3 | 111,990,400 | 19,038,368,000,000 | 190,383.68000000 |
| 4 | 89,592,320 | 15,230,694,400,000 | 152,306.94400000 |
| 5 | 71,673,856 | 12,184,555,520,000 | 121,845.55520000 |

The settled hundredths-place era totals for eras 4 and 5 are 152,306.94 and 121,845.56. The exact products are 152,306.94400000 and 121,845.55520000. Exact sum of all five eras: 99,999,027,920,000 base units = 999,990.27920000 MarsX.

The final reward block is height 850,000. It pays the era-5 subsidy and adds the 9.72080 bonus (972,080,000 base units). That brings the minted supply to 100,000,000,000,000 base units, which is exactly 1,000,000.00000000 MarsX. Every later block has subsidy 0.

Genesis does not count toward the 850,000 reward blocks (confirmed). Reward blocks are heights 1 through 850,000: era 1 is 1..170,000, era 2 is 170,001..340,000, era 3 is 340,001..510,000, era 4 is 510,001..680,000, and era 5 is 680,001..850,000. The 9.72080 bonus is paid at height 850,000. `GetBlockSubsidy(0)` is 0. The genesis coinbase stays unspendable (confirmed). Its serialized output is still 1.74985 MarsX. The coinbase message and timestamp were refreshed on 24 November 2026, so the merkle root and header hash changed. The header is still native version 4. ConnectBlock does not add that output to the UTXO set.

## Proof of work

- A native block is double SHA-256 of its own header. Miners grind that header's nonce. Native blocks stay valid at every height, including after AuxPoW has started, so the chain can run with no Bitcoin miners.
- AuxPoW merge-mining is also valid. A Bitcoin miner commits to the MarsX block in the Bitcoin coinbase and grinds the Bitcoin (parent) header. The parent hash is checked against this block's `nBits`. That target is the same ASERT target a native block at the same height would use. The parent's own `nBits` is not the MarsX target.
- AuxPoW turns on at `nAuxpowStartHeight` **1,344** on mainnet, testnet, testnet4, and signet. That is the end of the founder-only launch window. A block before that height that sets the AuxPoW bit, or carries a parent, is rejected as `auxpow-inactive`. Native blocks stay valid at every height, including before 1,344. Genesis is a native version-4 header. Regtest defaults to 0 so tests can mine an aux block immediately, and `-auxpowstartheight` (testing only) moves the start.
- The chain id is `0x4D58` (19800, ASCII "MX"). It is not Namecoin's 1, Dogecoin's 98 (`0x62`), Elastos's 1224, Syscoin's 4096 (`0x1000`), or Arrekta's `0x0D07`. It fits in the 15 version bits above the AuxPoW flag. An aux block's version is base version 4, the AuxPoW flag (bit 8), and this chain id in bits 16 and above (`0x4D580104`). The chain id is checked. A parent header that itself carries `0x4D58` is rejected (`fStrictChainId`). The chain-merkle branch is limited to 30 hashes, and the coinbase nonce plus the chain id pick the leaf index, which is the standard Namecoin merged-mining rule.
- A native block does not carry the chain id. Its version stays the standard BIP9 version (`0x20000000` and bits 0 through 28). An aux block uses those high bits for the chain id, so it does not signal BIP9. Solo blocks still do.
- The node mines native blocks with `getblocktemplate`, `submitblock`, and `generatetoaddress`. Merge mining uses `createauxblock` / `submitauxblock`, and `getauxblock` on a wallet. Regtest difficulty makes either kind of block cheap to grind.

## Launch-period finality

This is a node rule, not a block-validity rule. A competing chain is stored and is not marked invalid. The node logs a warning and raises `REORG_DEPTH_LIMIT` when it refuses a reorg. Heavier candidates stay in the block-index candidate set; the node only skips them while choosing a tip.

The limit depends on the tip height:

| Tip height | Max reorg |
| --- | --- |
| Below 64,128 | 10 blocks |
| 64,128 through 68,159 | linear from 10 up toward 2,016 |
| 68,160 and above | no limit |

64,128 is the guardian period (heights 0 through 64,127 stay at 10). The taper is 4,032 blocks. At tip height `h` inside that span the limit is `10 + (2016 - 10) * (h - 64128) / 4032`, using integer division. At height 68,160 (`64128 + 4032`) the rule turns off.

The tradeoff is a split. Two nodes that saw different chains first can each refuse the other's reorg and stay apart until an operator runs `invalidateblock` on the chain that node is on and `reconsiderblock` on the other chain. `-maxreorgdepth`, `-reorgfinalityheight`, `-reorgtaperblocks`, and `-reorgdepthceiling` override the flat depth, the taper start, the taper length, and the ceiling. They are testing-only. They do not change which blocks are valid. Regtest leaves the taper start at height 0, which disables the rule, unless a test sets `-reorgfinalityheight`.

## Launch checkpoints

Checkpoints are hardcoded in a release. There are no checkpoint signers and no council keys. Each entry is a height and the block hash at that height. Spacing is every 144 blocks. Nothing at or after height 64,128 is enforced; that is the same sunset as the flat finality window.

Mainnet's list contains only genesis, because the chain has not launched and there is no later block to pin. Testnet, testnet4, signet, and regtest also pin genesis. A later release adds a line to that network's map in `src/kernel/chainparams.cpp`: the height (a multiple of 144, and below 64,128) and the block hash from a node that followed the public chain. Nodes that do not upgrade do not learn the new pin.

A block at a checkpoint height must have that hash (`checkpoint-mismatch`). A block that forks off before a checkpoint already in the index is rejected (`bad-fork-prior-to-checkpoint`). A fresh node that is only offered a heavier chain which diverges below the checkpoint rejects that chain when it reaches the checkpoint height, and does not adopt it as the tip at or beyond the pin.

A checkpoint is a trust assumption in whoever ships the release, during launch that is the founder. It only protects nodes running a release that contains it. A reorg deeper than the finality limit that happens before the next checkpoint is published can still leave a fresh node on a different chain from a node that has been online the whole time.

Mainnet powLimit is difficulty 1, compact `0x1d00ffff`. The genesis header uses that same nBits and meets it. Height 1 uses `nInitialBits` `0x1a059070`, difficulty about 3,015,156. One Bitmain Antminer S9 at 14 TH/s expects a block in 925 seconds (`14e12 * 925 / 2^32`). The genesis header itself is not that target: grinding it is about 1.3×10^16 hashes, which is not practical while preparing the chain, and a header that missed its own nBits would need a special case. Later blocks can still fall as far as difficulty 1, and no further, but only by being found while the chain is actually running slow. A CPU at that floor is on the order of minutes per block. A stall with no blocks does not walk the target down by itself.

Difficulty uses the integer exponential from Bitcoin Cash ASERT (`aserti3-2d`), half-life 86,400 seconds (one day). Inside a window of 144 blocks the next target is the window anchor's target times 2 raised to (sum of clamped solvetimes, minus 925 times the number of blocks since the anchor) divided by the half-life. Each solvetime is that block's timestamp minus its parent, clamped to 1 second through one half-life. The anchor is the latest block whose height is 1, 145, 289, and so on. Height 1 stays `0x1a059070`. Until the first re-anchor, height 2 uses that same target: the gap from genesis to block 1 is a launch delay, not a solve time, so a late launch does not open block 2. The block being mined does not choose its own target.

A gap longer than one day counts as one day. The rest is forgotten, including after the next 144-block anchor, because the anchor's target never contained that extra time. The ideal schedule slips by the forgotten time instead of owing the chain a pile of easy blocks. One block can get just under 2× easier, and a burst after a long stall spends that ease in a few hundred blocks, not a couple of thousand at the difficulty floor. powLimit stays difficulty 1. Raising that floor would stop the chain from ever recovering if the hashrate really left, and the solvetime cap already stops a stall from being cashed in, so the floor is not raised.

On an honest clock and a steady hashrate, the mean interval is the 925 second target. An honest gap is far under a day, so the clamp does not fire and each window is ordinary absolute ASERT. That is what keeps the mean on 925 seconds; a purely recursive step is a fraction of a percent fast. A real hashrate drop is absorbed by the same exponential, because those solvetimes are still under a day. Losing 90% of the hashrate makes blocks slow for about six days and then the interval is back near 925 seconds at a 10× easier target. Compact nBits are rounded to nearest when a target is stored, so truncation does not walk the target harder across anchor boundaries. An exact on-time step is an exponent of zero and does not move nBits at all.

Timestamps have to move forward by at least one second. Combined with the existing median-of-11 rule and the two-hour future limit, a majority miner cannot repeat the old sawtooth (stamp far ahead, which used to make the next block 4× easier, then stamp back at the median, which was clamped to only 4× harder no matter how far back it went). A forward stamp now has to be kept: later blocks cannot go backwards, so the height schedule catches the stolen time and the extra blocks from a two-hour stamp are about `7200 / 925`, roughly eight blocks, once. The old claim that walking the difficulty down "has to actually wait four times longer" at every step was wrong. The backward stamp did not wait. It was clamped.

The earlier 2,880-block window with a 90–110% clamp is not the consensus rule. A 10% step once a month cannot follow a solo miner whose hash rate appears or vanishes. `nPowTargetTimespan` stays `925 * 2880` so `getblocktemplate` minimum time and the legacy interval lookback still have a period. That lookback is not the difficulty window. Header pre-sync, which has not checked proof of work yet, rejects a target more than about 1% harder than the previous header (the most a one-second gap can do) and rejects a target more than 2× easier (the most one half-life of solvetime can do). An easier header does not inflate claimed work, but a claim past 2× cannot be a valid capped step, so pre-sync does not treat it as one.

Testnet and testnet4 use compact `0x1e00ffff` for both powLimit and the genesis header. That is 256 times easier than difficulty 1. A CPU around 10 MH/s expects a block in about 2 seconds, so the networks are CPU/GPU-mineable. They have no pinned height-1 target, so the first block keeps the genesis target and later blocks use the same capped step. A late testnet block does not drop to the floor for one block: that easy target would be the next block's reference and the stall would stick. A stamp earlier than its parent is invalid on every network, including these.

Genesis headers (version 4, time `1795478400`, same coinbase):

| Network | nBits | Nonce | Hash |
| --- | --- | --- | --- |
| Mainnet | `0x1d00ffff` | 2141749888 | `00000000a0869c0cb83c3a720654ef6d4b7ecf8109f5e8d430fc6f90bc90a042` |
| Testnet and testnet4 | `0x1e00ffff` | 19649347 | `0000008972c8fbfa3e2d120e5ef5313655033b1b6f7ef50efd6fb8e54702f364` |
| Signet | `0x1e0377ae` | 14991811 | `00000261c62f73c753a30530f84361aa9966473b9838f76cfa6b758ecf7b0e21` |
| Regtest | `0x207fffff` | 4 | `0abdef0276737f16e49b38a5fc69bac0e1f5d76ab32d791777436d0c1c85d734` |

## Blocks

- Maximum raw block size is 1 MB.
- Maximum block weight is 4,000,000 weight units (4M).
- Coinbase maturity is 100 blocks, about 25.7 hours at the target spacing.

## Addresses and units

- Wallet addresses are Bech32 and Bech32m.
- Human-readable part (HRP), confirmed 22 October 2026. No two networks share an HRP. Mainnet is `marsx` (`marsx1...`). Testnet (the `test` chain) is `tmarsx` (`tmarsx1...`). Testnet4 is `t4marsx` (`t4marsx1...`). Signet is `smarsx` (`smarsx1...`). Regtest is `rmarsx` (`rmarsx1...`). Legacy Base58 prefixes are unchanged.
- The wallet does not create or use legacy Base58 addresses.
- Display and consensus use 8 decimal places, confirmed 22 October 2026. `COIN` is 100,000,000 base units. The smallest unit is 1 base unit, named solcent (plural solcents), confirmed 22 October 2026. One solcent is 1e-8 MarsX, the same size as Bitcoin's satoshi. Qt shows MarsX with 8 decimals and labels that unit solcent.
- The ticker is `MarsX`, confirmed. 1 MarsX = 100,000,000 solcents. Consensus values are integers in those base units.

## Genesis

- Launch date: 24 November 2026.
- Genesis block timestamp: `1795478400`, which is 2026-11-24 00:00:00 UTC.
- Coinbase message: `11/24/2026 Mars doesn't care if you're ready`.
- Merkle root, every network: `51d2c6e7192dd2f118ddb778fb2c6924027c9aa79ec934fc422ecdc5d9c470ea`.
- The genesis output is 1.74985 MarsX (174,985,000 base units). That value is not a reward-schedule payment. `GetBlockSubsidy(0)` is 0. The header is native version 4. nBits is unchanged. The nonce and hash were re-mined for this message and timestamp. See [Proof of work](#proof-of-work).
- The genesis coinbase is unspendable (confirmed). The output is OP_RETURN, it is not added to the UTXO set, and it has no pubkey.

The `11/24/2026` prefix in the coinbase message is self-asserted. See [Open questions](#open-questions).

## Network

DNS seed domain `marsx2051.com` is confirmed. These hostnames still need DNS records and a running seeder before they answer. The records, the crawler, and the hold during the first 1,344 blocks (14 days, 9 hours, 20 minutes) are in [src/namecoin-core/contrib/seeder/README.md](../src/namecoin-core/contrib/seeder/README.md). Seeds stay unpublished until that window ends. This document does not register a domain and does not publish a node address.

- Mainnet DNS seed: `seed.marsx2051.com`
- Testnet and testnet4 DNS seed: `testnet-seed.marsx2051.com`
- Signet has no DNS seed. Regtest keeps only the local placeholder `dummySeed.invalid`.
- `4d61727358.com` is the hex ASCII of "MarsX". Eduardo owns it as a reserved backup domain. It is not an active seed.
- The default signet challenge is a 1-of-2 bare multisig. The script is only the challenge and contains no text. Public keys: `036abdb95b080502ee2d4e564fdb7e1d08c011d8ca58dc450263791485109c5061` and `02d1df615947433506e044d9c3a5af5ad386a460d98a5dd4009b96a068a075a2db`. Challenge hex: `5121036abdb95b080502ee2d4e564fdb7e1d08c011d8ca58dc450263791485109c50612102d1df615947433506e044d9c3a5af5ad386a460d98a5dd4009b96a068a075a2db52ae`.
- Signet magic is the first 4 bytes of SHA256d of the serialized challenge. `marsxd -signet` logs `49be89f4` (`49 be 89 f4`). Signet has no assumevalid block and no default seed from the previous challenge.

Fixed seed nodes are empty. The lists say `MarsX seed nodes TBD — add here`.

Network magic is confirmed (22 October 2026). The bytes already in the code stay as they are. No consensus parameter changed.

- Mainnet: `4D415253` (ASCII "MARS")
- Testnet: `4D415254` (ASCII "MART")
- Testnet4: `4D415255` (ASCII "MARU")
- Regtest: `4D415252` (ASCII "MARR")
- Signet: `49BE89F4`, derived from the default challenge (the `49 be 89 f4` value above)

Network ports replace the 22 October 2026 defaults, which overlapped Litecoin. The onion port is the peer port plus one.

- Mainnet: P2P 37421, onion 37422, RPC 37420
- Testnet: P2P 37431, onion 37432, RPC 37430
- Testnet4: P2P 37441, onion 37442, RPC 37440
- Signet: P2P 37451, onion 37452, RPC 37450
- Regtest: P2P 37461, onion 37462, RPC 37460

The block is mainnet P2P 37421 / RPC 37420, then 37431, 37441, 37451, and 37461 for the other networks. 37420-37462 is unassigned in the IANA service registry (the unassigned span is 36866-37471). It does not use Bitcoin 8333/8332, Litecoin 9333/9332, Namecoin 8334/8336, Dogecoin 22556/22555, Monero 18080/18081, or the Bitcoin and Litecoin test, signet, and regtest ports (18333, 18444, 19332, 19335, 19443, 19444, 38333, 48333). Seed sets must stay distinct from Bitcoin's. None of these networks reuses a Bitcoin magic value.

The test network uses the CPU-mineable difficulty described under [Proof of work](#proof-of-work).

## Launch and operations

Launch operator: Eduardo is the initial operator and sole miner of MarsX for 1,344 blocks after launch (14 days, 9 hours, 20 minutes at the 925-second spacing). Confirmed 22 October 2026. He will run a node and mine the first coins himself to test the chain. Other miners can join after those 1,344 blocks.

Consensus code does not restrict who can mine. The sole-miner period is launch policy, not a consensus rule. During those 1,344 blocks Eduardo keeps the node address private and leaves seeds disabled. After that he shares the node address and enables seeds. It is not enforced on-chain.

Who runs the first nodes is Satoshi-style, exactly one node at launch (confirmed, 22 October 2026). At launch there is exactly one node, Eduardo's own machine. No additional seed nodes run by anyone else on day one. Others may join later by choosing to run nodes; no one assigned.

## Governance

Staking is a lock transaction. Staking pays no reward and applies no slashing. The holder chooses the lock duration. Wallets warn when the chosen lock is longer than 960 blocks (10 days, 6 hours, 40 minutes).

A coin's vote weight is its staked amount averaged over the 192 notice samples. A coin staked mid-notice has fewer samples, so its average is smaller. That weight does not depend on when in the qualification or approval window the vote is cast. The snapshot at the end of notice records the average. Coins staked after the snapshot do not vote. Votes are public on-chain. Coins with a pending unstake cannot vote. Only coins that vote are locked.

The quorum denominator is the time-averaged weight of all staked coins over the 192-block notice, fixed at the snapshot. Coins that unstake after the snapshot still count in it. A vote meets quorum only if the time-averaged voting weight is at least both the applicable percentage of that staked weight and the issued-coin floor. The floor is 2% of the coins issued as of the snapshot height while the guardian rules apply, and 1% after. It applies to qualification and to approval, on the standard path and on the fast track. On the standard path the qualification quorum is a 10% ratio test. The approval quorum is era-scaled, from 10% in era 1 by 2.5 percentage points each era, up to 20%. Fast-track qualification and approval use that same flat 10% ratio test, plus the floor. Guardian rules are the 95% standard-approval threshold and the 2% floor (whitepaper section 9.5). They are set by the block at which the approval vote starts, or by the block at which it would have started if qualification had passed. If that block is before height 64,128 (686 days, 13 hours, 20 minutes), those rules apply for the whole duration of the votes. Pass thresholds are a share of the time-averaged weight that votes: qualification passes at 51%, standard approval at 80% (95% under the guardian rules), and the fast track at 51% and then at 70%.

One vote per coin per proposal. A coin may vote on the in-progress standard proposal and the in-progress fast-track proposal at the same time. A qualification vote carries into approval with the same weight and the same direction. A coin that did not vote in qualification may vote in approval. A vote cannot be changed. A coin that voted stays locked until that proposal's last vote closes. Each lock runs on its own. The 96-block unstaking delay (24 hours, 40 minutes) begins after the later close. Non-voting stakers are never locked and can unstake normally.

There is no council. There is no per-person cap on standard proposals. An address may have only one pending fast-track proposal, whether that proposal is queued or in progress. Submitting a proposal requires a coin deposit, confirmed 23 October 2026. This reverses the 22 October 2026 decision that the deposit was none (`f7e2cad339`). The deposit is locked from submission. A standard proposal is refunded in full. A fast-track proposal that passes qualification is refunded in full. If a fast-track proposal fails qualification, half the deposit is burned to a provably unspendable output and half is returned after the 480-block cooldown. It is the spam limit, in place of a hard ban of one entry per person. A person may submit more than one standard proposal by locking a deposit for each. The deposit is the greater of 1 MarsX and one block subsidy at the submission height. While the subsidy is above 1 MarsX that is 1.74985 in era 1, 1.39988 in era 2, and 1.11990400 in era 3. From era 4, and after issuance ends, the deposit is 1 MarsX. The 9.72080 bonus at height 850,000 does not count. A full refund stays locked from submission and unlocks only after the 480-block cooldown (5 days, 3 hours, 20 minutes) that follows the proposal's last vote, not when that vote ends. The returned half of a fast-track deposit that failed qualification unlocks after that same cooldown. At most one standard-path proposal and one fast-track proposal are in progress at a time. The two paths have separate FIFO queues. A queued fast-track proposal that has not started within 2,016 blocks (21 days, 14 hours) expires, and its deposit is refunded in full, with no burn.

A proposal contains all of the following:

- the parameter or rule being changed
- the new value
- the rationale
- the exact code change
- the release hash

**Standard path** (whitepaper section 9.3). Notice lasts 192 blocks (2 days, 1 hour, 20 minutes). The qualification vote lasts 96 blocks (24.67 hours). The approval vote lasts 100 blocks and passes at 80% of the time-averaged weight that votes. From the start of notice to the close of the approval vote is 388 blocks. A passing vote is followed by a 960-block exit window (10 days, 6 hours, 40 minutes). Guardian rules, above, set a 95% pass for that approval vote when they apply.

**Quorum.** Quorum is a share of the time-averaged weight, separate from the share of that weight that votes:

| Era | Quorum |
| --- | ---: |
| 1 | 10% |
| 2 | 12.5% |
| 3 | 15% |
| 4 | 17.5% |
| 5 | 20% |

The approval quorum starts at 10% of the quorum denominator in era 1 and rises by 2.5 percentage points each era, up to 20%. The standard approval vote uses this quorum. Qualification on the standard path, and both fast-track votes, use a separate flat 10% of that same denominator. The era scale and the flat 10% are equal in era 1. From era 2 the approval quorum is higher. The era scale applies to standard-path approval, so the flat 10% ratio does not contradict it. Voting weight must also reach the issued-coin floor: 2% of coins issued as of the snapshot height while the guardian rules apply, and 1% after.

**Qualification.** A qualification vote passes at 51% of the time-averaged weight that votes. It also requires voting weight of at least 10% of the quorum denominator and at least the issued-coin floor. On the standard path the 10% ratio was confirmed 23 October 2026. Fast-track qualification uses that same 10% ratio. If either floor is missed, the qualification vote fails, whatever the yes/no split among the weight that voted. The 10% ratio is flat. It does not rise with the era. The qualification window is 96 blocks (24.67 hours) here and on the security fast track. The 51% pass threshold is the same on both paths. The fast-track approval stage is a separate 70% vote and is unchanged.

**Failed votes.** On the standard path, a failed vote expires and there is no penalty. A fast-track proposal that fails qualification burns half the deposit, described above. The only 480-block cooldown is the one after a failed vote: 480 blocks (5 days, 3 hours, 20 minutes). It applies to that proposal's release hash and to the same parameter or rule with the same new value. Editing the description, or changing a byte of the code, does not reset it. A materially different value or rule can be submitted at any time with a new deposit. That cooldown is confirmed (Eduardo, 22 October 2026). It replaces the earlier suggestion of no waiting period.

### Security fast track

The fast track (whitepaper section 9.6) applies only to an active exploit or a loss-of-funds fix. A fast-track proposal is not bundled with other changes. No consensus rule referees that limit.

| Stage | Length | Pass condition |
| --- | --- | --- |
| Notice | 192 blocks (2 days, 1 hour, 20 minutes) | — |
| Qualification vote | 96 blocks (24.67 hours) | 51% of the time-averaged weight that votes, a flat 10% of the quorum denominator, and the issued-coin floor |
| Approval vote | 100 blocks (1 day, 1 hour, 41 minutes, 40 seconds) | 70% of the time-averaged weight that votes, a flat 10% of the quorum denominator, and the issued-coin floor |
| Delay | 384 blocks (4 days, 2 hours, 40 minutes) | — |

The four stages total 772 blocks (8 days, 6 hours, 21 minutes, 40 seconds). The fast track is exempt from the guardian-period 95% pass. It is not exempt from the 2% issued-coin floor.

## Delivery

When a proposal passes, it does not update nodes. Operators choose to download and upgrade to the release themselves, after they see the vote result. Confirmed 23 October 2026. There is no auto-update. The vote does not ship a binary, flip a remote flag, or switch a running node onto the new code by itself. The release hash in the proposal is the release they upgrade to.

Stake votes approve a proposal and never force activation. Activation always requires miner signaling at the threshold, in the next section (whitepaper section 10).

## Activation signaling

Soft forks activate by stock BIP9 miner signaling after the exit window (whitepaper section 10). Manual delivery, above, puts the release in operators' hands. Stake votes approve a proposal and never force activation. Activation always requires miner signaling at the threshold. No stake vote can enforce a rule over miners who have not signaled. If miners activate a change that a substantial share of nodes do not run, the chain can split.

- The signaling window is 1,344 blocks (14 days, 9 hours, 20 minutes), confirmed. If at least 1,076 blocks in that window signal (80% of 1,344, rounded up from 1,075.2), the deployment moves to locked_in and then to active. Regtest uses 116 of 144.
- The BIP9 states are defined, started, locked_in, active, and failed.
- Signaling uses the standard BIP9 version. The top bits are `0x20000000`. The signal bits are 0 through 28. The testdummy deployment uses bit 13.
- A failed deployment leaves the proposal approved but inactive while that approval is in force. The old rules keep running, and there is no penalty. A passed-but-inactive proposal can be redeployed after one 1,344-block window past its BIP9 timeout. That redeploy is not subject to the governance cooldown, and it applies only while the approval is in force. If the deployment has not reached BIP9 `locked_in` within 26,880 blocks (287 days, 18 hours, 40 minutes) after the approval vote closes, the approval expires and needs a new vote and a new deposit. Operators can ship a new deployment.

## Payments and Lightning

- Large payments should wait for 6 confirmations, about 90 minutes at the target spacing. Exchanges and merchants should require more until independent hash power grows.
- MarsX is designed to support Lightning-style payment channels. Lightning is a protocol with several independent implementations. Any MarsX implementation would need MarsX chain parameters and a review of timelock and confirmation-depth defaults, which assume Bitcoin-level security against deep reorgs. Until the network has substantial independent hash power, channel funds carry reorg risk. No Lightning implementation ships with the node today. Support is planned.
- Wallets are expected to apply a default 10 MarsX per Lightning payment limit. A merchant may override that limit.

## Locked rules

The following are locked forever and are outside governance changes:

- the 1,000,000 MarsX supply cap
- the issuance schedule (era lengths, per-block rewards, and the final-block bonus)
- the 25-year issuance window and the 2051 end of issuance
- the governance rules in this document

## Open questions

1. **Genesis message proof.** The `11/24/2026` date prefix is self-asserted. A real headline from that date would prove the chain could not have been mined earlier.
2. **Mainnet starting difficulty.** Decided. Solo SHA-256d. Height 1 opens at `0x1a059070` (one Antminer S9 at 14 TH/s and 925 s). Height 2 uses that same target. Later blocks use ASERT, half-life one day, crediting at most one day of solvetime per block, re-anchored every 144 blocks. powLimit stays difficulty 1 (`0x1d00ffff`). Timestamps must move strictly forward. Testnet and testnet4 are `0x1e00ffff`. See [Proof of work](#proof-of-work).
3. **Network constants.** Fixed seed addresses are still empty. The DNS seeder procedure is written down for Eduardo to run by hand after the first 1,344 blocks (14 days, 9 hours, 20 minutes) ([contrib/seeder/README.md](../src/namecoin-core/contrib/seeder/README.md)). The seeder is not running, and no node address is published. Network ports were moved off the 22 October 2026 Litecoin-overlapping defaults and are no longer open: mainnet P2P 37421 / RPC 37420, testnet 37431 / 37430, testnet4 37441 / 37440, signet 37451 / 37450, and regtest 37461 / 37460. The onion port is the peer port plus one. Network magic is confirmed and is no longer open: mainnet `4D415253` (MARS), testnet `4D415254` (MART), testnet4 `4D415255` (MARU), regtest `4D415252` (MARR), and signet `49BE89F4` (derived). See [Network](#network). DNS hostnames are confirmed: `seed.marsx2051.com` on mainnet and `testnet-seed.marsx2051.com` on testnet and testnet4. They still need DNS records and a running seeder. `4d61727358.com` is a reserved backup domain owned by Eduardo and is not an active seed. Seed sets must stay distinct from Bitcoin's.
4. **AuxPoW chain ID.** Decided. The id is `0x4D58` (19800, ASCII "MX"). AuxPoW starts at height 1,344 on mainnet, testnet, testnet4, and signet. Native SHA-256d blocks stay valid. See [Proof of work](#proof-of-work).
5. **Concurrent proposals.** Resolved: at most one standard-path proposal and one fast-track proposal are in progress at a time. The paths have separate FIFO queues. The deposit is locked from submission. There is no per-person cap on standard proposals, and no council. An address may have only one pending fast-track proposal. A queued fast-track proposal that has not started within 2,016 blocks expires with a full deposit refund and no burn.
6. **Fee-only security after 2051.** Whether fees alone fund enough hash rate once the subsidy is 0.
7. **Rented hash power.** A solo SHA-256 chain is a small fraction of the public SHA-256 market, so a short rental can outwork one Antminer S9. AuxPoW lets Bitcoin miners add their work at the MarsX target from height 1,344. Through height 64,127 a node refuses a reorg deeper than 10 blocks; the limit then grows to 2,016 across the next 4,032 blocks and turns off. Launch checkpoints pin published block hashes below height 64,128. None of these makes a private chain invalid for a node that does not have the checkpoint. See [Proof of work](#proof-of-work), [Launch-period finality](#launch-period-finality), and [Launch checkpoints](#launch-checkpoints).
8. **Forced activation.** Resolved: miner-only activation (whitepaper section 10). A stake vote approves a proposal and never forces activation. Activation requires miner signaling at the BIP9 threshold, 1,076 of 1,344 (80%; regtest 116 of 144). A failed deployment leaves the proposal approved but inactive while that approval is in force. A passed-but-inactive proposal can be redeployed after one 1,344-block window past its BIP9 timeout, and that redeploy is not subject to the governance cooldown. If the deployment has not reached `locked_in` within 26,880 blocks after the approval vote closes, the approval expires. See [Activation signaling](#activation-signaling).
9. **Deposit after issuance ends, and the height-850,000 bonus.** Resolved. The deposit is the greater of 1 MarsX and one block subsidy at the submission height. After issuance ends it is 1 MarsX. The 9.72080 bonus at height 850,000 does not count. It is locked from submission. A standard proposal is refunded in full, as is a fast-track proposal that passes qualification. If a fast-track proposal fails qualification, half the deposit is burned to a provably unspendable output and half is returned after the 480-block cooldown (5 days, 3 hours, 20 minutes). A full refund unlocks after that same cooldown following the proposal's last vote.
10. **Manual upgrade and version-bit activation.** Confirmed 23 October 2026: a passed proposal reaches operators by a manual download and upgrade. There is no auto-update, and the vote does not flip a remote flag. Resolved: version-bit activation stays, as stock BIP9 miner signaling (whitepaper section 10). See [Activation signaling](#activation-signaling).
11. **Long-stalled approved proposals.** Resolved. An approved proposal whose deployment has not reached BIP9 `locked_in` within 26,880 blocks after its approval vote closes expires and needs a new vote and a new deposit. The redeploy-after-1,344 rule applies only while that approval is in force.
12. **Quorum denominator sabotage.** Partly addressed. A large non-voting staker can still raise the ratio bar.
