# ADR 0003 Option B, milestone 1 plan

Descriptor-wallet support for the opt-in witness version 2 address (`marsx1z` / `rmarsx1z`). Consensus, deployment parameters, and the verify-only library stay unchanged.

## Wallet shape

- Address types `pq-hybrid` (ML-DSA-65 + ECDSA, scheme `0x04`) and `pq-slh` (SLH-DSA-SHA2-128s, scheme `0x03`) are opt-in. A new wallet does not create them, and they are not the default.
- Ranged descriptors are `pqh(<public id>/<chain>/*)` and `pqs(<public id>/<chain>/*)`. Chain 0 receives, chain 1 is change. The id is public.
- The 32-byte master seed is not part of the descriptor string, is not returned by any RPC, and is stored only as wallet ciphertext. Creating an address requires an encrypted, unlocked wallet.
- The wallet tracks the witness programs it derived and signs spends with the existing signer. The keypool stays small because PQ key generation is expensive.

## Deferred

PSBT and hardware signers, a published spend demo, seed export outside the encrypted wallet, a large keypool, and watch-only derivation of future indexes without the seed.
