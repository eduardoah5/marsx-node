# NIST ACVP ML-DSA-65 vector provenance

These vectors are a trim of the official NIST ACVP files. Only groups whose
`parameterSet` is `ML-DSA-65` are kept. Field values (`pk`, `sk`, `seed`,
`message`, `context`, `mu`, `rnd`, `signature`, `hashAlg`, and `testPassed`)
are copied unchanged. `rnd` is present only on hedged sigGen cases; deterministic
sigGen cases omit it and are signed with a 32-byte all-zero rnd.

- Repository: https://github.com/usnistgov/ACVP-Server
- Commit: `c719d09ba78c58c8a2083f0967c23fafb2e088bc`
- Commit message: `RELEASE/v1.1.0.44`
- Commit date: 2026-12-01
- Tree: https://github.com/usnistgov/ACVP-Server/tree/c719d09ba78c58c8a2083f0967c23fafb2e088bc/gen-val/json-files

| File | SHA-256 |
| --- | --- |
| `ML-DSA-sigVer-FIPS204/prompt.json` | `c079f98addbde09bb8a577fa37683fa592a32e82ea116f1de21c91eda8c8c9bb` |
| `ML-DSA-sigVer-FIPS204/expectedResults.json` | `09404115e6ae01df4d7da39d26923f5e7d0f4f4aa8337968e06151ec322e4013` |
| `ML-DSA-sigGen-FIPS204/prompt.json` | `ac916a58f4db15d30684686deaec4426b8d713932f0389ff2728e93abd7f62d6` |
| `ML-DSA-sigGen-FIPS204/expectedResults.json` | `17bf0355c6e30c58bf2947d01c1018c0290cb675faf1801a480ab2887e435261` |
| `ML-DSA-keyGen-FIPS204/prompt.json` | `e452891e6849605ece0dedaf0d4cd216cda283abd950d7503921e7b46a3f7953` |
| `ML-DSA-keyGen-FIPS204/expectedResults.json` | `2de20e48f07d0e3895b84197917f564504670f17c368a36eae1eed4bc20dbf85` |

Trimmed file: `testdata/mldsa65_acvp.vec` (SHA-256 `16e314b1ee6261d6f0a4f47f2af7ff0cc17109be70b1af64df8f3626ae956ff9`).

Counts at this commit: 60 sigVer, 120 sigGen, 25 keyGen.

`ph` lines are not in the NIST files. They are the hashlib digest of the
official `message` for HashML-DSA cases other than SHAKE-256. Digest lengths
follow FIPS 204 (SHAKE-128 is 32 bytes, SHAKE-256 is 64 bytes). SHAKE-256
cases omit `ph` because the test calls the library's SHAKE-256 pre-hash
verify, which hashes the message itself. This matches the split in
mldsa-native's ACVP client (`test/acvp/acvp_client.py`).

Regenerate with `python3 scripts/prepare_vectors.py` from `pq-prototype/`.
