#!/usr/bin/env python3
# Copyright (c) 2026 The MarsX developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Simulate MarsX block spacing under the old per-block retarget and under ASERT.

The old rule prices the next target from one timestamp gap, clamped to
1/4..4x the 925 s spacing. The new rule is integer ASERT (aserti3-2d)
anchored at height 1, half-life one day, with timestamps required to move
forward by at least one second.

Run from anywhere:

    python3 contrib/marsx/daa-sim.py
"""

import math
import random
import statistics

SPACING = 925
HALF_LIFE = 86400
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


class AsertChain:
    """Anchor at the first recorded block. Height diff is blocks after it."""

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


def honest_asert(n, seed):
    rng = random.Random(seed)
    chain = AsertChain()
    chain.add(0)  # height 1, the anchor, at t = 0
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


def run_attacker(policy, days, hashrate=1.0, seed=1):
    """policy(prev, mtp, real, solve_dt) -> desired stamp."""
    rng = random.Random(seed)
    chain = AsertChain()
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
    new_rows = [honest_asert(n, seed) for seed in (1, 2, 3)]
    new_means = [row[0] for row in new_rows]
    print(f"  old clamped per-block:  mean {statistics.mean(old_means):.1f} s  "
          f"(seeds {', '.join(f'{m:.1f}' for m in old_means)})")
    print(f"    implied years to height 850000: {years_to_end(statistics.mean(old_means)):.1f}")
    print(f"  ASERT + forward stamps: mean {statistics.mean(new_means):.1f} s  "
          f"(seeds {', '.join(f'{m:.1f}' for m in new_means)})")
    print(f"    implied years to height 850000: {years_to_end(statistics.mean(new_means)):.2f}")
    print(f"    final relative targets: {', '.join(f'{row[1]:.3f}' for row in new_rows)}")
    print()

    n_blocks, days, per_day, violations, final = sawtooth_old()
    print("Old rule, audit sawtooth [B,B,B,+3700 x5, B, +973, B], 2000 cycles, hashrate matched to the opening target")
    print(f"  blocks {n_blocks}, real days {days:.2f}, blocks/day {per_day:.1f} "
          f"(planned {PLANNED_PER_DAY:.1f}), future-limit violations {violations}, final relative target {final:.3g}")
    print()

    print("ASERT, same hashrate, 60 real days, stamps forced inside the new rules")
    for name, policy in (
        ("honest wall-clock stamps", honest_stamp),
        ("sawtooth projected onto monotonic + median + 2h cap", sawtooth_desired),
        ("always stamp at the 2h future cap", max_future),
        ("always stamp parent+1 (slows the clock)", min_forward),
    ):
        sawtooth_desired.i = 0
        blocks, elapsed, per_day, rel = run_attacker(policy, days=60, hashrate=1.0, seed=11)
        print(f"  {name}: blocks/day {per_day:.2f} over {elapsed:.1f} d, "
              f"final relative target {rel:.3f} (planned {PLANNED_PER_DAY:.2f})")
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
    print("Sawtooth for 30 days, then honest stamps until the target is back near 1")
    sawtooth_desired.i = 0
    rng = random.Random(11)
    chain = AsertChain()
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
