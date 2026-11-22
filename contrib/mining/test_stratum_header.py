#!/usr/bin/env python3
"""Header reconstruction for the stratum bridge.

Bitcoin block 125552 is rebuilt from the mining.notify field order an
Antminer S9 (cgminer) actually hashes. A synthetic regtest job then checks
coinbase splitting, a merkle branch, share acceptance, and submitblock.
"""

import importlib.util
import struct
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("marsx_stratum", ROOT / "marsx-stratum.py")
bridge_mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bridge_mod)

# Bitcoin mainnet block 125552. Display hash is the usual one from the wiki.
BLOCK_125552_HASH = "00000000000000001e8d6829a8a21adc5d38d0a473b144b6765798e61f98bd1d"
PREV_DISPLAY = "00000000000008a3a41b85b8b29ad444def299fee21793cd8b9e567eab02cd81"
MERKLE_DISPLAY = "2b12fcf1b09288fcaff797d71e950e71ae42b91e8bdb2304758dfcffc2b620e3"
BLOCK_125552_TIME = 1305998791
BLOCK_125552_BITS = 0x1A44B9F2
BLOCK_125552_NONCE = 2504433986


def block_125552_header():
    return (
        struct.pack("<I", 1)
        + bytes.fromhex(PREV_DISPLAY)[::-1]
        + bytes.fromhex(MERKLE_DISPLAY)[::-1]
        + struct.pack("<III", BLOCK_125552_TIME, BLOCK_125552_BITS, BLOCK_125552_NONCE)
    )


def test_block_125552_stratum_fields():
    header = block_125552_header()
    digest = bridge_mod.dsha256(header)
    assert digest[::-1].hex() == BLOCK_125552_HASH
    assert bridge_mod.hash_to_int(digest) <= bridge_mod.compact_target(BLOCK_125552_BITS)

    # The bug: flip32 of the display hash is not the internal prevhash.
    display = bytes.fromhex(PREV_DISPLAY)
    internal = display[::-1]
    assert header[4:36] == internal
    assert bridge_mod.flip32(display) != internal

    # The fix: eight display words reversed, then the miner's per-word swap.
    notified = bridge_mod.stratum_prevhash(PREV_DISPLAY)
    assert bridge_mod.flip32(bytes.fromhex(notified)) == internal

    version, prev, merkle, ntime, nbits, nonce = struct.unpack("<I32s32sIII", header)
    rebuilt = (
        struct.pack("<I", version)
        + bridge_mod.flip32(bytes.fromhex(notified))
        + merkle
        + struct.pack("<III", ntime, nbits, nonce)
    )
    assert rebuilt == header
    # Notify carries those integers as big-endian hex, which is what mining.submit echoes.
    assert f"{version:08x}" == "00000001"
    assert f"{ntime:08x}" == "4dd7f5c7"
    assert f"{nbits:08x}" == "1a44b9f2"
    assert f"{nonce:08x}" == "9546a142"


def test_difficulty_one_target():
    assert bridge_mod.compact_target(0x1D00FFFF) == bridge_mod.DIFF1
    # Regtest 0x207fffff is far easier than share difficulty 16384.
    assert bridge_mod.compact_target(0x207FFFFF) > bridge_mod.target_for_difficulty(16384)


class FakeRpc:
    def __init__(self):
        self.calls = []

    def call(self, method, params):
        self.calls.append((method, params))
        return None


class FakeSession:
    def __init__(self, extranonce1, mask=0):
        self.extranonce1 = extranonce1
        self.version_mask = mask


def make_job(bits="207fffff", txids=None, commitment=None):
    template = {
        "height": 1,
        "version": 0x20000000,
        "previousblockhash": PREV_DISPLAY,
        "curtime": 1795284361,
        "bits": bits,
        "coinbasevalue": 174985000,
        "transactions": [{"data": "00", "txid": txid} for txid in (txids or [])],
    }
    if commitment:
        template["default_witness_commitment"] = commitment
    return bridge_mod.Job("00000001", template, bytes.fromhex("0014" + "11" * 20))


def test_coinbase_split_and_merkle_branch():
    job = make_job(txids=["ab" * 32], commitment="6a24aa21a9ed" + "22" * 32)
    en1 = bytes.fromhex("66872082")
    en2 = bytes.fromhex("01000000")
    raw, witness, txid = job.coinbase(en1, en2)
    coinb1, coinb2 = job.coinb1_coinb2(en1)
    assert coinb1 + en1 + en2 + coinb2 == raw
    assert witness != raw
    root = txid
    for sibling in job.merkle_branch():
        root = bridge_mod.dsha256(root + sibling)
    assert root == job.merkle_root(txid)
    assert bridge_mod.flip32(bytes.fromhex(bridge_mod.stratum_prevhash(job.prevhash_hex))) == job.prevhash


def test_share_accepted_and_block_submitted():
    rpc = FakeRpc()
    # 1e-12 is easier than regtest nBits 0x207fffff, so a block solution is a share.
    bridge = bridge_mod.Bridge(rpc, "rmarsx1qqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqq", 1e-12, None)
    bridge.debug = True
    bridge.refresh_job = lambda reason: None
    job = make_job(bits="207fffff")
    bridge.jobs[job.job_id] = job
    session = FakeSession(bytes.fromhex("66872082"))
    en2 = "01000000"
    ntime = f"{job.ntime:08x}"
    _raw, _witness, txid = job.coinbase(session.extranonce1, bytes.fromhex(en2))
    merkle = job.merkle_root(txid)
    nonce = None
    for candidate in range(100000):
        header = job.header(merkle, job.ntime, candidate)
        if bridge_mod.hash_to_int(bridge_mod.dsha256(header)) <= job.block_target:
            nonce = candidate
            break
    assert nonce is not None
    with tempfile.TemporaryDirectory() as tmp:
        bridge.log = str(Path(tmp) / "stratum.log")
        ok = bridge.submit(session, "addr.s9a", job.job_id, en2, ntime, f"{nonce:08x}")
        assert ok
        text = Path(bridge.log).read_text()
    assert rpc.calls and rpc.calls[0][0] == "submitblock"
    block_hex = rpc.calls[0][1][0]
    assert block_hex.startswith(job.header(merkle, job.ntime, nonce).hex())
    assert "submit=ok" in text
    assert "block=yes" in text


def test_low_hash_logs_hash_and_target_when_debug():
    bridge = bridge_mod.Bridge(FakeRpc(), "x", 1e18, None)
    bridge.debug = True
    job = make_job(bits="1d00ffff")
    bridge.jobs[job.job_id] = job
    session = FakeSession(bytes.fromhex("66872082"))
    with tempfile.TemporaryDirectory() as tmp:
        bridge.log = str(Path(tmp) / "stratum.log")
        ok = bridge.submit(session, "addr.s9a", job.job_id, "00000001", f"{job.ntime:08x}", "00000000")
        text = Path(bridge.log).read_text()
    assert ok is False
    assert "reason=low-hash" in text
    assert "hash=" in text and "target=" in text and "header=" in text


def test_version_rolling_mask():
    bridge = bridge_mod.Bridge(FakeRpc(), "x", 1e-8, None)
    job = make_job(bits="1d00ffff")
    bridge.jobs[job.job_id] = job
    session = FakeSession(bytes.fromhex("66872082"), mask=0)
    from types import SimpleNamespace
    holder = SimpleNamespace(
        version_mask=0,
        worker="addr.s9a",
        address=("127.0.0.1", 1),
        bridge=bridge,
    )
    result = bridge_mod.Session._configure(
        holder,
        [["version-rolling", "subscribe-extranonce"], {"version-rolling.mask": "ffffffff"}],
    )
    assert result["version-rolling"] is True
    assert result["version-rolling.mask"] == "1fffe000"
    assert result["subscribe-extranonce"] is False
    assert holder.version_mask == 0x1FFFE000

    session.version_mask = holder.version_mask
    rolled = job.version | 0x00002000
    # Easy share target, hard block target: accepted, not submitted.
    bridge.share_target = bridge_mod.MAX_TARGET
    ok = bridge.submit(
        session, "addr.s9a", job.job_id, "00000001", f"{job.ntime:08x}", "00000001", f"{rolled:08x}"
    )
    assert ok
    outside = job.version | 0x00000001  # bit 0 is not in the mask
    ok = bridge.submit(
        session, "addr.s9a", job.job_id, "00000001", f"{job.ntime:08x}", "00000001", f"{outside:08x}"
    )
    assert ok is False


def main():
    test_block_125552_stratum_fields()
    test_difficulty_one_target()
    test_coinbase_split_and_merkle_branch()
    test_share_accepted_and_block_submitted()
    test_low_hash_logs_hash_and_target_when_debug()
    test_version_rolling_mask()
    print("ok")


if __name__ == "__main__":
    main()
