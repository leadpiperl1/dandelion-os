#!/usr/bin/env python3
"""
Deterministic --seed 42 12-point (k_intra, k_inter) synchronization sweep &
bit-for-bit C99-vs-Python verifier for src/ternary_kuramoto_ring_64b_v1_0_0.c.
"""
import argparse
import subprocess
import sys
from pathlib import Path

RING_N = 13
TOTAL_N = RING_N * 2


def sgn_trit(x: int) -> int:
    return (1 if x > 0 else 0) - (1 if x < 0 else 0)


def sin_z3(target: int, self_val: int) -> int:
    d = target - self_val
    if d in (1, -2):
        return 1
    if d in (-1, 2):
        return -1
    return 0


def wrap_z3(x: int) -> int:
    if x > 1:
        return -1
    if x < -1:
        return 1
    return x


def xorshift32(state: int) -> int:
    x = state & 0xFFFFFFFF
    x ^= (x << 13) & 0xFFFFFFFF
    x ^= (x >> 17) & 0xFFFFFFFF
    x ^= (x << 5) & 0xFFFFFFFF
    return x & 0xFFFFFFFF


def fnv1a_rings(a, b) -> int:
    h = 2166136261
    for v in a:
        h ^= (v + 1) & 0xFF
        h = (h * 16777619) & 0xFFFFFFFF
    for v in b:
        h ^= (v + 1) & 0xFF
        h = (h * 16777619) & 0xFFFFFFFF
    return h


def compute_sync_bps(a, b) -> int:
    c_neg = sum(1 for v in a if v < 0) + sum(1 for v in b if v < 0)
    c_zero = sum(1 for v in a if v == 0) + sum(1 for v in b if v == 0)
    c_pos = sum(1 for v in a if v > 0) + sum(1 for v in b if v > 0)
    r2 = c_neg * c_neg + c_zero * c_zero + c_pos * c_pos - c_neg * c_zero - c_zero * c_pos - c_pos * c_neg
    return (r2 * 10000) // (TOTAL_N * TOTAL_N)


def step_dual_ring(a, b, oa, ob, k_intra: int, k_inter: int):
    next_a = [0] * RING_N
    next_b = [0] * RING_N
    for i in range(RING_N):
        left = (i + RING_N - 1) % RING_N
        right = (i + 1) % RING_N
        intra_a = sin_z3(a[left], a[i]) + sin_z3(a[right], a[i])
        inter_a = sin_z3(b[i], a[i])
        next_a[i] = wrap_z3(a[i] + sgn_trit(oa[i] + k_intra * intra_a + k_inter * inter_a))

        intra_b = sin_z3(b[left], b[i]) + sin_z3(b[right], b[i])
        inter_b = sin_z3(a[i], b[i])
        next_b[i] = wrap_z3(b[i] + sgn_trit(ob[i] + k_intra * intra_b + k_inter * inter_b))
    return next_a, next_b


def run_reference(seed: int, k_intra: int, k_inter: int, steps: int):
    rng = seed if seed else 42
    a, b, oa, ob = [], [], [], []
    for _ in range(RING_N):
        rng = xorshift32(rng); a.append((rng % 3) - 1)
        rng = xorshift32(rng); b.append((rng % 3) - 1)
        rng = xorshift32(rng); oa.append((rng % 3) - 1)
        rng = xorshift32(rng); ob.append((rng % 3) - 1)

    max_sync = compute_sync_bps(a, b)
    for _ in range(steps):
        a, b = step_dual_ring(a, b, oa, ob, k_intra, k_inter)
        sb = compute_sync_bps(a, b)
        if sb > max_sync:
            max_sync = sb

    return {
        "ABI_BYTES": "64",
        "SYNC_BPS": str(compute_sync_bps(a, b)),
        "MAX_SYNC": str(max_sync),
        "CROSS_L1": str(sum(abs(x - y) for x, y in zip(a, b))),
        "HASH": f"{fnv1a_rings(a, b):08x}",
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--seed", type=int, default=42)
    ap.add_argument("--steps", type=int, default=256)
    ap.add_argument("--bin", type=str, default="./build/ternary_kuramoto_ring_64b_v1_0_0")
    args = ap.parse_args()

    binary = Path(args.bin)
    if not binary.exists():
        print(f"[FAIL] Binary not found: {binary}", file=sys.stderr)
        sys.exit(1)

    print("=== Dual 13-Node Coupled-Ring Kuramoto Sync Sweep (--seed 42) ===")
    print(" k_in k_ex | Sync_bps Max_bps | CrossL1 |   Hash   | Regime")
    print("-----------+------------------+---------+----------+-----------")

    for k_inter in (-1, 0, 1, 2):
        for k_intra in (0, 1, 2):
            out = subprocess.check_output(
                [str(binary), str(args.seed), str(k_intra), str(k_inter), str(args.steps)],
                text=True,
            ).strip()
            parsed = dict(tok.split("=") for tok in out.split())
            ref = run_reference(args.seed, k_intra, k_inter, args.steps)
            for key in ("ABI_BYTES", "SYNC_BPS", "MAX_SYNC", "CROSS_L1", "HASH"):
                if parsed[key] != ref[key]:
                    print(f"[FAIL] Mismatch at ({k_intra},{k_inter}) {key}: C={parsed[key]} Py={ref[key]}", file=sys.stderr)
                    sys.exit(1)
            sb = int(parsed["SYNC_BPS"])
            regime = "LOCK" if sb >= 9000 else ("PARTIAL" if sb >= 3000 else "INCOHERENT")
            print(
                f"  {k_intra:+2d}   {k_inter:+2d}  |   {parsed['SYNC_BPS']:>5s}   {parsed['MAX_SYNC']:>5s}  "
                f"|    {parsed['CROSS_L1']:>2s}   | {parsed['HASH']} | {regime}"
            )

    print("[ OK ] All 12 coupled-ring Kuramoto regimes verified bit-for-bit (64B ABI, --seed 42).")


if __name__ == "__main__":
    main()
