#!/bin/sh -e

# MarsX Bech32 HRP converter. Run from the namecoin-core directory.
# Known HRPs: marsx, tmarsx, t4marsx, smarsx, rmarsx. Default is marsx.

export PYTHONPATH="test/functional/test_framework"
contrib/marsx/convertBechAddress.py "$@"
