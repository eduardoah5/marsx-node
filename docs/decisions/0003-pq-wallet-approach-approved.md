# ADR 0003: Approve descriptor-wallet support for hybrid post-quantum keys

- **Date:** 2026-12-04
- **Status:** Accepted
- **Decided by:** founder approval, recorded 2026-12-04

## Context

MarsX wallets are descriptor-only. Creating or loading a legacy wallet is rejected (`wallet/rpc/wallet.cpp` around lines 402–405 requires the descriptors flag; `wallet/wallet.cpp` around lines 2409–2410 returns `LEGACY_WALLET` and tells the caller to migrate).

`createpqaddress` keeps the ML-DSA-65 + ECDSA hybrid key in process memory only (`rpc/pq.cpp` around lines 63–66). The private key is not returned and is not written to the wallet. It is forgotten when the process exits.

Signing is linked into the node (`pq/sign.cpp` calls `mldsa65_sign`). `signpqtransaction` returns `complete=true` even when other inputs are still unsigned (`rpc/pq.cpp` around line 196). That result is not a finished transaction.

Options considered:

| Option | Scope | Estimate |
|---|---|---|
| A | A key-file wallet, outside the descriptor wallet | 1–2 person-weeks |
| B | Descriptor-wallet receive and spend for the hybrid key | 4–8 person-weeks |
| C | Option B, plus PSBT and hardware signers | 8–14 person-weeks |
| D | Legacy-wallet only | Not viable. Legacy wallet creation and load are already blocked. |

## Decision

Approve Option B: full descriptor-wallet support for ML-DSA-65 + ECDSA hybrid keys (scheme `0x04`), with an opt-in hybrid post-quantum address type (`marsx1z` on mainnet, `rmarsx1z` on regtest). Launch it with a public spend demo: fund a hybrid address and spend it, and publish a transaction that anyone can verify.

Fallback: Option A, a quick key-file wallet, if a demo is needed before Bitcoin's late-January 2027 post-quantum upgrade.

## Consequences

- The `signpqtransaction` `complete=true` bug must be fixed before any demo. A response must not claim the transaction is complete while inputs are still unsigned.
- Do not claim "first post-quantum wallet" in marketing.
- No mainnet activation is implied. The BIP9 start time and activation remain separate decisions.
