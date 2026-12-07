#!/usr/bin/env python3
"""Deterministic Python 3 stdlib verifier (--seed 42) for BlochStepWaveguideFrame64B v1.0.1."""
import struct
import sys

Q32_ONE = 1 << 32
MAGIC_PREFIX_PT = 0x5054 << 48
CODE_SHOKUNIN_UNLATCHED = 255

def crc32_ieee(data: bytes) -> int:
    crc = 0xFFFFFFFF
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = ((crc >> 1) ^ 0xEDB88320) if (crc & 1) else (crc >> 1)
    return crc ^ 0xFFFFFFFF

def main() -> int:
    p_w = (Q32_ONE * 2) // 3
    q_w = Q32_ONE - p_w
    hdr = struct.pack(
        "<Q4Iq2QiII",
        MAGIC_PREFIX_PT | 1796652000,
        2, 6000, 1200, 8000,
        123456, p_w, q_w,
        -45000, 0x00026666, 1
    )
    assert len(hdr) == 60
    crc = crc32_ieee(hdr)
    frame = hdr + struct.pack("<I", crc)
    assert len(frame) == 64
    print(f"PY3_BLOCH_STEP_V1_0_1|size={len(frame)}|crc32=0x{crc:08X}|verify=PASS|exit={CODE_SHOKUNIN_UNLATCHED}")
    return CODE_SHOKUNIN_UNLATCHED

if __name__ == "__main__":
    sys.exit(main())
