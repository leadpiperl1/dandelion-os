# Dandelion CoFrNet (`v1.0.0`)

Continuant-stabilized rational approximation kernels across **ISO C99**, **`#![no_std]` Rust**, and **Julia 1.12** with strict **64-byte L1 cache-line ABI parity** (`CoFrNetRung64B` and `CoFrNetRingHeader64B`) and **Linux `io_uring` fixed-buffer zero-copy telemetry streaming**.

## Core Invariants

1. **Three-Term Continuant Recurrence ($P_k / Q_k$):** Replaces deep serial division ladders with local multiplication-addition recurrences ($P_k = b_k P_{k-1} + a_k P_{k-2}$, $Q_k = b_k Q_{k-1} + a_k Q_{k-2}$) and a single terminal ratio division.
2. **Log-Exponential Symmetric Rescaling:** Normalizes $P_k, Q_k$ simultaneously via `frexp`/`ldexp` whenever $|P_k|, |Q_k|$ exit $[10^{-12}, 10^{12}]$, cancelling scale exponents identically in $P_N / Q_N$.
3. **Spectral Denominator Conditioning:** Clamps $|b_k(x)| \ge \epsilon_{\text{spec}}$ and flags `status = 1` (`COFRNET_STATUS_CLAMPED`) or `status = 253` (`COFRNET_STATUS_DIV_ZERO`, `Byte 253` fail-closed).
4. **Zero-Copy `io_uring` Ring Buffer:** Streams 64-byte cache-aligned `CoFrNetRung64B` frames directly into registered `IORING_OP_WRITE_FIXED` buffers without heap allocation.

## Quick Verification (`--seed 42`)

```bash
make verify
cargo build --release
```
