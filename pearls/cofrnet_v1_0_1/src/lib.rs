/* dandelion_cofrnet — v1.0.0 (no_std Rust Crate)
 * Continuant-Stabilized Rational Approximation Kernel with 64-byte L1 Cache-Line Parity
 */
#![no_std]

use core::ffi::c_int;

pub const COFRNET_MAX_DEPTH: usize = 16;
pub const COFRNET_STATUS_OK: u8 = 0;
pub const COFRNET_STATUS_CLAMPED: u8 = 1;
pub const COFRNET_STATUS_DIV_ZERO: u8 = 253;

#[repr(C, align(64))]
#[derive(Debug, Clone, Copy)]
pub struct CoFrNetRung64B {
    pub p_prev2: f64,       // 8 B
    pub p_prev1: f64,       // 8 B
    pub q_prev2: f64,       // 8 B
    pub q_prev1: f64,       // 8 B
    pub estimate: f64,      // 8 B
    pub cond_margin: f64,   // 8 B
    pub shared_exp: i32,    // 4 B
    pub depth: u32,         // 4 B
    pub rescale_count: u32, // 4 B
    pub status: u8,         // 1 B
    pub reserved: [u8; 3],  // 3 B
}

macro_rules! const_assert {
    ($x:expr) => {
        const _: [u8; 1] = [1; (($x) as usize)];
    };
}

const_assert!(core::mem::size_of::<CoFrNetRung64B>() == 64);
const_assert!(core::mem::align_of::<CoFrNetRung64B>() == 64);
const_assert!(core::mem::offset_of!(CoFrNetRung64B, estimate) == 32);
const_assert!(core::mem::offset_of!(CoFrNetRung64B, status) == 60);

#[inline]
fn spectral_clamp(b: f64, eps_spec: f64, status: &mut u8) -> f64 {
    let mag = if b < 0.0 { -b } else { b };
    if mag < eps_spec {
        *status = COFRNET_STATUS_CLAMPED;
        if b >= 0.0 { eps_spec } else { -eps_spec }
    } else {
        b
    }
}

#[no_mangle]
pub extern "C" fn cofrnet_eval_scalar(
    x: f64,
    a_w: *const f64,
    a_b: *const f64,
    b_w: *const f64,
    b_b: *const f64,
    depth: u32,
    eps_spec: f64,
    out_frame: *mut CoFrNetRung64B,
) -> c_int {
    unsafe {
        if depth == 0 || depth > COFRNET_MAX_DEPTH as u32 || out_frame.is_null() {
            if !out_frame.is_null() {
                (*out_frame).status = COFRNET_STATUS_DIV_ZERO;
            }
            return COFRNET_STATUS_DIV_ZERO as c_int;
        }

        let b0 = *b_w * x + *b_b;

        let mut p_prev2 = 1.0;
        let mut p_prev1 = b0;
        let mut q_prev2 = 0.0;
        let mut q_prev1 = 1.0;

        let mut status = COFRNET_STATUS_OK;
        let mut shared_exp = 0i32;
        let mut rescale_count = 0u32;
        let mut min_margin = f64::MAX;

        for k in 1..=depth as usize {
            let ak = *a_w.add(k) * x + *a_b.add(k);
            let bk_raw = *b_w.add(k) * x + *b_b.add(k);
            let raw_mag = if bk_raw < 0.0 { -bk_raw } else { bk_raw };
            if raw_mag < min_margin {
                min_margin = raw_mag;
            }
            let bk = spectral_clamp(bk_raw, eps_spec, &mut status);

            let p_curr = bk * p_prev1 + ak * p_prev2;
            let q_curr = bk * q_prev1 + ak * q_prev2;

            let p_abs = if p_curr < 0.0 { -p_curr } else { p_curr };
            let q_abs = if q_curr < 0.0 { -q_curr } else { q_curr };
            let peak = if p_abs > q_abs { p_abs } else { q_abs };

            if peak > 1.0e12 || (peak > 0.0 && peak < 1.0e-12) {
                let (_, exp_shift) = libm::frexp(peak);
                let scale = libm::ldexp(1.0, -exp_shift);
                let p_c = p_curr * scale;
                let q_c = q_curr * scale;
                let p_p1 = p_prev1 * scale;
                let q_p1 = q_prev1 * scale;
                shared_exp += exp_shift;
                rescale_count += 1;

                p_prev2 = p_p1;
                p_prev1 = p_c;
                q_prev2 = q_p1;
                q_prev1 = q_c;
            } else {
                p_prev2 = p_prev1;
                p_prev1 = p_curr;
                q_prev2 = q_prev1;
                q_prev1 = q_curr;
            }
        }

        let estimate = if libm::fabs(q_prev1) < f64::MIN {
            status = COFRNET_STATUS_DIV_ZERO;
            0.0
        } else {
            p_prev1 / q_prev1
        };

        *out_frame = CoFrNetRung64B {
            p_prev2,
            p_prev1,
            q_prev2,
            q_prev1,
            estimate,
            cond_margin: min_margin,
            shared_exp,
            depth,
            rescale_count,
            status,
            reserved: [0; 3],
        };

        status as c_int
    }
}

#[cfg(not(test))]
#[panic_handler]
fn panic(_info: &core::panic::PanicInfo) -> ! {
    loop {}
}
