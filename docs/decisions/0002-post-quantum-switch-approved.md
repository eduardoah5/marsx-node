# ADR 0002: Approve the switch to ML-DSA-65 + ECDSA

- **Date:** 2026-12-04
- **Status:** Accepted
- **Decided by:** founder approval, recorded 2026-12-04

`docs/decisions/` was not on `marsx-adaptation`. It is created here. ADR 0001 is the December 3, 2026 migration decision. It already existed on `cursor/pq-mldsa65-verifier-409e` and is copied unchanged so this record can follow that format.

## Context

MarsX signatures today are ECDSA and BIP340 Schnorr on Taproot. ADR 0001, confirmed by Eduardo Hinojosa on 2026-12-03, settled how existing coins move: a holder spends a legacy output under that output's current rules and pays a witness version 2 output. The move is voluntary. Legacy ECDSA and Taproot outputs stay valid. There is no freeze and no forced retirement.

The signature scheme for that new output was still a plan in the whitepaper. Bitcoin has no activated post-quantum output. Waiting for a Bitcoin consensus change leaves MarsX on ECDSA until that happens. The November 23, 2026 activation decision already fixed how any such change turns on: BIP9 miner signaling, 1,344-block windows, threshold 1,076 of 1,344 (80 percent; regtest 116 of 144).

A standalone ML-DSA-65 verifier and signer already exists on `cursor/pq-mldsa65-verifier-409e` (mldsa-native v2.1.0). It was not connected to consensus, policy, addresses, or the wallet. This decision approves the scheme and the soft fork that uses that library.

## Decision

Switch the new output from the current signature scheme to an ML-DSA-65 (FIPS 204) plus ECDSA hybrid. The approved size is about 1,383 virtual bytes per input. The hybrid is valid only when both signatures verify over the same sighash. The ECDSA half guards against a classical break of ML-DSA. It adds no protection against a quantum attacker.

SLH-DSA (FIPS 205), parameter set SHA2-128s, is the backup scheme, selected by a scheme-id byte. Falcon / FN-DSA is excluded and has no scheme id.

Migration stays the voluntary opt-in from ADR 0001: spend a legacy output to a witness version 2 output. Legacy ECDSA and Taproot outputs remain valid. There is no freeze and no forced retirement.

The target is to do this switch now, in this software, rather than wait for a Bitcoin-style consensus deployment of the same idea.

Activation is the November 23, 2026 BIP9 rule: 1,344-block windows, threshold 1,076 (80 percent). Regtest uses 144-block windows and threshold 116, the same ratio. Signaling on mainnet, testnet, testnet4, and signet can begin at the first period boundary at or after 2026-12-17 00:00:00 UTC. The rules are enforced only after the deployment reaches LOCKED_IN and then ACTIVE.

## Consensus encoding

Witness version 2. The program is 32 bytes: SHA-256 of the scheme byte followed by the public key bytes. The witness reveals the scheme byte, the keys, and the signatures, in that order. Both post-quantum signatures use pure FIPS signing over the 32-byte BIP143 sighash (`SIGHASH_ALL` only, scriptCode = the witness program script) with the context `MarsX/witv2`. The ECDSA signature is strict low-S DER plus the sighash byte `0x01`.

| Scheme id | Scheme | Witness |
|---|---|---|
| `0x03` | SLH-DSA-SHA2-128s | scheme, 32-byte key, 7,856-byte signature |
| `0x04` | ML-DSA-65 + ECDSA (default) | scheme, 1,952-byte ML-DSA key, 33-byte compressed ECDSA key, 3,309-byte ML-DSA signature, 71–73 byte ECDSA signature |

`0x01` and `0x02` stay reserved and fail. Any other id fails. A canonical ECDSA signature of 71 bytes makes the hybrid input 5,376 witness bytes, weight 5,540, 1,385 vB. A 72- or 73-byte signature makes it 1,386 vB. That is the measured band around the approved 1,383 vB figure. The tests measured the 71-byte case. The SLH-DSA input is 2,015 vB (weight 8,059). Witness bytes are counted at weight 1, the same discount as every other segwit input. The block weight limit is unchanged. The 520-byte witness element limit is not applied to this version; other versions keep it. Each scheme has one exact length, so a short or long element fails.

Until the deployment is active, a 32-byte version 2 program is anyone-can-spend at consensus and non-standard to spend in the mempool. Creating the output is standard. Sending coins to it before activation is unsafe: a miner can take them. After activation only the witness above can spend it.

Addresses are Bech32m. The encoder's witness version character for version 2 is `z`, so the mainnet prefix is `marsx1z` and the regtest prefix is `rmarsx1z`. Those prefixes were checked against the encoder.

## Libraries

ML-DSA-65 is mldsa-native v2.1.0, commit `c9999d77599a9f0f0281ad745ad59a83f177b22c`, license Apache-2.0 OR ISC OR MIT, already vendored under `pq-prototype/`. PQClean's ML-DSA tree was retired and now points at this library. SLH-DSA-SHA2-128s is the SPHINCS+ reference on branch `bas/fips205`, commit `ef36d20ff3588324ad69f844507b8217f008f35a`, license `(LicenseRef-SPHINCS-PLUS-Public-Domain OR CC0-1.0 OR 0BSD OR MIT-0) AND MIT`, vendored under `pq-prototype/third_party/sphincsplus-fips205/`. Both are the portable C code, not hand-rolled arithmetic. Neither is a CMVP certificate.

## Deployment parameters

| Network | Bit | Start | Timeout | Window | Threshold |
|---|---|---|---|---|---|
| mainnet, testnet, testnet4, signet | 4 | `1797465600` (2026-12-17 00:00:00 UTC), set via PR #21 | `1813248000` (2027-06-17 16:00:00 UTC, about six months after start), set via PR #23 | 1,344 | 1,076 |
| regtest | 4 | 0 (signaling can start immediately) | `NO_TIMEOUT` | 144 | 116 |

Bit 4 is unused (Taproot is bit 2, testdummy is bit 13). On regtest, `-vbparams=pq:start:timeout` still overrides the start and timeout. Signaling can begin at the first period boundary at or after 2026-12-17 00:00:00 UTC. A missed window retries at each later 1,344-block boundary until the timeout (about 19 windows at ~10-minute blocks). The rules are enforced only after LOCKED_IN and then ACTIVE.

## Consequences

- Review of the soft fork includes this scheme choice, not only the migration in ADR 0001.
- A design that freezes or retires legacy outputs does not satisfy ADR 0001 or this decision.
- On 2026-12-04 Eduardo decided to skip a formal outside security audit and a public-testnet prerequisite and proceed with an informal review only. Mainnet signaling opens 2026-12-17 00:00:00 UTC.
- Merge-mined blocks count as BIP9 signals via PR #21. The deployment bit is read from the base version, because an aux header cannot carry the 001 version-bit prefix.
- `createpqaddress` keeps keys in process memory only. They are not returned and they are not stored in the wallet.

## Amendments

- **2026-12-04.** PR #21: merge-mined blocks count as BIP9 signals from base-version bits, and the mainnet, testnet, testnet4, and signet start is `1797465600` (2026-12-17 00:00:00 UTC).
- **2026-12-04.** PR #22: the timeout on those networks is `1797465601` (2026-12-17 00:00:01 UTC), one second after the start, so there is exactly one 1,344-block signaling window. Superseded by PR #23.
- **2026-12-04.** Eduardo decided to skip a formal outside security audit and a public-testnet prerequisite and proceed with an informal review only. Mainnet signaling opens 2026-12-17 00:00:00 UTC.
- **2026-12-05.** PR #23 (merge `89a6f9f`) replaces the PR #22 timeout: mainnet, testnet, testnet4, and signet now time out at `1813248000` (2027-06-17 16:00:00 UTC), about six months after the unchanged start `1797465600` (2026-12-17 00:00:00 UTC). Regtest unchanged.
