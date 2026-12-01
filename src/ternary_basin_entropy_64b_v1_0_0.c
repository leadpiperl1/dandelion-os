/*
 * ternary_basin_entropy_64b_v1_0_0.c
 * Dandelion v5.6.0 — Multi-Seed Discrete Lyapunov-Proxy & Basin-Entropy Analyzer
 * Pure ISO C99, zero floating-point arithmetic, zero heap, exact 64-byte ABI.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RING_N    13
#define MAX_SEEDS 256

typedef struct {
    uint32_t base_seed;      /*  4B: base PRNG seed */
    int8_t   coupling_k;     /*  1B: integer ring coupling gain */
    int8_t   damping_gamma;  /*  1B: integer Landauer damping */
    uint16_t num_seeds;      /*  2B: ensemble size M (<= 256) */
    uint16_t steps;          /*  2B: steps per trajectory */
    uint16_t unique_basins;  /*  2B: distinct final attractor hashes */
    uint16_t largest_basin;  /*  2B: max seeds sharing one final hash */
    uint16_t diverged_seeds; /*  2B: seeds with final L1 > 0 */
    uint32_t sum_l1_final;   /*  4B: cumulative final L1 across M seeds */
    uint32_t sum_l1_max;     /*  4B: cumulative peak L1 across M seeds */
    uint32_t sum_basin_sq;   /*  4B: exact sum(c_b^2) collision numerator */
    uint32_t diversity_bps;  /*  4B: 10000 - floor(10000 * sum_c2 / M^2) */
    uint32_t ensemble_hash;  /*  4B: FNV-1a over all M final state hashes */
    uint8_t  reserved[28];   /* 28B: zero-padded to exact 64 bytes */
} TernaryBasinEntropyFrame64B;

/* Strict C99 compile-time 64-byte ABI assertion */
typedef char assert_basin_frame_is_64_bytes[(sizeof(TernaryBasinEntropyFrame64B) == 64) ? 1 : -1];

static inline int8_t sgn_trit(int32_t x) {
    return (int8_t)((x > 0) - (x < 0));
}

static uint32_t xorshift32(uint32_t *state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static uint32_t fnv1a_state(const int8_t phase[RING_N], const int8_t vel[RING_N]) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < RING_N; ++i) {
        int tmp = phase[i] + 1;
        h ^= (uint8_t)tmp;
        h *= 16777619u;
    }
    for (int i = 0; i < RING_N; ++i) {
        int tmp = vel[i] + 1;
        h ^= (uint8_t)tmp;
        h *= 16777619u;
    }
    return h;
}

static void step_ring(int8_t phase[RING_N], int8_t vel[RING_N],
                      int8_t k, int8_t gamma) {
    int8_t next_p[RING_N];
    int8_t next_v[RING_N];
    for (int i = 0; i < RING_N; ++i) {
        int32_t left  = phase[(i + RING_N - 1) % RING_N];
        int32_t right = phase[(i + 1) % RING_N];
        int32_t fold  = (int32_t)phase[(i + 6) % RING_N] * (int32_t)phase[(i + 7) % RING_N];
        int32_t drive = (int32_t)k * (left + right) - (int32_t)gamma * (int32_t)phase[i]
                        + (int32_t)vel[i] + fold;
        next_v[i] = sgn_trit(drive);
        next_p[i] = sgn_trit((int32_t)phase[i] + (int32_t)next_v[i]);
    }
    memcpy(phase, next_p, RING_N);
    memcpy(vel, next_v, RING_N);
}

static uint16_t compute_l1(const int8_t a[RING_N], const int8_t b[RING_N]) {
    uint16_t d = 0;
    for (int i = 0; i < RING_N; ++i) {
        int32_t diff = (int32_t)a[i] - (int32_t)b[i];
        d += (uint16_t)(diff < 0 ? -diff : diff);
    }
    return d;
}

int main(int argc, char **argv) {
    uint32_t base_seed = (argc > 1) ? (uint32_t)strtoul(argv[1], NULL, 10) : 42u;
    int8_t k           = (argc > 2) ? (int8_t)atoi(argv[2]) : 0;
    int8_t gamma       = (argc > 3) ? (int8_t)atoi(argv[3]) : 0;
    int num_seeds      = (argc > 4) ? atoi(argv[4]) : 64;
    int steps          = (argc > 5) ? atoi(argv[5]) : 128;

    if (num_seeds < 1) num_seeds = 1;
    if (num_seeds > MAX_SEEDS) num_seeds = MAX_SEEDS;

    TernaryBasinEntropyFrame64B frame;
    memset(&frame, 0, sizeof(frame));
    frame.base_seed     = base_seed;
    frame.coupling_k    = k;
    frame.damping_gamma = gamma;
    frame.num_seeds     = (uint16_t)num_seeds;
    frame.steps         = (uint16_t)steps;

    uint32_t final_hashes[MAX_SEEDS];
    uint32_t ens_hash = 2166136261u;

    for (int m = 0; m < num_seeds; ++m) {
        uint32_t rng = base_seed + (uint32_t)m * 2654435761u;
        if (rng == 0u) rng = 42u;

        int8_t phase[RING_N], vel[RING_N];
        for (int i = 0; i < RING_N; ++i) {
            phase[i] = (int8_t)((int32_t)(xorshift32(&rng) % 3u) - 1);
            vel[i]   = (int8_t)((int32_t)(xorshift32(&rng) % 3u) - 1);
        }

        int8_t twin_p[RING_N], twin_v[RING_N];
        memcpy(twin_p, phase, RING_N);
        memcpy(twin_v, vel, RING_N);
        twin_p[0] = (twin_p[0] == 1) ? 0 : (int8_t)(twin_p[0] + 1);

        uint16_t max_l1 = 0;
        uint16_t l1 = 0;
        for (int s = 1; s <= steps; ++s) {
            step_ring(phase, vel, k, gamma);
            step_ring(twin_p, twin_v, k, gamma);
            l1 = compute_l1(phase, twin_p);
            if (l1 > max_l1) max_l1 = l1;
        }

        if (l1 > 0u) frame.diverged_seeds++;
        frame.sum_l1_final += (uint32_t)l1;
        frame.sum_l1_max   += (uint32_t)max_l1;

        uint32_t h = fnv1a_state(phase, vel);
        final_hashes[m] = h;
        ens_hash ^= h;
        ens_hash *= 16777619u;
    }

    /* Count unique basins & sum(c_b^2) on stack without malloc */
    uint8_t visited[MAX_SEEDS];
    memset(visited, 0, sizeof(visited));
    for (int i = 0; i < num_seeds; ++i) {
        if (visited[i]) continue;
        uint16_t count = 0;
        for (int j = i; j < num_seeds; ++j) {
            if (final_hashes[j] == final_hashes[i]) {
                visited[j] = 1;
                count++;
            }
        }
        frame.unique_basins++;
        if (count > frame.largest_basin) frame.largest_basin = count;
        frame.sum_basin_sq += (uint32_t)count * (uint32_t)count;
    }

    uint32_t m_sq = (uint32_t)num_seeds * (uint32_t)num_seeds;
    frame.diversity_bps = 10000u - (frame.sum_basin_sq * 10000u) / m_sq;
    frame.ensemble_hash = ens_hash;

    printf("ABI_BYTES=%zu SEED=%u K=%d GAMMA=%d M=%u STEPS=%u UNIQUE=%u LARGEST=%u DIVERGED=%u SUM_L1_FIN=%u SUM_L1_MAX=%u DIV_BPS=%u ENS_HASH=%08x\n",
           sizeof(frame), base_seed, (int)k, (int)gamma,
           (unsigned)frame.num_seeds, (unsigned)frame.steps,
           (unsigned)frame.unique_basins, (unsigned)frame.largest_basin,
           (unsigned)frame.diverged_seeds, frame.sum_l1_final,
           frame.sum_l1_max, frame.diversity_bps, frame.ensemble_hash);
    return 0;
}
