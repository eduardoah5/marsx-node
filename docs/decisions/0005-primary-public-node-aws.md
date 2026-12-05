# ADR 0005: The AWS node is the primary public node

- **Date:** 2026-12-05
- **Status:** Proposed
- **Decided by:** Eduardo Hinojosa

## Context

An earlier informal note, dated 2026-12-01, described the AWS node as a backup plan for the Dell Ubuntu node on Eduardo's home network. That is not how the network is actually run.

The 2026-11-30 cutover moved Elastic IP `23.21.208.233` (allocation `eipalloc-087640d23eb3756e5`) to EC2 instance `i-06bec7fc5da2c9b63` in `us-east-1`. That instance's Name tag is `marsx-node`. On 2026-12-05, public DNS showed both `seed.marsx2051.com` and `x9.seed.marsx2051.com` as A records for `23.21.208.233`, TTL 3600. Miners and the Dell follow that IP. Stratum is port 3433. The older instance `i-05d38668ce0e1807f` is tagged `bkup-Spare=marsx-node`, has no public IP, and its SSM link has been down since 2026-12-02.

This record supersedes the 2026-12-01 informal note.

`src/namecoin-core/contrib/seeder/README.md` says no node address is committed to the repo, to a zone file in git, or to `dnsseed.dat`. This record names the Elastic IP at Eduardo's request. Eduardo should confirm, before any push, whether to keep the address or redact it.

## Decision

The AWS node is the primary, main public MarsX node:

| | |
|---|---|
| Instance | `i-06bec7fc5da2c9b63` |
| Region | `us-east-1` |
| Name tag | `marsx-node` |
| Elastic IP | `23.21.208.233` |
| Allocation | `eipalloc-087640d23eb3756e5` |
| DNS | `seed.marsx2051.com` and `x9.seed.marsx2051.com`, both A records to that IP, TTL 3600, verified 2026-12-05 via public DNS |

The Dell Ubuntu node on Eduardo's home network is secondary. It is a backup, for redundancy only. The spare instance `i-05d38668ce0e1807f` is not part of the active topology.

## Consequences

- Deploys and upgrades, including the post-quantum build, go to the AWS node first.
- Restarting the AWS node briefly interrupts miners and the Dell while they are connected through the Elastic IP. Stratum stays on port 3433.
- The Dell stays in sync as the backup. It is not the node the seed names advertise.
- The spare instance is not in the active topology. Its SSM link has been down since 2026-12-02.
- Publishing this file publishes the Elastic IP. That conflicts with the standing rule in `contrib/seeder/README.md`. Eduardo confirms whether to keep or redact the address before this commit is pushed.
