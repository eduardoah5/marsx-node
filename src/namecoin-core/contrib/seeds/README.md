# Seeds

Utility to generate the seeds.txt list that is compiled into the client
(see [src/chainparamsseeds.h](/src/chainparamsseeds.h) and other utilities in [contrib/seeds](/contrib/seeds)).

Be sure to update `PATTERN_AGENT` in `makeseeds.py` to include the current version,
and remove old versions as necessary (at a minimum when SeedsServiceFlags()
changes its default return value, as those are the services which seeds are added
to addrman with).

MarsX DNS seed hostnames are `seed.marsx2051.com` (mainnet) and `testnet-seed.marsx2051.com` (testnet and testnet4). The crawler, the NS and A records, and the hold for the first 1,344 blocks are in [contrib/seeder/README.md](../seeder/README.md). Seeds stay unpublished during that solo period, and no node address is added here. `4d61727358.com` is a reserved backup domain owned by Eduardo and is not a seed. The `nodes_*.txt` lists stay empty until MarsX fixed seeds exist. Do not import Namecoin peers. The crawl URL in the example below is the old Namecoin sample, not a MarsX seed.

The seeds compiled into a later release can be created from a MarsX DNS crawl, like this:

````
curl -s https://stats.nmctest.net/seeds.txt?s=MarsXNet > seeds_main.txt
python3 makeseeds.py -a asmap-filled.dat -s seeds_main.txt > nodes_main.txt
python3 makeseeds.py -a asmap-filled.dat -s seeds_signet.txt -m 266000 > nodes_signet.txt
python3 makeseeds.py -a asmap-filled.dat -s seeds_test.txt -m 4650000 > nodes_test.txt
python3 makeseeds.py -a asmap-filled.dat -s seeds_testnet4.txt -m 100000 > nodes_testnet4.txt
python3 generate-seeds.py . > ../../src/chainparamsseeds.h
````
