# MarsX DNS seeder

MarsX does not include a DNS crawler. `contrib/seeds` only turns an already collected peer list into the fixed seeds compiled into the client. Namecoin and Bitcoin ship their crawlers separately. This directory is the MarsX setup for [sipa/bitcoin-seeder](https://github.com/sipa/bitcoin-seeder) at commit `92d2b464702ac952cde59a29301dfcd9c1f81eb5` (7 October 2026).

No node address belongs in this tree, in a zone file committed to git, or in `dnsseed.dat`. The generated zone lists peer addresses and stays on the seeder host.

## Unpublished for the first 1,344 blocks

Launch policy (22 October 2026): Eduardo is the sole miner for 1,344 blocks after launch (14 days, 9 hours, 20 minutes at the 925-second spacing). During that window he keeps the node address private and leaves seeds disabled. Consensus does not enforce it.

Until those 1,344 blocks have passed:

- Do not add the NS or A records below.
- Do not start `marsx-dnsseed@mainnet` or `marsx-dnsseed@testnet`.
- Do not put a bootstrap address in git, in a public DNS name, or in a committed unit file.

`seed.marsx2051.com` and `testnet-seed.marsx2051.com` are already the hostnames in chainparams. They stay unanswered while the delegation is absent. That is the unpublished state. After the window, Eduardo enables seeds by hand using the steps at the end of this file.

## What the crawler must speak

| | Mainnet | Testnet |
| --- | --- | --- |
| DNS name (`-h`) | `seed.marsx2051.com` | `testnet-seed.marsx2051.com` |
| Magic (`--magic`) | `4D415253` (MARS) | `4D415254` (MART) |
| P2P port (`--p2port`) | 37421 | 37431 |
| Protocol version | 110016 | 110016 |
| User agent | `/MarsX:10.26.2026/` | `/MarsX:10.26.2026/` |
| Service bits (`-w`) | `0x9` | `0x9` |

`0x9` is `NODE_NETWORK | NODE_WITNESS`, the same mask as `SeedsServiceFlags()`. MarsX looks up `x9.<seed hostname>`. A node that also sets extra bits (for example bloom) still matches `x9`. A pruned node advertises `NODE_NETWORK_LIMITED | NODE_WITNESS` (`0x408`) and is left out, because a good node must have `NODE_NETWORK`.

Chainparams stores the hostnames with a trailing dot (`seed.marsx2051.com.`). Pass `-h` without that dot. Mainnet peers listen on 37421, which is not Litecoin's 9333. The magic bytes are what keep the networks apart, so the patched crawler drops any version message whose user agent is not `/MarsX:10.26.2026/`.

When a later MarsX release changes that user agent, update `marsx-seeder.patch` and rebuild. A crawler still looking for `10.26.2026` will ignore the new nodes.

Leave `--testnet` off the command line. In this upstream it selects Bitcoin testnet magic `0b110907` and the Bitcoin testnet flag. `--magic` can overwrite the four bytes afterwards, and it is the wrong switch for MarsX.

Leave `--knownblock` unset unless the value is a MarsX block hash. Passing `--magic` already skips Bitcoin's built-in known-block hashes. Pass `--minheight 1`. The patch changes the empty fallback from Bitcoin's 350000 / 500000 to 1, and the wrapper passes 1 as well. Height 0 is the genesis block.

The patch also sets the crawler's own version message to protocol 110016 and user agent `/MarsX:10.26.2026/`, and it refuses to start unless `-s` is set, so Bitcoin's compiled-in seed hostnames are never crawled. The MarsX node itself still accepts peers down to protocol 31800. The seeder is stricter and only lists protocol 110016.

This repository's build of the patched seeder compiled and refused to start without `-s`. It printed `Supporting whitelisted filters: 0x9`, `Using P2P port 9333`, and `Using magic 4D415253`. That run used the old port. The wrapper below passes 37421. A handshake against `marsxd` has not been run here. Do that on a private node before delegating DNS. g++ 13 can print a `-Wstringop-overflow` note while compiling `bitcoin.cpp`; the link still succeeds.

## Testnet4, signet, and regtest

Testnet4 uses magic `4D415255` (MARU) and P2P port 37441, and chainparams currently gives it the same DNS name as testnet (`testnet-seed.marsx2051.com`). One `dnsseed` process has one magic and one P2P port. The testnet crawler in this directory is MART on port 37431. Do not point a MARU crawler at that same name. Testnet4 clients would be handed the testnet crawler's addresses and would dial them on 37441.

Signet has no DNS seed. Regtest keeps only `dummySeed.invalid`. Fixed-seed lists under `contrib/seeds` stay empty. `makeseeds.py` still matches old `/Satoshi:` user agents; that filter is for a later fixed-seed import, not for this crawler. `4d61727358.com` is a reserved backup domain and is not a seed.

## Build

On the seeder host:

```
sudo apt-get install build-essential libboost-all-dev libssl-dev
git clone https://github.com/sipa/bitcoin-seeder.git
cd bitcoin-seeder
git checkout 92d2b464702ac952cde59a29301dfcd9c1f81eb5
patch -p1 < /path/to/marsx-node/src/namecoin-core/contrib/seeder/marsx-seeder.patch
make
sudo install -m 0755 dnsseed /usr/local/bin/dnsseed
sudo install -m 0755 /path/to/marsx-node/src/namecoin-core/contrib/seeder/marsx-dnsseed /usr/local/bin/marsx-dnsseed
sudo install -m 0644 /path/to/marsx-node/src/namecoin-core/contrib/seeder/marsx-dnsseed@.service /etc/systemd/system/marsx-dnsseed@.service
sudo systemctl daemon-reload
```

`patch -p1` is pinned to that commit. A newer bitcoin-seeder may need the hunks reapplied.

## One host, two names

Both delegations point at `ns.marsx2051.com`. Resolvers send every query for both names to that one address, port 53. Stock `dnsseed` binds one UDP socket and answers only the hostname given with `-h`, so two processes cannot share UDP 53 on one address, and neither process answers TCP.

Run two crawlers with `--nodns`. Each writes a zone file. BIND or NSD on the same host is authoritative for both names and listens on UDP 53 and TCP 53. The zone TTL is the export interval, 120 seconds, which stays above the one-minute floor in `doc/dnsseed-policy.md`.

```
sudo useradd --system --home-dir /var/lib/marsx-seeder --create-home --shell /usr/sbin/nologin marsx-seeder
sudo install -d -o marsx-seeder -g marsx-seeder -m 0755 \
  /var/lib/marsx-seeder/mainnet /var/lib/marsx-seeder/testnet /etc/marsx-seeder
sudo cp marsx-seeder.env.example /etc/marsx-seeder/mainnet.env
sudo cp marsx-seeder.env.example /etc/marsx-seeder/testnet.env
sudo chmod 0600 /etc/marsx-seeder/mainnet.env /etc/marsx-seeder/testnet.env
```

Edit the two env files on the server. Set `MARSX_SEED_MBOX` to a real mailbox with `@` written as `.` (`hostmaster@marsx2051.com` becomes `hostmaster.marsx2051.com`). Set `MARSX_SEED_BOOTSTRAP` to the node the crawler may contact. That value is the only place the node address goes. Set `MARSX_ZONE_RELOAD` to the reload command for that zone once BIND or NSD is up (`rndc reload seed.marsx2051.com`, and the testnet zone name on the other file).

A BIND view of the two zones, once each zone file exists:

```
zone "seed.marsx2051.com" {
    type primary;
    file "/var/lib/marsx-seeder/mainnet/seed.marsx2051.com.zone";
    allow-transfer { none; };
};
zone "testnet-seed.marsx2051.com" {
    type primary;
    file "/var/lib/marsx-seeder/testnet/testnet-seed.marsx2051.com.zone";
    allow-transfer { none; };
};
```

`dnsseed` writes a zone only after it has a good peer, and it will not replace a previous file with an empty one. Start the authoritative server after the first zone file is on disk. The seeder user must be able to write the file, and the DNS server user must be able to read it.

Open UDP 53 and TCP 53 on the public address of this host. The crawler also needs outbound TCP to the peer ports (37421 on mainnet, 37431 on testnet).

### Built-in UDP server, separate hosts

Use this only when each network has its own address. The process listens on UDP 53, answers one `-h` name, and does not speak TCP DNS. Give it `CAP_NET_BIND_SERVICE` (`setcap 'cap_net_bind_service=+ep' /usr/local/bin/dnsseed`) or redirect UDP 53 to an unprivileged port and pass `-p`. Still pass `-s` from the environment. Still leave `--testnet` off.

```
dnsseed -h seed.marsx2051.com -n ns.marsx2051.com -m HOSTMASTER.marsx2051.com \
  --magic 4D415253 --p2port 37421 -w 0x9 --minheight 1 -s "$MARSX_SEED_BOOTSTRAP"
```

Testnet is the same command with `-h testnet-seed.marsx2051.com`, `--magic 4D415254`, and `--p2port 37431`, on a second address. That layout does not match the single NS host below, because both names have to resolve to one A record.

## DNS records

Add these at the registrar that serves `marsx2051.com`, after the first 1,344 blocks, and only after a private crawl has produced a zone. `<SEEDER_PUBLIC_IPV4>` is the seeder server. It is glue for the nameserver host. It is not a list of MarsX nodes.

```
seed.marsx2051.com.         IN NS ns.marsx2051.com.
testnet-seed.marsx2051.com. IN NS ns.marsx2051.com.
ns.marsx2051.com.           IN A  <SEEDER_PUBLIC_IPV4>
```

`ns.marsx2051.com` is inside `marsx2051.com`, so the A record has to be published with the delegation as glue. The seeder's own zones also carry an NS at the apex; they do not replace this glue.

Check from outside, after the records exist:

```
dig NS seed.marsx2051.com
dig NS testnet-seed.marsx2051.com
dig A ns.marsx2051.com
dig x9.seed.marsx2051.com
dig x9.testnet-seed.marsx2051.com
```

Keep the `dig` output that contains peer addresses off the repository.

## What Eduardo does by hand

1. Leave the seeder off through the first 1,344 blocks after launch (14 days, 9 hours, 20 minutes). Do not publish the node address and do not create the NS or A records in that window.
2. On a VPS, build bitcoin-seeder at `92d2b464702ac952cde59a29301dfcd9c1f81eb5`, apply `marsx-seeder.patch`, and install `dnsseed` and `marsx-dnsseed`.
3. Confirm a patched crawler completes a version handshake with a private `marsxd` before any public delegation. This tree has not run that handshake.
4. Create the `marsx-seeder` user, the two data directories, and mode-0600 env files. Put the SOA mailbox and the bootstrap node only in those env files.
5. Start `marsx-dnsseed@mainnet` (and the testnet instance when that network should be seeded). Wait until each zone file exists. `dnsseed.dat` in the working directory also contains crawled addresses. Leave both files on the server.
6. Point BIND or NSD at the zone files, open UDP 53 and TCP 53, and set `MARSX_ZONE_RELOAD` to the real reload command.
7. Publish the two NS delegations and the A glue for `ns.marsx2051.com` at the `marsx2051.com` registrar.
8. When the client user agent changes, rebuild the seeder with the new `/MarsX:.../` string.
9. Give testnet4 its own hostname before crawling MARU. Until then, do not serve it from `testnet-seed.marsx2051.com`.
