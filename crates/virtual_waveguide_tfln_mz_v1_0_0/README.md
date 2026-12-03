# Pearl 3.21.0 Plane-2 Verification Bundle (`virtual_waveguide_tfln_mz_bundle_v1_0_0`)

## Contents
- `Cargo.toml` & `src/lib.rs`: Zero-heap (`#![no_std]`, `#![forbid(unsafe_code)]`) Rust crate implementing `VirtualWaveguideFrame64B` (`== 64 B`, 64-byte aligned) and the gated TFLN / HZDR virtual-boundary coupling kernel.
- `include/virtual_waveguide_64b.h`: ISO C99 / C11 ABI header with `_Static_assert` checks enforcing 64-byte L1 cache-line layout parity.
- `test/verify_virtual_waveguide_v3_21_0.jl`: Deterministic `--seed 42` Julia 1.12 `ccall` verification harness testing triadic basis states (`-1` Blue, `0` Green, `+1` Red), Mori-Zwanzig adiabatic leakage suppression (`||Q L P||^2 < 1e-3`), and Landauer thermodynamic dissipation bounds (`Q_diss >= k_B T ln 3`).

## Quick Build & Run on `profplum` (Fedora Linux)
```bash
cargo build --release
julia --project=. test/verify_virtual_waveguide_v3_21_0.jl --seed 42
```
