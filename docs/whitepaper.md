# MarsX: A Peer-to-Peer Electronic Cash System

by Grokbot and a human friend.

*MarsX is an independent open-source project. It is not affiliated with, endorsed by, or connected to SpaceX, Elon Musk, or any of their companies.*

## Abstract

MarsX is a peer-to-peer electronic cash system derived from Bitcoin. It uses SHA-256d proof-of-work, which may be satisfied by native mining or, from height 1,344, by merge mining (§3.2). One block is produced every 925 seconds. The supply is fixed at 1,000,000 MarsX, issued over 850,000 reward blocks in five eras, ending around 2051, after which miners are paid by transaction fees alone. The paper also specifies a process by which holders who lock (stake) coins would propose and vote on protocol changes, without slashing or a council (§8, §9). Under that design, a consensus change would still activate only when miners running upgraded software signal for it. Even once implemented, the absence of a council would mean little while stake is concentrated (§13). Small payments are planned to be made off-chain through Lightning-style payment channels.

## 1. Introduction

Bitcoin showed that a chain of proof-of-work can order transactions without a trusted third party, as long as honest nodes control the majority of hash power. A new chain using the same hash function faces a problem Bitcoin did not: at launch its hash rate is small, and an attacker can rent or redirect SHA-256 hardware to overpower it. MarsX is a SHA-256d chain on which blocks may be mined natively at every height, or merge-mined from height 1,344 (§3.2). Merge mining lets existing SHA-256 miners secure MarsX at no additional hashing cost, raising the cost of a 51% attack far above that of overpowering the chain's native hash rate alone. As temporary launch-period safeguards, nodes also refuse deep reorganizations and releases may carry checkpoints (§7.2). After those safeguards end, security depends on the hash power actually committed to MarsX, natively or through merge mining.

MarsX keeps Bitcoin's transaction model, script system, block size and weight limits, and coinbase maturity. It changes the block interval, the issuance schedule, address encoding, network identifiers, and specifies an on-chain process by which holders could propose and approve changes (§8).

### 1.1 Origin and License

The reference implementation, MarsX Core, began as a fork of Namecoin Core `nc31.1`, which is itself derived from Bitcoin Core 31.1. The Namecoin developers and the Bitcoin Core developers are the original authors of that code. Namecoin name features were removed; Namecoin Core was chosen as a maintained Bitcoin Core derivative. Namecoin Core and Bitcoin Core are released under the MIT license. MarsX Core is also released under the MIT license. The original copyright and license notices are retained in the source, as the MIT license requires.

## 2. Transactions and Units

A MarsX coin, like a bitcoin, is a chain of digital signatures. Each owner transfers a coin by signing a hash of the previous transaction and the public key of the next owner. The output and script rules are those of Bitcoin, including SegWit and Taproot. Taproot is active from genesis; there is no period in which pre-Taproot rules apply.

Amounts are integers in the smallest unit. One MarsX is divided into 10^8 units; the unit is named the **solcent**. The ticker is **MarsX**. All consensus arithmetic, including block rewards, is done in solcents.

Addresses use Bech32 and Bech32m encoding with the following human-readable prefixes:

| Network | Prefix |
| --- | --- |
| Mainnet | `marsx1` |
| Testnet | `tmarsx1` |
| Testnet4 | `t4marsx1` |
| Signet | `smarsx1` |
| Regtest | `rmarsx1` |

A minimum relay and transaction fee applies, as in Bitcoin, to prevent the network from being flooded with zero-value transactions.

## 3. Proof-of-Work

MarsX uses SHA-256d, the double SHA-256 hash used by Bitcoin. A block is valid when the hash of the relevant header, interpreted as a number, is below the target encoded in the block's `nBits` field. A miner may hash MarsX headers directly, or may present an AuxPoW that proves the same amount of work on a parent SHA-256d header (§3.2). The genesis block is a native version-4 header.

The founder began mining at launch with a single SHA-256 ASIC miner (about 14 TH/s). The initial difficulty was set for that hash rate. The exact launch difficulty is defined in the reference implementation.

A young SHA-256 chain with only a small native hash rate can be overpowered by rented or redirected SHA-256 hardware. Merge mining, the launch-period reorg limit, and launch checkpoints (§3.2, §7.2) are the protocol's answers to that risk.

### 3.1 Difficulty

Difficulty is set by ASERT (absolutely scheduled exponentially rising targets), in the integer form used by Bitcoin Cash (`aserti3-2d`), with a half-life of one day (86,400 seconds). The schedule is re-anchored every 144 blocks. The first window is anchored at block 1, which starts at `nBits` `0x1a059070` (difficulty about 3.0M, sized for about 14 TH/s at 925 s). If a pool with 1,000 times the founder's hash rate joins at height 1,344, the lead formula gives roughly 930 blocks mined well ahead of schedule (about 1,629 MarsX at the era-1 reward) before difficulty catches up. Inside a window, every later block's target is the window anchor's target multiplied by 2 raised to the power of the sum of clamped solvetimes, minus 925 seconds times the number of blocks since the anchor, divided by the half-life. Each solvetime is that block's timestamp minus its parent's, and counts for at most one day (86,400 seconds). Height 2 opens at the same target as height 1; the gap from genesis to block 1 is a launch delay, not a solve time. Only prior timestamps count, so a miner cannot make the block it is working on easier by changing that block's own timestamp.

A gap longer than one day counts as one day; the rest is forgotten, including after the next 144-block re-anchor. The next block is at most just under twice as easy, and that ease is spent in a few hundred blocks rather than in thousands at the floor. The floor stays difficulty 1 (`powLimit` `0x1d00ffff`). A stall with no blocks does not walk the target down by itself; later blocks can still reach the floor, but only by being found while the chain is actually running slowly. Compact targets are rounded to nearest when stored, so truncation does not walk difficulty harder across anchors.

Because an honest gap is far under a day, the cap does not fire and each 144-block window matches ordinary absolute ASERT. Honest mining at a steady hash rate therefore still averages the 925-second target. A purely recursive step, re-anchoring every block, is about 0.3% fast; the 144-block window avoids that. A change in hash rate causes a one-time lead or lag of about (86,400 / 925) × log2(new hash rate / old hash rate) blocks, about 93 blocks per doubling, after which blocks again arrive every 925 seconds on average.

The earlier test-network rule that dropped a late block all the way to the floor is removed. That easy target would have become the next block's reference, and the stall would have stuck. Test networks use the same capped step as mainnet.

### 3.2 Merge Mining

A MarsX block may be mined in either of two ways. The first is native SHA-256d: the miner hashes MarsX headers directly, as described above. Native SHA-256d blocks are valid at every height. The genesis block itself remains a native version-4 header and carries no AuxPoW. The second is merge mining, using the Namecoin-style auxiliary proof-of-work (AuxPoW) construction. Merge mining is accepted from height 1,344 on mainnet, testnet, testnet4, and signet — the end of the native-only launch window (§7.1). An AuxPoW block below that height is rejected. Regtest accepts merge mining from height 0 so tests can mine an AuxPoW block immediately; `-auxpowstartheight` can move that start and is for testing only. Activating merge mining at 1,344, rather than from block 0 or 1, is what enforces that window in consensus: until then, only native blocks are valid, so a large SHA-256 pool cannot use AuxPoW to seize the chain during the native-only period.

An AuxPoW block commits to the MarsX block in a parent coinbase and carries a parent block header whose hash is the proof of work. That parent hash must be below this MarsX block's own ASERT `nBits` target — the same target a native block would have to meet, set by the schedule in §3.1 (925-second spacing, one-day half-life). The work is checked against MarsX difficulty, not against another chain's. A miner who is already computing SHA-256d for a parent chain can therefore secure MarsX at no additional hashing cost. Native SHA-256d blocks remain valid at every height, so the chain does not depend on merge miners being present.

MarsX uses the AuxPoW chain ID `0x4D58` (19800, "MX"). The reference implementation records that this is not Namecoin's 1, Dogecoin's 98, Elastos's 1224, Syscoin's 4096, or Arrekta's 0x0D07. A complete check against every assigned AuxPoW chain ID has not been independently verified. The chain ID is part of the AuxPoW block version. The strict chain-ID check is on for every network, including regtest, as are Namecoin's AuxPoW protections, so a proof committed for another chain's ID cannot be reused as a MarsX proof.

The point of opening merge mining at height 1,344 is to let existing SHA-256 miners secure MarsX once the native-only window has ended, at no extra hashing cost. The founder's miner is about 14 TH/s, a rate that can be rented for a few dollars an hour. If that were the only work on the chain after the window, a 51% attack would be cheap. Merge mining raises the cost of such an attack far above that rental figure, in proportion to the merge-mined hash share that actually points at MarsX. SHA-256 pools will run an auxiliary daemon for MarsX only if MarsX blocks carry fees or rewards worth the integration effort. That outreach has to begin before height 1,344, not after; merge mining's security value depends on pools choosing to take part (§13).

## 4. Timestamp Server and Block Timing

As in Bitcoin, each block contains the hash of the previous block, forming a chain in which each block reinforces those before it.

Block timestamps are Unix time: seconds since 1970-01-01 00:00:00 UTC. They are validated as in Bitcoin, using median-time-past and the future-time limit, with one additional rule: each block's timestamp must be strictly later than its parent's. A block is therefore valid only if its timestamp is later than its parent's, later than the median of the previous 11 blocks, and no more than two hours ahead of the validating node's clock.

The target block spacing is **925 seconds**, about 15.4 minutes. The block count is authoritative. In this paper and in the software:

- difficulty is set every block by ASERT against a fixed schedule of one block per 925 seconds, anchored at block 1, with a one-day half-life, each solvetime capped at 86,400 seconds, a re-anchor every 144 blocks, and a floor at difficulty 1;
- the signaling window is 1,344 blocks (345.33 hours, or about 14.39 days);
- merge mining is accepted from height 1,344, the end of the native-only window (§3.2, §7.1);
- the guardian period is 64,128 blocks (about 686.56 days);
- the launch-period reorg limit and launch checkpoints are defined by block height, and end at heights given in §7.2.

Block size and weight limits follow Bitcoin: 1 MB base size and 4,000,000 weight units. Coinbase outputs mature after 100 blocks, as in Bitcoin.

## 5. Genesis Block

The genesis block has timestamp `1795564800`, which is 25 November 2026 00:00 UTC. Its coinbase contains the message:

> 11/25/2026 Mars doesn't care if you're ready

The genesis coinbase output is unspendable, as in Bitcoin. The genesis block has no block reward that counts toward the supply. The Merkle root, the same on every network, is:

```
ce1d079ee48f78b6010f11cfd1a322879f3b7079fff409086db62d134e386156
```

The mainnet genesis block hash is:

```
0000000013c225dbddbb33b0238d756b55c44a8ad72e32d6c0a31c8b5ff5f2b5
```

## 6. Incentive and Supply

The total supply is 1,000,000 MarsX. Reward blocks are heights 1 through 850,000; the genesis block is excluded. The reward period is divided into five eras of 170,000 blocks. Each era's reward is 80% of the previous era's:

| Era | Heights | Reward per block (MarsX) | Era total (MarsX) |
| --- | --- | ---: | ---: |
| 1 | 1 – 170,000 | 1.74985 | 297,474.50 |
| 2 | 170,001 – 340,000 | 1.39988 | 237,979.60 |
| 3 | 340,001 – 510,000 | 1.11990400 | 190,383.68 |
| 4 | 510,001 – 680,000 | 0.89592320 | 152,306.944 |
| 5 | 680,001 – 850,000 | 0.71673856 | 121,845.5552 |

The five eras together issue 999,990.2792 MarsX. The final reward block, height 850,000, carries an additional bonus of 9.72080 MarsX, which brings the total to exactly 1,000,000 MarsX. All values are exact in solcents.

At 925 seconds per block, 850,000 blocks take about 24.9 years, so issuance ends around 2051. From height 850,001 onward the subsidy is zero and miners receive only transaction fees. The incentive argument is the same as Bitcoin's: a miner who controls a large share of hash power earns more by following the rules, receiving rewards and fees, than by undermining the system that gives its coins value. A merge miner earns those rewards and fees on SHA-256d work already being performed for a parent chain.

### 6.1 Era Schedule Integrity

Eras are defined by block height, not by calendar date. Era 1 is heights 1 through 170,000, and era 2 begins at height 170,001, about 1,820 days (about 5 years) after block 1 at 925 seconds per block.

Era timing depends on difficulty tracking the 925-second schedule. Three consensus rules protect it:

- difficulty follows the capped ASERT schedule described in Section 3.1, so an honest chain stays on the 925-second target, and a stall counts for at most one day of solvetime rather than becoming a backlog of easy blocks;
- each block's timestamp must be strictly later than its parent's, so a miner cannot stamp one block far ahead to make the next one easier and then stamp back;
- median-time-past of 11 blocks and the two-hour future-time limit still apply, which caps how far ahead any timestamp can go.

A simulation of these rules in the reference implementation (`contrib/marsx/daa-sim.py`) is reported in Appendix B. Under honest timestamps and a constant hash rate, the capped schedule stays on the 925-second plan through height 850,000. Extra hash rate can bring an era transition forward only by a one-time lead, and timestamp manipulation cannot pull it in materially. A long stall delays issuance instead of creating a cheap backlog that would pull the next era in. The stall, recovery, and timestamp-attack figures are in Appendix B.

## 7. Network

Nodes operate as in Bitcoin: new transactions and blocks are broadcast to all nodes, each node collects transactions into a block and works on finding a proof of work for it, and nodes accept a block only if all transactions in it are valid. Nodes consider the chain with the most cumulative work to be correct, except during the launch period, when they also apply a reorg limit and launch checkpoints (§7.2).

Network identifiers keep MarsX nodes from connecting to nodes of other chains:

| Network | Magic | P2P port | RPC port |
| --- | --- | ---: | ---: |
| Mainnet | `4D415253` ("MARS") | 37421 | 37420 |
| Testnet | "MART" | 37431 | 37430 |
| Testnet4 | "MARU" | 37441 | 37440 |
| Signet | `49BE89F4` (derived) | 37451 | 37450 |
| Regtest | "MARR" | 37461 | 37460 |

Peers are found through DNS seeds: `seed.marsx2051.com` for mainnet and `testnet-seed.marsx2051.com` for testnet. The software contains no hardcoded seed nodes; a node that cannot reach a DNS seed must be given peers manually. Mainnet currently lists a single DNS seed, which is a single point of failure: if that seed is unreachable, new nodes cannot find peers unless they are given addresses by hand.

### 7.1 Launch

The network launched on 25 November 2026 (§5) with one node, operated by the founder, mining from genesis. Merge mining is rejected until height 1,344 (about 14.39 days) (§3.2). That part of the native-only window is a consensus rule, not merely a policy: an AuxPoW block below 1,344 is invalid. Native blocks remain valid at every height, so the rule does not, by itself, stop another operator from mining native SHA-256d blocks during the window. Its purpose is to let the chain run and be observed under one operator before merge-mined hash power can join and before difficulty adjusts to that hash power.

The founder operates the launch node on a cloud server, with a second node kept as a backup so that the chain and its history survive the loss of either machine. Both run the standard MarsX node software and connect to peers over the ordinary peer-to-peer protocol. SHA-256 mining hardware reaches the node through a stratum bridge, which translates the miners' stratum work requests into block templates from the node and submits solved blocks back to it. None of this infrastructure has any special status in consensus: any other operator running the same software validates the same chain by the same rules.

### 7.2 Launch-Period Finality and Checkpoints

The reorg limit is a node policy, not a block-validity rule. Through height 64,127, the node refuses a reorganization deeper than 10 blocks, even if the alternative chain has more cumulative work. The depth is the height of the current tip minus the height of the fork point, which is the number of blocks that would be disconnected from the active chain. The limit then grows linearly from 10 toward 2,016 over the next 4,032 blocks (1,036 hours, or about 43.17 days), and turns off at tip height 68,160 (about 729.72 days). A heavier chain that is refused is set aside, not deleted; it remains in the node's block index and is only skipped when choosing a tip. This is a temporary launch-era safeguard: it bounds how far a payment can be undone while native hash power is still small, including before merge-mined hash share has grown, and the taper avoids ending that protection all at once at height 64,128.

The rule has a cost: a node that falls behind or is partitioned while the limit is in force, and then sees a valid heavier chain deeper than the limit at its tip, will not follow it automatically and may need manual intervention. An attacker who can keep a node off the network, or far enough behind, can try to induce that state. The benefit, already stated above, is a bound on how far a payment can be undone while native hash power is still small. A refused heavier chain is kept in the node's block index and only skipped when choosing a tip, so an operator can inspect it. Following it is a deliberate choice by that operator. This paper does not specify a mainnet switch for bypassing the limit, and the testing settings in this section are not that interface.

The same launch era uses checkpoints: hardcoded height-and-hash pairs shipped in a release, not signed by a council. Operators choose whether to run the release, which is why the claim that there are no privileged signers still holds in that sense. Each network's list begins as genesis only. The founder intends to ship a release with the newest 144-spaced checkpoint at least weekly, at heights 0, 144, 288, and so on through 64,080, the last multiple of 144 below 64,128. This is an intention, not a protocol rule. Checkpoints below height 64,128 remain enforced permanently; none are added or enforced at or after that height. History through block 64,127 therefore rests on the founder's trust assumption, and history after it rests only on hash power. A header that conflicts with a checkpoint below that height is rejected, as is a fork that does not descend from a known checkpoint. The point of a checkpoint is to make a fresh or resyncing node and a long-running node agree on the chain below that height.

Checkpoints are a trust assumption in the founder during launch. A checkpoint only protects nodes running a release that contains it, so a reorganization deeper than 10 blocks before the next checkpoint can still split a fresh or resyncing node from a long-running one. Exchanges and other operators that resync are exposed to that split.

The `-maxreorgdepth`, `-reorgfinalityheight`, `-reorgtaperblocks`, and `-reorgdepthceiling` settings exist only for testing; they are not a mainnet operating interface.

## 8. Staking

Holders may lock coins to take part in governance. Staking does not affect who may produce blocks or the proof-of-work required; it only gives weight in votes. The vote locks, unstaking delay and deposit burns described in this section and in §9 are specified rules. They are not yet implemented in MarsX Core, so no node enforces them today. Before they can bind anyone, they would have to be added to the node and activated under §10.

- The holder chooses the lock duration.
- Unstaking takes effect after a delay of 96 blocks (24.67 hours). A coin that has cast a vote on a proposal is locked from the block it votes until that proposal's last vote closes, after which the 96-block unstaking delay begins (§9.3). A coin may vote on the in-progress standard proposal and the in-progress security-track proposal at the same time; each vote has its own lock until that proposal's last vote closes, and if the coin has voted on both, the 96-block unstaking delay begins after the later of those votes closes. Coins that have not voted can always unstake.
- There is no slashing. Staked coins cannot be confiscated or reduced by the protocol.
- Wallets warn the user when a chosen lock exceeds 960 blocks (about 10.28 days).
- Each coin's staked amount is sampled every block during a proposal's 192-block notice period and averaged; the snapshot at the end of the notice period is simply where that average is recorded (§9.3). A coin with a pending unstake request cannot vote on that proposal. A coin votes once per proposal: a qualification vote carries into the approval vote with the same weight and direction and cannot be changed; coins that did not vote in qualification may vote in approval (§9.3).

Staking earns no reward. Its only purpose is to give weight to holders who commit coins for a period of time.

## 9. Governance

MarsX defines a process by which holders propose, review, and approve changes to the protocol. The complete specification is in Appendix A; the subsections below are a summary. As §8 notes, these rules are not yet binding. The process produces a decision; it does not change the software running on anyone's node. There is no council and no privileged set of signers; that claim is limited in practice while stake is concentrated (§13).

### 9.1 Proposals

A proposal must state:

- the parameter or rule being changed;
- the new value;
- the rationale;
- the exact code change;
- the release hash of the software that implements it.

Submitting a proposal requires a deposit of the greater of 1 MarsX and one block reward at the submission height. After issuance ends the deposit is 1 MarsX. The 9.72080 MarsX bonus at height 850,000 does not count toward the block reward for this purpose. For a standard proposal, and for a security-track proposal that passes its qualification vote, the full deposit is returned. If a security-track proposal fails its qualification vote, half of the deposit is burned (sent to a provably unspendable output) and the other half is returned. The returned deposit unlocks after the 480-block cooldown (123.33 hours, or about 5.14 days) that follows the proposal's last vote, or after expiry if the proposal never starts. There is no fixed limit on the number of standard proposals per person. Queue limits, including the rule that an address may have at most one pending security-track proposal at a time and the 2,016-block expiry of a queued security-track proposal, are specified in §9.3. The deposit is the gate against spam.

### 9.2 Qualification

Before a proposal goes to an approval vote, it must pass a qualification vote. A qualification vote passes when at least 51% of the time-averaged weight that votes is in favor, and quorum is met. Qualification quorum on the standard path, and on both security-track qualification and security-track approval, is a flat 10% in every era: the time-averaged weight of the coins that vote, divided by the time-averaged weight of all staked coins over the notice period, fixed at the snapshot (§9.3, §9.4). Every qualification and approval vote, on both paths, must also meet the participation floor in §9.4: the time-averaged weight that votes must be at least 1% of the coins issued as of the snapshot height, or 2% during the guardian period (§9.5). Only coins that vote are counted in the vote; coins that unstake after the snapshot still count in the percentage denominator, as specified in §9.4.

### 9.3 Standard Path

1. **Notice:** 192 blocks (49.33 hours). During this period each coin's staked amount is sampled every block and averaged; a coin's vote weight for the proposal is that average. The snapshot at the end of the notice period is simply where that average is recorded. Coins staked after the snapshot do not vote on that proposal. This averaging is computed from on-chain stake history and adds no new trust assumption.
2. **Qualification vote:** 96 blocks (24.67 hours).
3. **Approval vote:** 100 blocks. The proposal passes at 80%, or 95% in the guardian period (§9.5), of the time-averaged vote weight that votes, subject to quorum. Those thresholds are measured in the time-averaged weight of the coins that vote; quorum is measured as in §9.4, requiring both the applicable percentage of all staked weight averaged over the notice period, fixed at the snapshot, and the participation floor in §9.4 (1% of coins issued as of the snapshot height, or 2% during the guardian period).
4. **Exit window:** 960 blocks (about 10.28 days) after a passing vote. Holders and operators who disagree have time to unstake, sell, or prepare not to upgrade.
5. **Activation:** by miner signaling (Section 10).

The total from the start of the notice period to the close of the approval vote is 388 blocks (192 notice + 96 qualification + 100 approval, about 4.15 days).

A coin votes once per proposal. A vote cast in the qualification vote carries into the approval vote, counted with the same weight and direction. Coins that did not vote in qualification may vote in approval. A coin cannot change its vote. Only coins that vote are locked. A coin that voted stays locked from the block it votes until the proposal's last vote closes (the qualification vote if that fails, otherwise the approval vote), and the 96-block unstaking delay begins after that vote closes. A coin may vote on the in-progress standard proposal and the in-progress security-track proposal at the same time; each vote has its own lock until that proposal's last vote closes, and if the coin has voted on both, the 96-block unstaking delay begins after the later of those votes closes. A coin with a pending unstake request cannot vote. Coins that do not vote are never locked and may unstake at any time.

A coin's weight is its notice-period average, fixed at the snapshot; it does not depend on when in the voting window the vote is cast. Voting late shortens a coin's lock but does not change its weight. Late voters can see the tally forming before they commit; votes are public on-chain.

At most one standard proposal and one security-track proposal may be in progress at a time; others wait in a queue. (The same rules are restated in Appendix A.) Each queue is first-come, first-served in submission order. Standard and security-track proposals use separate queues, so a security-track proposal never waits behind standard proposals. A queued proposal's deposit is locked from submission. For a standard proposal the deposit is returned in full, so holding a standard-queue slot costs only the temporary illiquidity of one deposit for as long as the slot is held. If a security-track proposal fails its qualification vote, half of the deposit is burned and only the other half is returned after the cooldown (§9.1, §9.6). An address may have at most one pending security-track proposal at a time, whether queued or in progress. A queued security-track proposal that has not started within 2,016 blocks (518 hours, or about 21.58 days) expires and its deposit is returned in full, with no burn.

A failed standard-path vote expires. There is no penalty on the standard path; the security-track half-burn of a deposit that fails qualification is specified in §9.1. The same proposal may be resubmitted after a 480-block cooldown (123.33 hours, or about 5.14 days). That cooldown applies to the proposal's release hash and to the same parameter or rule together with the same new value; changing the description text or a byte of the code does not reset the cooldown for the same parameter and value. A materially different value or rule may be submitted at any time with a new deposit.

### 9.4 Quorum

Quorum is the time-averaged weight of the coins that vote, divided by the time-averaged weight of all staked coins over the notice period (§9.3), separately from the share of voting weight in favor. The quorum denominator is the time-averaged weight of all staked coins over the notice period, fixed at the snapshot. Coins that unstake after the snapshot still count in it, which makes the percentage test harder, not easier, to meet.

A vote meets quorum only if the time-averaged weight that votes is at least both the applicable quorum percentage of that staked weight and the participation floor: 1% of the coins issued as of the snapshot height, or 2% during the guardian period (§9.5). This participation floor applies to qualification and approval votes on both the standard path and the security track. The floor guarantees a minimum absolute turnout, so a small staked base cannot pass a change with only tiny absolute turnout. The percentage test remains, so a large non-voting staker can still raise the ratio bar and make quorum harder to reach; staking without voting cannot by itself raise the floor, which is fixed against issued supply at the snapshot.

Qualification quorum on the standard path, and both the qualification and approval votes on the security track, use a flat 10% ratio test in every era (§9.2, §9.6). The era-scaled percentage below applies only to the standard approval vote: it starts at 10% in era 1 and rises by 2.5 percentage points per era to a ceiling of 20%:

| Era | Approval quorum |
| --- | ---: |
| 1 | 10% |
| 2 | 12.5% |
| 3 | 15% |
| 4 | 17.5% |
| 5 | 20% |

### 9.5 Guardian Period

During the first 64,128 blocks (about 686.56 days), a standard-path change requires 95% of the time-averaged vote weight that votes rather than 80%. In the same period the absolute participation floor is 2% of coins issued as of the snapshot height, instead of 1%, for qualification and approval votes on both the standard path and the security track (§9.4). These guardian rules — the 95% approval threshold and the 2% floor — are determined by the block at which the approval vote starts, or would have started if qualification had passed. If that block is before 64,128, the guardian rules apply to the proposal's votes for their whole duration, even if a vote later crosses that height. Early in the chain's life, stake is concentrated and few holders take part, so the protocol should be hard to change except by near-unanimous agreement.

### 9.6 Security Track

A separate path exists for active exploits and loss-of-funds bugs that can be fixed only by changing consensus rules. Its notice and voting periods are shorter than the standard path's, but it is not a rapid-response mechanism: a consensus fix still needs miner signaling (§10), as set out below. Security-track proposals may not bundle unrelated changes.

1. Notice: 192 blocks (49.33 hours).
2. Qualification vote: 96 blocks (24.67 hours), passing at 51% of the time-averaged vote weight that votes, subject to the same flat 10% ratio test as standard qualification and to the participation floor in §9.4.
3. Approval vote: 100 blocks, passing at 70% of the time-averaged vote weight that votes, subject to the same flat 10% ratio test and to the participation floor in §9.4.
4. Delay: 384 blocks (98.67 hours, or about 4.11 days).

The proposal steps total 772 blocks (about 8.27 days). The security track is exempt from the guardian period's 95% requirement; the 2% guardian participation floor still applies when guardian rules are in effect (§9.5). If a security-track proposal fails its qualification vote, half of its deposit is burned (sent to a provably unspendable output) and the other half is returned after the 480-block cooldown; a security-track proposal that passes qualification has its full deposit returned, as a standard proposal does (§9.1). Queue limits are specified in §9.3.

**How long a consensus fix takes.** A consensus change approved on this track still activates only by BIP9 miner signaling under §10. The 772 blocks above end before miner signaling starts. Signaling then needs one full 1,344-block window to lock in and a second 1,344-block window to activate, which is at least 2,688 more blocks (about 28.8 days at 925 seconds). A consensus fix on the security track therefore takes at least 3,460 blocks, about 37 days, from the start of notice, before counting the time operators need to install the release. Nothing in this track can shorten that.

**Fixes that do not change consensus rules.** Security fixes that do not change which blocks are valid, such as crashes, memory-safety bugs, denial-of-service bugs and P2P bugs, are not governance proposals. They ship as ordinary MarsX Core releases immediately, with no vote and no signaling, and are disclosed after enough nodes have upgraded. Operators choose whether to install them, as with any release (§10). The vote-and-signal path is only for fixes that change consensus rules. Publishing such a fix necessarily reveals the bug: a proposal must state the exact code change (§9.1) and the votes run in public for days, so anyone can read the change before it activates.

## 10. Delivery and Activation

A passed proposal does not update any node. The approved release, identified by its hash, is made available, and node operators decide for themselves whether to install it. MarsX Core has no automatic update mechanism. Security fixes that do not change consensus rules need no vote or signaling and ship as ordinary releases (§9.6). The complete activation and redeployment rules are in Appendix A.

A consensus change in upgraded software activates by BIP9 version-bit signaling, as in Bitcoin:

1. the signaling window is 1,344 blocks (345.33 hours, or about 14.39 days);
2. the threshold is 1,076 blocks in a window (80%);
3. the deployment moves through the usual BIP9 states: defined, started, locked in, active, or failed;
4. each deployment specifies a start time and a timeout, as in BIP9; a deployment that has not locked in by its timeout is failed.

Signaling begins only after a proposal's vote and delay have finished, so a consensus fix approved on the security track takes at least about 37 days to activate (§9.6).

Stake votes approve a proposal but never force it. Holders decide whether a change is worth deploying; miners decide whether it activates. If a deployment fails to reach the threshold, the proposal stays approved but inactive. Because it already passed its vote, it is not subject to the §9.3 cooldown; it can be shipped again as a new deployment after one full signaling window (1,344 blocks) has passed since the failed deployment's timeout. That redeployment rule applies only while the approval is still in force. An approved proposal whose deployment has not reached the BIP9 LOCKED_IN state within 26,880 blocks (about 287.78 days) after its approval vote closes expires and must be approved again, with a new vote and a new deposit. No stake vote can enforce a rule over miners who have not signaled. Nodes that do not upgrade continue to follow their own rules, so the result depends on what operators actually run. If miners activate a change that a substantial share of nodes do not run, the chain can split; operators choose which rules to follow.

## 11. Payments and Lightning

On-chain payments follow Bitcoin's confirmation model. Because blocks are about 15.4 minutes apart, six confirmations take about 90 minutes. While the launch-period reorg limit is at its 10-block floor, a payment should be treated as final only after more than 10 confirmations (eleven blocks, about 2.8 hours), not after the usual six. As the limit rises during the taper, wait until the confirmation count exceeds the limit currently in force (§7.2). A node that has seen a payment pass the reorg limit keeps refusing to reverse it while the limit is in force. Once the limit turns off at height 68,160, that protection ends and security depends on hash power. Fresh or resyncing nodes do not have the same protection (§7.2). Once the limit is off, the protection from a given number of confirmations depends on the share of SHA-256 hash power that is actually mining MarsX, natively or through merge mining (§3.2, §13). Six confirmations is enough only if that share is large; if it is small, exchanges and merchants should require more.

For small, fast payments, MarsX is designed to support Lightning-style payment channels. Lightning is a protocol with several independent implementations; any MarsX implementation would need MarsX chain parameters and a review of its timelock and confirmation-depth defaults, because those assume Bitcoin-level security against deep reorgs. Channel funds still carry reorg risk if the hash power committed to MarsX is small, especially after the reorg limit turns off at height 68,160. No Lightning implementation ships with the MarsX node today; support is planned. Wallets are expected to apply a default limit of 10 MarsX per Lightning payment, which a merchant may override.

## 12. Privacy

Privacy follows Bitcoin's model. Public keys are not tied to identities, and the public sees amounts moving between addresses without knowing who owns them. Users should use a new address for each payment. Taproot from genesis lets many spending conditions appear on-chain as single-key spends. Staking and voting records are public and link coins to governance actions; holders who want to separate them should stake from separate outputs.

## 13. Calculations

The analysis of an attacker generating an alternate chain is the same as in Bitcoin: the probability that an attacker with less than half the hash power catches up from z blocks behind falls exponentially with z. For MarsX the relevant hash power is the SHA-256 power actually mining the chain, whether natively or through merge mining (§3.2).

At launch, native hash power is small: the founder's miner is about 14 TH/s, a rate that can be rented for a few dollars an hour. Three protocol rules address that. First, merge mining is accepted from height 1,344, so existing SHA-256 miners can add their work to MarsX at no extra hashing cost once the native-only window ends, and raise the cost of a 51% attack in proportion to the hash share they commit (§3.2). Second, the launch-period reorg limit refuses deep reorganizations until it turns off at height 68,160 (§7.2). Third, releases may ship launch checkpoints (§7.2). Six confirmations is not by itself a defense at a low hash rate (§11).

These mitigations have limits. Merge mining helps only to the extent that SHA-256 miners actually merge-mine MarsX; the protocol cannot force them to, and that committed share is the real long-term security of the chain. The taper softens the old cliff at 64,128, but protection still ends at height 68,160, and a cheap 51% attack is again possible after that if the committed hash share is still small. The costs of the reorg limit and the founder-trust assumption behind checkpoints are described in §7.2.

Because blocks are spaced 925 seconds apart, a given number of confirmations takes about 1.54 times as long as on Bitcoin. Six confirmations take about 90 minutes; eleven take about 2.8 hours.

Stake voting has honest limits of its own. Staking pays no reward, applies no slashing, and imposes no duration lock beyond the lock that begins when a coin votes (§9.3), so voting power costs only temporary illiquidity. Coins that vote are locked until the proposal's last vote closes, so voting has a liquidity cost; non-voters stay free and can unstake normally. Quorum requires both a percentage of time-averaged staked weight and a floor of 1% of coins issued as of the snapshot height, or 2% during the guardian period (§9.4, §9.5). The floor means a small staked base cannot pass a change with only tiny absolute turnout; a large non-voting staker can still raise the percentage bar and block quorum. The guardian period's 95% threshold is a share of the weight that votes, so it depends on turnout. While stake is concentrated, the founder can block or carry votes. Time-averaging over the notice period closes the gap in which coins could be staked just before a snapshot to obtain full weight, and locking only voting coins means an attacker cannot freeze other holders by submitting proposals, since no one is locked who did not choose to vote. Neither measure reduces concentration. The claim that there is no council is therefore limited in practice until stake is widely distributed. Separate queues protect security-track proposals only from standard-proposal spam. One pending security-track proposal per address, and expiry of a queued security-track proposal that has not started within 2,016 blocks, limit how long a single address can occupy the queue; a junk proposal that starts and fails qualification still costs real coins (half a deposit is burned, about 0.875 MarsX in era 1). An attacker who can use many addresses, or a well-funded attacker willing to pay that burn, can still delay a real fix. The rule that security-track proposals may not bundle unrelated changes has no referee in consensus; it is enforced only by voters rejecting bundled proposals.

## 14. Future Plans: Post-Quantum Outputs

Like Bitcoin's, MarsX signatures rest on the elliptic-curve discrete logarithm problem. A large enough quantum computer running Shor's algorithm could recover a private key from its public key. Hash functions, and with them SHA-256d proof of work, lose much less to known quantum algorithms. NIST's transition plan deprecates quantum-vulnerable signatures, ECDSA included, after 2030 and disallows them under NIST standards after 2035 [9]. The Ethereum Foundation's Protocol cluster targets December 2029 for an Ethereum L1 that is quantum-resistant across execution, consensus and data. The EF notes that the date lines up with 2029 migration targets set by Google, Cloudflare and Microsoft [10]. MarsX plans to add quantum-resistant outputs while its holder base is small. None of the consensus changes described below is active. They would take effect only as a soft fork activated by miners under §10. Until §9 is implemented, the soft fork would be approved by the founder-operated process: the founder decides to ship the upgrade. Once §9 is implemented, approval would follow §9. The pool policy in §14.6 needs no consensus change.

### 14.1 Output type

A new SegWit witness version would commit to a 32-byte hash: SHA-256 of a scheme identifier followed by the public key or keys. A public key stays off-chain until its coin is spent. To spend, the witness reveals the scheme identifier, the key(s) and the signature(s). Addresses would use Bech32m, as other witness versions above zero do. For witness version 2 on mainnet the prefix would read `marsx1z…`, but that prefix is unverified and must be confirmed against the encoder before publication.

The current code limits each witness stack element to 520 bytes. Post-quantum keys and signatures are larger. The new version would therefore need its own verification rules, with an exact length for each scheme, and its own relay (standardness) rules.

### 14.2 Schemes

| Scheme ID | Scheme | Public key | Signature | Approx. input size |
|---|---|---|---|---|
| 0x01 | ML-DSA-44 (FIPS 204) [11] | 1,312 B | 2,420 B | ~977 vB |
| 0x02 | ML-DSA-44 + ECDSA hybrid | 1,345 B | ~2,492 B | ~1,003 vB |
| 0x03 | SLH-DSA-SHA2-128s (FIPS 205) [12] | 32 B | 7,856 B | ~2,015 vB |
| 0x04 | ML-DSA-65 + ECDSA hybrid (**default**) | ~1,985 B | ~3,381 B | ~1,385 vB |

These identifiers are illustrative. A P2WPKH input is about 68 vB, so post-quantum inputs are roughly 14 to 30 times larger and pay proportionally higher fees. The default hybrid, at about 1,385 vB per input, is roughly 38% larger than the ML-DSA-44 hybrid (about 1,003 vB) and about 20 times a P2WPKH input. Its higher security level is easier to defend, and because nothing is active yet, the choice can still change.

The hybrid scheme is valid only if both signatures verify. The default during the transition is the ML-DSA-65 + ECDSA hybrid. The ECDSA half guards against a classical break of ML-DSA; it adds no protection against a quantum attacker. SLH-DSA depends only on hash functions and serves as the backup. Only NIST-standardized schemes are used.

Every spend names its scheme, so a scheme found to be weak can be retired, and a new one added, by a later soft fork without redesigning the output type. Post-quantum coinbase outputs would remain pool policy, not a consensus rule, until the change has run on a public testnet and passed an outside audit.

### 14.3 Activation

Activation follows BIP9-style version-bit signaling with a start time and a timeout, under the rules in §10. The timeline is: fresh-address payouts and coinbases under the pool policy in §14.6 in December 2026 to January 2027; a public testnet in the first half of 2027; and mainnet signaling in mid 2027, subject to review and audit, and to founder-operated approval until §9 is implemented. After activation, the pool and then wallets would default to post-quantum outputs, with post-quantum by default targeted before December 2029. Retiring legacy outputs is not planned. Any such step would require approval under §9.

### 14.4 Recent findings

On November 30, 2026, Anthropic published a theoretical quantum algorithm for module-lattice problems, including those underlying ML-DSA [13]. Its authors state that the algorithms "are not practical for the parameter sets of ML-KEM and ML-DSA". An initial independent assessment by CIRG describes the attack's scale at those parameters as "galactic" [14]. CIRG still recommends continuing the transition, choosing higher security levels where affordable, using hybrids built on different mathematical foundations, and designing systems so that schemes can be replaced quickly. MarsX's planned design follows the recommendations to continue the transition, to choose a higher security level where affordable — the default hybrid uses ML-DSA-65 (§14.2) — and to keep schemes replaceable through scheme identifiers. It does not follow the hybrid recommendation as a defense against a quantum attacker. The default ML-DSA-65 + ECDSA hybrid uses different mathematics, but the ECDSA half is only a backstop against a classical break of ML-DSA; as §14.2 states, it adds no protection against a quantum attacker.

Separately, a research proposal called NAEST, built on the FAEST signature scheme (a NIST third-round candidate, not a standard [17]), claims watch-only wallets and stealth addresses for post-quantum keys [15][16]. ML-DSA and SLH-DSA lack those features because they have no public key derivation. NAEST's authors say a security proof remains future work, and it has not been benchmarked. MarsX is watching NAEST but has not adopted it.

### 14.5 Exposed public keys today

Every block from genesis to the tip was read with read-only RPC (`getblock <hash> 2`), the unspent output set was rebuilt, and every output was classified. The count was run at height 512 on November 30, 2026 (tip hash `00000000000002f0…2e06db`).

| Measure | Outputs | MarsX |
|---|---|---|
| (a) P2PK outputs, all time | 0 | 0 |
| (b) Taproot (witness v1) outputs, all time, coinbase included | 0 | 0 |
| (c) Outputs paid to an address after a spend revealed its key | 0 | 0 |
| Unspent coins at keys revealed by a spend | 0 | 0 |
| **Total unspent value at exposed keys** | **0** | **0** |
| All unspent outputs (P2WPKH coinbase) | 512 | 895.9232 |

No non-coinbase transaction had been confirmed yet, so no public key had appeared on-chain.

The count did find address reuse with no spend yet. All 512 coinbase outputs pay just two addresses:

| Address | Outputs | MarsX |
|---|---|---|
| `marsx1qkk7…re6sg3` | 415 | 726.18775 |
| `marsx1qzs0…x0wqyjh` | 97 | 169.73545 |

The first spend from either address will reveal the key that protects everything still held there. The pool policy in §14.6 fixes this going forward.

**Method.** The census script (`exposed_key_count.py`) and its runner are to be published with this paper.

1. It calls `getblockcount`, then `getblockhash` and `getblock <hash> 2` for every height.
2. It classifies each output by `scriptPubKey.type`: `pubkey` is P2PK and `witness_v1_taproot` is Taproot.
3. When an input spends an output, the script marks that output's address as revealed. Any later payment to a revealed address counts as reuse after a spend.
4. Exposed value is the unspent value in P2PK outputs, Taproot outputs, and outputs at revealed addresses.

The count will be rerun before public launch and at each milestone.

### 14.6 Phase 0: pool policy

Phase 0 is a pool policy and needs no consensus change:

- Pay only to `marsx1q` (P2WPKH) addresses, with a fresh address for every payout. Addresses are derived from a descriptor each miner registers.
- Reject `marsx1p` addresses (Taproot, which puts a tweaked public key on-chain, §2) and bare public keys.
- Solo and pool coinbase outputs also use a fresh address for every block. This ends the two-address reuse found in §14.5.
- The pool's hot wallet keeps a minimal balance and sends change to fresh addresses.

### 14.7 Merge mining and quantum risk

Merge mining is specified in §3.2 and is not changed by this section. Its proofs rely on hashes rather than signatures, so Shor's algorithm does not directly threaten them. Their security value depends on SHA-256 pools choosing to include MarsX (§13).

### 14.8 Crypto agility in practice

- **Library.** Neither liboqs nor PQClean is built as a consensus library. MarsX plans to vendor one pinned version.
- **Testing.** Releases must pass NIST ACVP test vectors. They must also be differential-tested against a second, independent implementation.
- **Strict encodings.** Verification must accept exactly one encoding per key and signature, and reject non-canonical lengths and padding, so every node agrees bit for bit.
- **Emergency path.** A broken scheme is retired through the security track (§9.6), then activated by miner signaling (§10, signaling window of 1,344 blocks, about 14.39 days). A consensus change on the security track takes at least 3,460 blocks, about 37 days, from the start of notice, before counting the time operators need to install the release (§9.6). The response to a break is therefore measured in weeks, not days. The security track covers only active exploits and loss-of-funds bugs that can be fixed only by changing consensus rules; a scheme that is weakening without such an exploit would go through the standard path (§9.3).

### 14.9 Scope: P = NP

A proof that P = NP would not by itself break MarsX. The proof might be non-constructive, or it might yield algorithms that are polynomial but impractically slow. Only an efficient, practical algorithm would threaten signatures, hash preimage resistance and proof of work, and such an algorithm would affect every blockchain equally. MarsX makes no claim of resistance to that scenario. Its design goal is narrower: being able to replace cryptographic primitives quickly if any of them weakens.

## 15. Open Questions

The following are not yet decided. This paper does not answer them.

1. **Voting lock.** Whether voting coins should stay locked until the last vote closes (as specified in §9.3) or be allowed to exit after the 96-block unstaking delay. Keeping coins locked holds voters exposed until the decision is made. Allowing earlier exit would reduce illiquidity and might raise turnout, but would let holders vote and leave before the result.
2. **Quorum denominator sabotage (partly addressed).** The participation floor in §9.4 sets a minimum absolute turnout, but the percentage test remains, so a large non-voting staker can still raise the ratio bar and block quorum at only the cost of temporary illiquidity.

The following is implementation work that remains, not an open design choice:

3. **DNS seeds.** Implement six DNS seed hostnames (Bitcoin-style, returning live peer addresses) for node bootstrapping.

## 16. Conclusion

MarsX is a Bitcoin-derived electronic cash system secured by SHA-256d proof-of-work, with a target spacing of 925 seconds and a fixed supply of 1,000,000 coins issued over five eras ending around 2051. Blocks may be mined natively at every height, or merge-mined from height 1,344 (§3.2). Launch-period safeguards, a reorg limit and checkpoints, are temporary (§7.2). It also specifies a process for holders to propose and approve changes through staked, unslashed votes, with a deposit instead of a council (§8). The design has higher thresholds during the first 64,128 blocks and a security track for consensus fixes that, at about 37 days minimum, is not a rapid response (§9.6). Approved changes would take effect only when operators install them and miners signal for them. The absence of a council would mean little while stake remains concentrated (§13). Small payments are planned to run over Lightning-style channels. The rest is Bitcoin.

## References

1. S. Nakamoto, "Bitcoin: A Peer-to-Peer Electronic Cash System," 2008.
2. Namecoin Core, release `nc31.1`.
3. Bitcoin Core, release 31.1.
4. P. Wuille, P. Todd, G. Maxwell, R. Russell, "BIP 9: Version bits with timeout and delay," 2015.
5. P. Wuille, G. Maxwell, "BIP 173: Base32 address format for native v0-16 witness outputs," 2017; P. Wuille, "BIP 350: Bech32m format for v1+ witness addresses," 2020.
6. P. Wuille, J. Nick, A. Towns, "BIP 341: Taproot," 2020.
7. J. Poon, T. Dryja, "The Bitcoin Lightning Network: Scalable Off-Chain Instant Payments," 2016 (background; Lightning support is planned, §11).
8. MarsX Core, branch `marsx-adaptation`, https://github.com/eduardoah5/marsx-node (pull requests #4, #6, #7, #13, #14, and #15; `docs/SPEC.md`).
9. NIST, IR 8547, "Transition to Post-Quantum Cryptography Standards," final, October 2026. <https://doi.org/10.6028/NIST.IR.8547>
10. Ethereum Foundation Protocol Cluster, "EF Protocol: Current and Emerging Priorities," September 7, 2026. <https://blog.ethereum.org/2026/09/07/protocol-priorities>
11. NIST, FIPS 204, "Module-Lattice-Based Digital Signature Standard" (ML-DSA), 2024. <https://doi.org/10.6028/NIST.FIPS.204>
12. NIST, FIPS 205, "Stateless Hash-Based Digital Signature Standard" (SLH-DSA), 2024. <https://doi.org/10.6028/NIST.FIPS.205>
13. Anthropic, "Four papers on lattices: a Lean 4 formalization," November 30, 2026 (paper 1: "Galactic quasi-polynomial quantum algorithms for integral and module lattices"). <https://github.com/anthropics/formal-math/tree/main/lattices>
14. Cryptography Incident Review Group, "Initial Assessment of Anthropic's Findings on Lattice Cryptography," November 30, 2026. <https://cirg.org/statements/1/>
15. Localhost Research, "NAEST," November 30, 2026. <https://lclhost.org/blog/naest/>
16. Localhost Research, "Introducing NAEST: Watch-Only Wallets and Stealth Addresses for Post-Quantum Bitcoin," Delving Bitcoin. <https://delvingbitcoin.org/t/introducing-naest-watch-only-wallets-and-stealth-addresses-for-post-quantum-bitcoin/3139>
17. NIST, "Nine Candidates Advance to the Third Round of the Additional Digital Signatures for the PQC Standardization Process," May 14, 2026. <https://www.nist.gov/news-events/news/2026/05/nine-candidates-advance-third-round-additional-digital-signatures-pqc>

## Appendix A. Governance and Activation Specification

This appendix is the complete specification of the process summarized in §8–§10. If a sentence here conflicts with the summary, this appendix governs once the rules are implemented and activated (§8, §10).

### A.1 Governance (full text of §9)

MarsX defines a process by which holders propose, review, and approve changes to the protocol. As §8 notes, these rules are specified but not yet implemented in MarsX Core. The process produces a decision; it does not change the software running on anyone's node. There is no council and no privileged set of signers; that claim is limited in practice while stake is concentrated (§13).

### 9.1 Proposals

A proposal must state:

- the parameter or rule being changed;
- the new value;
- the rationale;
- the exact code change;
- the release hash of the software that implements it.

Submitting a proposal requires a deposit of the greater of 1 MarsX and one block reward at the submission height. After issuance ends the deposit is 1 MarsX. The 9.72080 MarsX bonus at height 850,000 does not count toward the block reward for this purpose. For a standard proposal, and for a security-track proposal that passes its qualification vote, the full deposit is returned. If a security-track proposal fails its qualification vote, half of the deposit is burned (sent to a provably unspendable output) and the other half is returned. A queued security-track proposal that has not started within 2,016 blocks (518 hours, or about 21.58 days) expires and its deposit is returned in full, with no burn (§9.6). The returned deposit unlocks after the 480-block cooldown (123.33 hours, or about 5.14 days) that follows the proposal's last vote, or after expiry if the proposal never starts. There is no fixed limit on the number of standard proposals per person. An address may have at most one pending security-track proposal at a time, whether queued or in progress (§9.6). The deposit is the gate against spam.

### 9.2 Qualification

Before a proposal goes to an approval vote, it must pass a qualification vote. A qualification vote passes when at least 51% of the time-averaged weight that votes is in favor, and quorum is met. Qualification quorum on the standard path, and on both security-track qualification and security-track approval, is a flat 10% in every era: the time-averaged weight of the coins that vote, divided by the time-averaged weight of all staked coins over the notice period, fixed at the snapshot (§9.3, §9.4). Every qualification and approval vote, on both paths, must also meet the participation floor in §9.4: the time-averaged weight that votes must be at least 1% of the coins issued as of the snapshot height, or 2% during the guardian period (§9.5). Only coins that vote are counted in the vote; coins that unstake after the snapshot still count in the percentage denominator, as specified in §9.4.

### 9.3 Standard Path

1. **Notice:** 192 blocks (49.33 hours). During this period each coin's staked amount is sampled every block and averaged; a coin's vote weight for the proposal is that average. The snapshot at the end of the notice period is simply where that average is recorded. Coins staked after the snapshot do not vote on that proposal. This averaging is computed from on-chain stake history and adds no new trust assumption.
2. **Qualification vote:** 96 blocks (24.67 hours).
3. **Approval vote:** 100 blocks. The proposal passes at 80%, or 95% in the guardian period (§9.5), of the time-averaged vote weight that votes, subject to quorum. Those thresholds are measured in the time-averaged weight of the coins that vote; quorum is measured as in §9.4, requiring both the applicable percentage of all staked weight averaged over the notice period, fixed at the snapshot, and the participation floor in §9.4 (1% of coins issued as of the snapshot height, or 2% during the guardian period).
4. **Exit window:** 960 blocks (about 10.28 days) after a passing vote. Holders and operators who disagree have time to unstake, sell, or prepare not to upgrade.
5. **Activation:** by miner signaling (Section 10).

The total from the start of the notice period to the close of the approval vote is 388 blocks (192 notice + 96 qualification + 100 approval, about 4.15 days).

A coin votes once per proposal. A vote cast in the qualification vote carries into the approval vote, counted with the same weight and direction. Coins that did not vote in qualification may vote in approval. A coin cannot change its vote. Only coins that vote are locked. A coin that voted stays locked from the block it votes until the proposal's last vote closes (the qualification vote if that fails, otherwise the approval vote), and the 96-block unstaking delay begins after that vote closes. A coin may vote on the in-progress standard proposal and the in-progress security-track proposal at the same time; each vote has its own lock until that proposal's last vote closes, and if the coin has voted on both, the 96-block unstaking delay begins after the later of those votes closes. A coin with a pending unstake request cannot vote. Coins that do not vote are never locked and may unstake at any time.

A coin's weight is its notice-period average, fixed at the snapshot; it does not depend on when in the voting window the vote is cast. Voting late shortens a coin's lock but does not change its weight. Late voters can see the tally forming before they commit; votes are public on-chain.

At most one standard proposal and one security-track proposal may be in progress at a time; others wait in a queue. Each queue is first-come, first-served in submission order. Standard and security-track proposals use separate queues, so a security-track proposal never waits behind standard proposals. A queued proposal's deposit is locked from submission. For a standard proposal the deposit is returned in full, so holding a standard-queue slot costs only the temporary illiquidity of one deposit for as long as the slot is held. If a security-track proposal fails its qualification vote, half of the deposit is burned and only the other half is returned after the cooldown (§9.1, §9.6). An address may have at most one pending security-track proposal at a time, whether queued or in progress. A queued security-track proposal that has not started within 2,016 blocks (518 hours, or about 21.58 days) expires and its deposit is returned in full, with no burn.

A failed standard-path vote expires. There is no penalty on the standard path; the security-track half-burn of a deposit that fails qualification is specified in §9.1. The same proposal may be resubmitted after a 480-block cooldown (123.33 hours, or about 5.14 days). That cooldown applies to the proposal's release hash and to the same parameter or rule together with the same new value; changing the description text or a byte of the code does not reset the cooldown for the same parameter and value. A materially different value or rule may be submitted at any time with a new deposit.

### 9.4 Quorum

Quorum is the time-averaged weight of the coins that vote, divided by the time-averaged weight of all staked coins over the notice period (§9.3), separately from the share of voting weight in favor. The quorum denominator is the time-averaged weight of all staked coins over the notice period, fixed at the snapshot. Coins that unstake after the snapshot still count in it, which makes the percentage test harder, not easier, to meet.

A vote meets quorum only if the time-averaged weight that votes is at least both the applicable quorum percentage of that staked weight and the participation floor: 1% of the coins issued as of the snapshot height, or 2% during the guardian period (§9.5). This participation floor applies to qualification and approval votes on both the standard path and the security track. The floor guarantees a minimum absolute turnout, so a small staked base cannot pass a change with only tiny absolute turnout. The percentage test remains, so a large non-voting staker can still raise the ratio bar and make quorum harder to reach; staking without voting cannot by itself raise the floor, which is fixed against issued supply at the snapshot.

Qualification quorum on the standard path, and both the qualification and approval votes on the security track, use a flat 10% ratio test in every era (§9.2, §9.6). The era-scaled percentage below applies only to the standard approval vote: it starts at 10% in era 1 and rises by 2.5 percentage points per era to a ceiling of 20%:

| Era | Approval quorum |
| --- | ---: |
| 1 | 10% |
| 2 | 12.5% |
| 3 | 15% |
| 4 | 17.5% |
| 5 | 20% |

### 9.5 Guardian Period

During the first 64,128 blocks (about 686.56 days), a standard-path change requires 95% of the time-averaged vote weight that votes rather than 80%. In the same period the absolute participation floor is 2% of coins issued as of the snapshot height, instead of 1%, for qualification and approval votes on both the standard path and the security track (§9.4). These guardian rules — the 95% approval threshold and the 2% floor — are determined by the block at which the approval vote starts, or would have started if qualification had passed. If that block is before 64,128, the guardian rules apply to the proposal's votes for their whole duration, even if a vote later crosses that height. Early in the chain's life, stake is concentrated and few holders take part, so the protocol should be hard to change except by near-unanimous agreement.

### 9.6 Security Track

A separate path exists for active exploits and loss-of-funds bugs that can be fixed only by changing consensus rules. Its notice and voting periods are shorter than the standard path's, but it is not a rapid-response mechanism: a consensus fix still needs miner signaling (§10), as set out below. Security-track proposals may not bundle unrelated changes.

1. Notice: 192 blocks (49.33 hours).
2. Qualification vote: 96 blocks (24.67 hours), passing at 51% of the time-averaged vote weight that votes, subject to the same flat 10% ratio test as standard qualification and to the participation floor in §9.4.
3. Approval vote: 100 blocks, passing at 70% of the time-averaged vote weight that votes, subject to the same flat 10% ratio test and to the participation floor in §9.4.
4. Delay: 384 blocks (98.67 hours, or about 4.11 days).

The proposal steps total 772 blocks (about 8.27 days). The security track is exempt from the guardian period's 95% requirement; the 2% guardian participation floor still applies when guardian rules are in effect (§9.5). If a security-track proposal fails its qualification vote, half of its deposit is burned (sent to a provably unspendable output) and the other half is returned after the 480-block cooldown; a security-track proposal that passes qualification has its full deposit returned, as a standard proposal does (§9.1). At most one standard proposal and one security-track proposal may be in progress at a time; others wait in a queue. Each queue is first-come, first-served in submission order, as specified in §9.3. Standard and security-track proposals use separate queues, so a security-track proposal never waits behind standard proposals. An address may have at most one pending security-track proposal at a time, whether queued or in progress. A queued security-track proposal that has not started within 2,016 blocks (518 hours, or about 21.58 days) expires and its deposit is returned in full, with no burn.

**How long a consensus fix takes.** A consensus change approved on this track still activates only by BIP9 miner signaling under §10. The 772 blocks above end before miner signaling starts. Signaling then needs one full 1,344-block window to lock in and a second 1,344-block window to activate, which is at least 2,688 more blocks (about 28.8 days at 925 seconds). A consensus fix on the security track therefore takes at least 3,460 blocks, about 37 days, from the start of notice, before counting the time operators need to install the release. Nothing in this track can shorten that.

**Fixes that do not change consensus rules.** Security fixes that do not change which blocks are valid, such as crashes, memory-safety bugs, denial-of-service bugs and P2P bugs, are not governance proposals. They ship as ordinary MarsX Core releases immediately, with no vote and no signaling, and are disclosed after enough nodes have upgraded. Operators choose whether to install them, as with any release (§10). The vote-and-signal path is only for fixes that change consensus rules. Publishing such a fix necessarily reveals the bug: a proposal must state the exact code change (§9.1) and the votes run in public for days, so anyone can read the change before it activates.

### A.2 Delivery and Activation (full text of §10)

A passed proposal does not update any node. The approved release, identified by its hash, is made available, and node operators decide for themselves whether to install it. MarsX Core has no automatic update mechanism. Security fixes that do not change consensus rules need no vote or signaling and ship as ordinary releases (§9.6).

A consensus change in upgraded software activates by BIP9 version-bit signaling, as in Bitcoin:

1. the signaling window is 1,344 blocks (345.33 hours, or about 14.39 days);
2. the threshold is 1,076 blocks in a window (80%);
3. the deployment moves through the usual BIP9 states: defined, started, locked in, active, or failed;
4. each deployment specifies a start time and a timeout, as in BIP9; a deployment that has not locked in by its timeout is failed.

Signaling begins only after a proposal's vote and delay have finished, so a consensus fix approved on the security track takes at least about 37 days to activate (§9.6).

Stake votes approve a proposal but never force it. Holders decide whether a change is worth deploying; miners decide whether it activates. If a deployment fails to reach the threshold, the proposal stays approved but inactive. Because it already passed its vote, it is not subject to the §9.3 cooldown; it can be shipped again as a new deployment after one full signaling window (1,344 blocks) has passed since the failed deployment's timeout. That redeployment rule applies only while the approval is still in force. An approved proposal whose deployment has not reached the BIP9 LOCKED_IN state within 26,880 blocks (about 287.78 days) after its approval vote closes expires and must be approved again, with a new vote and a new deposit. No stake vote can enforce a rule over miners who have not signaled. Nodes that do not upgrade continue to follow their own rules, so the result depends on what operators actually run. If miners activate a change that a substantial share of nodes do not run, the chain can split; operators choose which rules to follow.

## Appendix B. Difficulty-Adjustment Simulation

The reference implementation includes a simulation of the era-schedule rules in §6.1 (`contrib/marsx/daa-sim.py`). Its results:

- With honest timestamps and constant hash rate, blocks average 924.9 seconds over 100,000 blocks (seeds 924.9 / 925.1 / 924.7), which puts height 850,000 about 24.91 years after block 1, the same as the 925-second plan. The earlier per-block rule, which clamped a single timestamp gap to a 4× change, averaged about 2,328 seconds under the same conditions, or about 63 years. Uncapped absolute ASERT averaged 925.0 seconds.
- After a three-week stall, "cheap" means easier than 1.05× the returning miner's equilibrium, and each cheap block is one block subsidy. At the original hash rate, uncapped absolute ASERT yields 2,361 cheap blocks in 4.2 days; the cap yields 283 cheap blocks in 2.0 days. At 100× the hash rate, the figures are 3,153 cheap blocks in 6.1 days versus 1,053 cheap blocks in 3.5 days. The 100× row includes the ordinary climb to a harder target. The stall itself is the difference: about 2,100 extra cheap blocks under the uncapped rule, and about 280 under the cap.
- A real 90% hash rate loss, with solvetimes still under a day so the cap does not fire, recovers in about 6.6 days and 306 blocks to an instantaneous interval of about 940 seconds (within 2% of the new equilibrium). The cap does not trap a chain whose miners are still producing blocks.

Timestamp attacks over 60 days, with hash rate matched to the opening target and stamps forced inside the monotonic, median, and two-hour rules:

| Policy | Blocks/day | Planned |
| --- | ---: | ---: |
| Honest wall clock | 93.55 | 93.41 |
| Always stamp at the 2 h cap | 93.67 | 93.41 |
| Audit sawtooth, clipped to the rules | 48.86 | 93.41 |
| Always stamp parent+1 | 8.36 | 93.41 |

Stamping at the two-hour cap is about 16 extra blocks in 60 days, not a faster rate. Thirty days of the clipped sawtooth, then honest stamps until the target is back near 1, finished 3 blocks under the schedule.

