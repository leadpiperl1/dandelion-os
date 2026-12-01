/*
 * ternary_kuramoto_ring_64b_v1_0_0.c
 * Dandelion v5.8.0 — Dual 13-Node Coupled-Ring Discrete Kuramoto Synchronizer
 * Pure ISO C99, zero floating-point arithmetic, zero heap, exact 64-byte ABI.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RING_N  13
#define TOTAL_N (RING_N * 2)

typedef struct {
    int8_t   ring_a[RING_N];  /* 13B: Z_3 phase {-1, 0, +1} on Ring A */
    int8_t   ring_b[RING_N];  /* 13B: Z_3 phase {-1, 0, +1} on Ring B */
    int8_t   omega_a[RING_N]; /* 13B: intrinsic natural frequency Ring A */
    int8_t   omega_b[RING_N]; /* 13B: intrinsic natural frequency Ring B */
    int8_t   k_intra;         /*  1B: intra-ring neighbor coupling gain */
    int8_t   k_inter;         /*  1B: inter-ring A<->B coupling gain */
    uint16_t step_count;      /*  2B: iteration counter (offset 54) */
    uint16_t sync_bps;        /*  2B: exact integer R^2 order param [0..10000] */
    uint16_t cross_l1;        /*  2B: L1 phase separation between Ring A & B */
    uint32_t state_hash;      /*  4B: FNV-1a 32-bit hash of (ring_a, ring_b) */
} TernaryKuramotoRing64B;

/* Strict C99 compile-time 64-byte ABI assertion */
typedef char assert_kuramoto_is_64_bytes[(sizeof(TernaryKuramotoRing64B) == 64) ? 1 : -1];

static inline int8_t sgn_trit(int32_t x) {
    return (int8_t)((x > 0) - (x < 0));
}

/* Discrete sine on Z_3 phase circle {-1, 0, +1} */
static inline int32_t sin_z3(int32_t target, int32_t self) {
    int32_t d = target - self;
    if (d == 1 || d == -2) return 1;
    if (d == -1 || d == 2) return -1;
    return 0;
}

/* Wrap phase step onto Z_3 circle {-1, 0, +1} */
static inline int8_t wrap_z3(int32_t x) {
    if (x > 1)  return -1;
    if (x < -1) return 1;
    return (int8_t)x;
}

static uint32_t xorshift32(uint32_t *state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static uint32_t fnv1a_rings(const int8_t a[RING_N], const int8_t b[RING_N]) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < RING_N; ++i) {
        int tmp = a[i] + 1;
        h ^= (uint8_t)tmp;
        h *= 16777619u;
    }
    for (int i = 0; i < RING_N; ++i) {
        int tmp = b[i] + 1;
        h ^= (uint8_t)tmp;
        h *= 16777619u;
    }
    return h;
}

static void step_dual_ring(int8_t a[RING_N], int8_t b[RING_N],
                           const int8_t oa[RING_N], const int8_t ob[RING_N],
                           int8_t k_intra, int8_t k_inter) {
    int8_t next_a[RING_N];
    int8_t next_b[RING_N];
    for (int i = 0; i < RING_N; ++i) {
        int left  = (i + RING_N - 1) % RING_N;
        int right = (i + 1) % RING_N;

        int32_t intra_a = sin_z3(a[left], a[i]) + sin_z3(a[right], a[i]);
        int32_t inter_a = sin_z3(b[i], a[i]);
        int32_t drive_a = (int32_t)oa[i] + (int32_t)k_intra * intra_a + (int32_t)k_inter * inter_a;
        next_a[i] = wrap_z3((int32_t)a[i] + (int32_t)sgn_trit(drive_a));

        int32_t intra_b = sin_z3(b[left], b[i]) + sin_z3(b[right], b[i]);
        int32_t inter_b = sin_z3(a[i], b[i]);
        int32_t drive_b = (int32_t)ob[i] + (int32_t)k_intra * intra_b + (int32_t)k_inter * inter_b;
        next_b[i] = wrap_z3((int32_t)b[i] + (int32_t)sgn_trit(drive_b));
    }
    memcpy(a, next_a, RING_N);
    memcpy(b, next_b, RING_N);
}

static uint16_t compute_sync_bps(const int8_t a[RING_N], const int8_t b[RING_N]) {
    int32_t c_neg = 0, c_zero = 0, c_pos = 0;
    for (int i = 0; i < RING_N; ++i) {
        if (a[i] < 0) c_neg++; else if (a[i] > 0) c_pos++; else c_zero++;
        if (b[i] < 0) c_neg++; else if (b[i] > 0) c_pos++; else c_zero++;
    }
    int32_t r2 = c_neg * c_neg + c_zero * c_zero + c_pos * c_pos
                 - c_neg * c_zero - c_zero * c_pos - c_pos * c_neg;
    return (uint16_t)(((uint32_t)r2 * 10000u) / (uint32_t)(TOTAL_N * TOTAL_N));
}

static uint16_t compute_cross_l1(const int8_t a[RING_N], const int8_t b[RING_N]) {
    uint16_t d = 0;
    for (int i = 0; i < RING_N; ++i) {
        int32_t diff = (int32_t)a[i] - (int32_t)b[i];
        d += (uint16_t)(diff < 0 ? -diff : diff);
    }
    return d;
}

int main(int argc, char **argv) {
    uint32_t seed  = (argc > 1) ? (uint32_t)strtoul(argv[1], NULL, 10) : 42u;
    int8_t k_intra = (argc > 2) ? (int8_t)atoi(argv[2]) : 1;
    int8_t k_inter = (argc > 3) ? (int8_t)atoi(argv[3]) : 1;
    int steps      = (argc > 4) ? atoi(argv[4]) : 256;

    TernaryKuramotoRing64B frame;
    memset(&frame, 0, sizeof(frame));
    frame.k_intra = k_intra;
    frame.k_inter = k_inter;

    uint32_t rng = seed ? seed : 42u;
    for (int i = 0; i < RING_N; ++i) {
        frame.ring_a[i]  = (int8_t)((int32_t)(xorshift32(&rng) % 3u) - 1);
        frame.ring_b[i]  = (int8_t)((int32_t)(xorshift32(&rng) % 3u) - 1);
        frame.omega_a[i] = (int8_t)((int32_t)(xorshift32(&rng) % 3u) - 1);
        frame.omega_b[i] = (int8_t)((int32_t)(xorshift32(&rng) % 3u) - 1);
    }

    uint16_t max_sync = compute_sync_bps(frame.ring_a, frame.ring_b);
    for (int s = 1; s <= steps; ++s) {
        step_dual_ring(frame.ring_a, frame.ring_b, frame.omega_a, frame.omega_b, k_intra, k_inter);
        frame.step_count = (uint16_t)s;
        uint16_t sb = compute_sync_bps(frame.ring_a, frame.ring_b);
        if (sb > max_sync) max_sync = sb;
    }

    frame.sync_bps   = compute_sync_bps(frame.ring_a, frame.ring_b);
    frame.cross_l1   = compute_cross_l1(frame.ring_a, frame.ring_b);
    frame.state_hash = fnv1a_rings(frame.ring_a, frame.ring_b);

    printf("ABI_BYTES=%zu SEED=%u K_INTRA=%d K_INTER=%d STEPS=%d SYNC_BPS=%u MAX_SYNC=%u CROSS_L1=%u HASH=%08x\n",
           sizeof(frame), seed, (int)k_intra, (int)k_inter, steps,
           (unsigned)frame.sync_bps, (unsigned)max_sync,
           (unsigned)frame.cross_l1, frame.state_hash);
    return 0;
}
