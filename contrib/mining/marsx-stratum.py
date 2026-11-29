#!/usr/bin/env python3
"""Solo SHA-256d stratum v1 bridge for MarsX.

Sits in front of marsxd getblocktemplate / submitblock. The node supplies the
block header fields, the coinbase value (era subsidy plus fees) and the
witness commitment. This process builds the coinbase and lets each miner grind
only extranonce2, ntime and nonce.

Default payout mode is solo: the whole coinbase pays payout_address. pplns
mode splits that value across miner addresses in proportion to accepted share
difficulty in a recent window, with an optional operator fee, and pays them
in the coinbase itself. An optional miner_password gates mining.authorize.
When it is unset, any password is accepted.

ckpool is not used: its address codec accepts Bitcoin base58 prefixes and the
"bc" bech32 HRP, and rejects a marsx1 payout before it will serve a job.
"""

import argparse
import hashlib
import hmac
import json
import math
import os
import socket
import socketserver
import struct
import sys
import threading
import time
import urllib.request
from collections import deque, namedtuple
from decimal import Decimal, ROUND_HALF_UP

DEFAULT_PORT = 3433
EXTRANONCE2_SIZE = 4
# Bitcoin pool "difficulty 1" target (nBits 0x1d00ffff).
DIFF1 = 0x00000000FFFF0000000000000000000000000000000000000000000000000000
MAX_TARGET = (1 << 256) - 1
SEQUENCE_NONFINAL = 0xFFFFFFFE
TX_VERSION = 2
DEFAULT_PAYOUT_WINDOW = 4096
DEFAULT_MAX_COINBASE_OUTPUTS = 64
# Value-bearing outputs only. The witness commitment is an extra output.
# Past this, a config typo could crowd transactions out of the block, so the
# bridge refuses to start. 256 standard outputs are a few tens of kilobytes.
HARD_MAX_COINBASE_OUTPUTS = 256
DEFAULT_MIN_PAYOUT_SATOSHIS = 1000
MAX_PAYOUT_WINDOW = 1_000_000
MAX_MIN_PAYOUT_SATOSHIS = 10 ** 18
# Integer share weight. Multiplying every difficulty by the same scale keeps
# integer difficulties (16384) and fractional ones (regtest) in one ratio.
WEIGHT_SCALE = 100_000_000

Payout = namedtuple("Payout", ["address", "amount"])


def dsha256(data: bytes) -> bytes:
    return hashlib.sha256(hashlib.sha256(data).digest()).digest()


def hash_to_int(internal: bytes) -> int:
    return int.from_bytes(internal, "little")


def flip32(data: bytes) -> bytes:
    """Byte-swap each 4-byte word. cgminer flip80/flip32 does this to the header."""
    if len(data) % 4:
        raise ValueError("length must be a multiple of 4")
    return b"".join(data[i:i + 4][::-1] for i in range(0, len(data), 4))


def stratum_prevhash(display_hex: str) -> str:
    """Prevhash for mining.notify.

    getblocktemplate gives the hash in display order. cgminer copies the notify
    hex into the work header and hashes flip32 of that header. Sending the
    eight display words in reverse order makes that flip land on the internal
    (consensus) prevhash. A full 32-byte reversal does not: the miner would
    hash a different header from the one this bridge rebuilds.
    """
    raw = bytes.fromhex(display_hex)
    if len(raw) != 32:
        raise ValueError("prevhash must be 32 bytes")
    words = [raw[i:i + 4] for i in range(0, 32, 4)]
    return b"".join(reversed(words)).hex()


def ser_varint(n: int) -> bytes:
    if n < 0xFD:
        return bytes([n])
    if n <= 0xFFFF:
        return b"\xfd" + struct.pack("<H", n)
    if n <= 0xFFFFFFFF:
        return b"\xfe" + struct.pack("<I", n)
    return b"\xff" + struct.pack("<Q", n)


def script_push(data: bytes) -> bytes:
    n = len(data)
    if n < 0x4C:
        return bytes([n]) + data
    if n <= 0xFF:
        return b"\x4c" + bytes([n]) + data
    if n <= 0xFFFF:
        return b"\x4d" + struct.pack("<H", n) + data
    return b"\x4e" + struct.pack("<I", n) + data


def bip34_height(height: int) -> bytes:
    """Match CScript::push_int64, which is what the node checks the coinbase against.

    Heights 1..16 are OP_1..OP_16 (a single opcode). Taller heights are a
    minimal CScriptNum push. Extra extranonce bytes are appended after this prefix.
    """
    if height == 0:
        return b"\x00"  # OP_0
    if 1 <= height <= 16:
        return bytes([0x50 + height])  # OP_1 .. OP_16
    value = height
    raw = bytearray()
    while value:
        raw.append(value & 0xFF)
        value >>= 8
    if raw[-1] & 0x80:
        raw.append(0)
    return script_push(bytes(raw))


def compact_target(nbits: int) -> int:
    exponent = nbits >> 24
    mantissa = nbits & 0xFFFFFF
    if exponent <= 3:
        return mantissa >> (8 * (3 - exponent))
    return mantissa << (8 * (exponent - 3))


def target_for_difficulty(difficulty: float) -> int:
    if difficulty <= 0:
        raise ValueError("share difficulty must be positive")
    scaled = int(DIFF1 / difficulty)
    if scaled < 1:
        return 1
    if scaled > MAX_TARGET:
        return MAX_TARGET
    return scaled


def safe_log_token(value, limit=180) -> str:
    """One log field. Newlines are stripped so a worker name cannot forge a line."""
    text = str(value).replace("\r", "").replace("\n", "")
    if len(text) > limit:
        return text[:limit]
    return text


def parse_miner_username(username: str):
    """Return (payout address, worker label).

    Workers authorize as `address` or `address.workername`. A MarsX bech32
    address has no dot, so the label cannot be read as part of the address.
    """
    name = str(username).strip()
    if not name:
        return "", ""
    address, sep, label = name.partition(".")
    if not sep:
        return address, ""
    return address, label


def share_weight(difficulty: float) -> int:
    """Integer weight proportional to the share difficulty the bridge assigned."""
    value = float(difficulty)
    if value <= 0:
        raise ValueError("share difficulty must be positive")
    weight = int(round(value * WEIGHT_SCALE))
    if weight < 1:
        return 1
    return weight


def _fee_ppm(fee_percent: float) -> int:
    """Percent of the coinbase, as parts per million of the value. 1% -> 10000."""
    ppm = (Decimal(str(fee_percent)) * Decimal(10_000)).quantize(Decimal("1"), rounding=ROUND_HALF_UP)
    return int(ppm)


def operator_fee_sats(coinbase_value: int, fee_percent: float) -> int:
    """Floor of coinbase_value * fee_percent / 100.

    Flooring leaves the rounding remainder with the miners. 0 and 100 percent
    are exact. The paying outputs still sum to coinbase_value.
    """
    if coinbase_value <= 0 or fee_percent <= 0:
        return 0
    if fee_percent >= 100:
        return coinbase_value
    ppm = _fee_ppm(fee_percent)
    if ppm <= 0:
        return 0
    if ppm >= 1_000_000:
        return coinbase_value
    return (int(coinbase_value) * ppm) // 1_000_000


def split_weighted(total: int, weights):
    """Split `total` satoshis across (address, weight) by largest remainder.

    The amounts are integers and sum to `total`. Equal remainders go to the
    lexicographically smaller address, so the split does not depend on dict order.
    """
    clean = [(key, int(weight)) for key, weight in weights if int(weight) > 0]
    if total <= 0 or not clean:
        return {key: 0 for key, _weight in clean}
    weight_sum = sum(weight for _key, weight in clean)
    amounts = {}
    remainders = []
    assigned = 0
    for key, weight in clean:
        base = (total * weight) // weight_sum
        rem = (total * weight) % weight_sum
        amounts[key] = base
        remainders.append((rem, key))
        assigned += base
    leftover = total - assigned
    remainders.sort(key=lambda item: (-item[0], item[1]))
    if leftover > len(remainders):
        raise RuntimeError("split leftover exceeds payees")
    for index in range(leftover):
        amounts[remainders[index][1]] += 1
    return amounts


def plan_payouts(coinbase_value, credits, operator_address, fee_percent, min_payout, max_outputs, solo=False):
    """Value-bearing coinbase outputs. They sum to coinbase_value.

    solo, an empty window, or a 100% fee pays payout_address only. Otherwise
    the operator fee is taken first (floor), and the rest is split by share
    weight. Miner amounts below min_payout, and miners that do not fit in
    max_outputs, are dust. Dust is added to the operator output when that
    output already exists, otherwise to the largest remaining miner. If nobody
    qualifies, the operator receives the whole value. The witness commitment
    is not included here; the job appends it as a 0-value output.
    """
    coinbase_value = int(coinbase_value)
    if coinbase_value < 0:
        raise ValueError("negative coinbase value")
    max_outputs = max(int(max_outputs), 1)
    threshold = max(int(min_payout), 1)
    if coinbase_value == 0 or solo or not credits:
        return [Payout(operator_address, coinbase_value)]

    fee = operator_fee_sats(coinbase_value, fee_percent)
    miner_budget = coinbase_value - fee
    positive = [(addr, weight) for addr, weight in credits.items() if weight and addr]
    if miner_budget <= 0 or not positive:
        return [Payout(operator_address, coinbase_value)]

    amounts = split_weighted(miner_budget, positive)
    payable = {}
    dust = 0
    for addr, amount in amounts.items():
        if amount >= threshold:
            payable[addr] = amount
        else:
            dust += amount

    operator_amount = fee
    if operator_address in payable:
        operator_amount += payable.pop(operator_address)

    slots = max_outputs - (1 if operator_amount > 0 else 0)
    if slots < 0:
        slots = 0
    if len(payable) > slots:
        # Higher amount first. Equal amounts keep the lexicographically smaller address.
        ranked = sorted(payable.items(), key=lambda item: (-item[1], item[0]))
        for addr, amount in ranked[slots:]:
            dust += amount
        payable = dict(ranked[:slots])

    if dust:
        if operator_amount > 0 or not payable:
            operator_amount += dust
        else:
            winner = sorted(payable, key=lambda addr: (-payable[addr], addr))[0]
            payable[winner] += dust

    outputs = []
    if operator_amount > 0:
        outputs.append(Payout(operator_address, operator_amount))
    for addr in sorted(payable):
        if payable[addr] > 0:
            outputs.append(Payout(addr, payable[addr]))
    if not outputs:
        return [Payout(operator_address, coinbase_value)]

    got = sum(item.amount for item in outputs)
    if got != coinbase_value:
        raise RuntimeError(f"payout split sums to {got}, not {coinbase_value}")
    if len(outputs) > max_outputs:
        raise RuntimeError(f"payout split has {len(outputs)} outputs, cap is {max_outputs}")
    return outputs


def _cfg_int(cfg, name, default, lo, hi):
    value = cfg.get(name, default)
    if isinstance(value, bool) or not isinstance(value, int):
        raise ValueError(f"{name} must be an integer from {lo} to {hi}")
    if value < lo or value > hi:
        raise ValueError(f"{name} must be an integer from {lo} to {hi}")
    return value


def read_bridge_settings(cfg):
    """Password and payout keys. Unknown keys (including notes) are ignored.

    An empty or missing miner_password leaves authorize open. The returned
    password is the configured string, or None. Callers must not log it.
    """
    if not isinstance(cfg, dict):
        raise ValueError("config must be a JSON object")
    mode = cfg.get("payout_mode", "solo")
    if mode not in ("solo", "pplns"):
        raise ValueError('payout_mode must be "solo" or "pplns"')
    if "miner_password" not in cfg or cfg["miner_password"] is None or cfg["miner_password"] == "":
        password = None
    else:
        password = cfg["miner_password"]
        if not isinstance(password, str):
            raise ValueError("miner_password must be a string")
    fee = cfg.get("operator_fee_percent", 0)
    if isinstance(fee, bool) or not isinstance(fee, (int, float)) or not math.isfinite(float(fee)):
        raise ValueError("operator_fee_percent must be a number from 0 to 100")
    if fee < 0 or fee > 100:
        raise ValueError("operator_fee_percent must be a number from 0 to 100")
    return {
        "miner_password": password,
        "payout_mode": mode,
        "operator_fee_percent": float(fee),
        "payout_window": _cfg_int(cfg, "payout_window", DEFAULT_PAYOUT_WINDOW, 1, MAX_PAYOUT_WINDOW),
        "max_coinbase_outputs": _cfg_int(
            cfg, "max_coinbase_outputs", DEFAULT_MAX_COINBASE_OUTPUTS, 1, HARD_MAX_COINBASE_OUTPUTS
        ),
        "min_payout_satoshis": _cfg_int(
            cfg, "min_payout_satoshis", DEFAULT_MIN_PAYOUT_SATOSHIS, 0, MAX_MIN_PAYOUT_SATOSHIS
        ),
    }


class ShareWindow:
    """Last N accepted shares, weighted by the difficulty they were found at.

    Callers that share a bridge hold its lock. The oldest share falls out once
    the window is full, which is the whole of the PPLNS rule used here.
    """

    def __init__(self, limit):
        limit = int(limit)
        if limit < 1:
            raise ValueError("payout window must be at least 1")
        self.limit = limit
        self.entries = deque()
        self.totals = {}
        self.total = 0

    def add(self, address, weight):
        weight = int(weight)
        if not address or weight <= 0:
            return
        self.entries.append((address, weight))
        self.totals[address] = self.totals.get(address, 0) + weight
        self.total += weight
        while len(self.entries) > self.limit:
            old_address, old_weight = self.entries.popleft()
            self.totals[old_address] -= old_weight
            self.total -= old_weight
            if self.totals[old_address] <= 0:
                del self.totals[old_address]

    def credits(self):
        return dict(self.totals)


class Rpc:
    def __init__(self, url, user, password):
        self.url = url
        self.user = user
        self.password = password
        self._id = 0

    def call(self, method, params):
        self._id += 1
        body = json.dumps({"jsonrpc": "1.0", "id": self._id, "method": method, "params": params}).encode()
        req = urllib.request.Request(self.url, data=body, headers={"Content-Type": "application/json"})
        auth = f"{self.user}:{self.password}".encode()
        import base64
        req.add_header("Authorization", "Basic " + base64.b64encode(auth).decode())
        with urllib.request.urlopen(req, timeout=60) as resp:
            payload = json.loads(resp.read().decode())
        if payload.get("error"):
            raise RuntimeError(f"{method} RPC error: {payload['error']}")
        return payload["result"]


class Job:
    def __init__(self, job_id, template, payout):
        self.job_id = job_id
        self.height = int(template["height"])
        self.version = int(template["version"])
        self.prevhash_hex = template["previousblockhash"]
        self.prevhash = bytes.fromhex(self.prevhash_hex)[::-1]
        self.ntime = int(template["curtime"])
        self.nbits = int(template["bits"], 16)
        self.block_target = compact_target(self.nbits)
        self.coinbase_value = int(template["coinbasevalue"])
        # A single script pays the whole coinbase (solo, and the header tests).
        # A list of (script, amount) is a split. Amounts must sum to the value
        # the node put on the template, which is the subsidy plus fees.
        if isinstance(payout, (bytes, bytearray)):
            self.payouts = ((bytes(payout), self.coinbase_value),)
        else:
            self.payouts = tuple((bytes(script), int(amount)) for script, amount in payout)
            if not self.payouts:
                raise ValueError("coinbase needs at least one output")
            if any(amount < 0 for _script, amount in self.payouts):
                raise ValueError("negative coinbase output")
            total = sum(amount for _script, amount in self.payouts)
            if total != self.coinbase_value:
                raise ValueError(f"coinbase outputs sum to {total}, not {self.coinbase_value}")
        self.paid_addresses = ()
        commitment = template.get("default_witness_commitment")
        self.witness_script = bytes.fromhex(commitment) if commitment else b""
        self.tx_data = [bytes.fromhex(tx["data"]) for tx in template["transactions"]]
        self.txids = [bytes.fromhex(tx["txid"])[::-1] for tx in template["transactions"]]
        self.prefix = bip34_height(self.height)
        self.created = time.time()

    def coinbase(self, extranonce1: bytes, extranonce2: bytes):
        script_sig = self.prefix + extranonce1 + extranonce2
        parts = []
        for script, amount in self.payouts:
            parts.append(struct.pack("<Q", amount) + ser_varint(len(script)) + script)
        vout_count = len(self.payouts)
        # Witness commitment is last so it is the commitment Bitcoin Core keeps
        # when more than one output matches the pattern. Its value is 0; the
        # paying outputs already sum to the full coinbase value.
        if self.witness_script:
            parts.append(struct.pack("<Q", 0) + ser_varint(len(self.witness_script)) + self.witness_script)
            vout_count += 1
        outputs = b"".join(parts)
        vin = (
            b"\x00" * 32
            + b"\xff\xff\xff\xff"
            + ser_varint(len(script_sig))
            + script_sig
            + struct.pack("<I", SEQUENCE_NONFINAL)
        )
        locktime = struct.pack("<I", self.height - 1)
        body_wo_witness = (
            struct.pack("<I", TX_VERSION)
            + ser_varint(1)
            + vin
            + ser_varint(vout_count)
            + outputs
            + locktime
        )
        if not self.witness_script:
            return body_wo_witness, body_wo_witness, dsha256(body_wo_witness)
        witness = b"\x01" + ser_varint(32) + (b"\x00" * 32)
        # Split version off so the witness marker can sit where consensus expects it.
        with_witness = (
            struct.pack("<I", TX_VERSION)
            + b"\x00\x01"
            + body_wo_witness[4:]
        )
        # body_wo_witness[4:] is vin..locktime. Witness must come before locktime.
        without_lock = body_wo_witness[4:-4]
        with_witness = struct.pack("<I", TX_VERSION) + b"\x00\x01" + without_lock + witness + locktime
        return body_wo_witness, with_witness, dsha256(body_wo_witness)

    def coinb1_coinb2(self, extranonce1: bytes):
        """Split the non-witness coinbase so miners rebuild it as coinb1 + extranonce1 + extranonce2 + coinb2."""
        dummy2 = b"\x00" * EXTRANONCE2_SIZE
        raw, _witness, _txid = self.coinbase(extranonce1, dummy2)
        script_sig = self.prefix + extranonce1 + dummy2
        marker = ser_varint(len(script_sig)) + self.prefix
        at = raw.find(marker)
        if at < 0:
            raise RuntimeError("coinbase scriptSig marker not found")
        split = at + len(marker)
        return raw[:split], raw[split + len(extranonce1) + EXTRANONCE2_SIZE:]

    def merkle_root(self, coinbase_txid: bytes) -> bytes:
        level = [coinbase_txid] + self.txids
        while len(level) > 1:
            if len(level) % 2 == 1:
                level.append(level[-1])
            level = [dsha256(level[i] + level[i + 1]) for i in range(0, len(level), 2)]
        return level[0]

    def merkle_branch(self):
        """Sibling hashes for the coinbase (index 0), internal byte order.

        The coinbase leaf is not known yet, so that path is a placeholder.
        Every sibling is a hash of the other subtree and does not depend on it.
        """
        level = [None] + self.txids
        branch = []
        index = 0
        while len(level) > 1:
            if len(level) % 2 == 1:
                level.append(level[-1])
            branch.append(level[index ^ 1])
            nxt = []
            for i in range(0, len(level), 2):
                left, right = level[i], level[i + 1]
                if left is None or right is None:
                    nxt.append(None)
                else:
                    nxt.append(dsha256(left + right))
            level = nxt
            index //= 2
        return branch

    def header(self, merkle: bytes, ntime: int, nonce: int, version: int = None) -> bytes:
        # Consensus order. This is the header after the miner's flip32, not the
        # bytes stored in cgminer's work->data.
        return (
            struct.pack("<I", self.version if version is None else version)
            + self.prevhash
            + merkle
            + struct.pack("<I", ntime)
            + struct.pack("<I", self.nbits)
            + struct.pack("<I", nonce)
        )


class Bridge:
    def __init__(
        self,
        rpc: Rpc,
        payout_address: str,
        share_difficulty: float,
        log=None,
        miner_password=None,
        payout_mode="solo",
        operator_fee_percent=0.0,
        payout_window=DEFAULT_PAYOUT_WINDOW,
        max_coinbase_outputs=DEFAULT_MAX_COINBASE_OUTPUTS,
        min_payout_satoshis=DEFAULT_MIN_PAYOUT_SATOSHIS,
    ):
        self.rpc = rpc
        self.payout_address = payout_address
        self.share_difficulty = share_difficulty
        self.share_target = target_for_difficulty(share_difficulty)
        self.log = log
        self.lock = threading.Lock()
        self.sessions = []
        self.job = None
        self.jobs = {}
        self.job_counter = 0
        self.payout_script = b""
        self.scripts = {}
        self.shares = []
        self.blocks = []
        self.debug = False
        settings = read_bridge_settings({
            "miner_password": miner_password,
            "payout_mode": payout_mode,
            "operator_fee_percent": operator_fee_percent,
            "payout_window": payout_window,
            "max_coinbase_outputs": max_coinbase_outputs,
            "min_payout_satoshis": min_payout_satoshis,
        })
        self.miner_password = settings["miner_password"]
        self.payout_mode = settings["payout_mode"]
        self.operator_fee_percent = settings["operator_fee_percent"]
        self.payout_window = settings["payout_window"]
        self.max_coinbase_outputs = settings["max_coinbase_outputs"]
        self.min_payout_satoshis = settings["min_payout_satoshis"]
        self.window = ShareWindow(self.payout_window)
        # Address set a refresh is already building. Stops one share per new
        # address from queueing a template call for the same set.
        self._refresh_set = None

    def log_line(self, text):
        stamp = time.strftime("%Y-%m-%d %H:%M:%S")
        line = f"{stamp} {text}"
        print(line, flush=True)
        if self.log:
            with open(self.log, "a", encoding="utf-8") as handle:
                handle.write(line + "\n")

    def password_ok(self, supplied) -> bool:
        """True when authorize may proceed. The supplied password is not logged."""
        if self.miner_password is None:
            return True
        if supplied is None:
            supplied = ""
        if not isinstance(supplied, str):
            supplied = str(supplied)
        return hmac.compare_digest(supplied, self.miner_password)

    def script_for_address(self, address):
        if not address:
            return None
        with self.lock:
            cached = self.scripts.get(address)
        if cached is not None:
            return cached
        try:
            info = self.rpc.call("validateaddress", [address])
        except Exception as exc:
            self.log_line(f"ADDRESS error address={safe_log_token(address)} error={exc}")
            return None
        if not isinstance(info, dict) or not info.get("isvalid") or not info.get("scriptPubKey"):
            return None
        try:
            script = bytes.fromhex(info["scriptPubKey"])
        except ValueError:
            return None
        if not script:
            return None
        with self.lock:
            self.scripts[address] = script
        return script

    def load_payout(self):
        script = self.script_for_address(self.payout_address)
        if script is None:
            raise SystemExit(f"payout address is not a valid MarsX address: {self.payout_address}")
        self.payout_script = script
        self.log_line(f"PAYOUT address={self.payout_address} script={script.hex()}")

    def _plan_locked(self, coinbase_value):
        if self.payout_mode != "pplns":
            return [Payout(self.payout_address, int(coinbase_value))]
        return plan_payouts(
            coinbase_value,
            self.window.credits(),
            self.payout_address,
            self.operator_fee_percent,
            self.min_payout_satoshis,
            self.max_coinbase_outputs,
            solo=False,
        )

    def _coinbase_outputs_locked(self, coinbase_value):
        """(script, amount) pairs, the address tuple, and a missing address or None.

        A missing miner script pays the operator the whole value for this job
        rather than building a coinbase that does not sum to the reward.
        """
        if not self.payout_script:
            raise RuntimeError("payout script is not loaded")
        plan = self._plan_locked(coinbase_value)
        outputs = []
        addresses = []
        for item in plan:
            if item.address == self.payout_address:
                script = self.payout_script
            else:
                script = self.scripts.get(item.address)
            if not script:
                return [(self.payout_script, int(coinbase_value))], (self.payout_address,), item.address
            outputs.append((script, item.amount))
            addresses.append(item.address)
        return outputs, tuple(addresses), None

    def _payout_set_changed_locked(self):
        """True when the addresses on the current job are not the ones a new job would pay.

        Amounts move on every share. The set of addresses moves when someone
        newly clears the dust floor or falls out of the window or the cap.
        Miners keep hashing until that set changes; the template timer picks
        up the new proportions.
        """
        job = self.job
        if job is None or self.payout_mode != "pplns":
            return False
        planned = frozenset(item.address for item in self._plan_locked(job.coinbase_value))
        if planned == frozenset(job.paid_addresses) or planned == self._refresh_set:
            return False
        self._refresh_set = planned
        return True

    def refresh_job(self, reason):
        template = self.rpc.call("getblocktemplate", [{"rules": ["segwit"]}])
        with self.lock:
            outputs, addresses, missing = self._coinbase_outputs_locked(int(template["coinbasevalue"]))
            self.job_counter += 1
            job = Job(f"{self.job_counter:08x}", template, outputs)
            job.paid_addresses = addresses
            self.job = job
            self.jobs[job.job_id] = job
            self._refresh_set = frozenset(addresses)
            # Keep a few previous jobs so a share in flight is still recognized.
            if len(self.jobs) > 8:
                oldest = sorted(self.jobs)[: len(self.jobs) - 8]
                for key in oldest:
                    self.jobs.pop(key, None)
            sessions = list(self.sessions)
            payout_log = ",".join(f"{addr}:{amount}" for addr, (_script, amount) in zip(addresses, outputs))
        if missing:
            self.log_line(
                f"PAYOUT missing-script address={safe_log_token(missing)} fallback=operator"
            )
        self.log_line(
            f"TEMPLATE reason={reason} job={job.job_id} height={job.height} "
            f"bits={job.nbits:08x} value={job.coinbase_value} prev={job.prevhash_hex} "
            f"mode={self.payout_mode} payouts={payout_log}"
        )
        for session in sessions:
            try:
                session.send_job(job, clean=True)
            except OSError:
                pass
        return job

    def _schedule_refresh(self, reason):
        def run():
            try:
                self.refresh_job(reason)
            except Exception as exc:
                self.log_line(f"TEMPLATE error={exc}")
                with self.lock:
                    if self.job is not None:
                        self._refresh_set = frozenset(self.job.paid_addresses)
                    else:
                        self._refresh_set = None

        threading.Thread(target=run, daemon=True).start()

    def register(self, session):
        with self.lock:
            if session not in self.sessions:
                self.sessions.append(session)
            job = self.job
        return job

    def unregister(self, session):
        with self.lock:
            if session in self.sessions:
                self.sessions.remove(session)

    def submit(self, session, worker, job_id, extranonce2_hex, ntime_hex, nonce_hex, version_hex=None):
        # Sessions start unauthorized. A missing flag is treated as authorized
        # so the header tests' fake sessions still submit.
        if getattr(session, "authorized", True) is False:
            self.log_line(f"SHARE rejected worker={safe_log_token(worker)} reason=unauthorized")
            return False
        worker = safe_log_token(worker)
        with self.lock:
            job = self.jobs.get(job_id)
        if job is None:
            self.log_line(f"SHARE rejected worker={worker} reason=unknown-job job={job_id}")
            return False
        try:
            extranonce2 = bytes.fromhex(extranonce2_hex)
            ntime = int(ntime_hex, 16) & 0xFFFFFFFF
            nonce = int(nonce_hex, 16) & 0xFFFFFFFF
            version = job.version if version_hex is None else int(version_hex, 16) & 0xFFFFFFFF
        except ValueError:
            self.log_line(f"SHARE rejected worker={worker} reason=malformed")
            return False
        if len(extranonce2) != EXTRANONCE2_SIZE:
            self.log_line(f"SHARE rejected worker={worker} reason=extranonce2-size")
            return False
        mask = getattr(session, "version_mask", 0)
        if version_hex is not None and (version ^ job.version) & ~mask:
            self.log_line(f"SHARE rejected worker={worker} reason=version job={job_id}")
            return False
        _raw, witness_tx, txid = job.coinbase(session.extranonce1, extranonce2)
        merkle = job.merkle_root(txid)
        header = job.header(merkle, ntime, nonce, version)
        digest = dsha256(header)
        value = hash_to_int(digest)
        if value > self.share_target:
            if self.debug:
                self.log_line(
                    f"SHARE rejected worker={worker} reason=low-hash job={job_id} "
                    f"hash={digest[::-1].hex()} target={self.share_target:064x} "
                    f"header={header.hex()}"
                )
            else:
                self.log_line(f"SHARE rejected worker={worker} reason=low-hash job={job_id}")
            return False
        block_hex = header.hex() + ser_varint(1 + len(job.tx_data)).hex() + witness_tx.hex()
        for raw_tx in job.tx_data:
            block_hex += raw_tx.hex()
        display_hash = digest[::-1].hex()
        is_block = value <= job.block_target
        block_result = "not-a-block"
        if is_block:
            try:
                block_result = self.rpc.call("submitblock", [block_hex])
            except Exception as exc:
                block_result = str(exc)
        accepted_block = is_block and block_result is None
        payout_address = getattr(session, "payout_address", None)
        record = {
            "worker": worker,
            "address": payout_address,
            "job": job_id,
            "nonce": f"{nonce:08x}",
            "hash": display_hash,
            "height": job.height,
            "block": accepted_block,
            "submitblock": block_result,
        }
        set_changed = False
        with self.lock:
            self.shares.append(record)
            if accepted_block:
                self.blocks.append(record)
            # Credit the address captured at authorize, not the name on the
            # submit. A miner cannot point this share at a different address.
            if self.payout_mode == "pplns" and payout_address and payout_address in self.scripts:
                self.window.add(payout_address, share_weight(self.share_difficulty))
                set_changed = self._payout_set_changed_locked()
        submit_text = "ok" if block_result is None else block_result
        credited = f" address={safe_log_token(payout_address)}" if payout_address else ""
        self.log_line(
            f"SHARE accepted worker={worker} job={job_id} height={job.height} "
            f"nonce={nonce:08x} hash={display_hash} block={'yes' if accepted_block else 'no'} "
            f"submit={submit_text}{credited}"
        )
        if accepted_block:
            self._schedule_refresh("block-accepted")
        elif set_changed:
            self._schedule_refresh("payout-set")
        return True


class Session:
    def __init__(self, bridge: Bridge, conn: socket.socket, address):
        self.bridge = bridge
        self.conn = conn
        self.address = address
        self.extranonce1 = os.urandom(4)
        self.worker = None
        self.payout_address = None
        self.authorized = False
        self.version_mask = 0
        self.lock = threading.Lock()

    def send(self, payload):
        data = (json.dumps(payload) + "\n").encode()
        with self.lock:
            self.conn.sendall(data)

    def send_job(self, job: Job, clean: bool):
        coinb1, coinb2 = job.coinb1_coinb2(self.extranonce1)
        branch = [part.hex() for part in job.merkle_branch()]
        # version, nbits and ntime are the integer in big-endian hex. cgminer
        # hex2bins them into work->data and flip32s each word before hashing,
        # which is the little-endian consensus field. prevhash is the eight
        # display words reversed (see stratum_prevhash). Merkle branches stay
        # in internal order: the miner flip32s the finished root, and the
        # same flip on the way into SHA-256 puts the internal root back.
        self.send({
            "id": None,
            "method": "mining.notify",
            "params": [
                job.job_id,
                stratum_prevhash(job.prevhash_hex),
                coinb1.hex(),
                coinb2.hex(),
                branch,
                f"{job.version:08x}",
                f"{job.nbits:08x}",
                f"{job.ntime:08x}",
                clean,
            ],
        })
        self.bridge.log_line(
            f"JOB worker={self.worker or self.address[0]} job={job.job_id} "
            f"height={job.height} extranonce1={self.extranonce1.hex()}"
        )

    def handle(self):
        buf = b""
        self.conn.settimeout(300)
        while True:
            chunk = self.conn.recv(4096)
            if not chunk:
                break
            buf += chunk
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                line = line.strip()
                if not line:
                    continue
                try:
                    msg = json.loads(line.decode())
                except json.JSONDecodeError:
                    continue
                self.on_message(msg)

    def on_message(self, msg):
        method = msg.get("method")
        mid = msg.get("id")
        params = msg.get("params") or []
        if method == "mining.subscribe":
            self.send({
                "id": mid,
                "result": [
                    [["mining.set_difficulty", "marsx"], ["mining.notify", "marsx"]],
                    self.extranonce1.hex(),
                    EXTRANONCE2_SIZE,
                ],
                "error": None,
            })
            return
        if method == "mining.authorize":
            self._authorize(mid, params if isinstance(params, list) else [])
            return
        if method == "mining.submit":
            if not self.authorized:
                shown = safe_log_token(self.worker) if self.worker else "unknown"
                self.bridge.log_line(
                    f"SHARE rejected worker={shown} "
                    f"peer={self.address[0]}:{self.address[1]} reason=unauthorized"
                )
                self.send({"id": mid, "result": False, "error": [24, "unauthorized worker", None]})
                return
            if not isinstance(params, list) or len(params) < 5:
                self.send({"id": mid, "result": False, "error": [20, "bad params", None]})
                return
            worker, job_id, extranonce2, ntime, nonce = params[:5]
            version = params[5] if len(params) > 5 else None
            ok = self.bridge.submit(
                self, str(worker), str(job_id), str(extranonce2), str(ntime), str(nonce),
                None if version is None else str(version),
            )
            if ok:
                self.send({"id": mid, "result": True, "error": None})
            else:
                self.send({"id": mid, "result": False, "error": [23, "low difficulty share", None]})
            return
        if method == "mining.configure":
            self.send({"id": mid, "result": self._configure(params), "error": None})
            return
        if method in ("mining.suggest_difficulty", "mining.extranonce.subscribe"):
            self.send({"id": mid, "result": True, "error": None})
            return
        if method:
            self.send({"id": mid, "result": None, "error": [20, f"unknown method {method}", None]})

    def _authorize(self, mid, params):
        """Accept mining.authorize. The password is compared and then discarded.

        It is not stored on the session and it is not written to the log.
        A failed attempt does not clear an authorization that already succeeded.
        """
        username = str(params[0]) if params else ""
        supplied = params[1] if len(params) > 1 else ""
        if supplied is None:
            supplied = ""
        peer = f"{self.address[0]}:{self.address[1]}"
        shown = safe_log_token(username) if username else "unknown"
        if not self.bridge.password_ok(supplied):
            self.bridge.log_line(f"AUTHORIZE rejected worker={shown} peer={peer} reason=password")
            self.send({"id": mid, "result": False, "error": [24, "unauthorized worker", None]})
            return
        payout_address = None
        if self.bridge.payout_mode == "pplns":
            address, _label = parse_miner_username(username)
            if self.bridge.script_for_address(address) is None:
                self.bridge.log_line(f"AUTHORIZE rejected worker={shown} peer={peer} reason=address")
                self.send({"id": mid, "result": False, "error": [24, "invalid payout address", None]})
                return
            payout_address = address
        self.worker = username or "unknown"
        self.authorized = True
        self.payout_address = payout_address
        self.send({"id": mid, "result": True, "error": None})
        if payout_address:
            self.bridge.log_line(
                f"AUTHORIZE worker={shown} peer={peer} address={safe_log_token(payout_address)}"
            )
        else:
            self.bridge.log_line(f"AUTHORIZE worker={shown} peer={peer}")
        self.send({
            "id": None,
            "method": "mining.set_difficulty",
            "params": [self.bridge.share_difficulty],
        })
        job = self.bridge.register(self)
        if job is not None:
            self.send_job(job, clean=True)

    def _configure(self, params):
        """Answer mining.configure. Version rolling is BIP 320 bits 13..28."""
        extensions = params[0] if params else []
        options = params[1] if len(params) > 1 and isinstance(params[1], dict) else {}
        result = {}
        if "version-rolling" in extensions:
            try:
                requested = int(str(options.get("version-rolling.mask", "1fffe000")), 16)
            except ValueError:
                requested = 0
            # Bits 13 through 28. Bit 29 is the version-bit prefix and stays put.
            mask = requested & 0x1FFFE000
            if mask:
                self.version_mask = mask
                result["version-rolling"] = True
                result["version-rolling.mask"] = f"{mask:08x}"
                self.bridge.log_line(
                    f"CONFIGURE worker={self.worker or self.address[0]} version-rolling mask={mask:08x}"
                )
            else:
                result["version-rolling"] = False
        if "subscribe-extranonce" in extensions:
            result["subscribe-extranonce"] = False
        return result


class Handler(socketserver.BaseRequestHandler):
    def handle(self):
        session = Session(self.server.bridge, self.request, self.client_address)
        try:
            session.handle()
        except (ConnectionError, socket.timeout, OSError):
            pass
        finally:
            self.server.bridge.unregister(session)
            self.server.bridge.log_line(f"DISCONNECT worker={session.worker} peer={self.client_address[0]}")


class Server(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True

    def __init__(self, address, bridge):
        self.bridge = bridge
        super().__init__(address, Handler)


def main():
    parser = argparse.ArgumentParser(description="MarsX solo stratum v1 bridge")
    parser.add_argument("--config", required=True)
    args = parser.parse_args()
    with open(args.config, encoding="utf-8") as handle:
        cfg = json.load(handle)
    try:
        settings = read_bridge_settings(cfg)
    except ValueError as exc:
        raise SystemExit(str(exc))
    port = int(cfg.get("stratum_port", DEFAULT_PORT))
    rpc_port = int(cfg["rpc_port"])
    url = f"http://{cfg.get('rpc_host', '127.0.0.1')}:{rpc_port}/"
    rpc = Rpc(url, cfg["rpc_user"], cfg["rpc_password"])
    log_path = cfg.get("log")
    bridge = Bridge(rpc, cfg["payout_address"], float(cfg["share_difficulty"]), log_path, **settings)
    bridge.debug = bool(cfg.get("debug", False))
    bridge.load_payout()
    bridge.refresh_job("startup")
    server = Server((cfg.get("stratum_bind", "0.0.0.0"), port), bridge)
    refresher = threading.Thread(target=_refresh_loop, args=(bridge, float(cfg.get("refresh_seconds", 30))), daemon=True)
    refresher.start()
    bind = cfg.get("stratum_bind", "0.0.0.0")
    auth = "password" if bridge.miner_password else "open"
    bridge.log_line(
        f"LISTEN stratum={bind}:{port} difficulty={bridge.share_difficulty} "
        f"mode={bridge.payout_mode} fee={bridge.operator_fee_percent:g} auth={auth} "
        f"rpc={rpc_port} debug={'yes' if bridge.debug else 'no'}"
    )
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        server.shutdown()


def _refresh_loop(bridge, seconds):
    while True:
        time.sleep(seconds)
        try:
            bridge.refresh_job("timer")
        except Exception as exc:
            bridge.log_line(f"TEMPLATE error={exc}")


if __name__ == "__main__":
    try:
        main()
    except BrokenPipeError:
        sys.exit(0)
