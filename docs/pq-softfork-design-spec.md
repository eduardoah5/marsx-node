# MarsX PQ soft fork — consensus rules

**Status:** DRAFT v0.2 (2026-12-03). Regtest and prototype only. Not activated on any network.
**Supersedes:** v0.1 of this file. Migration in §8 is decided. Every other rule in this file is a design for a later patch. None of it is implemented, except the opt-in ML-DSA-65 library, which is not linked into `marsxd`.

A number that is not in the tree and not fixed by this draft is marked TBD. Where this draft chooses a byte string or a count so an implementer has one rule, it says "this draft."

## 1. Summary

After activation, a witness version 2 output with a 32-byte program is a pay-to-commitment. The program is SHA-256 of the scheme byte and the public keys revealed at spend time. The only scheme accepted at activation is `0x04`: ML-DSA-65 and ECDSA, both required, over one new tagged sighash.

Existing outputs stay valid. A holder moves coins by spending a legacy output to a v2 output. There is no freeze and no forced retirement (ADR 0001, confirmed by Eduardo Hinojosa on 2026-12-03).

Proof of work stays SHA-256d (`CheckProofOfWork` in `src/namecoin-core/src/validation.cpp`). Replacing that hash is a hard fork and is out of scope. ASERT, the 925-second spacing, and AuxPoW parent-chain proof of work do not change.

## 2. Non-goals

- No change to `MAX_BLOCK_WEIGHT` (4,000,000) or `MAX_BLOCK_SIGOPS_COST` (80,000) in `src/namecoin-core/src/consensus/consensus.h`.
- No P2SH-wrapped v2. `VerifyWitnessProgram` is called with `is_p2sh=true` for a P2SH witness program (`VerifyScript` in `script/interpreter.cpp`). That path stays on today's "return true" rule. Nested P2SH-PQ is a different proposal.
- No SLH-DSA and no ML-DSA-44 spend rules. Whitepaper §14 names them. This draft rejects every scheme byte other than `0x04`.
- No consensus use of the signing API. Consensus only verifies. `pq::mldsa65_sign` takes a caller `rnd` and is not deterministic unless the caller passes 32 zero bytes (`src/pq/mldsa65.h`).

## 3. Code this design sits on

| Fact | Where |
|---|---|
| `DeploymentPos` is only `DEPLOYMENT_TESTDUMMY`, `DEPLOYMENT_TAPROOT` | `consensus/params.h` |
| `BIP9Deployment` fields: `bit`, `nStartTime`, `nTimeout`, `min_activation_height`, `period`, `threshold` | same |
| Main/test/testnet4/signet: bit 13 testdummy `NEVER_ACTIVE`, bit 2 taproot `ALWAYS_ACTIVE`, period 1344, threshold 1076 | `kernel/chainparams.cpp` |
| Regtest: same bits, period 144, threshold 116, testdummy start `0` | same |
| Unknown-bit warnings use 1344/1076, or 144/116 when `MineBlocksOnDemand()` | `versionbits.cpp` `WarningBitsConditionChecker` |
| Signal test: `(nVersion & 0xE0000000) == 0x20000000` and the deployment bit | `versionbits.h`, `versionbits_impl.h` `Condition` |
| `LOCKED_IN` becomes `ACTIVE` only when `nHeight + 1 >= min_activation_height`, and only on a period boundary | `versionbits.cpp` |
| `-vbparams=name:start:end[:min_activation_height]` is parsed only in `ReadRegTestArgs` | `chainparams.cpp`, help text in `chainparamsbase.cpp` |
| Names `testdummy` and `taproot` only | `deploymentinfo.cpp` |
| AuxPoW flag is bit 8 (`1 << 8`). Chain id is `nVersion / (1 << 16)`. Id is `0x4D58` | `primitives/pureheader.h`, `consensus/params.h` |
| AuxPoW allowed from height 1344 (regtest 0, overridable with `-auxpowstartheight`). Native blocks always allowed | `kernel/chainparams.cpp` |
| Witness v0 and v1 Taproot are special. Every other program returns true unless `SCRIPT_VERIFY_DISCOURAGE_UPGRADABLE_WITNESS_PROGRAM` | `VerifyWitnessProgram` in `script/interpreter.cpp` |
| That discourage flag is standardness, not `GetBlockScriptFlags` | `policy/policy.h`, `validation.cpp` |
| Witness stack element cap 520 is inside `ExecuteWitnessScript` | `script/script.h`, `script/interpreter.cpp` |
| `MAX_STACK_SIZE` is 1000 | `script/script.h` |
| Witness sigops are counted only for v0, and are not multiplied by 4 | `WitnessSigOps`, `GetTransactionSigOpCost` in `consensus/tx_verify.cpp` |
| Script-cache key is SHA256(witness hash \|\| flags), after a process nonce | `CheckInputScripts` in `validation.cpp` |
| ECDSA sig-cache entry is SHA256(sighash \|\| pubkey \|\| sig), salted | `SignatureCache::ComputeEntryECDSA` in `script/sigcache.cpp` |
| Parallel checks: `CCheckQueue` via `control->Add` | `Chainstate::ConnectBlock` |
| Coinbase `scriptSig` length 2..100. Coinbase inputs are not script-checked | `consensus/tx_check.cpp`, `CheckInputScripts` |
| Bech32m for witness version ≥ 1. Unknown v1–v16 programs of 2..40 bytes are `WitnessUnknown`. HRP `marsx`, `tmarsx`, `t4marsx`, `smarsx`, `rmarsx` | `key_io.cpp`, `kernel/chainparams.cpp` |
| `Solver` returns `WITNESS_UNKNOWN` for those programs, and `IsStandard` returns true for that type | `script/solver.cpp`, `policy/policy.cpp` |
| Prototype sizes: pk 1952, sig 3309, sk 4032, seed 32, rnd 32, mu 64, context ≤ 255 | `src/pq/mldsa65.h` |

`GetBlockScriptFlags` always sets `SCRIPT_VERIFY_P2SH | SCRIPT_VERIFY_WITNESS | SCRIPT_VERIFY_TAPROOT`, then ORs `DERSIG`, `CHECKLOCKTIMEVERIFY`, `CHECKSEQUENCEVERIFY`, and `NULLDUMMY` when the matching buried deployment is active. There is no PQ flag.

## 4. Activation

### 4.1 Deployment record

Add `DEPLOYMENT_PQ_MLDSA65` to `DeploymentPos` before `MAX_VERSION_BITS_DEPLOYMENTS`, and add `{.name = "pq_mldsa65", .gbt_optional_rule = true}` to `VersionBitsDeploymentInfo`. Until that name exists, `-vbparams` throws `Invalid deployment`.

This draft's parameters, not in `chainparams` yet:

| Field | Mainnet, testnet, testnet4, signet | Regtest |
|---|---|---|
| `bit` | 4 | 4 |
| `period` | 1344 | 144 |
| `threshold` | 1076 | 116 |
| `nStartTime` | TBD | set with `-vbparams` |
| `nTimeout` | TBD | set with `-vbparams` |
| `min_activation_height` | TBD | 0 unless the test sets it |

Bit 4 is unused. Bit 2 is Taproot. Bit 13 is testdummy. Bit 8 is `VERSION_AUXPOW`: a native header with bit 8 set is `IsAuxpow()` and `CheckProofOfWork` rejects it when `block.auxpow` is null. Do not use bit 8.

1344 blocks at 925 seconds is the spacing already written in the chainparams comment (14 days, 9 hours, 20 minutes). 1076 is 80% of 1344, rounded up. Regtest matches the existing regtest deployments and `WarningBitsConditionChecker`.

`nStartTime`, `nTimeout`, and `min_activation_height` are TBD. The whitepaper's calendar target (public testnet in the first half of 2027, mainnet signaling in mid 2027) is not a median time or a height. Do not invent one here.

`min_activation_height` does not activate by itself. In `versionbits.cpp`, a period that reaches `threshold` enters `LOCKED_IN`. The next period boundary moves to `ACTIVE` only if `pindexPrev->nHeight + 1 >= min_activation_height`. Otherwise it stays `LOCKED_IN`. `FAILED` and `ACTIVE` are terminal. Timeout is tested only when a finished period is still under threshold.

### 4.2 Why AuxPoW headers cannot signal BIP9

`VERSIONBITS_TOP_BITS` is `0x20000000`. `VERSIONBITS_TOP_MASK` is `0xE0000000`. `Condition` requires the masked version to equal the top bits.

An AuxPoW header stores chain id `0x4D58` in `nVersion / (1 << 16)`, so those bits are `0x4D580000`. Masked with `0xE0000000` that is `0x40000000`, not `0x20000000`. Every legal AuxPoW header fails `Condition`, on every bit. Native headers do not carry the chain id (`consensus/params.h`, `CheckProofOfWork`).

AuxPoW starts at height 1344 on the public networks. The threshold is 1076 signals out of every block in the 1344-block period, not out of native blocks only. Native-only version bits can fail to lock in if AuxPoW blocks are more than 268 of the period (1344 − 1076).

### 4.3 Signal rule (this draft)

A block signals `DEPLOYMENT_PQ_MLDSA65` if either clause is true.

**Native version bit.** `!block.IsAuxpow()` and `VersionBitsConditionChecker::Condition(nVersion)` for bit 4. That is top bits `0x20000000` and bit 4 set.

**Coinbase commitment.** `block.vtx[0]` is the MarsX coinbase (`CheckInputScripts` skips script execution for it). Its `scriptSig` contains this exact push, as six consecutive bytes:

```
05 4d 58 50 51 01
```

`05` is the push opcode for five bytes. `4d 58 50 51` is ASCII `MXPQ`. `01` is the selector for this deployment only. The parent-chain coinbase inside an AuxPoW payload does not count. `scriptSig` must still be 2..100 bytes (`tx_check.cpp`). BIP34 already pushes the height at the start of the coinbase; this push is additional and must fit in what remains.

The state machine is otherwise unchanged: count signals across `period`, lock in at `threshold`, honor `min_activation_height`, fail on timeout. Implementing the coinbase clause means `Condition` cannot look only at `pindex->nVersion`. It needs the block's coinbase. The index does not store `scriptSig`. This draft's requirement is: the signal is decided when the block is connected, and the result is what `GetStateFor` later reads. Caching that bit on the index (or re-reading the block) is an implementation detail, but two nodes must agree. Re-reading is deterministic if the block body is.

Height-only activation (`ALWAYS_ACTIVE`, or `min_activation_height` with no signal) is not the rule. The whitepaper describes miner signaling. A freeze of the deployment if signaling is stalled is a later decision, not this one.

### 4.4 `GetBlockScriptFlags`

When `DeploymentActiveAt(block_index, chainman, DEPLOYMENT_PQ_MLDSA65)` is true, OR in a new flag, this draft's name `SCRIPT_VERIFY_PQ_V2`. The name is not in `script/verify_flags.h` yet. OR it in the same place as `SCRIPT_VERIFY_DERSIG`, after the `script_flag_exceptions` assignment. That map replaces the base `P2SH|WITNESS|TAPROOT` set for a listed block hash and then the buried flags are added back. A PQ flag placed after the assignment still applies. Do not add PQ hashes to `script_flag_exceptions`.

Before that, the flag is absent. Insert the v2 branch in `VerifyWitnessProgram` ahead of the pay-to-anchor test and the final `else`. Pay-to-anchor is version 1 with a 2-byte program `4e 73` (`CScript::IsPayToAnchor` in `script/script.cpp`), so it does not match v2. If `SCRIPT_VERIFY_PQ_V2` is off, do not enter the new checks: fall through to the existing `else`. That `else` returns true unless `SCRIPT_VERIFY_DISCOURAGE_UPGRADABLE_WITNESS_PROGRAM` is set. Consensus therefore accepts a pre-activation v2 spend with any witness, including an empty one, as long as `scriptSig` is empty (`SCRIPT_ERR_WITNESS_MALLEATED` otherwise).

Standard mempool policy already refuses the spend, twice. `AreInputsStandard` (`policy/policy.cpp`) returns false for `TxoutType::WITNESS_UNKNOWN`, which is what `Solver` returns for witness version ≠ 0 that is not Taproot and not an anchor. Separately, `STANDARD_SCRIPT_VERIFY_FLAGS` includes `SCRIPT_VERIFY_DISCOURAGE_UPGRADABLE_WITNESS_PROGRAM`, and `CheckInputScripts` maps a standard-flag failure to `TX_NOT_STANDARD`. `IsWitnessStandard` does not reject it: versions other than the v0 and v1 branches fall through to `return true`.

After activation the flag is on for the block and for mempool checks that use `GetBlockScriptFlags` against the tip (`validation.cpp` reads the tip's flags before re-checking). The discourage flag stays on for every program this draft does not define. A v2 program with the flag set does not fall through to that `else`.

### 4.5 Regtest

`-vbparams=pq_mldsa65:<start>:<timeout>[:<min_activation_height>]` works only after the name is in `VersionBitsDeploymentInfo`, and only on regtest. Period and threshold stay 144 and 116 unless a test constructs a `BIP9Deployment` directly (`versionbits_tests.cpp` does that for testdummy). A functional test that needs lock-in in one period must produce 116 signaling blocks out of 144.

## 5. Consensus rules for a v2 spend

These rules run only when `SCRIPT_VERIFY_PQ_V2` is set, the witness version is 2, the program length is 32, and `is_p2sh` is false. Any other v2 shape (wrong program length, or P2SH-wrapped) is not this rule: it stays on today's upgradable path (consensus success without the discourage flag, policy failure with it). A 32-byte v2 program with the flag unset also stays on that path (§4.4).

Do not call `ExecuteWitnessScript`. It rejects any stack element larger than `MAX_SCRIPT_ELEMENT_SIZE` (520). A 3,309-byte signature cannot pass. `MAX_STACK_SIZE` (1000) is not the constraint; the stack has five elements.

### 5.1 Program

The 32-byte program MUST equal SHA-256 of this exact preimage, with no length prefixes:

```
scheme_id || mldsa_pk || ecdsa_pk
```

`scheme_id` is one byte. For the only accepted scheme it is `0x04`, so the preimage is 1 + 1952 + 33 = 1986 bytes. SHA-256 is Bitcoin's `CSHA256` (single, not double).

### 5.2 Stack layout (scheme `0x04`)

`CScriptWitness::stack` has exactly these five elements, in this order. No annex. An extra element fails.

| Index | Name | Size | Contents |
|---|---|---|---|
| 0 | `scheme_id` | 1 | `0x04` |
| 1 | `mldsa_pk` | 1952 | ML-DSA-65 public key |
| 2 | `ecdsa_pk` | 33 | compressed secp256k1 key, first byte `0x02` or `0x03`, `CPubKey::IsFullyValid()` |
| 3 | `mldsa_sig` | 3309 | ML-DSA-65 signature |
| 4 | `ecdsa_sig` | 9..73 | BIP66 DER encoding of the ECDSA signature, then one sighash byte |

The ECDSA item is the same shape `CheckSignatureEncoding` already understands: the last byte is the sighash type, and the preceding bytes are the DER signature (`IsValidSignatureEncoding` / `IsLowDERSignature` in `interpreter.cpp`). This draft requires both strict DER and low S for this item, unconditionally, not only when `SCRIPT_VERIFY_DERSIG` or `SCRIPT_VERIFY_LOW_S` happen to be set. Empty ECDSA signatures are not allowed (they are allowed for `CHECKSIG` under `CheckSignatureEncoding`).

The sighash byte MUST be `0x01` (`SIGHASH_ALL`). `SIGHASH_NONE`, `SIGHASH_SINGLE`, `SIGHASH_ANYONECANPAY`, and `SIGHASH_DEFAULT` (`0x00`, the Taproot default) fail. One type keeps a v2 signature from being lifted onto a different set of outputs.

The ECDSA half is ECDSA, not BIP340. The whitepaper's hybrid is ECDSA. Schnorr on the 33-byte key is not a substitute.

Scheme bytes `0x01`, `0x02`, and `0x03` are reserved. They fail at activation. A later soft fork can start accepting one of them, because a spend that fails today can be made to succeed later. Accepting unknown scheme bytes now would make that impossible. Unknown scheme ids fail.

### 5.3 Sighash

New `SigVersion` value, this draft's name `PQ_V2`. Do not reuse `TAPROOT` or `TAPSCRIPT` (`interpreter.h`). Do not call `SignatureHashSchnorr`.

Tagged hash, BIP340-style (tag hashed twice, then the message), tag string this draft:

```
MarsX/PQv2/1
```

That tag is not in the tree. Epoch byte inside the message is `0x01`, not BIP341's `0`, so a v2 hash is not a Taproot hash even if a caller reused `HASHER_TAPSIGHASH` by mistake. Both signatures are over the resulting 32-byte digest. ML-DSA's message is that digest, not the raw transaction. The ML-DSA context is empty (zero bytes). The prototype rejects a context longer than 255 and allows empty.

Message bytes, in order, after the tagged-hash prefix:

1. Epoch `0x01`.
2. Hash type `0x01`.
3. Transaction `version` (`int32`) and `nLockTime` (`uint32`), little-endian, as in `SignatureHashSchnorr`.
4. `m_prevouts_single_hash`, `m_spent_amounts_single_hash`, `m_spent_scripts_single_hash`, `m_sequences_single_hash`. There is no `ANYONECANPAY` branch.
5. `m_outputs_single_hash`. There is no `SINGLE` or `NONE` branch.
6. Spend type byte `0x00` (no annex, no ext flag).
7. Input index as `uint32` little-endian.
8. The one-byte scheme id and both public keys, the same bytes as the commitment preimage.

If the witness has an annex-shaped extra element, fail at the stack-size check. Do not hash an annex.

`CheckInputScripts` does call `PrecomputedTransactionData::Init` with the spent outputs when `m_spent_outputs_ready` is false. That is not enough for the amount and script hashes. `Init` (`interpreter.cpp`) sets `uses_bip341_taproot` only when the spent `scriptPubKey` is 34 bytes and starts with `OP_1`. A v2 output is `OP_2` plus a 32-byte push, also 34 bytes, so it takes the other branch and is treated as BIP143. That branch fills `m_prevouts_single_hash`, `m_sequences_single_hash`, and `m_outputs_single_hash`. It does not fill `m_spent_amounts_single_hash` or `m_spent_scripts_single_hash`. Those two are filled only when a real Taproot input is present (or `force` is set) and spent outputs were passed in.

The implementation must extend `Init` so a v2 program (34-byte `scriptPubKey` starting with `OP_2`, witness non-empty, spent outputs present) also computes the amount and script hashes, the same `GetSpentAmountsSHA256` / `GetSpentScriptsSHA256` Taproot uses. Do not set `m_bip341_taproot_ready` for that. A pure v2 transaction must still produce all four hashes in item 4. Add a test that spends only v2 and checks the amount hash is non-empty. Until that change, a v2 sighash that reads the amount hash is reading an uninitialized value.

### 5.4 ML-DSA

Call the same verification as `pq::mldsa65_verify`: FIPS 204 Algorithm 3, external pure, context empty, message = the 32-byte sighash, public key 1952 bytes, signature 3309 bytes. The function returns false on any other length before it reads the buffers (`pq-prototype/src/mldsa65_verify.c`).

Consensus links that verify routine into the node. Today's CMake target `pq_mldsa65` is linked only into `test_marsx` (`cmake/pq_mldsa.cmake`). Shipping the rule means linking `mldsa65_verify` from the consensus script check, still not the sign library. The verify archive must keep failing `scripts/check_verify_symbols.sh` if a sign or keygen symbol appears.

The implementation is mldsa-native v2.1.0, commit `c9999d77599a9f0f0281ad745ad59a83f177b22c`, portable C, native backends off (`pq-prototype/third_party/mldsa-native/PROVENANCE.md`). Verify has no RNG. Two builds of that commit accept and reject the same NIST vectors. Do not swap in another library without re-running those vectors. The portable C code aims at secret-independent branches; it assumes constant-time 32-bit multiplication, which this draft does not claim for every CPU. Consensus correctness does not depend on constant time. Denial-of-service does: see §9.

### 5.5 Order of checks and failures

Stop at the first failure. Proposed `ScriptError` names, not in the tree yet:

| Step | Check | Failure |
|---|---|---|
| 1 | `stack.size() == 5` | `SCRIPT_ERR_PQ_WITNESS_SIZE` |
| 2 | element 0 is one byte `0x04` | `SCRIPT_ERR_PQ_SCHEME` |
| 3 | element 1 is 1952 bytes, element 3 is 3309 bytes | `SCRIPT_ERR_PQ_MLDSA_LENGTH` |
| 4 | element 2 is 33 bytes, `0x02`/`0x03`, `IsFullyValid()` | `SCRIPT_ERR_PQ_ECDSA_PUBKEY` |
| 5 | element 4 length 9..73, last byte `0x01`, DER and low S | `SCRIPT_ERR_PQ_ECDSA_SIG` |
| 6 | SHA-256(preimage) equals the 32-byte program | `SCRIPT_ERR_PQ_PROGRAM_MISMATCH` |
| 7 | sighash computes (spent outputs present) | `SCRIPT_ERR_PQ_SIGHASH` |
| 8 | ECDSA verify over that sighash | `SCRIPT_ERR_PQ_ECDSA_VERIFY` |
| 9 | ML-DSA verify over that sighash, empty context | `SCRIPT_ERR_PQ_MLDSA_VERIFY` |

Scheme bytes other than `0x04` fail at step 2, including `0x01` and `0x03`. A length mismatch fails before cryptography. A program mismatch fails before cryptography. ECDSA runs before ML-DSA so a cheap rejection happens first. If ECDSA fails, ML-DSA is not run. If ML-DSA fails, the spend fails even though ECDSA succeeded. One success is not enough.

`scriptSig` must be empty, which `VerifyScript` already enforces for every witness program (`SCRIPT_ERR_WITNESS_MALLEATED`).

### 5.6 Weight and sigops

No new block-weight cap. Witness bytes are weight 1, non-witness bytes weight 4 (`WITNESS_SCALE_FACTOR`).

Worked example, not a consensus constant. Non-witness input is 41 bytes (32+4+1+4) = 164 weight. Witness serialization for the five items, with a 73-byte ECDSA item (72-byte DER plus the sighash byte):

- stack count: 1 (`0x05`)
- scheme: 1 + 1 (`0x01 0x04`)
- ML-DSA key: 3 + 1952. 1952 is `0x07a0`, so the compact size is `fd a0 07`
- ECDSA key: 1 + 33 (`0x21` then the key)
- ML-DSA sig: 3 + 3309. 3309 is `0x0ced`, so the compact size is `fd cd 0c`
- ECDSA sig: 1 + 73 (`0x49` then the 72-byte DER and `0x01`)

That is 5378 witness bytes. Total weight 164 + 5378 = 5542. Virtual size is 1386 vbytes (5542 / 4, rounded up). The whitepaper's "~1,385 vB" and "~5.3 KB" match this shape within the ECDSA length. A different DER length moves it by a few weight units.

`4000000 / 5542` is about 721. A real block also has a coinbase and outputs, so the practical count is lower. There is no separate cap. `MAX_STANDARD_TX_WEIGHT` (400,000) allows one such input and rejects a standard transaction that stacks enough of them to cross 400,000 weight. That is the existing `IsStandardTx` check (`policy/policy.cpp`), reason `"tx-size"`.

`WitnessSigOps` returns 0 for v2 today, so the input would be free under the 80,000 sigop limit. This draft counts 2 per `0x04` input on the witness path in `CountWitnessSigOps`. Witness sigops are not multiplied by 4 (`tx_verify.cpp` multiplies only legacy and P2SH). Two is one per signature that must verify. It is this draft's choice, not a constant in the tree. Coinbase is excluded from witness sigop counting today; leave that exclusion.

There is no tapscript-style `m_validation_weight_left` for v2. The block weight limit is the CPU budget until a benchmark says otherwise. ML-DSA-65 verify is heavier than ECDSA. A block full of these inputs is the worst case. If that case is too slow, add a budget then. The number is TBD. Do not guess it here.

## 6. Mixed blocks

`ConnectBlock` walks transactions in order. For each non-coinbase transaction it adds `GetTransactionSigOpCost(tx, view, flags)` with the block's `GetBlockScriptFlags`, then calls `CheckInputScripts` with those same flags. Flags are per block, not per input. A block may contain legacy, v0, v1, and v2 inputs. Each input's `scriptPubKey` selects the path inside `VerifyScript` / `VerifyWitnessProgram`. v0 and v1 rules are unchanged. v2 uses §5 only when the flag is set and the program matches.

`CheckInputScripts` returns immediately for a coinbase. A coinbase may still *create* v2 outputs. Spending them waits for `COINBASE_MATURITY` (100). The whitepaper's note that pool software may prefer not to pay miners in PQ outputs is pool policy, not this rule.

Script-execution cache (`CheckInputScripts`):

The hasher is built once per process. `ValidationCache`'s constructor writes a 32-byte nonce twice into `m_script_execution_cache_hasher` (`validation.cpp`). Each lookup copies that hasher and writes `tx.GetWitnessHash()` (32 bytes) then `flags` (`sizeof(script_verify_flags)`). One entry per transaction, not per input. `flags` includes `SCRIPT_VERIFY_PQ_V2` after activation and omits it before. A cached success under the old flags is not a success under the new flags. `ConnectBlock` sets `fCacheResults = fJustCheck` ("Don't cache results if we're actually connecting blocks (still consult the cache, though)") and passes that as both `cacheSigStore` and `cacheFullScriptStore`. A real connect consults and does not insert. Mempool acceptance passes both stores as true.

ECDSA signature cache (`ComputeEntryECDSA`) hashes sighash, then pubkey, then signature, on a hasher pre-salted with the nonce and `PADDING_ECDSA` (`{'E', 0, ...}`). Schnorr uses a separate hasher salted with `PADDING_SCHNORR` (`{'S', 0, ...}`). Neither entry includes script flags. A hit means the mathematical tuple is valid, not that a v2 spend succeeded. Do not store a v2 success bit in either cache. This draft does not require an ML-DSA sig cache. If one is added, give it a third pre-salted hasher, not a reuse of the `'E'` or `'S'` one, and miss when unsure. The NIST vectors are the conformance set, not the cache.

Parallelism: when `control` is non-null, `ConnectBlock` pushes `CScriptCheck` objects and the queue runs them on worker threads. The block fails if any check fails. The pass/fail result must not depend on thread order. `pq::mldsa65_verify` does not use RNG and does not write shared state. Keep it that way. Do not call `mldsa65_sign` from a script check.

## 7. Standardness, mempool, and the anyone-can-spend window

Before activation, a v2 output is consensus-valid to create and consensus-valid to spend with any witness (including empty), provided `scriptSig` is empty. A miner can take the coins. That is the anyone-can-spend window.

What policy does today:

- `Solver` classifies the output as `WITNESS_UNKNOWN`. `IsStandard` returns true for that type (it rejects only `NONSTANDARD` and an oversized bare multisig). A transaction that *creates* a v2 output is standard.
- A transaction that *spends* a v2 output fails earlier than script verify. `AreInputsStandard` returns false for `WITNESS_UNKNOWN`. The mempool calls that when `require_standard` is set (`validation.cpp`). `IsWitnessStandard` returns true for this version. `DISCOURAGE_UPGRADABLE_WITNESS_PROGRAM` would also fail the spend if execution reached it. `MAX_STANDARD_P2WSH_STACK_ITEM_SIZE` is 80 and applies only to v0 P2WSH inside `IsWitnessStandard`, so it does not cap a v2 stack item.

This draft adds one pre-activation policy rule: `IsStandard` returns false for witness version 2 of any program length. Creation does not enter the mempool. Miners can still put a v2 output in a block they build. Wallets in this draft must not create v2 outputs until `DeploymentActiveAt` is true for the tip they are spending against. Making creation consensus-invalid is not the rule. That would reject a block that already contains a v2 output.

After activation:

- `IsStandard` returns true again for witness version 2 with a 32-byte program. Other lengths of version 2 stay non-standard. Other unknown witness versions stay as they are today (creation standard, spend non-standard).
- `AreInputsStandard` must allow a spend of witness version 2 with a 32-byte program. Without that change, a consensus-valid v2 spend never enters the mempool, because `WITNESS_UNKNOWN` still fails the function. Other unknown versions stay rejected.
- `IsWitnessStandard` gains a version-2, 32-byte, non-P2SH branch: the stack is exactly the five elements and sizes in §5.2, or the spend is non-standard. Do not apply the 80-byte P2WSH item cap to those elements. The 520-byte `MAX_SCRIPT_ELEMENT_SIZE` is not applied either. This path does not call `ExecuteWitnessScript`.

`MAX_STANDARD_TX_WEIGHT` (400,000) still applies, reason `"tx-size"` in `IsStandardTx`.

Mempool acceptance re-checks scripts against the tip's flags (`validation.cpp` takes `GetBlockScriptFlags` of the tip). A v2 spend is not relayed before activation: `AreInputsStandard` rejects `WITNESS_UNKNOWN`, and this draft also rejects creating the output. A block may still contain either. A spend that carries a real `0x04` witness is consensus-valid before activation, because the witness is ignored, and consensus-valid after activation only if §5 passes. When the tip becomes active, re-accept uses the new flags. The script-cache key includes those flags, so a pre-activation success is not reused. Any v2 spend that was accepted with `require_standard` off, and that does not satisfy §5, leaves the mempool.

Dust: `GetDustThreshold` uses a P2WPKH-sized satisfaction for every witness program, not the ~5.4 KB witness. Do not silently lower v2 dust to that estimate. This draft leaves dust as it is (a v2 output is a witness program, so it gets the witness branch of `GetDustThreshold`) and marks a PQ-specific dust formula TBD. Underpaying fees is the practical problem: at the same feerate, a ~1386 vB input costs about twenty times a P2WPKH input (the whitepaper's ~68 vB). Wallets must estimate from the real witness size, not from `GetDustThreshold`.

## 8. Migration

**Decided (confirmed by Eduardo Hinojosa, 2026-12-03).** Not implemented. ADR 0001.

### 8.1 Rule

- P2PKH, P2SH, P2WPKH, P2WSH, P2TR, bare pubkey, and every other output that is valid today stays spendable under its current rules.
- The holder moves coins by spending that output to a witness v2 output.
- Nothing is frozen, expired, or required to move. A deadline freeze, or a sunset of outputs whose public key is already on chain, was considered and rejected. It confiscates coins that do not move, and "exposed" is not one predicate: a Taproot program is an x-only key, a P2PK output is a full key, and a P2PKH or P2WPKH key appears only when it is spent or when the address was reused.

### 8.2 Address

`DecodeDestination` (`key_io.cpp`) already returns `WitnessUnknown` for a Bech32m witness version 2 program of 32 bytes, HRP from `params.Bech32HRP()`: `marsx`, `tmarsx`, `t4marsx`, `smarsx`, `rmarsx`. Version 2 must be Bech32m, not Bech32. `EncodeDestination` must round-trip that `WitnessUnknown`. The whitepaper's `marsx1z…` text is unverified against this encoder. Check it before any address is published. No new HRP.

There is no `pq()` descriptor and no PQ PSBT key type in the tree. This draft's minimum, all TBD as field numbers:

- Descriptor: `raw()` of the v2 script, or a new `pq(SCHEME,MLDSA_KEY,ECDSA_KEY)` that emits `OP_2 <32-byte program>`. Do not overload `tr()` or `wpkh()`.
- PSBT: the witness items in §5.2 in the existing witness stack, plus the ML-DSA secret (4032 bytes) and the ECDSA secret as proprietary keys until a BIP assigns numbers. The sighash is `SIGHASH_ALL` only. A combiner that does not understand the proprietary keys cannot sign. That is acceptable for v0.

No sweep RPC exists. A later wallet tool builds one transaction per selected set of legacy UTXOs, destination a v2 address of scheme `0x04`, and must be usable on regtest first. The consensus rule does not depend on it.

### 8.3 Keys and fees

Until the spend, the chain stores 32 bytes. The spend reveals the 1952-byte ML-DSA key and the 33-byte ECDSA key. Revealing the ML-DSA key does not enable a Shor attack on ML-DSA. Revealing the ECDSA key does. Do not reuse the same ECDSA key on a non-v2 output, and do not send change to a v2 program whose ECDSA key was already revealed if that key is also used elsewhere. Prefer a fresh hybrid key per spend. The ML-DSA context stays empty, so the signed message is only the sighash. Key reuse across transactions still repeats the public key on chain.

Fees use the virtual size from §5.6, not a P2WPKH guess. One hybrid input is about 1386 vbytes in the worked example.

## 9. Edge cases

**Reorg across activation.** `DisconnectBlock` undoes coins from the undo data. It does not re-run scripts. The block that is reconnected uses `GetBlockScriptFlags` for that block's height. A v2 spend in a post-activation block is checked with `SCRIPT_VERIFY_PQ_V2`. If the reorg removes activation, that block is not in the chain. A pre-activation block that spends v2 with an empty witness is valid in its own height and must not be judged with the later flag.

**Mempool across activation.** Re-accept uses the new tip's flags. A v2 spend without a valid `0x04` witness becomes invalid when the flag turns on and must leave the mempool. A v2 spend with a valid witness was also consensus-valid before activation (witness ignored) but this draft's policy does not relay it early.

**v2 outputs created before activation.** Consensus allows them. Spending them before activation does not require a signature. Policy in §7 refuses to relay their creation. A miner can still create one and can still spend one. Wallets do not create them until the tip is active. Coins sent to a v2 program whose preimage nobody has are stuck after activation, because the program check fails closed.

**Malleability.** `scriptSig` must be empty. Stack size is fixed. Lengths are fixed except the DER ECDSA item, which low-S and strict DER already constrain. No annex. `SIGHASH_ALL` only, so an output cannot be swapped under a signature.

**One hybrid component fails.** Step 8 or step 9 fails the input. The other signature is not optional.

**Unknown scheme id.** Fail. Later schemes are a soft fork (invalid becomes valid).

**DoS.** Weight limits how many 3,309-byte verifies fit in a block. Verify is deterministic. The portable libraries allocate working buffers on the stack, on the order of 40 KB (`pq-prototype/README.md`). The sign path uses more and is not in consensus. Reject bad lengths and bad programs before calling verify (§5.5). The script-cache key includes the flags, so a mempool success at the active flags is reusable when the block is checked with the same flags. `ConnectBlock` consults that cache and does not insert into it (`fCacheResults = fJustCheck`). A separate CPU budget is TBD.

**Determinism.** Consensus calls verify only. mldsa-native verify does not read `rnd`. The node build must pin the commit in §5.4. Do not enable `MLD_CONFIG_USE_NATIVE_BACKEND_*` until the assembly backends are in the tree and covered by the same vectors. Two acceptable implementations must agree on every NIST ML-DSA-65 sigVer vector.

**AuxPoW blocks.** They can include the coinbase push and can contain v2 transactions. They cannot satisfy `Condition` on `nVersion`. Native blocks can do both. Bit 8 remains forbidden as a signal.

**P2SH-v2.** Not this rule. Remains upgradable-witness behavior.

**Coinbase scriptSig overflow.** The push is 6 bytes. BIP34 height is already in the first push. If the remaining room under 100 bytes is less than 6, the miner cannot signal with this commitment. That is a miner software constraint, not a reason to raise the 100-byte consensus limit.

## 10. Test plan

- **Library.** Already required: `pq-prototype` `make test` and `make test-asan`. NIST ML-DSA-65 sigVer is 60 vectors (12 expected pass, 48 expected fail). keyGen is 25 exact key pairs. sigGen is 60 deterministic exact signatures and 60 exact signatures where `rnd` is supplied, then 120 verifies. `pq_mldsa65_tests` repeats that through `src/pq/mldsa65.h` when `-DWITH_PQ_MLDSA=ON`.
- **Interpreter.** `script_tests.cpp`: each failure row in §5.5; both signatures good; ECDSA good and ML-DSA bad; ML-DSA good and ECDSA bad; program hash off by one bit; scheme `0x01` and `0x03` and `0x00`; stack of 4 and of 6; `scriptSig` non-empty; element larger than 520 bytes succeeds only because it does not go through `ExecuteWitnessScript`; before the flag, empty witness on v2 succeeds; with the discourage flag and without `SCRIPT_VERIFY_PQ_V2`, v2 fails.
- **Sighash.** Vectors for the tag `MarsX/PQv2/1`: change one output, one prevout, the index, the scheme byte, the ECDSA key. `SIGHASH_NONE` and `SIGHASH_SINGLE` and `ANYONECANPAY` rejected. Cross-check that the digest is not `SignatureHashSchnorr` with epoch 0.
- **Activation.** Regtest `-vbparams=pq_mldsa65:...`. 116 of 144 native bit-4 signals lock in. An AuxPoW header does not increment the count. The six-byte coinbase push does. `min_activation_height` above lock-in delays `ACTIVE`. Bit 8 on a native header is rejected by proof of work. Reorg from active back to locked-in uses the flags of the block being connected.
- **Mempool.** Pre-activation, `IsStandard` rejects v2 creation and `AreInputsStandard` rejects a v2 spend. Post-activation, `AreInputsStandard` allows a 32-byte v2 program, `IsWitnessStandard` allows only the §5.2 stack, and a mutated witness is not standard. A block may still contain a pre-activation v2 spend.
- **Mixed block.** One transaction with a P2WPKH input and a v2 input, plus a legacy input in the same block. Sigop cost increases by 2 for the v2 input only.
- **Fuzz.** `VerifyWitnessProgram` with version 2, random program lengths, random stack lengths, including 0, 520, 521, 1952, 3309.
- **Cache.** Same transaction, flags with and without `SCRIPT_VERIFY_PQ_V2`, must not share a script-cache hit.
- **Testnet and audit.** No testnet parameters in this draft. The whitepaper's bar is a public testnet and an outside audit before mainnet signaling.

## 11. Open questions

- `nStartTime`, `nTimeout`, and `min_activation_height` per network.
- Whether the coinbase push is the only AuxPoW signal, or native bit 4 remains beside it. This draft keeps both.
- PQ-specific dust formula. Left at the current witness estimate.
- Extra CPU budget beyond block weight. TBD after a benchmark of `mldsa65_verify`.
- PSBT key numbers and the `pq()` descriptor text. Minimum behavior is in §8.2.
- Human-readable check of the witness v2 address against the whitepaper's `marsx1z…`.
- Whether `SCRIPT_VERIFY_PQ_V2` is also set on the mandatory mempool flags (`MANDATORY_SCRIPT_VERIFY_FLAGS`) or only through `GetBlockScriptFlags`. This draft uses `GetBlockScriptFlags`, which is what block connection and the tip re-check use.
