# MarsX PQ soft fork — design spec

**Status:** DRAFT v0.1 (2026-12-03). Regtest and prototype only. Not activated on any network.
**This document does not change code.** It describes a soft fork that is not implemented, except where it points at the opt-in ML-DSA-65 library that already exists and is not linked into `marsxd`.

Numbers below are taken from the tree this branch builds, or from `docs/whitepaper.md` §14 when the text says so. A figure that is neither is marked TBD.

## 1. Summary

Add a witness version 2 output whose 32-byte program is a commitment to a post-quantum public key. The default spend is the whitepaper's scheme `0x04`: an ML-DSA-65 signature and an ECDSA signature, both required. Existing outputs stay spendable. Holders move coins by spending them to a v2 output. There is no freeze and no automatic retirement of legacy outputs in this draft.

Proof of work stays SHA-256d on the header (`CheckProofOfWork` in `src/namecoin-core/src/validation.cpp`). Replacing that hash would be a hard fork and is out of scope.

The prototype verifier and signer live in `pq-prototype/` and, when CMake is configured with `-DWITH_PQ_MLDSA=ON` (default off), behind `src/namecoin-core/src/pq/mldsa65.{h,cpp}`. That wrapper is linked only into `test_marsx`. `marsxd` does not call it. Consensus, script, policy, wallet, and chain parameters do not reference it.

## 2. Non-goals

- No change to SHA-256d, ASERT, the 925-second spacing, or AuxPoW parent-chain proof of work.
- No new output on mainnet, testnet, testnet4, signet, or the default regtest parameters. `DeploymentPos` today is only `DEPLOYMENT_TESTDUMMY` and `DEPLOYMENT_TAPROOT` (`src/namecoin-core/src/consensus/params.h`).
- No wallet sweep, no address encoder change, and no consensus flag in this draft's implementation. Those are specified here so the later patch has a target.
- SLH-DSA and ML-DSA-44 are named in the whitepaper and are not specified here beyond "not the default."

## 3. Decision callout

**UTXO migration: RESOLVED up front per Eduardo's executive decision (see ADR 0001).**

The migration approach is part of this spec. It is not deferred. The mechanism written in §7 is the current proposal. It is labeled there as proposed until Eduardo confirms that specific mechanism. ADR 0001 does not itself pick a mechanism; it requires that the spec's migration section is the place the choice is written.

## 4. What the code does today

### 4.1 Version bits

`BIP9Deployment` (`consensus/params.h`) has `bit`, `nStartTime`, `nTimeout`, `min_activation_height`, `period`, and `threshold`. `min_activation_height` holds `LOCKED_IN` until `pindexPrev->nHeight + 1` reaches it (`versionbits.cpp`). State changes only on a period boundary, not on an ASERT window.

`VersionBitsConditionChecker::Condition` (`versionbits_impl.h`) is true only when `(nVersion & VERSIONBITS_TOP_MASK) == VERSIONBITS_TOP_BITS` and the deployment bit is set. The constants in `versionbits.h` are `VERSIONBITS_TOP_BITS = 0x20000000`, `VERSIONBITS_TOP_MASK = 0xE0000000`, and `VERSIONBITS_NUM_BITS = 29`.

Assigned bits in `kernel/chainparams.cpp`, on every network that sets them:

| Deployment | Bit | Start | Period / threshold |
|---|---|---|---|
| `testdummy` | 13 | `NEVER_ACTIVE`, except regtest where start is `0` | 1344 / 1076, regtest 144 / 116 |
| `taproot` | 2 | `ALWAYS_ACTIVE` | same |

1344 and 1076 are 80% of 1344, rounded up from 1075.2. The comment in chainparams says 1344 blocks is 14 days, 9 hours, 20 minutes at the 925-second spacing. Regtest uses 144 and 116 (80% of 144). The same 1344/1076 and, when `MineBlocksOnDemand()`, 144/116 pair is hardcoded for unknown-bit warnings in `versionbits.cpp`. The struct default of period 2016 / threshold 1916 is not what MarsX networks set.

`-vbparams=deployment:start:end[:min_activation_height]` is parsed only in `ReadRegTestArgs` (`chainparams.cpp`). The help text in `chainparamsbase.cpp` marks it regtest-only. The deployment name must already exist in `VersionBitsDeploymentInfo` (`deploymentinfo.cpp`), which today lists only `testdummy` and `taproot`.

### 4.2 AuxPoW and BIP9

`CPureBlockHeader` (`primitives/pureheader.h`) stores the AuxPoW flag in bit 8 (`VERSION_AUXPOW = 1 << 8`) and the chain id above bit 16 (`VERSION_CHAIN_START = 1 << 16`). `GetChainId()` is `nVersion / VERSION_CHAIN_START`. The MarsX id is `0x4D58` (`consensus/params.h`), checked on AuxPoW headers in `CheckProofOfWork`. Native headers do not carry the id. The comment there says a native block does not carry the chain id, so a solo BIP9 header stays valid.

An AuxPoW header with chain id `0x4D58` has high bits `0x4D580000`. Masked with `0xE0000000` that is `0x40000000`, not `0x20000000`. `Condition()` is therefore false for every such header, whatever the low signal bits are. A native header that sets bit 8 is `IsAuxpow()` and is rejected by `CheckProofOfWork` if it has no AuxPoW payload. Bit 8 cannot be a BIP9 signal bit.

AuxPoW is valid from height 1344 on mainnet, testnet, testnet4, and signet, and from height 0 on regtest unless `-auxpowstartheight` moves it (`kernel/chainparams.cpp`). Native blocks stay valid at every height.

### 4.3 Script

`VerifyWitnessProgram` (`script/interpreter.cpp`) handles witness v0 and witness v1 Taproot. Any other version, size, or P2SH combination hits the final `else`: if `SCRIPT_VERIFY_DISCOURAGE_UPGRADABLE_WITNESS_PROGRAM` is set it fails; otherwise it returns true. That flag is not set by `GetBlockScriptFlags` (`validation.cpp`), which sets `SCRIPT_VERIFY_P2SH | SCRIPT_VERIFY_WITNESS | SCRIPT_VERIFY_TAPROOT` plus buried-deployment flags. It is set in `STANDARD_SCRIPT_VERIFY_FLAGS` (`policy/policy.h`) and not in `MANDATORY_SCRIPT_VERIFY_FLAGS`. So a witness v2 program is a consensus success today and a policy failure.

`MAX_SCRIPT_ELEMENT_SIZE` is 520 (`script/script.h`). `ExecuteWitnessScript` rejects a witness stack element larger than that. The v2 success path returns before `ExecuteWitnessScript`, so the 520-byte cap does not apply to a v2 spend today. It would apply if a future v2 path reused that function.

`WitnessSigOps` returns a count only for witness v0. Every other version, including v2, contributes 0. `GetTransactionSigOpCost` (`consensus/tx_verify.cpp`) multiplies legacy and P2SH sigops by `WITNESS_SCALE_FACTOR` (4) and adds the witness count unscaled. `MAX_BLOCK_WEIGHT` is 4,000,000 and `MAX_BLOCK_SIGOPS_COST` is 80,000 (`consensus/consensus.h`). `MAX_STANDARD_TX_WEIGHT` is 400,000 and `MAX_STANDARD_TX_SIGOPS_COST` is `MAX_BLOCK_SIGOPS_COST/5` (`policy/policy.h`).

`DecodeDestination` (`key_io.cpp`) accepts witness versions 0 through 16. Version 0 must be Bech32. Version 1 and above must be Bech32m. Version 1 with a 32-byte program is Taproot. Any other version 1–16 program of 2 to 40 bytes (`BECH32_WITNESS_PROG_MAX_LEN`) is `WitnessUnknown`. A 32-byte witness v2 program already decodes. The whitepaper's `marsx1z…` prefix for v2 is explicitly unverified there and is TBD against this encoder.

### 4.4 Prototype library

`pq::MLDSA65_PUBLICKEY_BYTES` is 1952 and `pq::MLDSA65_SIGNATURE_BYTES` is 3309 (`src/pq/mldsa65.h`). The secret key is 4032 bytes, the seed and `rnd` are 32, the internal `mu` is 64, and the context maximum is 255. `mldsa65_verify` is FIPS 204 Algorithm 3 (external pure). Signing takes a caller-supplied `rnd`; the deterministic variant uses 32 zero bytes. Neither function is called from consensus.

## 5. Activation predicate

### 5.1 New deployment

Add `DEPLOYMENT_PQ_MLDSA65` to `DeploymentPos`, and a row to `VersionBitsDeploymentInfo`, before `MAX_VERSION_BITS_DEPLOYMENTS`. Until that row exists, `-vbparams` cannot name it.

Proposed parameters, not yet in `chainparams`:

| Field | Mainnet, testnet, testnet4, signet | Regtest |
|---|---|---|
| `bit` | 4 | 4 |
| `period` | 1344 | 144 |
| `threshold` | 1076 | 116 |
| `nStartTime` | TBD | overridden by `-vbparams` in tests |
| `nTimeout` | TBD | overridden by `-vbparams` in tests |
| `min_activation_height` | TBD | 0 in unit tests unless the test sets it |

Bit 4 is free: bit 2 is Taproot, bit 13 is testdummy, and bit 8 is `VERSION_AUXPOW`. Bits 16 and above on an AuxPoW header are the chain id, not BIP9.

`nStartTime`, `nTimeout`, and `min_activation_height` are TBD. The whitepaper's target is a public testnet in the first half of 2027 and mainnet signaling in mid 2027. This draft does not convert that sentence into a median-time or a height. `min_activation_height` is the field to use once a height is chosen; activation still waits for the next period boundary after lock-in (`versionbits.cpp`).

### 5.2 AuxPoW signaling

`Condition()` on `nVersion` cannot see an AuxPoW signal. After height 1344 a large share of blocks may be AuxPoW, and 1076 of 1344 is 80% of every block in the period, not 80% of native blocks. Native-only version bits can fail to lock in even if every native miner signals.

Options:

1. **Native-only version bits.** No new signal field. AuxPoW blocks count as non-signals. Simple, and it matches `Condition()` today. It can make lock-in impossible once AuxPoW is common. Not recommended as the only signal.
2. **Coinbase commitment.** A fixed tag in the coinbase `scriptSig` (or in the coinbase witness) counts as a signal whether or not the header is AuxPoW. The child-chain miner controls the MarsX coinbase. The header version stays a legal AuxPoW version. This is a new consensus check. Recommended.
3. **Height-only activation.** Set the deployment `ALWAYS_ACTIVE` at a buried height, or ignore version bits and use `min_activation_height` alone. No miner signal. The whitepaper describes miner signaling. This is the fallback if a signal can be stalled, not the default.

**Recommendation:** keep the BIP9 state machine (period, threshold, start, timeout, `min_activation_height`) and treat a block as signaling if either of these holds: a native header with `VERSIONBITS_TOP_BITS` and bit 4 set, or the coinbase commitment. AuxPoW headers are not required to carry `VERSIONBITS_TOP_BITS`. Threshold stays 1076 of 1344 blocks in the period. The commitment bytes are TBD (a short ASCII tag plus the deployment name is enough; the exact script is not in the tree).

`-vbparams` remains the regtest way to force start, timeout, and `min_activation_height` once the deployment name is registered. It does not by itself teach AuxPoW headers to signal.

## 6. Script rules

All of §6 is proposed. None of it is in `interpreter.cpp`.

### 6.1 Output

Witness version 2, program length 32. The program is SHA-256 of a scheme identifier followed by the public key or keys, as in whitepaper §14.1. The byte layout of that preimage (where the scheme byte sits, whether keys are length-prefixed) is TBD. A 32-byte program is within the 2-to-40 byte range `DecodeDestination` already accepts as `WitnessUnknown`.

The public key stays off the chain until the spend. The ML-DSA-65 key alone is 1,952 bytes, which does not fit in a 32-byte witness program.

### 6.2 Default spend (scheme `0x04`)

Whitepaper §14.2 lists scheme `0x04` as the ML-DSA-65 + ECDSA hybrid and calls it the default. The hybrid is valid only if both signatures verify. The ECDSA half does not protect against a quantum attacker.

Exact sizes from `src/pq/mldsa65.h`, which match FIPS 204 ML-DSA-65:

- ML-DSA-65 public key: 1,952 bytes
- ML-DSA-65 signature: 3,309 bytes

The whitepaper's "~1,985 B" public key is 1,952 plus a 33-byte compressed ECDSA key. Its "~3,381 B" signature is 3,309 plus a DER ECDSA signature of about 72 bytes. Both paper figures are approximate. This draft uses the exact ML-DSA lengths and treats the ECDSA lengths as the usual compressed key and a DER signature, not as new consensus constants.

A witness that carries a 1-byte scheme id, the 1,952-byte key, the 3,309-byte signature, a 33-byte ECDSA key, and a ~72-byte ECDSA signature is about 5.4 KB before compact-size markers. The whitepaper's "~1,385 vB" per input is the published weight estimate (a P2WPKH input is about 68 vB there). It is not recomputed here as a consensus limit. `WITNESS_SCALE_FACTOR` is 4, so witness bytes are discounted; the non-witness part of a segwit input is the outpoint, an empty `scriptSig`, and the sequence.

Other scheme ids in the whitepaper table (`0x01`, `0x02`, `0x03`) are illustrative there. This draft specifies spend rules only for `0x04`. Any other scheme id at v2 is invalid until a later soft fork names it.

### 6.3 Verification

After `DEPLOYMENT_PQ_MLDSA65` is active, `VerifyWitnessProgram` for version 2 and a 32-byte program, not wrapped in P2SH:

1. Hash the revealed key material and require it to equal the program. The preimage encoding is the TBD from §6.1.
2. Require scheme byte `0x04` for this deployment. Other scheme bytes fail.
3. Require the ML-DSA-65 key to be 1,952 bytes and the ML-DSA-65 signature to be 3,309 bytes. Any other length fails. The prototype's `pq::mldsa65_verify` already rejects other lengths.
4. Require the ECDSA signature to verify under the revealed ECDSA key, over the same sighash.
5. Require `pq::mldsa65_verify` (or the same routine compiled into the node, not merely the test binary) to succeed. Context string for the consensus message is TBD; the prototype allows a context of at most 255 bytes. An empty context is the conservative proposal until a context is specified.
6. Both checks must succeed. One success is not enough.

P2SH-wrapped v2 stays on the current "return true" path (`is_p2sh` is true, and the v1 special case already excludes P2SH). Nested P2SH-PQ is out of scope.

Do not send this witness through `ExecuteWitnessScript`. That function enforces `MAX_SCRIPT_ELEMENT_SIZE` (520). A 3,309-byte signature cannot pass it. v2 needs its own length checks, as the whitepaper says.

### 6.4 Sighash

Proposed: a BIP341-style tagged hash, with a new epoch so a v2 signature is not a Taproot signature and a Taproot signature is not a v2 signature. The tag string is TBD. It must not reuse `TapSighash`, `TapLeaf`, or `TapTweak` (`interpreter.cpp` uses those via `HASHER_TAPLEAF` and `HASHER_TAPBRANCH` for Taproot only). The signed message includes the scheme id, both keys, and the usual transaction commitments (outputs, amounts, prevouts, sequence, locktime, annex if any). Annex policy is TBD; Taproot annexes are non-standard in `IsWitnessStandard` (`policy/policy.cpp`).

### 6.5 Weight and sigops

Block weight stays `MAX_BLOCK_WEIGHT` (4,000,000). No weight discount unique to PQ. A ~5.4 KB witness is legal weight and is expensive on purpose.

`WitnessSigOps` returns 0 for v2 today, so a v2 input would be free under `MAX_BLOCK_SIGOPS_COST` (80,000) and under `MAX_STANDARD_TX_SIGOPS_COST`. Proposed: count 2 for a scheme-`0x04` input (one per signature that must verify), on the witness path, which is not multiplied again by `WITNESS_SCALE_FACTOR`. That number is a proposal, not a constant in the tree. Legacy sigops stay multiplied by 4 in `GetTransactionSigOpCost`.

### 6.6 Standardness and flags

`GetBlockScriptFlags` gains a new flag, name TBD (proposed `SCRIPT_VERIFY_PQ_MLDSA65`), set only when `DeploymentActiveAt` is true for `DEPLOYMENT_PQ_MLDSA65`. Before that height the flag is absent, v2 stays a consensus success under the upgradable-witness rule, and standard mempool policy keeps rejecting it via `SCRIPT_VERIFY_DISCOURAGE_UPGRADABLE_WITNESS_PROGRAM`.

After activation, policy allows a v2 program of exactly 32 bytes and a witness of the scheme-`0x04` shape, and still sets `DISCOURAGE_UPGRADABLE_WITNESS_PROGRAM` for every other unknown program. `IsWitnessStandard` today has special cases only for v0 P2WSH and v1 Taproot; v2 needs its own branch or the discourage flag will reject a consensus-valid v2 spend at relay. Relay limits: the witness items exceed 520 bytes, so any standardness check that reuses `MAX_SCRIPT_ELEMENT_SIZE` or `MAX_STANDARD_P2WSH_STACK_ITEM_SIZE` must exempt the exact `0x04` item lengths and no others. `MAX_STANDARD_TX_WEIGHT` (400,000) still applies; one `0x04` input fits, and a transaction of many such inputs may not.

## 7. UTXO migration

**Proposed — Eduardo to confirm the specific mechanism.** This section is the migration the soft fork specifies up front (ADR 0001). It is not implemented.

### 7.1 Proposed approach

Voluntary opt-in migration, consistent with whitepaper §14:

- A legacy output (P2PKH, P2SH, P2WPKH, P2WSH, P2TR, and any other output that is valid today) stays valid after activation. Spending rules for those outputs do not change.
- The holder moves the coins by spending that output, under its existing rules, to a witness v2 output.
- No output is frozen. No output expires. Retiring legacy outputs is not part of this soft fork. The whitepaper says any retirement would be a separate approval.

That is a migration of coins the holder chooses to move, not a migration of the UTXO set by force.

### 7.2 Alternatives considered

**Deadline freeze, or a sunset of outputs whose public key is already exposed.** After a height, those outputs would not be spendable, or would be spendable only into a v2 output under a new rule.

This is contentious because it confiscates coins that do not move, including lost keys, cold storage, and outputs whose owner is slow. It also needs a precise list of "exposed." A Taproot output is an x-only key. A P2PK output is a full key. A P2PKH or P2WPKH output hides the key until it is spent, unless the address was reused and an earlier spend revealed it. A sunset that keys off "pubkey is on chain" and a sunset that keys off "this script type" are different rules, and either one is a confiscation debate. The whitepaper does not plan legacy retirement. This draft does not recommend a freeze.

### 7.3 Wallet sweep

No sweep tool exists. A later wallet change, outside this spec's code, would build a transaction that spends selected legacy UTXOs to a v2 address under scheme `0x04`. It should be able to run on regtest before any other network. Whether that is an RPC, a GUI action, or an external tool is TBD. It must not be required for the consensus rule: a user can construct the spend without it.

### 7.4 Exposed-pubkey notes

Spending reveals the ML-DSA-65 public key and the ECDSA public key. Until that spend, a v2 output shows only the 32-byte commitment. After the spend, the ECDSA key is public. Reusing the same v2 commitment, or leaving the change on an output that uses the same revealed ECDSA key, brings back the quantum exposure the hybrid was meant to limit. The ML-DSA-65 key is not an ECDSA key; revealing it does not by itself allow a Shor attack on ML-DSA. The ECDSA half of a spent input does.

Unspent P2PKH and P2WPKH outputs do not reveal a public key. Unspent Taproot key-path outputs do: the program is the tweaked x-only key. That difference is why a "sunset of exposed keys" is hard to define and is not the proposal in §7.1.

## 8. Test plan

- **Library.** `pq-prototype` `make test` already runs every NIST ACVP ML-DSA-65 sigVer vector (60, of which 12 are expected successes and 48 expected failures), every ML-DSA-65 keyGen vector (25 exact public and secret keys), and every ML-DSA-65 sigGen vector (60 deterministic exact signatures, 60 exact signatures where the vector supplies `rnd`, then 120 verify round-trips). `make test-asan` covers the same. `pq_mldsa65_tests` in `test_marsx` repeats those checks through `src/pq/mldsa65.h` when `-DWITH_PQ_MLDSA=ON`.
- **Interpreter.** New cases in `src/test/script_tests.cpp`: v2 program of length other than 32 fails after activation; wrong scheme byte fails; ML-DSA key or signature length other than 1,952 or 3,309 fails; either signature failing alone fails the spend; both succeeding passes; before activation, v2 remains a consensus success and a standardness failure.
- **Activation.** Regtest functional tests with `-vbparams=pq_mldsa65:start:timeout[:min_activation_height]` once the name exists. Cover lock-in on native bit 4, a native block that sets bit 8 (must not be a legal solo header), an AuxPoW header that cannot satisfy `VERSIONBITS_TOP_BITS`, and the coinbase commitment once its bytes are fixed. `min_activation_height` above the lock-in height must delay `ACTIVE`.
- **Fuzz.** A witness-v2 fuzz target beside `src/test/fuzz/`, feeding `VerifyWitnessProgram` with random program lengths and stack items, including items larger than 520 bytes.
- **Testnet.** The whitepaper's public-testnet target is the first half of 2027. No testnet parameters are set by this draft.
- **External audit.** The whitepaper says a scheme is not a consensus rule for coinbase policy, and is not ready, until it has run on a public testnet and passed an outside audit. The same bar applies to this soft fork before mainnet signaling.

## 9. Open questions

- Exact preimage for the 32-byte commitment (scheme byte, key order, length prefixes).
- Sighash tag string and whether the annex is signed or forbidden.
- Coinbase commitment bytes, and whether native bit 4 remains a signal beside it.
- `nStartTime`, `nTimeout`, and `min_activation_height` for each network.
- ECDSA signature encoding constraints (low-S, strict DER) for the hybrid half. `SCRIPT_VERIFY_LOW_S` and `SCRIPT_VERIFY_DERSIG` exist; whether v2 reuses them is TBD.
- Sigop cost: the proposal is 2 per `0x04` input, unscaled. Not confirmed.
- Context string passed to ML-DSA.Verify: empty, or a fixed domain tag. Max 255 bytes is what the prototype enforces.
- Whether scheme ids other than `0x04` are rejected or ignored until defined. This draft rejects them.
- Address human-readable prefix check for witness v2 (`marsx1z…` in the whitepaper is unverified).
- Confirmation of §7 by Eduardo. Until then the mechanism is proposed, and the requirement that some mechanism is specified here is accepted (ADR 0001).
