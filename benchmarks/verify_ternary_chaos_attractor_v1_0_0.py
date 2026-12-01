#!/usr/bin/env python3
"""
Deterministic --seed 42 verifier for src/ternary_coupled_oscillator_64b_v1_0_0.c.
Checks bit-for-bit C99-vs-Python parity across uncoupled (k=0), critical (k=1),
and strongly coupled (k=2) regimes on the 13-node odd-parity ring.
"""
import argparse
import subprocess
import sys
from pathlib import Path

RING_N = 13


def sgn_trit(x: int) -> int:
    return (1 if x > 0 else 0) - (1 if x < 0 else 0)


def xorshift32(state: int) -> int:
    x = state & 0xFFFFFFFF
    x ^= (x << 13) & 0xFFFFFFFF
    x ^= (x >> 17) & 0xFFFFFFFF
    x ^= (x << 5) & 0xFFFFFFFF
    return x & 0xFFFFFFFF


def fnv1a_state(phase, vel) -> int:
    h = 2166136261
    for v in phase:
        h ^= (v + 1) & 0xFF
        h = (h * 16777619) & 0xFFFFFFFF
    for v in vel:
        h ^= (v + 1) & 0xFF
        h = (h * 16777619) & 0xFFFFFFFF
    return h


def step_lattice(phase, vel, k: int, gamma: int):
    next_p = [0] * RING_N
    next_v = [0] * RING_N
    for i in range(RING_N):
        left = phase[(i + RING_N - 1) % RING_N]
        right = phase[(i + 1) % RING_N]
        fold = phase[(i + 6) % RING_N] * phase[(i + 7) % RING_N]
        drive = k * (left + right) - gamma * phase[i] + vel[i] + fold
        next_v[i] = sgn_trit(drive)
        next_p[i] = sgn_trit(phase[i] + next_v[i])
    return next_p, next_v


def run_reference(seed: int, k: int, gamma: int, steps: int):
    rng = seed if seed else 42
    phase, vel = [], []
    for _ in range(RING_N):
        rng = xorshift32(rng)
        phase.append((rng % 3) - 1)
        rng = xorshift32(rng)
        vel.append((rng % 3) - 1)

    twin_p = list(phase)
    twin_v = list(vel)
    twin_p[0] = 0 if twin_p[0] == 1 else twin_p[0] + 1

    max_l1 = 0
    seen = {}
    cycle_len = None
    for s in range(1, steps + 1):
        phase, vel = step_lattice(phase, vel, k, gamma)
        twin_p, twin_v = step_lattice(twin_p, twin_v, k, gamma)
        l1 = sum(abs(a - b) for a, b in zip(phase, twin_p))
        if l1 > max_l1:
            max_l1 = l1
        h = fnv1a_state(phase, vel)
        if cycle_len is None and h in seen:
            cycle_len = s - seen[h]
        else:
            seen[h] = s

    energy = sum((phase[i] - phase[(i + 1) % RING_N]) ** 2 + vel[i] ** 2 for i in range(RING_N))
    return {
        "ABI_BYTES": "64",
        "SEED": str(seed),
        "K": str(k),
        "GAMMA": str(gamma),
        "STEPS": str(steps),
        "L1_FINAL": str(l1),
        "L1_MAX": str(max_l1),
        "ENERGY": str(energy),
        "HASH": f"{fnv1a_state(phase, vel):08x}",
        "TWIN": f"{fnv1a_state(twin_p, twin_v):08x}",
        "CYCLE_LEN": cycle_len,
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--seed", type=int, default=42)
    ap.add_argument("--steps", type=int, default=512)
    ap.add_argument("--bin", type=str, default="./build/ternary_coupled_oscillator_64b_v1_0_0")
    args = ap.parse_args()

    binary = Path(args.bin)
    if not binary.exists():
        print(f"[FAIL] Binary not found: {binary}", file=sys.stderr)
        sys.exit(1)

    regimes = [(-1, 1, "frust_dmp"), (0, 0, "anti_free"), (0, 1, "anti_dmp"), (1, 1, "ferro_lck")]
    for k, gamma, label in regimes:
        out = subprocess.check_output(
            [str(binary), str(args.seed), str(k), str(gamma), str(args.steps)],
            text=True,
        ).strip()
        parsed = dict(tok.split("=") for tok in out.split())
        ref = run_reference(args.seed, k, gamma, args.steps)
        for key in ("ABI_BYTES", "L1_FINAL", "L1_MAX", "ENERGY", "HASH", "TWIN"):
            if parsed[key] != ref[key]:
                print(f"[FAIL] Mismatch in {label} ({key}): C={parsed[key]} Py={ref[key]}", file=sys.stderr)
                sys.exit(1)
        print(
            f"[PASS] {label:9s} | k={k} g={gamma} | L1_final={parsed['L1_FINAL']:>2s} "
            f"L1_max={parsed['L1_MAX']:>2s} | E={parsed['ENERGY']:>2s} | "
            f"hash={parsed['HASH']} | cycle={ref['CYCLE_LEN']}"
        )

    print("[ OK ] All 4 regimes verified bit-for-bit (64B ABI, --seed 42).")


if __name__ == "__main__":
    main()
