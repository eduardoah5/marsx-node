# Mining MarsX with two Antminer S9s

MarsX accepts solo SHA-256d blocks and AuxPoW blocks. An Antminer S9 speaks stratum v1 and does about 14 TH/s. The S9 path below is solo mining. Bitcoin pools merge-mine with `createauxblock` and `submitauxblock` instead. Two of them together are about 28 TH/s. This page is the pool URL, the worker names, and the share difficulty to start with. The S9s talk to a small stratum bridge on the same machine as `marsxd`. The bridge calls `getblocktemplate` and `submitblock`. Every block pays the MarsX address in the bridge config.

The bridge listens on **3433**. MarsX P2P and RPC ports stay where they are:

| Network | P2P | RPC |
| --- | --- | --- |
| mainnet | 37421 | 37420 |
| testnet | 37431 | 37430 |
| testnet4 | 37441 | 37440 |
| signet | 37451 | 37450 |
| regtest | 37461 | 37460 |

3433 is also clear of the usual stratum port 3333, and of SSH, HTTP, and HTTPS.

## S9 settings

Use the same pool URL and password on both miners. The worker name is the only field that differs. Coins from both machines go to `payout_address` in the bridge config. The worker suffix is how the bridge log tells the two machines apart.

| Setting | Miner A | Miner B |
| --- | --- | --- |
| Pool URL | `stratum+tcp://<host-ip>:3433` | `stratum+tcp://<host-ip>:3433` |
| Worker | `<marsxaddress>.s9a` | `<marsxaddress>.s9b` |
| Password | `x` | `x` |

`<host-ip>` is the LAN address of the machine running the bridge, for example `192.168.1.20`. `<marsxaddress>` is a mainnet `marsx1...` address. It should be the same address you put in `payout_address`.

On the Antminer web page that is Pool 1 URL, Pool 1 worker, and Pool 1 password. Leave pools 2 and 3 empty. The S9 does not have a share-difficulty box that overrides the pool: the bridge sends `mining.set_difficulty`.

## Starting share difficulty

Launch difficulty is the height-1 target `nBits 0x1a059070`, about **3,015,156** (difficulty 1 is `0x1d00ffff`). One S9 at 14 TH/s is aimed at one block every 925 seconds at that target:

```
time = difficulty * 2^32 / hashrate
     = 3015156 * 4294967296 / 14e12
     = 925 seconds
```

A share should land every few seconds, not once per block. For one share about every 5 seconds on one S9:

```
share_difficulty = hashrate * seconds / 2^32
                 = 14e12 * 5 / 4294967296
                 = 16300
```

**Start both miners at difficulty 16384** (the value in `contrib/mining/marsx-stratum.conf.example`). The bridge sends that with `mining.set_difficulty` on each connection.

If a miner's shares in the bridge log are closer than about 2 seconds apart, double `share_difficulty` and restart the bridge. If they are further than about 15 seconds apart, halve it. Two S9s at the launch target find a block in about 460 seconds; the per-block retarget (capped at 4×) moves the network target toward them. Share difficulty is independent of that target. Raise it when the miners get faster relative to the current target, using the same formula with the new hashrate or a shorter interval.

Regtest and testnet are easier than mainnet. The regtest check in this repo uses a tiny share difficulty so a CPU worker can submit a share. Do not put that value on an S9.

## Node RPC

`getblocktemplate` must be called with `{"rules": ["segwit"]}`. On mainnet the node also has to be out of initial sync and have a peer. `submitblock` takes the block hex the bridge builds. The coinbase value in the template is the era subsidy plus fees, in the smallest unit (1 MarsX = 100,000,000). The bridge pays that value to `payout_address`.

Copy `contrib/mining/marsxd-lan.conf.example` into the datadir as `marsx.conf`. Create a password the bridge will use:

```
python3 src/namecoin-core/share/rpcauth/rpcauth.py miner 'YOUR_PASSWORD'
```

Paste the printed `rpcauth=` line into `marsx.conf` in place of the placeholder. `rpcbind` and `rpcallowip` in that file open RPC on the LAN for the bridge host. Keep `rpcallowip` on the subnet you actually use.

Start the node with that datadir, then create a payout address from the wallet (or use one you already have):

```
marsx-cli createwallet miner
marsx-cli -rpcwallet=miner getnewaddress "s9" bech32
```

## Stratum bridge

Copy `contrib/mining/marsx-stratum.conf.example` to `marsx-stratum.conf`. Set:

- `rpc_port` to **37420** on mainnet (37430 testnet, 37460 regtest)
- `rpc_user` / `rpc_password` to the `rpcauth` user and the plaintext password
- `payout_address` to the `marsx1...` address
- `stratum_port` to **3433**
- `share_difficulty` to **16384**

From the repo root, with the node already running:

```
python3 contrib/mining/marsx-stratum.py --config /path/to/marsx-stratum.conf
```

`contrib/mining/run-solo.sh` is the same process. Set `MARSXD` and `MARSX_DATADIR` as well and it starts `marsxd` before the bridge.

`contrib/mining/docker-compose.yml` runs both on the host network (so the compiled MarsX ports stay in place and stratum can bind 3433). Copy the two example configs to `marsxd-lan.conf` and `marsx-stratum.conf` in `contrib/mining/` first. The VM check below used the shell script, not Docker.

ckpool's solo mode builds a Bitcoin coinbase and accepts Bitcoin addresses (base58, and bech32 only for the `bc` HRP). A `marsx1` payout is refused by that check, so this bridge is the stratum server. It asks the node for `validateaddress` and uses the returned script.

## What was checked here

`contrib/mining/verify-two-workers.sh` starts a regtest node, the bridge on 3433, and two CPU stratum workers named `<rmarsx address>.s9a` and `.s9b` with password `x`. Both must receive a job, and the bridge log must show an accepted share from each, including at least one `submitblock` the node kept.

An Antminer S9 was not connected. This machine cannot see the miners' LAN, and the regtest share difficulty is not the mainnet starting difficulty of 16384.
