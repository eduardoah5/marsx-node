#!/usr/bin/env bash
# Start marsxd (optional) and the solo stratum bridge.
# Existing MarsX P2P and RPC ports are left as compiled. Stratum listens on
# the port in the json config (3433 in the example).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
CONFIG="${1:-$ROOT/contrib/mining/marsx-stratum.conf.example}"

if [[ ! -f "$CONFIG" ]]; then
    echo "missing stratum config: $CONFIG" >&2
    exit 1
fi

if [[ -n "${MARSXD:-}" ]]; then
    if [[ -z "${MARSX_DATADIR:-}" ]]; then
        echo "MARSXD is set; also set MARSX_DATADIR" >&2
        exit 1
    fi
    mkdir -p "$MARSX_DATADIR"
    echo "starting marsxd datadir=$MARSX_DATADIR"
    "$MARSXD" -datadir="$MARSX_DATADIR" ${MARSX_ARGS:--daemon}
fi

exec python3 "$ROOT/contrib/mining/marsx-stratum.py" --config "$CONFIG"
