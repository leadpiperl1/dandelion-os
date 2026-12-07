#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define SPECIES_NO   1U
#define SPECIES_CO   2U
#define SPECIES_NH3  3U

#define MAX_HORIZON_PM          10000U
#define MAX_SHIFT_UEV           200000
#define Q32_ONE                 (1ULL << 32)
#define MAGIC_PREFIX_MASK       0xFFFF000000000000ULL
#define MAGIC_PREFIX_PT         0x5054000000000000ULL
#define CODE_SHOKUNIN_UNLATCHED 255

typedef struct __attribute__((aligned(64))) {
    uint64_t magic_timestamp;   /* 0x00..0x07 */
    uint32_t species_id;        /* 0x08..0x0B */
    uint32_t decay_length_pm;   /* 0x0C..0x0F */
    uint32_t terrace_disp_pm;   /* 0x10..0x13 */
    uint32_t terrace_width_pm;  /* 0x14..0x17 */
    int64_t  bloch_phase_q16;   /* 0x18..0x1F */
    uint64_t p_proj_weight_q16; /* 0x20..0x27 */
    uint64_t q_proj_weight_q16; /* 0x28..0x2F */
    int32_t  binding_shift_uev; /* 0x30..0x33 */
    uint32_t fermi_wavevec_q16; /* 0x34..0x37 */
    uint32_t flags_status;      /* 0x38..0x3B */
    uint32_t crc32_checksum;    /* 0x3C..0x3F */
} BlochStepWaveguideFrame64B;

typedef char bsw_assert_size_64[(sizeof(BlochStepWaveguideFrame64B) == 64) ? 1 : -1];
typedef char bsw_assert_crc_off_60[(offsetof(BlochStepWaveguideFrame64B, crc32_checksum) == 60) ? 1 : -1];

static uint32_t crc32_ieee(const uint8_t *data, size_t length) {
    uint32_t crc = 0xFFFFFFFFU;
    for (size_t i = 0; i < length; ++i) {
        crc ^= (uint32_t)data[i];
        for (int j = 0; j < 8; ++j) {
            crc = (crc & 1U) ? ((crc >> 1) ^ 0xEDB88320U) : (crc >> 1);
        }
    }
    return ~crc;
}

static int bsw_verify(const BlochStepWaveguideFrame64B *f) {
    if (!f) return 1;
    if (crc32_ieee((const uint8_t *)f, 60) != f->crc32_checksum) return 1;
    if ((f->magic_timestamp & MAGIC_PREFIX_MASK) != MAGIC_PREFIX_PT) return 1;
    if (f->species_id == SPECIES_NO  && f->decay_length_pm != 4000U) return 1;
    if (f->species_id == SPECIES_CO  && f->decay_length_pm != 6000U) return 1;
    if (f->species_id == SPECIES_NH3 && f->decay_length_pm != 7000U) return 1;
    if (f->species_id < SPECIES_NO || f->species_id > SPECIES_NH3) return 1;
    if (f->terrace_disp_pm > MAX_HORIZON_PM) return 1;
    if (f->binding_shift_uev > MAX_SHIFT_UEV || f->binding_shift_uev < -MAX_SHIFT_UEV) return 1;
    if ((f->p_proj_weight_q16 + f->q_proj_weight_q16) != Q32_ONE) return 1;
    if (f->terrace_width_pm == 0U && f->binding_shift_uev != 0) return 1;
    return 0;
}

int main(void) {
    BlochStepWaveguideFrame64B f;
    memset(&f, 0, sizeof(f));
    f.magic_timestamp   = MAGIC_PREFIX_PT | 1796652000ULL;
    f.species_id        = SPECIES_CO;
    f.decay_length_pm   = 6000U;
    f.terrace_disp_pm   = 1200U;
    f.terrace_width_pm  = 8000U;
    f.bloch_phase_q16   = 123456;
    f.p_proj_weight_q16 = (Q32_ONE * 2ULL) / 3ULL;
    f.q_proj_weight_q16 = Q32_ONE - f.p_proj_weight_q16;
    f.binding_shift_uev = -45000;
    f.fermi_wavevec_q16 = 0x00026666U;
    f.flags_status      = 1U;
    f.crc32_checksum    = crc32_ieee((const uint8_t *)&f, 60);

    int ok = (bsw_verify(&f) == 0);
    printf("C99_BLOCH_STEP_V1_0_1|size=%zu|crc32=0x%08X|verify=%s|exit=%d\n",
           sizeof(BlochStepWaveguideFrame64B), f.crc32_checksum, ok ? "PASS" : "FAIL",
           ok ? CODE_SHOKUNIN_UNLATCHED : 1);
    return ok ? CODE_SHOKUNIN_UNLATCHED : 1;
}
