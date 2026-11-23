#!/usr/bin/env python3
# Copyright (c) 2026 The MarsX developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Simulate MarsX difficulty: clamped per-block, absolute ASERT, and capped ASERT.

Absolute ASERT (the merged rule) keeps an ideal schedule from height 1. A
long stall is stored as backlog and paid back as easy blocks. Capped ASERT
credits at most one half-life of solvetime per block and forgets the rest,
so a stall delays issuance instead of being caught up.

Run from anywhere:

    python3 contrib/marsx/daa-sim.py
"""

import math
import random
import statistics

SPACING = 925
HALF_LIFE = 86400
# Re-anchor this often so honest spacing stays on the absolute schedule.
# The stall cap is applied to each interval inside the window.
WINDOW = 144
FUTURE_LIMIT = 2 * 60 * 60
ANCHOR_BITS = 0x1A059070
PLANNED_PER_DAY = 86400 / SPACING


def cdiv(num, den):
    """C++ toward-zero division."""
    if num < 0:
        return -((-num) // den)
    return num // den


def compact_target(bits):
    exp = bits >> 24
    mant = bits & 0xFFFFFF
    if exp <= 3:
        return mant >> (8 * (3 - exp))
    return mant << (8 * (exp - 3))


ANCHOR = compact_target(ANCHOR_BITS)
# Mainnet powLimit, compact 0x1d00ffff.
POW_LIMIT = 0xFFFF << 208


def asert_target(anchor, time_diff, height_diff, spacing=SPACING, half_life=HALF_LIFE):
    """Integer ASERT from the anchor block's own time and height.

    next = anchor * 2^((time_diff - spacing * height_diff) / half_life)
    """
    exponent = cdiv((time_diff - spacing * height_diff) * 65536, half_life)
    # Python >> on a negative int is an arithmetic shift, same as C++20.
    shifts = exponent >> 16
    frac = exponent & 0xFFFF
    assert exponent == shifts * 65536 + frac
    factor = 65536 + (
        (
            195766423245049 * frac
            + 971821376 * frac * frac
            + 5127 * frac * frac * frac
            + (1 << 47)
        )
        >> 48
    )
    next_target = anchor * factor
    shifts -= 16
    if shifts > 0:
        next_target <<= shifts
    elif shifts < 0:
        next_target >>= -shifts
    if next_target <= 0:
        next_target = 1
    if next_target > POW_LIMIT:
        next_target = POW_LIMIT
    return next_target


def old_next(target, dt):
    lo = SPACING // 4
    hi = SPACING * 4
    dt = min(max(dt, lo), hi)
    return target * dt / SPACING


def self_check():
    # On schedule: nothing changes. One half-life behind: exact double.
    assert asert_target(ANCHOR, 0, 0) == ANCHOR
    assert asert_target(ANCHOR, SPACING, 1) == ANCHOR
    assert asert_target(ANCHOR, SPACING + HALF_LIFE, 1) == ANCHOR * 2
    assert asert_target(ANCHOR, SPACING - HALF_LIFE, 1) == ANCHOR // 2
    # One-second gap is a fraction of a percent harder, not 4x.
    hard = asert_target(ANCHOR, 1, 1)
    ratio = ANCHOR / hard
    assert 1.0 < ratio < 1.01, ratio


class CappedChain:
    """Absolute ASERT inside a window, with each solvetime clamped to one half-life.

    Re-anchoring every WINDOW blocks drops forgotten stall time. Honest
    gaps never hit the clamp, so this matches absolute ASERT block for block
    until a stall.
    """

    def __init__(self):
        self.times = []
        self.targets = []

    def add(self, stamp):
        tgt = self.target
        self.times.append(int(stamp))
        self.targets.append(tgt)

    @property
    def target(self):
        n = len(self.times)
        if n == 0:
            return ANCHOR
        parent = n - 1
        anchor = (parent // WINDOW) * WINDOW
        if parent == anchor:
            return self.targets[anchor]
        total = 0
        for i in range(anchor + 1, parent + 1):
            dt = self.times[i] - self.times[i - 1]
            if dt < 1:
                dt = 1
            if dt > HALF_LIFE:
                dt = HALF_LIFE
            total += dt
        return asert_target(self.targets[anchor], total, parent - anchor)


class AsertChain:
    """Absolute ASERT anchored at the first recorded block. The merged rule."""

    def __init__(self):
        self.times = []
        self.anchor_target = ANCHOR

    def add(self, stamp):
        self.times.append(stamp)

    @property
    def target(self):
        if len(self.times) < 1:
            return self.anchor_target
        # Target of the block that will be built on the current tip.
        parent = len(self.times) - 1
        if parent == 0:
            return self.anchor_target
        return asert_target(self.anchor_target, self.times[parent] - self.times[0], parent)


def exp_dt(rng, mean):
    return rng.expovariate(1.0 / mean)


def honest_old(n, seed):
    rng = random.Random(seed)
    target = 1.0
    total = 0.0
    for _ in range(n):
        dt = exp_dt(rng, SPACING / target)
        total += dt
        target = old_next(target, dt)
    return total / n


def honest_chain(n, seed, chain_cls):
    rng = random.Random(seed)
    chain = chain_cls()
    chain.add(0)  # height 1 at t = 0
    real = 0.0
    total = 0.0
    for _ in range(n):
        # Larger target is easier work, so the mean solve time falls.
        mean = SPACING * (ANCHOR / chain.target)
        dt = exp_dt(rng, mean)
        real += dt
        total += dt
        stamp = max(chain.times[-1] + 1, math.ceil(real))
        chain.add(stamp)
    return total / n, chain.target / ANCHOR


def sawtooth_old(cycles=2000):
    """The audit pattern. 'B' stamps one second after the median of the last 11."""
    pattern = ["B", "B", "B", 3700, 3700, 3700, 3700, 3700, "B", 973, "B"]
    ts = [i * SPACING for i in range(11)]
    real = float(ts[-1])
    lag = 4 * 3600
    ts = [t - lag for t in ts]
    target = 1.0
    start = real
    violations = 0
    n = 0
    for _ in range(cycles):
        for step in pattern:
            mtp = sorted(ts[-11:])[5]
            prev = ts[-1]
            stamp = (mtp + 1) if step == "B" else prev + step
            assert stamp > mtp
            real += SPACING / target
            if stamp > real + FUTURE_LIMIT:
                violations += 1
            target = old_next(target, stamp - prev)
            ts.append(stamp)
            n += 1
    elapsed = real - start
    return n, elapsed / 86400, n / (elapsed / 86400), violations, target


def legal_stamp(desired, prev, mtp, real):
    """Project a desired stamp onto the rules, waiting out a future-limit stall.

    Returns (stamp, real_after_wait).
    """
    earliest = max(prev + 1, mtp + 1)
    if desired < earliest:
        desired = earliest
    if desired > real + FUTURE_LIMIT:
        # Cannot publish this stamp yet. Waiting is the attacker's time.
        real = desired - FUTURE_LIMIT
    if earliest > real + FUTURE_LIMIT:
        real = earliest - FUTURE_LIMIT
    latest = real + FUTURE_LIMIT
    stamp = min(max(desired, earliest), latest)
    return stamp, real


def run_attacker(policy, days, hashrate=1.0, seed=1, chain_cls=AsertChain):
    """policy(prev, mtp, real, solve_dt) -> desired stamp."""
    rng = random.Random(seed)
    chain = chain_cls()
    # Eleven blocks already on schedule, so the median rule is live.
    # The anchor is the first of them. Relative targets use ANCHOR as height 1.
    start = 0
    for i in range(11):
        chain.add(start + i * SPACING)
    real = float(chain.times[-1])
    origin = real
    blocks = 0
    while real < origin + days * 86400:
        mean = SPACING * (ANCHOR / chain.target) / hashrate
        solve = exp_dt(rng, mean)
        real += solve
        prev = chain.times[-1]
        mtp = sorted(chain.times[-11:])[5]
        desired = policy(prev, mtp, real, solve)
        stamp, real = legal_stamp(desired, prev, mtp, real)
        chain.add(max(prev + 1, math.ceil(stamp)))
        blocks += 1
        if blocks > days * 24 * 3600:
            break
    elapsed_days = (real - origin) / 86400
    return blocks, elapsed_days, blocks / elapsed_days, chain.target / ANCHOR


def sawtooth_desired(prev, mtp, real, solve):
    # Same shape as the audit pattern, but each call is one block. The pattern
    # is applied by closing over a counter stored on the function.
    step = sawtooth_desired.pattern[sawtooth_desired.i % len(sawtooth_desired.pattern)]
    sawtooth_desired.i += 1
    if step == "B":
        return mtp + 1
    return prev + step


sawtooth_desired.pattern = ["B", "B", "B", 3700, 3700, 3700, 3700, 3700, "B", 973, "B"]
sawtooth_desired.i = 0


def max_future(prev, mtp, real, solve):
    return real + FUTURE_LIMIT


def min_forward(prev, mtp, real, solve):
    return prev + 1


def honest_stamp(prev, mtp, real, solve):
    return real


def hashrate_shock(hashrate, days, seed=7):
    """Steady 1x long enough to settle, then `hashrate` for `days` of real time."""
    rng = random.Random(seed)
    chain = AsertChain()
    chain.add(0)
    real = 0.0
    # Two half-lives of honest mining so the schedule error is near zero.
    while real < 2 * HALF_LIFE:
        mean = SPACING * (ANCHOR / chain.target)
        dt = exp_dt(rng, mean)
        real += dt
        chain.add(max(chain.times[-1] + 1, math.ceil(real)))
    start = real
    blocks = 0
    samples = []
    while real < start + days * 86400:
        mean = SPACING * (ANCHOR / chain.target) / hashrate
        dt = exp_dt(rng, mean)
        real += dt
        chain.add(max(chain.times[-1] + 1, math.ceil(real)))
        blocks += 1
        if blocks % 200 == 0:
            samples.append(( (real - start) / 86400, chain.target / ANCHOR))
    return blocks, (real - start) / 86400, blocks / ((real - start) / 86400), chain.target / ANCHOR, samples


def stall_then_burst(chain_cls, stall_days, hashrate, seed):
    """Burn in, jump the clock, then mine until difficulty matches `hashrate`.

    A block is counted as cheap while its target is more than 5% easier than
    the equilibrium for that hashrate. Each such block pays one subsidy, so
    the cheap-block count is the cheap-coin count.
    """
    rng = random.Random(seed)
    chain = chain_cls()
    chain.add(0)
    real = 0.0
    while real < 2 * HALF_LIFE:
        mean = SPACING * (ANCHOR / chain.target)
        real += exp_dt(rng, mean)
        chain.add(max(chain.times[-1] + 1, math.ceil(real)))
    real += stall_days * 86400
    # The block that ends the stall still carries the pre-stall target.
    chain.add(max(chain.times[-1] + 1, math.ceil(real)))
    eq = ANCHOR / hashrate
    cheap = 0
    blocks = 0
    start = real
    while True:
        mean = SPACING * (ANCHOR / chain.target) / hashrate
        real += exp_dt(rng, mean)
        if chain.target > eq * 1.05:
            cheap += 1
        chain.add(max(chain.times[-1] + 1, math.ceil(real)))
        blocks += 1
        rel = chain.target / eq
        if blocks > 20 and 0.95 <= rel <= 1.05:
            break
        if blocks > 20000 or real > start + 80 * 86400:
            break
    return cheap, blocks, (real - start) / 86400, chain.target / ANCHOR


def recover_hashrate_loss(chain_cls, hashrate, seed):
    """Drop hashrate and mine until the target is within 10% of equilibrium."""
    rng = random.Random(seed)
    chain = chain_cls()
    chain.add(0)
    real = 0.0
    while real < 2 * HALF_LIFE:
        mean = SPACING * (ANCHOR / chain.target)
        real += exp_dt(rng, mean)
        chain.add(max(chain.times[-1] + 1, math.ceil(real)))
    eq = ANCHOR / hashrate
    start = real
    blocks = 0
    recent = []
    while True:
        mean = SPACING * (ANCHOR / chain.target) / hashrate
        dt = exp_dt(rng, mean)
        real += dt
        recent.append(dt)
        if len(recent) > 200:
            recent.pop(0)
        chain.add(max(chain.times[-1] + 1, math.ceil(real)))
        blocks += 1
        if blocks > 40 and 0.98 * eq <= chain.target <= 1.02 * eq:
            break
        if real > start + 90 * 86400:
            break
    window = statistics.mean(recent) if recent else 0.0
    return (real - start) / 86400, blocks, chain.target / ANCHOR, window


def years_to_end(mean_interval):
    return 850_000 * mean_interval / (86400 * 365.25)


def main():
    self_check()
    n = 100_000
    print("MarsX difficulty simulation")
    print(f"spacing {SPACING} s, ASERT half-life {HALF_LIFE} s, anchor compact 0x{ANCHOR_BITS:08x}")
    print(f"planned blocks/day {PLANNED_PER_DAY:.2f}, years to height 850000 at 925 s: {years_to_end(SPACING):.2f}")
    print()

    print(f"Honest constant hashrate, {n} blocks, exponential solve times")
    old_means = [honest_old(n, seed) for seed in (1, 2, 3)]
    abs_rows = [honest_chain(n, seed, AsertChain) for seed in (1, 2, 3)]
    cap_rows = [honest_chain(n, seed, CappedChain) for seed in (1, 2, 3)]
    abs_means = [row[0] for row in abs_rows]
    cap_means = [row[0] for row in cap_rows]
    print(f"  old clamped per-block:  mean {statistics.mean(old_means):.1f} s  "
          f"(seeds {', '.join(f'{m:.1f}' for m in old_means)})")
    print(f"  absolute ASERT (merged): mean {statistics.mean(abs_means):.1f} s  "
          f"(seeds {', '.join(f'{m:.1f}' for m in abs_means)})")
    print(f"  capped relative ASERT:   mean {statistics.mean(cap_means):.1f} s  "
          f"(seeds {', '.join(f'{m:.1f}' for m in cap_means)})")
    print(f"    capped years to height 850000: {years_to_end(statistics.mean(cap_means)):.2f}")
    print(f"    capped final relative targets: {', '.join(f'{row[1]:.3f}' for row in cap_rows)}")
    print()

    n_blocks, days, per_day, violations, final = sawtooth_old()
    print("Old rule, audit sawtooth [B,B,B,+3700 x5, B, +973, B], 2000 cycles, hashrate matched to the opening target")
    print(f"  blocks {n_blocks}, real days {days:.2f}, blocks/day {per_day:.1f} "
          f"(planned {PLANNED_PER_DAY:.1f}), future-limit violations {violations}, final relative target {final:.3g}")
    print()

    print("Capped ASERT, same hashrate, 60 real days, stamps forced inside the rules")
    for name, policy in (
        ("honest wall-clock stamps", honest_stamp),
        ("sawtooth projected onto monotonic + median + 2h cap", sawtooth_desired),
        ("always stamp at the 2h future cap", max_future),
        ("always stamp parent+1 (slows the clock)", min_forward),
    ):
        sawtooth_desired.i = 0
        blocks, elapsed, per_day, rel = run_attacker(
            policy, days=60, hashrate=1.0, seed=11, chain_cls=CappedChain)
        print(f"  {name}: blocks/day {per_day:.2f} over {elapsed:.1f} d, "
              f"final relative target {rel:.3f} (planned {PLANNED_PER_DAY:.2f})")
    print()

    print("3-week stall, then a miner returns and works until difficulty matches them")
    print("  Cheap blocks are those easier than 1.05x that miner's equilibrium.")
    print("  Each is one block subsidy, so this is the cheap-coin count.")
    for label, hashrate in (("original hashrate returns", 1.0), ("100x hashrate burst", 100.0)):
        print(f"  {label}:")
        for kind, cls in (("absolute ASERT", AsertChain), ("capped ASERT", CappedChain)):
            cheap, blocks, days, rel = stall_then_burst(cls, 21, hashrate, seed=5)
            print(f"    {kind}: cheap blocks {cheap}, burst blocks {blocks}, "
                  f"burst days {days:.2f}, relative target at end {rel:.3f}")
    print()

    print("Genuine 90% hashrate loss (hashrate x0.1), from a settled chain")
    for kind, cls in (("absolute ASERT", AsertChain), ("capped ASERT", CappedChain)):
        days, blocks, rel, window = recover_hashrate_loss(cls, 0.1, seed=9)
        instant = SPACING * (10.0 / rel)
        print(f"  {kind}: {days:.2f} days, {blocks} blocks until relative "
              f"target {rel:.2f} (equilibrium 10), instantaneous interval "
              f"{instant:.0f} s, mean of the trailing intervals {window:.0f} s")
    print()

    print("ASERT hashrate shocks after a 2-day honest burn-in (stamps = wall clock)")
    print("  Equilibrium relative target is 1/hashrate (2x hashrate -> target 0.5).")
    for factor, days in ((2, 14), (10, 14), (0.1, 14)):
        blocks, elapsed, per_day, rel, _samples = hashrate_shock(factor, days)
        planned = PLANNED_PER_DAY * elapsed
        print(f"  hashrate x{factor:<4} for {elapsed:.1f} d: {blocks} blocks "
              f"(planned {planned:.0f}, delta {blocks - planned:+.0f}), "
              f"{per_day:.1f}/day, relative target {rel:.3f} "
              f"(equilibrium {1/factor:.3f})")

    # A sawtooth that is clipped to the new rules runs slow and leaves the
    # target easy. Mining honestly afterwards should pay that slowness back
    # and not leave the attacker ahead of the 925 s schedule.
    print()
    print("Capped ASERT: sawtooth for 30 days, then honest stamps until the target is back near 1")
    sawtooth_desired.i = 0
    rng = random.Random(11)
    chain = CappedChain()
    for i in range(11):
        chain.add(i * SPACING)
    real = float(chain.times[-1])
    origin = real
    phase = "attack"
    attack_blocks = 0
    while True:
        mean = SPACING * (ANCHOR / chain.target)
        solve = exp_dt(rng, mean)
        real += solve
        prev = chain.times[-1]
        mtp = sorted(chain.times[-11:])[5]
        if phase == "attack" and real < origin + 30 * 86400:
            desired = sawtooth_desired(prev, mtp, real, solve)
            attack_blocks += 1
        else:
            phase = "recover"
            desired = real
        stamp, real = legal_stamp(desired, prev, mtp, real)
        chain.add(max(prev + 1, math.ceil(stamp)))
        rel = chain.target / ANCHOR
        if phase == "recover" and 0.98 <= rel <= 1.02 and real > origin + 30 * 86400:
            break
        if real > origin + 400 * 86400:
            break
    elapsed = real - origin
    total_blocks = len(chain.times) - 11
    planned = elapsed / SPACING
    print(f"  attack blocks {attack_blocks}, total blocks {total_blocks}, "
          f"real days {elapsed/86400:.1f}, planned blocks {planned:.0f}, "
          f"delta {total_blocks - planned:+.0f}, relative target {chain.target/ANCHOR:.3f}")


if __name__ == "__main__":
    main()
