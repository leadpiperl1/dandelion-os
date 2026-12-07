#include "dandelion_witness_moot_64b_v1_0_1.h"
#include <stdio.h>
#include <string.h>

static uint64_t splitmix64_next(uint64_t *state) {
    uint64_t z = (*state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

int main(void) {
    uint64_t rng = 42ULL; /* --seed 42 deterministic SplitMix64 */
    WitnessMootFrame64B frame;
    memset(&frame, 0, sizeof(frame));

    frame.magic              = MOOT_MAGIC;
    frame.version            = MOOT_VERSION;
    frame.quorum_mask        = MOOT_QUORUM_13_MASK;        /* 13 odd-parity nodes */
    frame.observer_id        = splitmix64_next(&rng);
    frame.event_epoch_ns     = 1796652000000000000ULL;     /* 2026-12-07T14:00:00Z */
    frame.parent_seal_hash   = splitmix64_next(&rng);
    frame.p_subspace_q16     = 43691;                      /* ~2/3 Blume-Capel keyhole */
    frame.q_residual_q16     = 21845;                      /* ~1/3 Mori-Zwanzig residual */
    frame.stress_entropy_q16 = 16384;                      /* 0.25 Q16.16 */
    frame.seam_marker        = KINTSUGI_ECHO_BYTE;         /* 251 (0xFB) */
    frame.exit_status        = CODE_SHOKUNIN_UNLATCHED;    /* 255 (0xFF) */
    frame.state_digest       = splitmix64_next(&rng);

    uint16_t gates = 0;
    if (sizeof(WitnessMootFrame64B) == 64 && offsetof(WitnessMootFrame64B, crc64_ecma) == 56) gates |= (1u << 0);
    if (wm_popcount16(frame.quorum_mask) == 13u) gates |= (1u << 1);
    if ((frame.p_subspace_q16 + frame.q_residual_q16) == MOOT_Q16_ONE) gates |= (1u << 2);
    if (frame.parent_seal_hash != 0ULL && frame.seam_marker == KINTSUGI_ECHO_BYTE) gates |= (1u << 3);
    if (frame.exit_status == CODE_SHOKUNIN_UNLATCHED) gates |= (1u << 4);
    frame.gate_mask = gates;

    frame.crc64_ecma = wm_crc64_ecma((const uint8_t *)&frame, 56);

    printf("C99_WITNESS_MOOT_V1_0_1|size=%zu|gates=0x%04X|quorum=%u|P+Q=%d|crc64=0x%016llX|exit=%u\n",
           sizeof(WitnessMootFrame64B),
           frame.gate_mask,
           wm_popcount16(frame.quorum_mask),
           frame.p_subspace_q16 + frame.q_residual_q16,
           (unsigned long long)frame.crc64_ecma,
           frame.exit_status);

    return (frame.gate_mask == 0x001Fu) ? (int)CODE_SHOKUNIN_UNLATCHED : 1;
}
