#!/usr/bin/env python3
"""
Deterministic --seed 42 multi-seed Lyapunov-proxy & basin-entropy verifier
for src/ternary_basin_entropy_64b_v1_0_0.c.
"""
import argparse
import subprocess
import sys
from collections import Counter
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


def step_ring(phase, vel, k: int, gamma: int):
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


def run_reference(base_seed: int, k: int, gamma: int, num_seeds: int, steps: int):
    final_hashes = []
    ens_hash = 2166136261
    diverged = 0
    sum_l1_fin = 0
    sum_l1_max = 0

    for m in range(num_seeds):
        rng = (base_seed + m * 2654435761) & 0xFFFFFFFF
        if rng == 0:
            rng = 42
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
        l1 = 0
        for _ in range(steps):
            phase, vel = step_ring(phase, vel, k, gamma)
            twin_p, twin_v = step_ring(twin_p, twin_v, k, gamma)
            l1 = sum(abs(a - b) for a, b in zip(phase, twin_p))
            if l1 > max_l1:
                max_l1 = l1

        if l1 > 0:
            diverged += 1
        sum_l1_fin += l1
        sum_l1_max += max_l1

        h = fnv1a_state(phase, vel)
        final_hashes.append(h)
        ens_hash ^= h
        ens_hash = (ens_hash * 16777619) & 0xFFFFFFFF

    counts = Counter(final_hashes)
    sum_sq = sum(c * c for c in counts.values())
    div_bps = 10000 - (sum_sq * 10000) // (num_seeds * num_seeds)

    return {
        "ABI_BYTES": "64",
        "UNIQUE": str(len(counts)),
        "LARGEST": str(max(counts.values())),
        "DIVERGED": str(diverged),
        "SUM_L1_FIN": str(sum_l1_fin),
        "SUM_L1_MAX": str(sum_l1_max),
        "DIV_BPS": str(div_bps),
        "ENS_HASH": f"{ens_hash:08x}",
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--seed", type=int, default=42)
    ap.add_argument("--seeds", type=int, default=64)
    ap.add_argument("--steps", type=int, default=128)
    ap.add_argument("--bin", type=str, default="./build/ternary_basin_entropy_64b_v1_0_0")
    args = ap.parse_args()

    binary = Path(args.bin)
    if not binary.exists():
        print(f"[FAIL] Binary not found: {binary}", file=sys.stderr)
        sys.exit(1)

    print(f"=== 64-Seed Discrete Lyapunov & Basin-Entropy Sweep (--seed {args.seed}, M={args.seeds}) ===")
    print("  k  gamma | Basins Largest | Diverged | SumL1_f SumL1_m | Div_bps | EnsHash")
    print("-----------+----------------+----------+-----------------+---------+---------")

    for k, gamma in [(-1, 0), (-1, 1), (0, 0), (0, 1), (1, 0), (1, 1)]:
        out = subprocess.check_output(
            [str(binary), str(args.seed), str(k), str(gamma), str(args.seeds), str(args.steps)],
            text=True,
        ).strip()
        parsed = dict(tok.split("=") for tok in out.split())
        ref = run_reference(args.seed, k, gamma, args.seeds, args.steps)
        for key in ("ABI_BYTES", "UNIQUE", "LARGEST", "DIVERGED", "SUM_L1_FIN", "SUM_L1_MAX", "DIV_BPS", "ENS_HASH"):
            if parsed[key] != ref[key]:
                print(f"[FAIL] Mismatch at k={k}, g={gamma} ({key}): C={parsed[key]} Py={ref[key]}", file=sys.stderr)
                sys.exit(1)
        print(
            f" {k:+2d}    {gamma:1d}   |   {parsed['UNIQUE']:>3s}     {parsed['LARGEST']:>3s}    "
            f"|   {parsed['DIVERGED']:>2s}/{args.seeds:<2d}  "
            f"|   {parsed['SUM_L1_FIN']:>4s}    {parsed['SUM_L1_MAX']:>4s}  "
            f"|  {parsed['DIV_BPS']:>5s}  | {parsed['ENS_HASH']}"
        )

    print("[ OK ] All 6 multi-seed ensemble regimes verified bit-for-bit (64B ABI, --seed 42).")


if __name__ == "__main__":
    main()
