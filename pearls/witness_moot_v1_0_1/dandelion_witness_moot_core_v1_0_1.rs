//! Dandelion Non-Erasure Odd-Parity Quorum & Mori-Zwanzig Witness Moot (v1.0.1)
//! Freestanding #![no_std], #![forbid(unsafe_code)], 64-byte L1 cache-line parity.

#![no_std]
#![forbid(unsafe_code)]

use core::mem::{align_of, offset_of, size_of};

pub const MOOT_MAGIC: u32 = 0x4D4F_4F54;
pub const MOOT_VERSION: u16 = 0x0101;
pub const MOOT_QUORUM_13_MASK: u16 = 0x1FFF;
pub const MOOT_Q16_ONE: i32 = 65_536;
pub const KINTSUGI_ECHO_BYTE: u8 = 251;
pub const CODE_SHOKUNIN_UNLATCHED: u8 = 255;

#[repr(C, align(64))]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct WitnessMootFrame64B {
    pub magic: u32,
    pub version: u16,
    pub quorum_mask: u16,
    pub observer_id: u64,
    pub event_epoch_ns: u64,
    pub parent_seal_hash: u64,
    pub p_subspace_q16: i32,
    pub q_residual_q16: i32,
    pub stress_entropy_q16: u32,
    pub gate_mask: u16,
    pub seam_marker: u8,
    pub exit_status: u8,
    pub state_digest: u64,
    pub crc64_ecma: u64,
}

const _: () = {
    assert!(size_of::<WitnessMootFrame64B>() == 64);
    assert!(align_of::<WitnessMootFrame64B>() == 64);
    assert!(offset_of!(WitnessMootFrame64B, magic) == 0);
    assert!(offset_of!(WitnessMootFrame64B, quorum_mask) == 6);
    assert!(offset_of!(WitnessMootFrame64B, observer_id) == 8);
    assert!(offset_of!(WitnessMootFrame64B, p_subspace_q16) == 32);
    assert!(offset_of!(WitnessMootFrame64B, q_residual_q16) == 36);
    assert!(offset_of!(WitnessMootFrame64B, gate_mask) == 44);
    assert!(offset_of!(WitnessMootFrame64B, seam_marker) == 46);
    assert!(offset_of!(WitnessMootFrame64B, exit_status) == 47);
    assert!(offset_of!(WitnessMootFrame64B, crc64_ecma) == 56);
};

pub fn compute_crc64_ecma(bytes: &[u8]) -> u64 {
    let mut crc = 0u64;
    for &b in bytes {
        crc ^= (b as u64) << 56;
        for _ in 0..8 {
            if (crc & 0x8000_0000_0000_0000) != 0 {
                crc = (crc << 1) ^ 0x42F0_E1EB_A9EA_3693;
            } else {
                crc <<= 1;
            }
        }
    }
    crc
}

impl WitnessMootFrame64B {
    pub fn to_header_bytes(&self) -> [u8; 56] {
        let mut out = [0u8; 56];
        out[0..4].copy_from_slice(&self.magic.to_le_bytes());
        out[4..6].copy_from_slice(&self.version.to_le_bytes());
        out[6..8].copy_from_slice(&self.quorum_mask.to_le_bytes());
        out[8..16].copy_from_slice(&self.observer_id.to_le_bytes());
        out[16..24].copy_from_slice(&self.event_epoch_ns.to_le_bytes());
        out[24..32].copy_from_slice(&self.parent_seal_hash.to_le_bytes());
        out[32..36].copy_from_slice(&self.p_subspace_q16.to_le_bytes());
        out[36..40].copy_from_slice(&self.q_residual_q16.to_le_bytes());
        out[40..44].copy_from_slice(&self.stress_entropy_q16.to_le_bytes());
        out[44..46].copy_from_slice(&self.gate_mask.to_le_bytes());
        out[46] = self.seam_marker;
        out[47] = self.exit_status;
        out[48..56].copy_from_slice(&self.state_digest.to_le_bytes());
        out
    }

    pub fn verify_gates(&self) -> bool {
        self.quorum_mask.count_ones() == 13
            && self.p_subspace_q16.checked_add(self.q_residual_q16) == Some(MOOT_Q16_ONE)
            && self.parent_seal_hash != 0
            && self.seam_marker == KINTSUGI_ECHO_BYTE
            && self.exit_status == CODE_SHOKUNIN_UNLATCHED
            && self.crc64_ecma == compute_crc64_ecma(&self.to_header_bytes())
    }
}
