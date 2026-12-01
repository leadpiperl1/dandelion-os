#!/usr/bin/env python3
"""
Deterministic --seed 42 15-point (k, gamma) bifurcation sweep & bit-for-bit
C99-vs-Python parity verifier for src/ternary_cml_2d_64b_v1_0_0.c.
"""
import argparse
import subprocess
import sys
from pathlib import Path

GRID_W = 5
GRID_H = 5
GRID_N = GRID_W * GRID_H


def sgn_trit(x: int) -> int:
    return (1 if x > 0 else 0) - (1 if x < 0 else 0)


def idx2d(r: int, c: int) -> int:
    return ((r + GRID_H) % GRID_H) * GRID_W + ((c + GRID_W) % GRID_W)


def xorshift32(state: int) -> int:
    x = state & 0xFFFFFFFF
    x ^= (x << 13) & 0xFFFFFFFF
    x ^= (x >> 17) & 0xFFFFFFFF
    x ^= (x << 5) & 0xFFFFFFFF
    return x & 0xFFFFFFFF


def fnv1a_state(grid, vel) -> int:
    h = 2166136261
    for v in grid:
        h ^= (v + 1) & 0xFF
        h = (h * 16777619) & 0xFFFFFFFF
    for v in vel:
        h ^= (v + 1) & 0xFF
        h = (h * 16777619) & 0xFFFFFFFF
    return h


def step_cml_2d(grid, vel, k: int, gamma: int):
    next_g = [0] * GRID_N
    next_v = [0] * GRID_N
    for r in range(GRID_H):
        for c in range(GRID_W):
            i = r * GRID_W + c
            nbrs = (
                grid[idx2d(r - 1, c)]
                + grid[idx2d(r + 1, c)]
                + grid[idx2d(r, c - 1)]
                + grid[idx2d(r, c + 1)]
            )
            fold = grid[idx2d(r + 2, c + 3)] * grid[idx2d(r + 3, c + 2)]
            drive = k * nbrs - gamma * grid[i] + vel[i] + fold
            next_v[i] = sgn_trit(drive)
            next_g[i] = sgn_trit(grid[i] + next_v[i])
    return next_g, next_v


def run_reference(seed: int, k: int, gamma: int, steps: int):
    rng = seed if seed else 42
    grid, vel = [], []
    for _ in range(GRID_N):
        rng = xorshift32(rng)
        grid.append((rng % 3) - 1)
        rng = xorshift32(rng)
        vel.append((rng % 3) - 1)

    twin_g = list(grid)
    twin_v = list(vel)
    twin_g[12] = 0 if twin_g[12] == 1 else twin_g[12] + 1

    max_l1 = 0
    seen = {}
    cycle_len = None
    l1 = 0
    for s in range(1, steps + 1):
        grid, vel = step_cml_2d(grid, vel, k, gamma)
        twin_g, twin_v = step_cml_2d(twin_g, twin_v, k, gamma)
        l1 = sum(abs(a - b) for a, b in zip(grid, twin_g))
        if l1 > max_l1:
            max_l1 = l1
        h = fnv1a_state(grid, vel)
        if cycle_len is None and h in seen:
            cycle_len = s - seen[h]
        else:
            seen[h] = s

    energy = 0
    for r in range(GRID_H):
        for c in range(GRID_W):
            i = r * GRID_W + c
            dx = grid[i] - grid[idx2d(r, c + 1)]
            dy = grid[i] - grid[idx2d(r + 1, c)]
            energy += dx * dx + dy * dy + vel[i] * vel[i]

    return {
        "ABI_BYTES": "64",
        "L1_FINAL": str(l1),
        "L1_MAX": str(max_l1),
        "ENERGY": str(energy),
        "HASH": f"{fnv1a_state(grid, vel):08x}",
        "TWIN": f"{fnv1a_state(twin_g, twin_v):08x}",
        "CYCLE_LEN": cycle_len,
    }


def classify(l1_final: int, cycle_len):
    if l1_final == 0 and cycle_len in (1, 2):
        return "LOCK"
    if cycle_len is None or cycle_len > 20:
        return "CHAOS/MIX"
    return "PERIODIC"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--seed", type=int, default=42)
    ap.add_argument("--steps", type=int, default=256)
    ap.add_argument("--bin", type=str, default="./build/ternary_cml_2d_64b_v1_0_0")
    args = ap.parse_args()

    binary = Path(args.bin)
    if not binary.exists():
        print(f"[FAIL] Binary not found: {binary}", file=sys.stderr)
        sys.exit(1)

    print("=== 2D Balanced-Ternary CML (5x5 Torus) Bifurcation Sweep (--seed 42) ===")
    print("  k  gamma | L1_fin L1_max | Energy | Cycle |   Hash   | Phase")
    print("-----------+---------------+--------+-------+----------+----------")

    for gamma in (0, 1, 2):
        for k in (-2, -1, 0, 1, 2):
            out = subprocess.check_output(
                [str(binary), str(args.seed), str(k), str(gamma), str(args.steps)],
                text=True,
            ).strip()
            parsed = dict(tok.split("=") for tok in out.split())
            ref = run_reference(args.seed, k, gamma, args.steps)
            for key in ("ABI_BYTES", "L1_FINAL", "L1_MAX", "ENERGY", "HASH", "TWIN"):
                if parsed[key] != ref[key]:
                    print(
                        f"[FAIL] Mismatch at k={k}, g={gamma} ({key}): C={parsed[key]} Py={ref[key]}",
                        file=sys.stderr,
                    )
                    sys.exit(1)
            cyc_str = f">{args.steps}" if ref["CYCLE_LEN"] is None else str(ref["CYCLE_LEN"])
            phase = classify(int(parsed["L1_FINAL"]), ref["CYCLE_LEN"])
            print(
                f" {k:+2d}    {gamma:1d}   |   {parsed['L1_FINAL']:>3s}    {parsed['L1_MAX']:>3s}  "
                f"|   {parsed['ENERGY']:>3s}  | {cyc_str:>5s} | {parsed['HASH']} | {phase}"
            )

    print("[ OK ] All 15 (k, gamma) bifurcation points verified bit-for-bit (64B ABI, --seed 42).")


if __name__ == "__main__":
    main()
