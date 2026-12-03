#ifndef VIRTUAL_WAVEGUIDE_64B_H
#define VIRTUAL_WAVEGUIDE_64B_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CODE_SHOKUNIN_UNLATCHED 255u
#define LANDAUER_LN3_300K_J     4.56357196e-21

/**
 * Unified 64-byte L1-cache-line telemetry frame for Virtual-Boundary Waveguides.
 * Enforces exact 64-byte size and alignment across Rust #[repr(C, align(64))],
 * ISO C99, and Julia 1.12 ccall.
 */
#if defined(_MSC_VER)
__declspec(align(64))
#endif
typedef struct {
    double  b_perp_x_tesla;       /*  8 B: Transverse B_x (or Graphene B_z proxy) */
    double  b_perp_y_tesla;       /*  8 B: Transverse B_y */
    double  gate_detuning_rad_m;  /*  8 B: Electro-optic Delta-Beta(V_g) barrier */
    double  eta_tl;               /*  8 B: Transverse-to-Longitudinal transfer ratio [0, 1] */
    double  ez_phase_rad;         /*  8 B: Longitudinal E_z phase orientation [-pi, pi] */
    double  mz_leakage_norm;      /*  8 B: Mori-Zwanzig ||Q L P||^2 boundary leakage metric */
    double  dissipation_joules;   /*  8 B: Measured per-symbol energy (>= k_B T ln 3) */
    int8_t  ternary_state;        /*  1 B: -1 (Blue), 0 (Green), +1 (Red) */
    uint8_t regime_flag;          /*  1 B: 0 = Subthreshold/Blocked, 1 = Type-II Virtual Guided */
    uint8_t status_code;          /*  1 B: 0 = OK, 252 = Underwidth, 255 = UNLATCHED */
    uint8_t reserved[5];          /*  5 B: Explicit zero-padding to exact 64 B */
}
#if defined(__GNUC__) || defined(__clang__)
__attribute__((aligned(64)))
#endif
VirtualWaveguideFrame64B;

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert(sizeof(VirtualWaveguideFrame64B) == 64, "VirtualWaveguideFrame64B must be exactly 64 bytes");
_Static_assert(_Alignof(VirtualWaveguideFrame64B) == 64, "VirtualWaveguideFrame64B must be 64-byte aligned");
#endif

typedef struct {
    double gamma_mo;              /* Gyromagnetic coupling constant (m^2 / (V*s)) */
    double epsilon_diag;          /* Unperturbed diagonal relative permittivity */
    double interaction_len_m;     /* Waveguide interaction length L (m) */
    double wavelength_m;          /* Optical carrier wavelength (m) */
    double barrier_width_m;       /* Characteristic electrostatic/EO gradient scale */
    double temperature_k;         /* Operating bath temperature (K) */
} GatedWaveguideConfig;

/**
 * C-ABI entry point for evaluating a gated virtual-boundary waveguide state.
 * Zero heap allocation (malloc == 0). Returns 0 on success, -1 on null pointer.
 */
int32_t evaluate_virtual_waveguide_ffi(
    const GatedWaveguideConfig* cfg,
    double b_x,
    double b_y,
    double delta_beta_vg,
    double measured_loss_fraction,
    double input_pulse_joules,
    VirtualWaveguideFrame64B* out_frame
);

/**
 * Returns sizeof(VirtualWaveguideFrame64B) for runtime FFI ABI parity checks.
 */
size_t virtual_waveguide_frame_size(void);

#ifdef __cplusplus
}
#endif

#endif /* VIRTUAL_WAVEGUIDE_64B_H */
