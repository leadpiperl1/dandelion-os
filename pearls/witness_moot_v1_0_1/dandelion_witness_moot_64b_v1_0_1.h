#ifndef DANDELION_WITNESS_MOOT_64B_V1_0_1_H
#define DANDELION_WITNESS_MOOT_64B_V1_0_1_H

#include <stdint.h>
#include <stddef.h>

#define MOOT_MAGIC              0x4D4F4F54u /* "MOOT" */
#define MOOT_VERSION            0x0101u     /* v1.0.1 */
#define MOOT_QUORUM_13_MASK     0x1FFFu     /* 12 + 1 = 13 odd-parity nodes */
#define MOOT_Q16_ONE            65536       /* 1.0 in Q16.16 */
#define KINTSUGI_ECHO_BYTE      251u        /* 0xFB: Preserved divergence seam */
#define CODE_SHOKUNIN_UNLATCHED 255u        /* 0xFF: Open boundary N_max - 1 */

typedef struct __attribute__((aligned(64))) {
    uint32_t magic;              /*  0: 0x4D4F4F54 ("MOOT") */
    uint16_t version;            /*  4: 0x0101 (v1.0.1) */
    uint16_t quorum_mask;        /*  6: 13-bit odd-parity node bitmask (0x1FFF max) */
    uint64_t observer_id;        /*  8: Sovereign node/observer key */
    uint64_t event_epoch_ns;     /* 16: Local monotonic timestamp */
    uint64_t parent_seal_hash;   /* 24: Prior statement hash (append-only, non-erasure) */
    int32_t  p_subspace_q16;     /* 32: Resolved local projection P (Q16.16) */
    int32_t  q_residual_q16;     /* 36: Uncollapsed Mori-Zwanzig Q = I - P (Q16.16) */
    uint32_t stress_entropy_q16; /* 40: Local load / temporal dilation index (Q16.16) */
    uint16_t gate_mask;          /* 44: 5-gate verification bitmask (0x001F) */
    uint8_t  seam_marker;        /* 46: 251 (0xFB) when recall diverges from t_0 */
    uint8_t  exit_status;        /* 47: 255 (CODE_SHOKUNIN_UNLATCHED) */
    uint64_t state_digest;       /* 48: Payload / statement commitment */
    uint64_t crc64_ecma;         /* 56: ECMA-182 CRC64 over bytes [0..55] */
} WitnessMootFrame64B;

typedef char wm_assert_size_64[(sizeof(WitnessMootFrame64B) == 64) ? 1 : -1];
typedef char wm_assert_align_64[(__alignof__(WitnessMootFrame64B) == 64) ? 1 : -1];
typedef char wm_assert_crc_off_56[(offsetof(WitnessMootFrame64B, crc64_ecma) == 56) ? 1 : -1];

static inline uint64_t wm_crc64_ecma(const uint8_t *data, size_t length) {
    uint64_t crc = 0x0000000000000000ULL;
    for (size_t i = 0; i < length; ++i) {
        crc ^= ((uint64_t)data[i]) << 56;
        for (int b = 0; b < 8; ++b) {
            if (crc & 0x8000000000000000ULL) {
                crc = (crc << 1) ^ 0x42F0E1EBA9EA3693ULL;
            } else {
                crc <<= 1;
            }
        }
    }
    return crc;
}

static inline uint16_t wm_popcount16(uint16_t x) {
    uint16_t c = 0;
    while (x) {
        c = (uint16_t)(c + (x & 1u));
        x >>= 1;
    }
    return c;
}

#endif /* DANDELION_WITNESS_MOOT_64B_V1_0_1_H */
