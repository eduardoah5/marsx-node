#!/usr/bin/env bash
# Regtest check: marsxd + stratum bridge + two simulated stratum workers.
# Real Antminer S9 hardware is not attached to this machine.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
MARSXD="${MARSXD:-$ROOT/src/namecoin-core/build/bin/marsxd}"
CLI="${CLI:-$ROOT/src/namecoin-core/build/bin/marsx-cli}"
DIR="${DIR:-/tmp/marsx-s9-verify}"
PORT="${STRATUM_PORT:-3433}"
RPC_USER="marsxrpc"
RPC_PASS="marsxrpc-test"

if [[ ! -x "$MARSXD" || ! -x "$CLI" ]]; then
    echo "marsxd or marsx-cli is missing; build src/namecoin-core first" >&2
    exit 1
fi

cleanup() {
    if [[ -n "${STRATUM_PID:-}" ]]; then kill "$STRATUM_PID" 2>/dev/null || true; fi
    if [[ -f "$DIR/marsxd.pid" ]]; then
        kill "$(cat "$DIR/marsxd.pid")" 2>/dev/null || true
    fi
    # The node may have daemonized. Stop it via RPC if it is still up.
    "$CLI" -regtest -datadir="$DIR" -rpcuser="$RPC_USER" -rpcpassword="$RPC_PASS" stop >/dev/null 2>&1 || true
}
trap cleanup EXIT

rm -rf "$DIR"
mkdir -p "$DIR"
cat >"$DIR/marsx.conf" <<EOF
[regtest]
server=1
rpcuser=$RPC_USER
rpcpassword=$RPC_PASS
rpcbind=127.0.0.1
rpcallowip=127.0.0.1
listen=0
fallbackfee=0.0002
EOF

echo "starting marsxd datadir=$DIR"
"$MARSXD" -regtest -datadir="$DIR" -daemon
# pid file is written by the node as marsxd.pid inside the datadir.
for _ in $(seq 1 50); do
    if "$CLI" -regtest -datadir="$DIR" -rpcuser="$RPC_USER" -rpcpassword="$RPC_PASS" getblockcount >/dev/null 2>&1; then
        break
    fi
    sleep 0.2
done

"$CLI" -regtest -datadir="$DIR" -rpcuser="$RPC_USER" -rpcpassword="$RPC_PASS" createwallet miner >/dev/null
ADDR="$("$CLI" -regtest -datadir="$DIR" -rpcuser="$RPC_USER" -rpcpassword="$RPC_PASS" -rpcwallet=miner getnewaddress "payout" bech32)"
echo "PAYOUT $ADDR"

"$CLI" -regtest -datadir="$DIR" -rpcuser="$RPC_USER" -rpcpassword="$RPC_PASS" getblocktemplate '{"rules":["segwit"]}' >"$DIR/gbt.json"
python3 - "$DIR/gbt.json" <<'PY'
import json, sys
gbt = json.load(open(sys.argv[1]))
print(f"GBT height={gbt['height']} bits={gbt['bits']} coinbasevalue={gbt['coinbasevalue']} prev={gbt['previousblockhash']}")
PY

cat >"$DIR/stratum.conf" <<EOF
{
  "rpc_host": "127.0.0.1",
  "rpc_port": 37460,
  "rpc_user": "$RPC_USER",
  "rpc_password": "$RPC_PASS",
  "payout_address": "$ADDR",
  "stratum_bind": "127.0.0.1",
  "stratum_port": $PORT,
  "share_difficulty": 1e-12,
  "refresh_seconds": 60,
  "log": "$DIR/stratum.log"
}
EOF

python3 "$ROOT/contrib/mining/marsx-stratum.py" --config "$DIR/stratum.conf" >"$DIR/stratum.stdout" 2>&1 &
STRATUM_PID=$!
for _ in $(seq 1 50); do
    if grep -q "^.* LISTEN " "$DIR/stratum.log" 2>/dev/null; then
        break
    fi
    sleep 0.2
done
if ! grep -q "LISTEN" "$DIR/stratum.log"; then
    echo "stratum bridge did not start" >&2
    cat "$DIR/stratum.stdout" >&2 || true
    exit 1
fi

WORKER_A="${ADDR}.s9a"
WORKER_B="${ADDR}.s9b"
python3 "$ROOT/contrib/mining/stratum-worker.py" --port "$PORT" --worker "$WORKER_A" --password x --shares 2 >"$DIR/worker-a.log" 2>&1 &
PID_A=$!
python3 "$ROOT/contrib/mining/stratum-worker.py" --port "$PORT" --worker "$WORKER_B" --password x --shares 2 >"$DIR/worker-b.log" 2>&1 &
PID_B=$!

for _ in $(seq 1 80); do
    shares="$(grep -c "SHARE accepted" "$DIR/stratum.log" || true)"
    blocks="$(grep -c "block=yes" "$DIR/stratum.log" || true)"
    if [[ "$shares" -ge 2 && "$blocks" -ge 2 ]]; then
        break
    fi
    sleep 0.25
done
wait "$PID_A" || true
wait "$PID_B" || true
sleep 0.5

echo "----- stratum log -----"
cat "$DIR/stratum.log"
echo "----- worker A -----"
cat "$DIR/worker-a.log"
echo "----- worker B -----"
cat "$DIR/worker-b.log"
echo "----- chain -----"
"$CLI" -regtest -datadir="$DIR" -rpcuser="$RPC_USER" -rpcpassword="$RPC_PASS" getblockcount
TIP="$("$CLI" -regtest -datadir="$DIR" -rpcuser="$RPC_USER" -rpcpassword="$RPC_PASS" getbestblockhash)"
"$CLI" -regtest -datadir="$DIR" -rpcuser="$RPC_USER" -rpcpassword="$RPC_PASS" getblock "$TIP" 2 | python3 -c 'import json,sys; b=json.load(sys.stdin); v=b["tx"][0]["vout"][0]; print("tip", b["hash"], "height", b["height"], "coinbase", v.get("scriptPubKey",{}).get("address"), v.get("value"))'

shares="$(grep -c "SHARE accepted" "$DIR/stratum.log" || true)"
a_job="$(grep -c "JOB worker=${WORKER_A}" "$DIR/stratum.log" || true)"
b_job="$(grep -c "JOB worker=${WORKER_B}" "$DIR/stratum.log" || true)"
blocks="$(grep -c "block=yes" "$DIR/stratum.log" || true)"
echo "RESULT shares=$shares blocks=$blocks jobs_a=$a_job jobs_b=$b_job"
if [[ "$shares" -lt 2 || "$a_job" -lt 1 || "$b_job" -lt 1 || "$blocks" -lt 2 ]]; then
    exit 1
fi
