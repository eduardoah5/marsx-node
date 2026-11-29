#!/usr/bin/env python3
"""Password gate and PPLNS coinbase split for the stratum bridge.

Header byte order stays in test_stratum_header.py. This file checks that a
configured miner password accepts and rejects authorize, that submits before
a successful authorize are ignored, and that coinbase outputs match the
share window (proportions, fee, dust, cap, solo).
"""

import hashlib
import importlib.util
import json
import struct
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("marsx_stratum", ROOT / "marsx-stratum.py")
bridge_mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bridge_mod)

SECRET = "s3cret-pool-pass"
PREV_DISPLAY = "00000000000008a3a41b85b8b29ad444def299fee21793cd8b9e567eab02cd81"
COMMITMENT = "6a24aa21a9ed" + "22" * 32


class FakeConn:
    def __init__(self):
        self.sent = []

    def sendall(self, data):
        self.sent.append(data)


class ScriptRpc:
    def __init__(self, valid=None, template=None):
        self.valid = set(valid or [])
        self.template = template
        self.calls = []

    def call(self, method, params):
        self.calls.append((method, params))
        if method == "validateaddress":
            addr = params[0]
            if addr not in self.valid:
                return {"isvalid": False}
            script = bytes([0x00, 0x14]) + hashlib.sha256(addr.encode()).digest()[:20]
            return {"isvalid": True, "scriptPubKey": script.hex()}
        if method == "getblocktemplate":
            if self.template is None:
                raise RuntimeError("no template")
            return self.template
        if method == "submitblock":
            return None
        return None


class ShareSession:
    def __init__(self, address, authorized=True):
        self.extranonce1 = bytes.fromhex("66872082")
        self.version_mask = 0
        self.authorized = authorized
        self.payout_address = address
        self.worker = address


def messages(conn):
    out = []
    for blob in conn.sent:
        for line in blob.decode().splitlines():
            if line:
                out.append(json.loads(line))
    return out


def read_varint(buf, index):
    marker = buf[index]
    if marker < 0xFD:
        return marker, index + 1
    if marker == 0xFD:
        return struct.unpack_from("<H", buf, index + 1)[0], index + 3
    if marker == 0xFE:
        return struct.unpack_from("<I", buf, index + 1)[0], index + 5
    return struct.unpack_from("<Q", buf, index + 1)[0], index + 9


def parse_outputs(raw):
    index = 4
    vin_count, index = read_varint(raw, index)
    assert vin_count == 1
    index += 32 + 4
    script_len, index = read_varint(raw, index)
    index += script_len + 4
    vout_count, index = read_varint(raw, index)
    outputs = []
    for _ in range(vout_count):
        amount = struct.unpack_from("<Q", raw, index)[0]
        index += 8
        length, index = read_varint(raw, index)
        script = raw[index:index + length]
        index += length
        outputs.append((amount, script))
    assert index + 4 == len(raw)
    return outputs


def template(value=100000, bits="1d00ffff", commitment=COMMITMENT):
    payload = {
        "height": 2,
        "version": 0x20000000,
        "previousblockhash": PREV_DISPLAY,
        "curtime": 1795284361,
        "bits": bits,
        "coinbasevalue": value,
        "transactions": [],
    }
    if commitment:
        payload["default_witness_commitment"] = commitment
    return payload


def make_job(payouts, value=100000, bits="207fffff", commitment=COMMITMENT):
    return bridge_mod.Job("00000001", template(value, bits, commitment), payouts)


def attach_log(bridge):
    directory = tempfile.TemporaryDirectory()
    bridge.log = str(Path(directory.name) / "stratum.log")
    return directory


def log_text(bridge):
    path = Path(bridge.log)
    if not path.exists():
        return ""
    return path.read_text()


def plan(value, credits, fee=0, minimum=1, cap=64, solo=False, operator="op"):
    return bridge_mod.plan_payouts(value, credits, operator, fee, minimum, cap, solo=solo)


def amounts(rows):
    return [(row.address, row.amount) for row in rows]


def test_open_authorize_accepts_any_password():
    bridge = bridge_mod.Bridge(ScriptRpc(), "op", 1, None)
    directory = attach_log(bridge)
    conn = FakeConn()
    session = bridge_mod.Session(bridge, conn, ("127.0.0.1", 4000))
    session.on_message({"id": 2, "method": "mining.authorize", "params": ["not-an-address.s9a", "x"]})
    assert session.authorized is True
    assert session.payout_address is None
    assert messages(conn)[0]["result"] is True
    assert bridge.rpc.calls == []
    session.on_message({"id": 3, "method": "mining.authorize", "params": ["other"]})
    assert session.authorized is True
    text = log_text(bridge)
    assert "AUTHORIZE rejected" not in text
    directory.cleanup()


def test_password_accept_and_reject():
    bridge = bridge_mod.Bridge(ScriptRpc(), "op", 1, None, miner_password=SECRET)
    directory = attach_log(bridge)
    conn = FakeConn()
    session = bridge_mod.Session(bridge, conn, ("10.0.0.8", 4001))

    session.on_message({"id": 2, "method": "mining.authorize", "params": ["s9a", "wrong-pass"]})
    assert session.authorized is False
    assert messages(conn)[0]["result"] is False
    assert messages(conn)[0]["error"][0] == 24

    session.on_message({"id": 3, "method": "mining.authorize", "params": ["s9a", SECRET + " "]})
    assert session.authorized is False

    session.on_message({"id": 4, "method": "mining.authorize", "params": ["s9a", SECRET]})
    assert session.authorized is True
    assert session.worker == "s9a"
    assert messages(conn)[2]["result"] is True

    session.on_message({"id": 5, "method": "mining.authorize", "params": ["s9a", "nope"]})
    assert session.authorized is True
    rejected = [msg for msg in messages(conn) if msg.get("id") == 5]
    assert rejected[-1]["result"] is False

    blob = b"".join(conn.sent)
    text = log_text(bridge)
    assert SECRET.encode() not in blob
    assert SECRET not in text
    assert "reason=password" in text
    assert "AUTHORIZE worker=s9a peer=10.0.0.8:4001" in text
    directory.cleanup()


def test_unauthorized_submit_is_ignored():
    rpc = ScriptRpc(valid=["op", "alice"])
    bridge = bridge_mod.Bridge(
        rpc, "op", 1, None, miner_password=SECRET, payout_mode="pplns", min_payout_satoshis=1
    )
    directory = attach_log(bridge)
    bridge.load_payout()
    bridge.script_for_address("alice")
    job = make_job(bridge.payout_script, bits="207fffff")
    bridge.job = job
    bridge.jobs[job.job_id] = job
    bridge.share_target = bridge_mod.MAX_TARGET
    scheduled = []
    bridge._schedule_refresh = lambda reason: scheduled.append(reason)

    conn = FakeConn()
    session = bridge_mod.Session(bridge, conn, ("10.0.0.9", 4002))
    session.on_message({
        "id": 7,
        "method": "mining.submit",
        "params": ["alice.rig", job.job_id, "01000000", f"{job.ntime:08x}", "00000000"],
    })
    assert session.authorized is False
    assert bridge.shares == []
    assert bridge.window.credits() == {}
    assert scheduled == []
    assert not any(call[0] == "submitblock" for call in rpc.calls)
    assert messages(conn)[0]["result"] is False
    assert messages(conn)[0]["error"][0] == 24

    session.on_message({"id": 2, "method": "mining.authorize", "params": ["alice.rig", "nope"]})
    session.on_message({
        "id": 8,
        "method": "mining.submit",
        "params": ["alice.rig", job.job_id, "01000000", f"{job.ntime:08x}", "00000000"],
    })
    assert bridge.shares == []
    assert bridge.window.credits() == {}
    text = log_text(bridge)
    blob = b"".join(conn.sent)
    assert SECRET.encode() not in blob
    assert SECRET not in text
    assert "reason=unauthorized" in text
    direct = ShareSession("alice", authorized=False)
    assert bridge.submit(direct, "alice.rig", job.job_id, "01000000", f"{job.ntime:08x}", "00000001") is False
    assert bridge.shares == []
    directory.cleanup()


def test_pplns_authorize_checks_address_not_password_log():
    rpc = ScriptRpc(valid=["alice"])
    bridge = bridge_mod.Bridge(
        rpc, "op", 1, None, miner_password=SECRET, payout_mode="pplns", min_payout_satoshis=1
    )
    # Operator script is not required for the authorize check. Keep load_payout
    # from calling the node for "op", which this rpc would reject.
    bridge.payout_script = b"\x00\x14" + b"\x01" * 20
    bridge.scripts["op"] = bridge.payout_script
    directory = attach_log(bridge)
    conn = FakeConn()
    session = bridge_mod.Session(bridge, conn, ("10.0.0.4", 9))
    session.on_message({"id": 2, "method": "mining.authorize", "params": ["not-valid.rig", SECRET]})
    assert session.authorized is False
    assert messages(conn)[0]["result"] is False
    assert any(call[0] == "validateaddress" and call[1][0] == "not-valid" for call in rpc.calls)

    session.on_message({"id": 3, "method": "mining.authorize", "params": ["alice.rig", SECRET]})
    assert session.authorized is True
    assert session.payout_address == "alice"
    assert session.worker == "alice.rig"
    assert any(call[0] == "validateaddress" and call[1][0] == "alice" for call in rpc.calls)
    text = log_text(bridge)
    assert SECRET not in text
    assert "reason=address" in text
    assert "address=alice" in text
    directory.cleanup()


def test_example_config_defaults_and_bad_values():
    cfg = json.loads((ROOT / "marsx-stratum.conf.example").read_text())
    settings = bridge_mod.read_bridge_settings(cfg)
    assert cfg["stratum_port"] == 3433
    assert cfg["miner_password"] == ""
    assert settings["miner_password"] is None
    assert settings["payout_mode"] == "solo"
    assert settings["operator_fee_percent"] == 0
    assert settings["payout_window"] == 4096
    assert settings["max_coinbase_outputs"] == 64
    assert settings["min_payout_satoshis"] == 1000
    assert SECRET not in json.dumps(cfg)

    def rejected(overrides, hidden=None):
        try:
            bridge_mod.read_bridge_settings(overrides)
        except ValueError as exc:
            if hidden is not None:
                assert hidden not in str(exc)
            return
        raise AssertionError(overrides)

    rejected({"payout_mode": "prop"})
    rejected({"operator_fee_percent": 101})
    rejected({"operator_fee_percent": -1})
    rejected({"operator_fee_percent": True})
    rejected({"payout_window": 0})
    rejected({"payout_window": bridge_mod.MAX_PAYOUT_WINDOW + 1})
    rejected({"max_coinbase_outputs": 0})
    rejected({"max_coinbase_outputs": bridge_mod.HARD_MAX_COINBASE_OUTPUTS + 1})
    rejected({"min_payout_satoshis": -1})
    rejected({"miner_password": 123456}, hidden="123456")


def test_fee_math():
    assert bridge_mod.operator_fee_sats(1_000_000, 0.1) == 1000
    assert bridge_mod.operator_fee_sats(100000, 10) == 10000
    assert bridge_mod.operator_fee_sats(100000, 0) == 0
    assert bridge_mod.operator_fee_sats(100000, 100) == 100000
    assert bridge_mod.operator_fee_sats(101, 1) == 1


def test_proportional_fee_dust_cap_and_solo():
    assert amounts(plan(100000, {"a": 1, "b": 3})) == [("a", 25000), ("b", 75000)]
    assert amounts(plan(100, {"a": 1, "b": 1, "c": 1})) == [("a", 34), ("b", 33), ("c", 33)]
    assert amounts(plan(100000, {"a": 1, "b": 1}, fee=10)) == [("op", 10000), ("a", 45000), ("b", 45000)]
    assert amounts(plan(101, {"m": 1}, fee=1)) == [("op", 1), ("m", 100)]
    assert amounts(plan(100000, {"op": 1, "other": 1}, fee=10)) == [("op", 55000), ("other", 45000)]
    assert amounts(plan(100000, {"a": 5}, fee=100)) == [("op", 100000)]
    assert amounts(plan(100000, {"a": 5}, solo=True)) == [("op", 100000)]
    assert amounts(plan(100000, {}, fee=0)) == [("op", 100000)]

    # 99:1 of 10000 is 9900 and 100. 100 is below the dust floor and folds into the larger miner.
    assert amounts(plan(10000, {"big": 99, "tiny": 1}, minimum=1000)) == [("big", 10000)]
    # Same split after a 10% fee. Dust then folds into the operator output.
    assert amounts(plan(10000, {"big": 99, "tiny": 1}, fee=10, minimum=1000)) == [("op", 1090), ("big", 8910)]
    # A 1-sat fee is below the dust floor and is still paid. The miner share is not.
    assert amounts(plan(101, {"m": 1}, fee=1, minimum=1000)) == [("op", 101)]

    # Five equal miners, three output slots, no fee. The later addresses are the ones dropped.
    assert amounts(plan(10000, {"a": 1, "b": 1, "c": 1, "d": 1, "e": 1}, cap=3)) == [
        ("a", 6000),
        ("b", 2000),
        ("c", 2000),
    ]
    # The fee occupies one of the two slots, so only the first miner is paid separately.
    assert amounts(plan(100000, {"a": 1, "b": 1, "c": 1}, fee=10, cap=2)) == [("op", 70000), ("a", 30000)]


def test_split_invariants():
    for count in range(1, 12):
        credits = {f"m{index:02d}": (index * 3 + 1) for index in range(count)}
        for fee in (0, 0.5, 1, 10, 100):
            for cap in (1, 2, 4, 64):
                for minimum in (1, 1000, 50_000):
                    value = 174_985_000
                    rows = plan(value, credits, fee=fee, minimum=minimum, cap=cap)
                    assert sum(row.amount for row in rows) == value
                    assert 1 <= len(rows) <= cap
                    assert len({row.address for row in rows}) == len(rows)
                    for row in rows:
                        assert row.amount > 0
                        if row.address != "op":
                            assert row.amount >= max(minimum, 1)


def test_window_drops_oldest_shares():
    window = bridge_mod.ShareWindow(2)
    window.add("a", 1)
    window.add("b", 1)
    window.add("a", 3)
    assert window.credits() == {"b": 1, "a": 3}
    assert amounts(plan(10000, window.credits())) == [("a", 7500), ("b", 2500)]
    assert bridge_mod.share_weight(16384) == 16384 * bridge_mod.WEIGHT_SCALE
    assert bridge_mod.share_weight(1) * 3 == bridge_mod.share_weight(3)


def test_coinbase_outputs_sum_and_keep_witness():
    script_a = bytes.fromhex("0014" + "11" * 20)
    script_b = bytes.fromhex("0014" + "22" * 20)
    value = 100000
    job = make_job([(script_a, 25000), (script_b, 75000)], value=value)
    en1 = bytes.fromhex("66872082")
    en2 = bytes.fromhex("01000000")
    raw, witness, txid = job.coinbase(en1, en2)
    coinb1, coinb2 = job.coinb1_coinb2(en1)
    assert coinb1 + en1 + en2 + coinb2 == raw
    outputs = parse_outputs(raw)
    assert outputs[:-1] == [(25000, script_a), (75000, script_b)]
    assert outputs[-1] == (0, bytes.fromhex(COMMITMENT))
    assert sum(amount for amount, _script in outputs) == value
    assert witness != raw
    assert txid == bridge_mod.dsha256(raw)
    assert script_a in witness and script_b in witness
    try:
        make_job([(script_a, 1)], value=value)
    except ValueError as exc:
        assert "sum" in str(exc)
    else:
        raise AssertionError("bad sum was accepted")


def test_refresh_bakes_split_and_solo_ignores_window():
    value = 100000
    rpc = ScriptRpc(valid=["op", "alice", "bob"], template=template(value))
    bridge = bridge_mod.Bridge(
        rpc,
        "op",
        1,
        None,
        payout_mode="pplns",
        operator_fee_percent=10,
        min_payout_satoshis=1,
        payout_window=10,
        max_coinbase_outputs=8,
    )
    directory = attach_log(bridge)
    bridge.load_payout()
    bridge.script_for_address("alice")
    bridge.script_for_address("bob")
    bridge.window.add("alice", bridge_mod.share_weight(1))
    bridge.window.add("bob", bridge_mod.share_weight(3))
    job = bridge.refresh_job("test")
    assert job.paid_addresses == ("op", "alice", "bob")
    assert [amount for _script, amount in job.payouts] == [10000, 22500, 67500]
    raw, _witness, _txid = job.coinbase(b"\x01\x02\x03\x04", b"\x00\x00\x00\x01")
    outputs = parse_outputs(raw)
    assert [amount for amount, _script in outputs[:-1]] == [10000, 22500, 67500]
    assert outputs[-1][0] == 0
    assert sum(amount for amount, _script in outputs) == value

    solo = bridge_mod.Bridge(rpc, "op", 1, None, payout_mode="solo")
    solo.payout_script = bridge.payout_script
    solo.scripts["op"] = bridge.payout_script
    solo.window.add("alice", 100)
    solo_job = solo.refresh_job("solo")
    assert solo_job.paid_addresses == ("op",)
    assert [amount for _script, amount in solo_job.payouts] == [value]
    directory.cleanup()


def test_missing_script_falls_back_to_operator():
    value = 50000
    rpc = ScriptRpc(valid=["op"], template=template(value, commitment=None))
    bridge = bridge_mod.Bridge(rpc, "op", 1, None, payout_mode="pplns", min_payout_satoshis=1)
    directory = attach_log(bridge)
    bridge.load_payout()
    bridge.window.add("alice", 10)
    job = bridge.refresh_job("missing")
    assert job.paid_addresses == ("op",)
    assert job.payouts == ((bridge.payout_script, value),)
    assert "missing-script" in log_text(bridge)
    assert "alice" in log_text(bridge)
    directory.cleanup()


def test_accepted_shares_credit_window_and_refresh_on_set_change():
    value = 100000
    rpc = ScriptRpc(valid=["op", "alice", "bob"], template=template(value, bits="01000001"))
    bridge = bridge_mod.Bridge(
        rpc, "op", 1, None, payout_mode="pplns", min_payout_satoshis=1, payout_window=8
    )
    bridge.load_payout()
    bridge.script_for_address("alice")
    bridge.script_for_address("bob")
    job = bridge.refresh_job("startup")
    assert job.paid_addresses == ("op",)
    scheduled = []
    bridge._schedule_refresh = lambda reason: scheduled.append(reason)
    bridge.share_target = bridge_mod.MAX_TARGET

    def submit(address, nonce, difficulty):
        bridge.share_difficulty = difficulty
        session = ShareSession(address)
        assert bridge.submit(
            session, address + ".rig", job.job_id, "01000000", f"{job.ntime:08x}", f"{nonce:08x}"
        )

    submit("alice", 1, 1)
    submit("alice", 2, 1)
    assert scheduled == ["payout-set"]
    assert bridge.window.credits()["alice"] == bridge_mod.share_weight(1) * 2
    submit("bob", 3, 3)
    assert scheduled == ["payout-set", "payout-set"]
    submit("bob", 4, 3)
    assert scheduled == ["payout-set", "payout-set"]
    assert bridge.shares[-1]["address"] == "bob"
    rows = plan(value, bridge.window.credits(), minimum=1)
    # alice weight 2, bob weight 6.
    assert amounts(rows) == [("alice", 25000), ("bob", 75000)]
    # The submit's worker name cannot move the share onto a different address.
    assert bridge.submit(ShareSession("alice"), "bob.rig", job.job_id, "01000000", f"{job.ntime:08x}", "00000005")
    assert bridge.shares[-1]["address"] == "alice"
    assert "bob.rig" not in bridge.window.credits()
    assert set(bridge.window.credits()) == {"alice", "bob"}
    low = bridge_mod.Bridge(rpc, "op", 1e18, None, payout_mode="pplns", min_payout_satoshis=1)
    low.scripts["alice"] = bridge.scripts["alice"]
    low.payout_script = bridge.payout_script
    low.job = job
    low.jobs[job.job_id] = job
    low.share_target = 1
    assert low.submit(ShareSession("alice"), "alice.rig", job.job_id, "01000000", f"{job.ntime:08x}", "00000000") is False
    assert low.window.credits() == {}


def test_block_hex_uses_split_coinbase():
    script_a = bytes.fromhex("0014" + "11" * 20)
    script_b = bytes.fromhex("0014" + "22" * 20)
    job = make_job([(script_a, 40000), (script_b, 60000)], value=100000, bits="207fffff")
    rpc = ScriptRpc()
    bridge = bridge_mod.Bridge(rpc, "op", 1e-12, None)
    bridge.refresh_job = lambda reason: None
    bridge.jobs[job.job_id] = job
    bridge.job = job
    session = ShareSession("alice")
    en2 = "01000000"
    _raw, witness, txid = job.coinbase(session.extranonce1, bytes.fromhex(en2))
    merkle = job.merkle_root(txid)
    nonce = None
    for candidate in range(100000):
        header = job.header(merkle, job.ntime, candidate)
        if bridge_mod.hash_to_int(bridge_mod.dsha256(header)) <= job.block_target:
            nonce = candidate
            break
    assert nonce is not None
    directory = attach_log(bridge)
    assert bridge.submit(session, "alice.s9a", job.job_id, en2, f"{job.ntime:08x}", f"{nonce:08x}")
    block_hex = rpc.calls[0][1][0]
    assert witness.hex() in block_hex
    assert script_a.hex() in block_hex
    assert script_b.hex() in block_hex
    assert "block=yes" in log_text(bridge)
    directory.cleanup()


def main():
    test_open_authorize_accepts_any_password()
    test_password_accept_and_reject()
    test_unauthorized_submit_is_ignored()
    test_pplns_authorize_checks_address_not_password_log()
    test_example_config_defaults_and_bad_values()
    test_fee_math()
    test_proportional_fee_dust_cap_and_solo()
    test_split_invariants()
    test_window_drops_oldest_shares()
    test_coinbase_outputs_sum_and_keep_witness()
    test_refresh_bakes_split_and_solo_ignores_window()
    test_missing_script_falls_back_to_operator()
    test_accepted_shares_credit_window_and_refresh_on_set_change()
    test_block_hex_uses_split_coinbase()
    print("ok")


if __name__ == "__main__":
    main()
