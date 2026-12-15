# ADR 0004: Informal security review plan for the post-quantum soft fork

- **Date:** 2026-12-05
- **Status:** Accepted
- **Decided by:** Eduardo Hinojosa, with Grok reading the tree and running tests. Recorded 2026-12-05.

## Context

ADR 0002, as amended on 2026-12-04, records that Eduardo skipped a formal outside security audit and a public-testnet prerequisite and will proceed with an informal review only. Mainnet signaling opens 2026-12-17 00:00:00 UTC (`1797465600`). The timeout is `1813248000` (2027-06-17 16:00:00 UTC), so there are about 19 signaling windows of 1,344 blocks. Threshold is 1,076. A missed window retries at the next period boundary until that timeout.

The review is Eduardo and Grok only, before the first signaling window. Grok cannot reach Eduardo's routers, the Dell, or the miners. Eduardo runs those checks himself and gives the go or no-go.

## Decision

Do this informal review, and only this review, before the 2026-12-17 window. Finish the review by Sunday 2026-12-13. Eduardo signs go or no-go by Tuesday 2026-12-15. Both dates are before 2026-12-17 00:00:00 UTC. A no-go on 2026-12-15 means miners do not signal yet. Signaling can begin in any later 1,344-block window before the timeout `1813248000` (2027-06-17 16:00:00 UTC).

### Scope

- **PQ signatures, as they exist in this tree.** The default spend is the ML-DSA-65 + ECDSA hybrid (scheme `0x04`) on an opt-in witness version 2 output. SLH-DSA-SHA2-128s (scheme `0x03`) is implemented, not only a design: key generation and signing are in `src/namecoin-core/src/pq/sign.cpp`, verification is in `src/namecoin-core/src/pq/verify.cpp`, `createpqaddress slh-dsa` is in `src/namecoin-core/src/rpc/pq.cpp`, and `slhdsa_verifier` is in `src/namecoin-core/src/test/pq_witness_tests.cpp`. The portable library is vendored at `pq-prototype/third_party/sphincsplus-fips205/`. Known-answer vectors are wired for ML-DSA-65 (`pq-prototype/testdata/mldsa65_acvp.vec`, consumed by `src/namecoin-core/src/test/pq_mldsa65_tests.cpp`) and for SLH-DSA-SHA2-128s (`pq-prototype/testdata/slhdsa_sha2_128s_acvp.vec`, consumed by `src/namecoin-core/src/test/pq_slhdsa_tests.cpp`).
- **BIP9 signaling from PR #21 and PR #22.** Merge-mined blocks count a deployment bit from the base version. `DEPLOYMENT_PQ` is bit 4. Start `1797465600`, timeout `1813248000` (2027-06-17 16:00:00 UTC, PR #23), about 19 windows of 1,344 blocks, threshold 1,076. Regtest stays start 0 and `NO_TIMEOUT`, window 144, threshold 116.
- **Wallet.** ADR 0003 approves descriptor-wallet receive and spend for the hybrid (scheme `0x04`, addresses `marsx1z` / `rmarsx1z`), with a key-file wallet as fallback. That wallet support is not in the tree. What exists is `createpqaddress` and `signpqtransaction` in `src/namecoin-core/src/rpc/pq.cpp`, with keys kept in process memory (`g_hybrid` and `g_slh` in `src/namecoin-core/src/pq/sign.cpp`).
- **UTXO migration.** Defined in [ADR 0001](0001-pq-utxo-migration-decided-upfront.md) (2026-12-03, Eduardo Hinojosa): voluntary opt-in. A holder spends a legacy output under that output's current rules and pays a witness version 2 output. Legacy ECDSA and Taproot outputs stay valid. There is no freeze and no forced retirement. ADR 0001 says no migration code exists. ADR 0003 references that record and does not replace it. The specification is whitepaper §14.
- **Seeder and node deployment.** The AWS node, the stratum bridge (`src/namecoin-core/contrib/mining/marsx-stratum.py`, port 3433, described in `docs/mining-s9.md`), and the DNS seeder procedure (`src/namecoin-core/contrib/seeder/README.md`). The seeder hostnames in chainparams are `seed.marsx2051.com` and `testnet-seed.marsx2051.com`. The standing rule in that README is that no node address is committed, and seeds stay unpublished through the first 1,344 blocks.

### Out of scope

- A full cryptographic audit by an outside firm, and a public testnet. ADR 0002's 2026-12-04 amendment dropped both as prerequisites.
- Assembly backends, CMVP certification, and Falcon / FN-DSA. Falcon has no scheme id.
- Hardware signers and PSBT for the hybrid. ADR 0003 lists those as Option C, which was not chosen.
- Grok does not log into routers, the Dell, or the miners, and does not publish a seed or a node address.

Other limits, stated so they are not mistaken for a finished audit: The hybrid descriptor wallet is not written. `signpqtransaction` returns `complete=true` only when every input is signed (`feature_pq_hybrid.py` checks a mixed spend). There is no in-repo test that the AWS host, the Dell, or a pool is configured correctly.

## Checklist

Pass means the named check was run on this tree, or on the deployed node where the row says so, and the criterion held. Fail means it did not. "To write" means the check or the code is not in the tree yet. Eduardo owns decisions, the node, the Dell, the miners, the pool, and the final sign-off. Grok owns reading, tests in CI or a cloud build, missing tests, diff review, and docs.

| Item | Pass | Fail | State | Owner |
|---|---|---|---|---|
| ML-DSA-65 known-answer vectors | `pq_mldsa65_tests` (`acvp_through_wrapper`) passes against `pq-prototype/testdata/mldsa65_acvp.vec` | Any vector mismatches | Exists | Grok |
| Hybrid consensus negatives | `pq_witness_tests` `hybrid_verifier`: valid spend passes; flipped ML-DSA, flipped ECDSA, and wrong length fail with `SCRIPT_ERR_PQ_VERIFY` or `SCRIPT_ERR_WITNESS_PROGRAM_WRONG_LENGTH`; before activation an empty witness is anyone-can-spend | A bad witness verifies, or a good one does not | Exists | Grok |
| Address prefixes | Same test: mainnet `marsx1z`, regtest `rmarsx1z` | Prefix does not match the encoder | Exists | Grok |
| SLH-DSA as implemented | `pq_witness_tests` `slhdsa_verifier` passes, input vsize 2015, and a bad signature does not verify | Verifier accepts a bad SLH-DSA witness, or the case does not build | Exists | Grok |
| SLH-DSA known-answer file | `pq_slhdsa_tests` `acvp_sha2_128s` passes against `pq-prototype/testdata/slhdsa_sha2_128s_acvp.vec` | Any vector mismatches, or the file is missing | Exists | Grok |
| Regtest hybrid spend | `test/functional/feature_pq_hybrid.py`: before activation a hybrid spend is nonstandard; after activation it is mined; P2WPKH and Taproot still spend | Activation or the spend disagrees with that script | Exists | Grok |
| Merge-mined BIP9 counting | `versionbits_tests` (`marsx_auxpow_pq_signals`, `versionbits_computeblockversion`) and `auxpow_tests` pass. Non-signaling aux blocks do not count. Signaling aux blocks move `STARTED` to `LOCKED_IN` to `ACTIVE`. `nStartTime < nTimeout` holds | Any of those suites fail | Exists | Grok |
| Aux template versions on a node | Before `pq` is `started`, an aux block from `createauxblock` / `submitauxblock` has version `0x4D580104`. While `started` or `locked_in`, it has `0x4D580114` (bit 4 in the base version). `feature_auxpow_versionbits.py` checks this on regtest via `getblock` | Version lacks bit 4 while signaling, or sets it before the window | Exists for regtest. The live AWS node check is Eduardo | Grok writes and runs the regtest test. Eduardo runs `getblock` on the deployed node |
| `getdeploymentinfo` on the deployed node | `getdeploymentinfo` shows `pq` bit 4, start `1797465600`, timeout `1813248000`, and `defined` until the first period boundary at or after the start. It does not show `active` before `LOCKED_IN` then `ACTIVE` | Parameters differ, or the state is `active` early | RPC exists (`src/namecoin-core/src/rpc/blockchain.cpp`). No test of the AWS node is in the repo | Eduardo |
| Solo template is not an aux header | `getblocktemplate` on a solo template keeps the BIP9 `001` prefix (`ComputeBlockVersion` in `src/namecoin-core/src/versionbits.cpp`). It is not `0x4D580104` or `0x4D580114` | A solo template carries chain id `0x4D58` | The code path exists. A dedicated assertion is to write if `feature_auxpow_versionbits.py` is not enough for the reviewer | Grok |
| `signpqtransaction` completeness | The RPC returns `complete=true` only when every input is signed. `src/namecoin-core/src/rpc/pq.cpp` sets `complete` from an empty error list, and `feature_pq_hybrid.py` checks a mixed spend | `complete=true` with an unsigned input | Exists | Grok |
| `createpqaddress` key handling | The RPC does not return the private key, does not write it to the wallet, and drops it on shutdown (`sign.cpp` clears `g_hybrid` and `g_slh`). `feature_pq_hybrid.py` checks the result fields, that the wallet database and descriptors are unchanged, and that a restart cannot sign | A key is returned, written to disk, or kept after shutdown | Exists | Grok |
| Descriptor wallet for the hybrid | A descriptor wallet can receive and spend scheme `0x04` as ADR 0003 requires, or Eduardo records that the demo will use the key-file fallback instead | The demo depends on a wallet that is not implemented and has no recorded fallback | Not written. PR #29 (descriptor addresses) was reverted by PR #30 on 2026-12-10, so no PQ descriptor code is in `src/namecoin-core/src/wallet/`. Any spend demo will use the key-file fallback from ADR 0003 | Grok for the code. Eduardo for which option the demo uses |
| UTXO migration record | ADR 0001 and ADR 0003 agree: voluntary opt-in, no freeze, no forced retirement. No consensus code freezes legacy outputs. Whitepaper §14 matches ADR 0001 | A later change freezes or retires legacy outputs, or contradicts ADR 0001 | Records exist. No migration program is in the tree, which matches ADR 0001 | Grok reads. Eduardo signs |
| Seeder stays unpublished | `src/namecoin-core/contrib/seeder/README.md` still forbids committing a node address, a zone file, or `dnsseed.dat`, and forbids starting `marsx-dnsseed` during the first 1,344 blocks. `git grep` of the tree finds no host address for the AWS node | A node address or a populated zone is committed | The rule exists. The live DNS check is Eduardo | Grok reads the tree. Eduardo checks DNS and the host |
| Stratum bridge and miners | `contrib/mining/marsx-stratum.py` matches `docs/mining-s9.md` (port 3433). Eduardo confirms the Dell and the miners point at the bridge he intends, and that the coinbase pays the address he intends | Docs and the script disagree, or the miners are pointed somewhere else | Docs and the script exist. No in-repo test of the Dell or the miners | Grok reads the script. Eduardo runs the machines |
| Go / no-go | Eduardo writes go or no-go by 2026-12-15, after the rows above are pass or explicitly accepted as residual risk | No sign-off, or a failed row is ignored | GO, decided 2026-12-09, confirmed in writing 2026-12-15, by the project owner. See Go decision | Eduardo |

## Go decision

**GO.** Decided 2026-12-09 and confirmed in writing 2026-12-15, by the project owner. This accepts the residual risk of an informal review, as stated under Consequences.

Deployment `pq`, as set in chainparams:

- BIP9 bit 4, period 1,344 blocks, threshold 1,076 (80%).
- `start_time` `1797465600` (2026-12-17 00:00:00 UTC), `timeout` `1813248000` (2027-06-17), `min_activation_height` 0.

Verified 2026-12-15:

- Both live nodes, the AWS node and the second operator node, report `pq` status `defined` with matching start and timeout. Chain height was about 1,879 to 1,888.
- Estimates at about 15.5 to 16 minutes per block. The first signaling period starts at block 2,688 (about 2026-12-24). Earliest lock-in is block 4,032 (about 2027-01-07 to 2027-01-08). Earliest activation is block 5,376 (about 2027-01-21 to 2027-01-23).
- Branch head is `516b54e` (PR #30, 2026-12-10). Consensus parameters (`chainparams.cpp`, `consensus/params.h`, `versionbits.cpp`, `deploymentinfo`) are byte-identical from `80154b5` (the deployed build) through head, so the deployed binary matches head for consensus.
- Wallet: PR #29 (descriptor wallet) was reverted by PR #30 on 2026-12-10. Any spend demo will use the key-file fallback.

## Consequences

- A go on 2026-12-15 means Eduardo accepts the residual risk of an informal review. It does not mean an outside firm audited the cryptography.
- A no-go, or a missed sign-off, means miners must not treat the 2026-12-17 window as ready. A 2026-12-15 no-go only means miners do not signal yet. Signaling can begin in any later window before the timeout `1813248000` (2027-06-17 16:00:00 UTC).
- Rows marked "to write" are part of the review. Leaving them unwritten without Eduardo accepting that residual risk is a no-go.
- This plan does not change consensus, chain parameters, or the wallet. It does not publish a seed or a node address.
