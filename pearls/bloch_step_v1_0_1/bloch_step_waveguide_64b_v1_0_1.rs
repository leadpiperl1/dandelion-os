//! BlochStepWaveguideFrame64B v1.0.1 — Fixed 64-byte #![no_std] Rust ABI (removed erroneous 4B tail pad)
#![no_std]
#![forbid(unsafe_code)]

use core::mem::{align_of, offset_of, size_of};

pub const SPECIES_NO: u32 = 1;
pub const SPECIES_CO: u32 = 2;
pub const SPECIES_NH3: u32 = 3;
pub const MAX_HORIZON_PM: u32 = 10_000;
pub const MAX_SHIFT_UEV: i32 = 200_000;
pub const Q32_ONE: u64 = 1u64 << 32;
pub const MAGIC_PREFIX_PT: u64 = 0x5054_0000_0000_0000;
pub const MAGIC_PREFIX_MASK: u64 = 0xFFFF_0000_0000_0000;
pub const CODE_SHOKUNIN_UNLATCHED: u8 = 255;

#[repr(C, align(64))]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct BlochStepWaveguideFrame64B {
    pub magic_timestamp: u64,
    pub species_id: u32,
    pub decay_length_pm: u32,
    pub terrace_disp_pm: u32,
    pub terrace_width_pm: u32,
    pub bloch_phase_q16: i64,
    pub p_proj_weight_q16: u64,
    pub q_proj_weight_q16: u64,
    pub binding_shift_uev: i32,
    pub fermi_wavevec_q16: u32,
    pub flags_status: u32,
    pub crc32_checksum: u32,
}

const _: () = {
    assert!(size_of::<BlochStepWaveguideFrame64B>() == 64);
    assert!(align_of::<BlochStepWaveguideFrame64B>() == 64);
    assert!(offset_of!(BlochStepWaveguideFrame64B, crc32_checksum) == 60);
};
