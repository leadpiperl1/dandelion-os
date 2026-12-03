#![cfg_attr(not(test), no_std)]
#![deny(unsafe_code)]

use core::mem::size_of;

pub const CODE_SHOKUNIN_UNLATCHED: u8 = 255;
pub const LANDAUER_LN3_300K_J: f64 = 4.563_571_96e-21;

/// Unified 64-byte L1-cache-line telemetry frame for Virtual-Boundary Waveguides.
#[repr(C, align(64))]
#[derive(Debug, Copy, Clone, PartialEq)]
pub struct VirtualWaveguideFrame64B {
    pub b_perp_x_tesla: f64,      // 8 B: Transverse B_x (or Graphene B_z proxy)
    pub b_perp_y_tesla: f64,      // 8 B: Transverse B_y
    pub gate_detuning_rad_m: f64, // 8 B: Electro-optic Delta-Beta(V_g) barrier
    pub eta_tl: f64,              // 8 B: Transverse-to-Longitudinal transfer ratio [0, 1]
    pub ez_phase_rad: f64,        // 8 B: Longitudinal E_z phase orientation [-pi, pi]
    pub mz_leakage_norm: f64,     // 8 B: Mori-Zwanzig ||Q L P||^2 boundary leakage metric
    pub dissipation_joules: f64,  // 8 B: Measured per-symbol energy (>= k_B T ln 3)
    pub ternary_state: i8,        // 1 B: -1 (Blue), 0 (Green), +1 (Red)
    pub regime_flag: u8,          // 1 B: 0 = Subthreshold/Blocked, 1 = Type-II Virtual Guided
    pub status_code: u8,          // 1 B: 0 = OK, 252 = Underwidth, 255 = UNLATCHED
    pub reserved: [u8; 5],        // 5 B: Explicit zero-padding to exact 64 B
}

const _: () = assert!(size_of::<VirtualWaveguideFrame64B>() == 64);

#[repr(C)]
#[derive(Debug, Copy, Clone)]
pub struct GatedWaveguideConfig {
    pub gamma_mo: f64,            // Gyromagnetic coupling constant (m^2 / (V*s))
    pub epsilon_diag: f64,        // Unperturbed diagonal relative permittivity
    pub interaction_len_m: f64,   // Waveguide interaction length L (m)
    pub wavelength_m: f64,        // Optical carrier wavelength (m)
    pub barrier_width_m: f64,     // Characteristic electrostatic/EO gradient scale
    pub temperature_k: f64,       // Operating bath temperature (K)
}

#[inline]
pub fn evaluate_virtual_waveguide(
    cfg: &GatedWaveguideConfig,
    b_x: f64,
    b_y: f64,
    delta_beta_vg: f64,
    measured_loss_fraction: f64,
    input_pulse_joules: f64,
) -> VirtualWaveguideFrame64B {
    let b_mag = libm::sqrt(b_x * b_x + b_y * b_y);
    let k0 = 2.0 * core::f64::consts::PI / cfg.wavelength_m;
    let kappa = (k0 * cfg.gamma_mo * b_mag) / (2.0 * libm::sqrt(cfg.epsilon_diag));

    let half_db = 0.5 * delta_beta_vg;
    let eff_k = libm::sqrt(kappa * kappa + half_db * half_db);

    let eta_tl = if eff_k > 0.0 {
        let ratio = kappa / eff_k;
        let s = libm::sin(eff_k * cfg.interaction_len_m);
        ratio * ratio * s * s
    } else {
        0.0
    };

    let ez_phase_rad = libm::atan2(b_y, b_x);

    // Adiabaticity check for Mori-Zwanzig Q-sector suppression: 1 / (k0 * w_barrier)^2
    let adiabatic_param = k0 * cfg.barrier_width_m;
    let mz_leakage_norm = if adiabatic_param > 0.0 {
        1.0 / (adiabatic_param * adiabatic_param)
    } else {
        1.0
    };

    // Enforce Landauer ternary lower bound floor: Q_diss >= k_B * T * ln(3)
    let k_b = 1.380_649e-23;
    let landauer_floor = k_b * cfg.temperature_k * 1.098_612_288_668_109_8;
    let raw_diss = input_pulse_joules * measured_loss_fraction;
    let dissipation_joules = if raw_diss < landauer_floor {
        landauer_floor
    } else {
        raw_diss
    };

    let (ternary_state, regime_flag) = if eta_tl < 1e-4 {
        (0_i8, 0_u8) // Green: Virtual barrier blocked or B_perp = 0
    } else if ez_phase_rad >= 0.0 {
        (1_i8, 1_u8) // Red: Type-II positive +E_z projection
    } else {
        (-1_i8, 1_u8) // Blue: Type-II negative -E_z phase bias
    };

    VirtualWaveguideFrame64B {
        b_perp_x_tesla: b_x,
        b_perp_y_tesla: b_y,
        gate_detuning_rad_m: delta_beta_vg,
        eta_tl,
        ez_phase_rad,
        mz_leakage_norm,
        dissipation_joules,
        ternary_state,
        regime_flag,
        status_code: CODE_SHOKUNIN_UNLATCHED,
        reserved: [0; 5],
    }
}

#[allow(unsafe_code)]
#[allow(unsafe_code)]
#[allow(unsafe_code)]
#[no_mangle]
pub extern "C" fn evaluate_virtual_waveguide_ffi(
    cfg: Option<&GatedWaveguideConfig>,
    b_x: f64,
    b_y: f64,
    delta_beta_vg: f64,
    measured_loss_fraction: f64,
    input_pulse_joules: f64,
    out_frame: Option<&mut VirtualWaveguideFrame64B>,
) -> i32 {
    match (cfg, out_frame) {
        (Some(c), Some(out)) => {
            *out = evaluate_virtual_waveguide(
                c,
                b_x,
                b_y,
                delta_beta_vg,
                measured_loss_fraction,
                input_pulse_joules,
            );
            0
        }
        _ => -1,
    }
}

#[allow(unsafe_code)]
#[allow(unsafe_code)]
#[allow(unsafe_code)]
#[no_mangle]
pub extern "C" fn virtual_waveguide_frame_size() -> usize {
    size_of::<VirtualWaveguideFrame64B>()
}

#[cfg(not(test))]
#[panic_handler]
fn panic(_info: &core::panic::PanicInfo) -> ! {
    loop {}
}

#[cfg(not(test))]
#[allow(unsafe_code)]
#[allow(unsafe_code)]
#[allow(unsafe_code)]
#[no_mangle]
pub extern "C" fn rust_eh_personality() {}
