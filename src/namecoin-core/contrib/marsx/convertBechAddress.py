#!/usr/bin/env python3

#   MarsX Bech32 HRP converter
#   Copyright (C) 2018-2021  Daniel Kraft <d@domob.eu>
#
#   This program is free software: you can redistribute it and/or modify
#   it under the terms of the GNU Affero General Public License as published by
#   the Free Software Foundation, either version 3 of the License, or
#   (at your option) any later version.
#
#   This program is distributed in the hope that it will be useful,
#   but WITHOUT ANY WARRANTY; without even the implied warranty of
#   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#   GNU Affero General Public License for more details.
#
#   You should have received a copy of the GNU Affero General Public License
#   along with this program.  If not, see <http://www.gnu.org/licenses/>.

"""Re-encode a Bech32 or Bech32m address under a MarsX human-readable part.

This is the MarsX form of the old Namecoin helper. The Namecoin default HRP
"nc" is not accepted. Confirmed MarsX HRPs (22 October 2026):

  marsx     mainnet
  tmarsx    testnet
  t4marsx   testnet4
  smarsx    signet
  rmarsx    regtest

Run from the namecoin-core directory so segwit_addr can be imported:

  PYTHONPATH=test/functional/test_framework contrib/marsx/convertBechAddress.py ADDRESS [TO-HRP]

TO-HRP defaults to marsx. The witness program is unchanged.
"""

import sys

import segwit_addr

MARSX_HRPS = ("marsx", "tmarsx", "t4marsx", "smarsx", "rmarsx")


def usage():
    names = ", ".join(MARSX_HRPS)
    print("Usage: convertBechAddress.py ADDRESS [TO-HRP]")
    print("TO-HRP is one of: %s (default marsx)" % names)


if len(sys.argv) not in (2, 3):
    usage()
    sys.exit(1)

addr = sys.argv[1]
hrp = sys.argv[2] if len(sys.argv) >= 3 else "marsx"
if hrp not in MARSX_HRPS:
    usage()
    sys.exit(1)

enc, old_hrp, data = segwit_addr.bech32_decode(addr)
if enc is None or data is None:
    print("Not a Bech32 or Bech32m address: %s" % addr)
    sys.exit(1)

print("Encoding %s, old HRP: %s" % (enc, old_hrp))
print(segwit_addr.bech32_encode(enc, hrp, data))
