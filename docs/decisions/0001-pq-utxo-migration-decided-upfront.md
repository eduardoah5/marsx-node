# ADR 0001: Decide the ECDSA-to-ML-DSA-65 UTXO migration up front

- **Date:** 2026-12-03
- **Status:** Accepted
- **Decided by:** Eduardo Hinojosa

## Context

MarsX signatures are ECDSA and BIP340 Schnorr. A later soft fork is planned to add ML-DSA-65 outputs. Coins already in legacy outputs will still need a defined path onto that new output type. Leaving that path unnamed until activation invites a second consensus argument after the script rules are already in review, and a chain can stall if spend rules and migration rules are decided by different groups at different times.

The whitepaper says retiring legacy outputs is not planned, and that any such step would need its own approval. It does not name the migration procedure. No migration code exists.

## Decision

The approach for moving existing UTXOs from ECDSA (and Taproot) to ML-DSA-65 is resolved now. It will be specified up front in the soft-fork design spec, in the same document as the script and activation rules, and it will not be deferred to a later paper or a later soft fork.

This record does not choose a mechanism. The mechanism is the one written in the migration section of [docs/pq-softfork-design-spec.md](../pq-softfork-design-spec.md). That section is the specification of the decision. If the mechanism changes, this ADR stays as the requirement that a mechanism is named before the soft fork is proposed for activation, and the spec is what changes.

## Consequences

- Review of the soft fork includes migration, not only witness v2 verification.
- A design that says "migration TBD" does not satisfy this decision.
- The current spec text is still a draft. The requirement to specify migration up front is accepted; the particular mechanism in the draft is labeled there as proposed until Eduardo confirms it.
- Nothing in this decision activates a rule, freezes a coin, or changes consensus.
