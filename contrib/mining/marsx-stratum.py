#!/usr/bin/env python3
"""Solo SHA-256d stratum v1 bridge for MarsX.

Sits in front of marsxd getblocktemplate / submitblock. The node supplies the
block header fields, the coinbase value (era subsidy plus fees) and the
witness commitment. This process builds the coinbase so it pays the operator's
marsx address, and lets each miner grind only extranonce2, ntime and nonce.

ckpool is not used: its address codec accepts Bitcoin base58 prefixes and the
"bc" bech32 HRP, and rejects a marsx1 payout before it will serve a job.
"""

import argparse
import hashlib
import json
import os
import socket
import socketserver
import struct
import sys
import threading
import time
import urllib.request

DEFAULT_PORT = 3433
EXTRANONCE2_SIZE = 4
# Bitcoin pool "difficulty 1" target (nBits 0x1d00ffff).
DIFF1 = 0x00000000FFFF0000000000000000000000000000000000000000000000000000
MAX_TARGET = (1 << 256) - 1
SEQUENCE_NONFINAL = 0xFFFFFFFE
TX_VERSION = 2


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
    def __init__(self, job_id, template, payout_script):
        self.job_id = job_id
        self.height = int(template["height"])
        self.version = int(template["version"])
        self.prevhash_hex = template["previousblockhash"]
        self.prevhash = bytes.fromhex(self.prevhash_hex)[::-1]
        self.ntime = int(template["curtime"])
        self.nbits = int(template["bits"], 16)
        self.block_target = compact_target(self.nbits)
        self.coinbase_value = int(template["coinbasevalue"])
        self.payout_script = payout_script
        commitment = template.get("default_witness_commitment")
        self.witness_script = bytes.fromhex(commitment) if commitment else b""
        self.tx_data = [bytes.fromhex(tx["data"]) for tx in template["transactions"]]
        self.txids = [bytes.fromhex(tx["txid"])[::-1] for tx in template["transactions"]]
        self.prefix = bip34_height(self.height)
        self.created = time.time()

    def coinbase(self, extranonce1: bytes, extranonce2: bytes):
        script_sig = self.prefix + extranonce1 + extranonce2
        outputs = struct.pack("<Q", self.coinbase_value) + ser_varint(len(self.payout_script)) + self.payout_script
        vout_count = 1
        if self.witness_script:
            outputs += struct.pack("<Q", 0) + ser_varint(len(self.witness_script)) + self.witness_script
            vout_count = 2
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
    def __init__(self, rpc: Rpc, payout_address: str, share_difficulty: float, log):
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
        self.shares = []
        self.blocks = []
        self.debug = False

    def log_line(self, text):
        stamp = time.strftime("%Y-%m-%d %H:%M:%S")
        line = f"{stamp} {text}"
        print(line, flush=True)
        if self.log:
            with open(self.log, "a", encoding="utf-8") as handle:
                handle.write(line + "\n")

    def load_payout(self):
        info = self.rpc.call("validateaddress", [self.payout_address])
        if not info.get("isvalid"):
            raise SystemExit(f"payout address is not a valid MarsX address: {info.get('error')}")
        self.payout_script = bytes.fromhex(info["scriptPubKey"])
        self.log_line(f"PAYOUT address={self.payout_address} script={info['scriptPubKey']}")

    def refresh_job(self, reason):
        template = self.rpc.call("getblocktemplate", [{"rules": ["segwit"]}])
        with self.lock:
            self.job_counter += 1
            job = Job(f"{self.job_counter:08x}", template, self.payout_script)
            self.job = job
            self.jobs[job.job_id] = job
            # Keep a few previous jobs so a share in flight is still recognized.
            if len(self.jobs) > 8:
                oldest = sorted(self.jobs)[: len(self.jobs) - 8]
                for key in oldest:
                    self.jobs.pop(key, None)
            sessions = list(self.sessions)
        self.log_line(
            f"TEMPLATE reason={reason} job={job.job_id} height={job.height} "
            f"bits={job.nbits:08x} value={job.coinbase_value} prev={job.prevhash_hex}"
        )
        for session in sessions:
            try:
                session.send_job(job, clean=True)
            except OSError:
                pass
        return job

    def register(self, session):
        with self.lock:
            self.sessions.append(session)
            job = self.job
        return job

    def unregister(self, session):
        with self.lock:
            if session in self.sessions:
                self.sessions.remove(session)

    def submit(self, session, worker, job_id, extranonce2_hex, ntime_hex, nonce_hex, version_hex=None):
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
        record = {
            "worker": worker,
            "job": job_id,
            "nonce": f"{nonce:08x}",
            "hash": display_hash,
            "height": job.height,
            "block": accepted_block,
            "submitblock": block_result,
        }
        with self.lock:
            self.shares.append(record)
            if accepted_block:
                self.blocks.append(record)
        submit_text = "ok" if block_result is None else block_result
        self.log_line(
            f"SHARE accepted worker={worker} job={job_id} height={job.height} "
            f"nonce={nonce:08x} hash={display_hash} block={'yes' if accepted_block else 'no'} "
            f"submit={submit_text}"
        )
        if accepted_block:
            threading.Thread(target=self.refresh_job, args=("block-accepted",), daemon=True).start()
        return True


class Session:
    def __init__(self, bridge: Bridge, conn: socket.socket, address):
        self.bridge = bridge
        self.conn = conn
        self.address = address
        self.extranonce1 = os.urandom(4)
        self.worker = None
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
            self.worker = str(params[0]) if params else "unknown"
            self.authorized = True
            self.send({"id": mid, "result": True, "error": None})
            self.bridge.log_line(f"AUTHORIZE worker={self.worker} peer={self.address[0]}:{self.address[1]}")
            self.send({
                "id": None,
                "method": "mining.set_difficulty",
                "params": [self.bridge.share_difficulty],
            })
            job = self.bridge.register(self)
            if job is not None:
                self.send_job(job, clean=True)
            return
        if method == "mining.submit":
            if len(params) < 5:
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
    port = int(cfg.get("stratum_port", DEFAULT_PORT))
    rpc_port = int(cfg["rpc_port"])
    url = f"http://{cfg.get('rpc_host', '127.0.0.1')}:{rpc_port}/"
    rpc = Rpc(url, cfg["rpc_user"], cfg["rpc_password"])
    log_path = cfg.get("log")
    bridge = Bridge(rpc, cfg["payout_address"], float(cfg["share_difficulty"]), log_path)
    bridge.debug = bool(cfg.get("debug", False))
    bridge.load_payout()
    bridge.refresh_job("startup")
    server = Server((cfg.get("stratum_bind", "0.0.0.0"), port), bridge)
    refresher = threading.Thread(target=_refresh_loop, args=(bridge, float(cfg.get("refresh_seconds", 30))), daemon=True)
    refresher.start()
    bind = cfg.get("stratum_bind", "0.0.0.0")
    bridge.log_line(
        f"LISTEN stratum={bind}:{port} difficulty={bridge.share_difficulty} "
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
