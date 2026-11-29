# Mining MarsX with two Antminer S9s

MarsX accepts solo SHA-256d blocks and AuxPoW blocks. An Antminer S9 speaks stratum v1 and does about 14 TH/s. The S9 path below is solo mining. Bitcoin pools merge-mine with `createauxblock` and `submitauxblock` instead. Two of them together are about 28 TH/s. This page is the pool URL, the worker names, and the share difficulty to start with. The S9s talk to a small stratum bridge on the same machine as `marsxd`. The bridge calls `getblocktemplate` and `submitblock`. In the default solo mode, every block pays the MarsX address in the bridge config. A separate mode can split that coinbase across outside hashers. The port stays **3433**.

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

Use the same pool URL and password on both miners. The worker name is the only field that differs. With the default solo config, coins from both machines go to `payout_address`. The worker suffix is how the bridge log tells the two machines apart. Leave `miner_password` empty and the password `x` below is accepted. If you set `miner_password`, both miners must use that exact string. The bridge does not write it to the log.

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

`getblocktemplate` must be called with `{"rules": ["segwit"]}`. On mainnet the node also has to be out of initial sync and have a peer. `submitblock` takes the block hex the bridge builds. The coinbase value in the template is the era subsidy plus fees, in the smallest unit (1 MarsX = 100,000,000). Solo mode pays that whole value to `payout_address`. The paying outputs always sum to it, and the segwit witness commitment stays a 0-value output at the end of the coinbase.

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

These have defaults and can stay as they are for two S9s on one address:

- `miner_password` empty (any authorize password works). Set a secret before other people can reach port 3433.
- `payout_mode` `solo`
- `operator_fee_percent` `0`
- `payout_window` `4096`
- `max_coinbase_outputs` `64`
- `min_payout_satoshis` `1000`

From the repo root, with the node already running:

```
python3 contrib/mining/marsx-stratum.py --config /path/to/marsx-stratum.conf
```

`contrib/mining/run-solo.sh` is the same process. Set `MARSXD` and `MARSX_DATADIR` as well and it starts `marsxd` before the bridge.

`contrib/mining/docker-compose.yml` runs both on the host network (so the compiled MarsX ports stay in place and stratum can bind 3433). Copy the two example configs to `marsxd-lan.conf` and `marsx-stratum.conf` in `contrib/mining/` first. The VM check below used the shell script, not Docker.

ckpool's solo mode builds a Bitcoin coinbase and accepts Bitcoin addresses (base58, and bech32 only for the `bc` HRP). A `marsx1` payout is refused by that check, so this bridge is the stratum server. It asks the node for `validateaddress` and uses the returned script.

## Paying outside hashers

`payout_mode` `pplns` is for hashers who are not you. Set `miner_password` to a secret you give them, and set `payout_address` to your own MarsX address (the fee and the fallback). Each hasher puts their own MarsX address in the worker field, or `address.workername` if they want a label in the log. The address is the part before the first dot. The bridge checks it with `validateaddress` and rejects the login when the node says it is not valid. Solo mode does not do that check, so a worker name that is not an address still connects when you are mining to yourself.

Accepted shares are scored by the bridge's share difficulty. When a job is built, the coinbase is split across the addresses in the last `payout_window` accepted shares (default 4096), in proportion to the difficulty they contributed. Those people are paid in that coinbase. The bridge never holds the coins and does not change the node's reward schedule.

`operator_fee_percent` (default 0) is taken first and paid to `payout_address`. The percentage is floored to the nearest base unit. The rest is split. Amounts are whole base units and the paying outputs sum to the template value. A miner output below `min_payout_satoshis` (default 1000) is not created. If more miners remain than `max_coinbase_outputs` (default 64, and the bridge will not start above 256), the smallest are dropped. Equal amounts keep the lexicographically smaller address. Dropped base units are added to `payout_address` when that output already exists, and otherwise to the largest remaining miner. A tie for that miner goes to the lexicographically smaller address. If nobody clears the floor, or the window is empty, `payout_address` receives the whole coinbase. The witness commitment does not count toward the cap.

The amounts are whatever the window was when the job was built. They move on the template timer (`refresh_seconds`, default 30) and when the set of paid addresses changes. A set change pushes a new job with `clean_jobs`, so the miners drop the previous work. A block pays the outputs of the job that was being mined, not a split recomputed after the nonce is found. Shares that arrive on an older job still count toward later jobs, as long as that job id is one of the last eight the bridge kept.

The window lives in memory. A restart clears it. Until new shares arrive, blocks pay `payout_address` only.

### What this does not fix

A short window pays whoever hashed recently. Someone can point a lot of hashrate at the bridge for a little while, fill the window, and take most of the next block, then leave. A long window does the opposite: a hasher who left is still paid until their shares age out, and a new hasher's cut stays small until then. At one share every couple of seconds, 4096 shares is on the order of twenty blocks for two S9s at the launch target, and fewer once more hashrate shows up. The window is a count of shares, so a jump in hashrate fills it faster.

Anyone who knows `miner_password` can authorize with any valid MarsX address, including an address that is not theirs. The password is not a list of allowed payees. It is compared in full and is not written to the log. It is still sitting in the config file.

Share difficulty is one number for the whole bridge. A hasher cannot raise it to inflate their weight. Weight is the difficulty of shares the bridge actually accepted. Low-hash submits are not counted. Submits before a successful authorize are rejected and not counted.

Splitting one machine across more addresses than the output cap does not create more outputs. The extras are folded in as dust. A very small `payout_window`, or hashers who come and go, changes the paid set often and restarts miner work each time. The coinbase stays small at the default cap (the hard stop is 256 value-bearing outputs, plus the witness output). The bridge will not build a job whose paying outputs do not sum to the template value.

## What was checked here

`contrib/mining/verify-two-workers.sh` starts a regtest node, the bridge on 3433, and two CPU stratum workers named `<rmarsx address>.s9a` and `.s9b` with password `x`. It does not set `miner_password` or `payout_mode`, so any password is accepted and both workers pay `payout_address`. Both must receive a job, and the bridge log must show an accepted share from each, including at least one `submitblock` the node kept.

`contrib/mining/test_stratum_header.py` checks header byte order. `contrib/mining/test_stratum_payouts.py` checks the password gate and the coinbase split.

An Antminer S9 was not connected. This machine cannot see the miners' LAN, and the regtest share difficulty is not the mainnet starting difficulty of 16384.
