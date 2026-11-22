#!/usr/bin/env python3
"""One simulated stratum v1 worker. Used to stand in for an Antminer S9.

Connects, subscribes, authorizes, waits for a job, then submits the first nonce
that meets the pool share target. The pool, not this client, decides whether
the share is also a block.
"""

import argparse
import hashlib
import json
import socket
import struct
import sys

DIFF1 = 0x00000000FFFF0000000000000000000000000000000000000000000000000000
MAX_TARGET = (1 << 256) - 1


def dsha256(data: bytes) -> bytes:
    return hashlib.sha256(hashlib.sha256(data).digest()).digest()


def target_for_difficulty(difficulty: float) -> int:
    scaled = int(DIFF1 / difficulty)
    if scaled < 1:
        return 1
    if scaled > MAX_TARGET:
        return MAX_TARGET
    return scaled


def compact_target(nbits: int) -> int:
    exponent = nbits >> 24
    mantissa = nbits & 0xFFFFFF
    if exponent <= 3:
        return mantissa >> (8 * (3 - exponent))
    return mantissa << (8 * (exponent - 3))


def merkle_root(coinbase_txid: bytes, branch):
    root = coinbase_txid
    for sibling in branch:
        root = dsha256(root + sibling)
    return root


def flip32(data: bytes) -> bytes:
    """Undo the per-word swap cgminer applies to the mining.notify prevhash."""
    return b"".join(data[i:i + 4][::-1] for i in range(0, len(data), 4))


class Client:
    def __init__(self, host, port, worker, password):
        self.worker = worker
        self.password = password
        self.sock = socket.create_connection((host, port), timeout=30)
        self.buf = b""
        self.extranonce1 = b""
        self.extranonce2_size = 4
        self.difficulty = None
        self.job = None
        self._next = 1

    def send(self, method, params):
        msg = {"id": self._next, "method": method, "params": params}
        self._next += 1
        self.sock.sendall((json.dumps(msg) + "\n").encode())

    def read_message(self):
        while b"\n" not in self.buf:
            chunk = self.sock.recv(4096)
            if not chunk:
                raise ConnectionError("stratum closed")
            self.buf += chunk
        line, self.buf = self.buf.split(b"\n", 1)
        return json.loads(line.decode())

    def run(self, max_nonces, shares_needed):
        self.send("mining.subscribe", ["marsx-stratum-worker/1.0"])
        self.send("mining.authorize", [self.worker, self.password])
        got = 0
        while got < shares_needed:
            msg = self.read_message()
            if msg.get("method") == "mining.set_difficulty":
                self.difficulty = float(msg["params"][0])
                print(f"DIFFICULTY worker={self.worker} difficulty={self.difficulty}", flush=True)
                continue
            if msg.get("method") == "mining.notify":
                self.job = msg["params"]
                print(
                    f"JOB worker={self.worker} job={self.job[0]} prev={self.job[1]} "
                    f"version={self.job[5]} nbits={self.job[6]} ntime={self.job[7]}",
                    flush=True,
                )
                self.search(max_nonces)
                continue
            if msg.get("id") == 1:
                result = msg.get("result") or []
                self.extranonce1 = bytes.fromhex(result[1])
                self.extranonce2_size = int(result[2])
                print(f"SUBSCRIBE worker={self.worker} extranonce1={self.extranonce1.hex()}", flush=True)
            elif msg.get("id") == 2 and msg.get("result") is True:
                print(f"AUTHORIZE worker={self.worker}", flush=True)
            elif msg.get("result") is True and self.job is not None:
                got += 1
                print(f"SHARE accepted worker={self.worker} count={got}", flush=True)
                self.job = None
            elif msg.get("result") is False and self.job is not None:
                print(f"SHARE rejected worker={self.worker} error={msg.get('error')}", flush=True)
                self.job = None
        return 0

    def search(self, max_nonces):
        if self.difficulty is None or self.job is None:
            return False
        job_id, prevhash, coinb1, coinb2, branch, version, nbits, ntime, _clean = self.job
        # Submit a header that satisfies both the pool share target and the
        # block nBits. On regtest the block target is the tighter one, and it
        # is still loose enough for a short CPU search. On mainnet the share
        # target is the tighter one.
        target = min(target_for_difficulty(self.difficulty), compact_target(int(nbits, 16)))
        extranonce2 = (1).to_bytes(self.extranonce2_size, "big")
        coinbase = bytes.fromhex(coinb1) + self.extranonce1 + extranonce2 + bytes.fromhex(coinb2)
        root = merkle_root(dsha256(coinbase), [bytes.fromhex(part) for part in branch])
        # Notify prevhash is eight display words reversed. flip32 of that is
        # the internal prevhash that goes in the hashed header.
        prev = flip32(bytes.fromhex(prevhash))
        version_i = int(version, 16)
        nbits_i = int(nbits, 16)
        ntime_i = int(ntime, 16)
        for nonce in range(max_nonces):
            header = (
                struct.pack("<I", version_i)
                + prev
                + root
                + struct.pack("<III", ntime_i, nbits_i, nonce)
            )
            if int.from_bytes(dsha256(header), "little") <= target:
                self.send("mining.submit", [
                    self.worker,
                    job_id,
                    extranonce2.hex(),
                    f"{ntime_i:08x}",
                    f"{nonce:08x}",
                ])
                print(f"SUBMIT worker={self.worker} job={job_id} nonce={nonce:08x}", flush=True)
                return False
        print(f"NO-SHARE worker={self.worker} tried={max_nonces}", flush=True)
        return False


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=3433)
    parser.add_argument("--worker", required=True)
    parser.add_argument("--password", default="x")
    parser.add_argument("--max-nonces", type=int, default=100000)
    parser.add_argument("--shares", type=int, default=1, help="accepted shares to collect before exiting")
    args = parser.parse_args()
    client = Client(args.host, args.port, args.worker, args.password)
    client.sock.settimeout(60)
    try:
        code = client.run(args.max_nonces, args.shares)
    except socket.timeout:
        print(f"TIMEOUT worker={args.worker}", flush=True)
        code = 1
    print(f"DONE worker={args.worker} code={code}", flush=True)
    return code


if __name__ == "__main__":
    sys.exit(main())
