# ADR 0001: Decide the ECDSA-to-ML-DSA-65 UTXO migration up front

- **Date:** 2026-12-03
- **Status:** Accepted
- **Decided by:** Eduardo Hinojosa

## Context

MarsX signatures are ECDSA and BIP340 Schnorr. A later soft fork is planned to add ML-DSA-65 outputs. Coins already in legacy outputs will still need a defined path onto that new output type. Leaving that path unnamed until activation invites a second consensus argument after the script rules are already in review, and a chain can stall if spend rules and migration rules are decided by different groups at different times.

The whitepaper says retiring legacy outputs is not planned, and that any such step would need its own approval. It does not name the migration procedure. No migration code exists.

## Decision

The approach for moving existing UTXOs from ECDSA (and Taproot) to ML-DSA-65 is resolved now. It is specified up front in the soft-fork design spec, in the same document as the script and activation rules, and it is not deferred to a later paper or a later soft fork.

Eduardo Hinojosa confirmed the mechanism on 2026-12-03. It is voluntary opt-in migration to witness v2. A holder moves coins by spending an existing output, under that output's current rules, to a witness v2 output. Legacy ECDSA and Taproot outputs stay valid. There is no freeze and no forced retirement.

A deadline freeze, or a sunset of outputs whose public key is already exposed, was considered and rejected. The full write-up is §7 of [docs/pq-softfork-design-spec.md](../pq-softfork-design-spec.md).

## Consequences

- Review of the soft fork includes migration, not only witness v2 verification.
- A design that says "migration TBD", or that freezes or retires legacy outputs, does not satisfy this decision.
- The rest of the soft-fork spec is still a draft. This migration mechanism is decided.
- Nothing in this decision activates a rule, freezes a coin, or changes consensus.
