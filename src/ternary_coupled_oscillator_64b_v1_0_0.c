/*
 * ternary_coupled_oscillator_64b_v1_0_0.c
 * Dandelion v5.4.0 — Discrete Balanced-Ternary Coupled Nonlinear Oscillator
 * Pure C99, zero floating-point arithmetic, 64-byte cache-line aligned frame.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RING_N 13

typedef struct {
    int8_t   phase[RING_N];   /* 13B: balanced ternary {-1, 0, +1} */
    int8_t   vel[RING_N];     /* 13B: discrete momentum {-1, 0, +1} */
    int8_t   coupling_k;      /*  1B: integer coupling gain */
    int8_t   damping_gamma;   /*  1B: integer Landauer damping */
    uint16_t step_count;      /*  2B: iteration counter */
    uint16_t l1_divergence;   /*  2B: L1 distance to twin trajectory */
    int32_t  energy_proxy;    /*  4B: discrete ring frustration sum */
    uint32_t state_hash;      /*  4B: FNV-1a 32-bit hash of (phase, vel) */
    uint32_t twin_hash;       /*  4B: FNV-1a 32-bit hash of twin */
    uint8_t  reserved[20];    /* 20B: zero-padded to exact 64 bytes */
} TernaryOscillatorFrame64B;

/* Strict C99 compile-time 64-byte ABI assertion */
typedef char assert_frame_is_64_bytes[(sizeof(TernaryOscillatorFrame64B) == 64) ? 1 : -1];

static inline int8_t sgn_trit(int32_t x) {
    return (int8_t)((x > 0) - (x < 0));
}

static uint32_t fnv1a_state(const int8_t phase[RING_N], const int8_t vel[RING_N]) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < RING_N; ++i) {
        h ^= (uint8_t)(phase[i] + 1);
        h *= 16777619u;
    }
    for (int i = 0; i < RING_N; ++i) {
        h ^= (uint8_t)(vel[i] + 1);
        h *= 16777619u;
    }
    return h;
}

static void step_lattice(int8_t phase[RING_N], int8_t vel[RING_N],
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

static int32_t compute_energy(const int8_t phase[RING_N], const int8_t vel[RING_N]) {
    int32_t e = 0;
    for (int i = 0; i < RING_N; ++i) {
        int32_t diff = (int32_t)phase[i] - (int32_t)phase[(i + 1) % RING_N];
        e += diff * diff + (int32_t)vel[i] * (int32_t)vel[i];
    }
    return e;
}

static uint16_t compute_l1(const int8_t a[RING_N], const int8_t b[RING_N]) {
    uint16_t d = 0;
    for (int i = 0; i < RING_N; ++i) {
        int32_t diff = (int32_t)a[i] - (int32_t)b[i];
        d += (uint16_t)(diff < 0 ? -diff : diff);
    }
    return d;
}

/* Deterministic xorshift32 for --seed parity with Python */
static uint32_t xorshift32(uint32_t *state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

int main(int argc, char **argv) {
    uint32_t seed = (argc > 1) ? (uint32_t)strtoul(argv[1], NULL, 10) : 42u;
    int8_t k      = (argc > 2) ? (int8_t)atoi(argv[2]) : 1;
    int8_t gamma  = (argc > 3) ? (int8_t)atoi(argv[3]) : 1;
    int steps     = (argc > 4) ? atoi(argv[4]) : 256;

    TernaryOscillatorFrame64B frame;
    memset(&frame, 0, sizeof(frame));
    frame.coupling_k    = k;
    frame.damping_gamma = gamma;

    uint32_t rng = seed ? seed : 42u;
    for (int i = 0; i < RING_N; ++i) {
        frame.phase[i] = (int8_t)((int32_t)(xorshift32(&rng) % 3u) - 1);
        frame.vel[i]   = (int8_t)((int32_t)(xorshift32(&rng) % 3u) - 1);
    }

    /* Twin trajectory perturbed by exactly 1 trit at node 0 */
    int8_t twin_p[RING_N], twin_v[RING_N];
    memcpy(twin_p, frame.phase, RING_N);
    memcpy(twin_v, frame.vel, RING_N);
    twin_p[0] = (twin_p[0] == 1) ? 0 : (int8_t)(twin_p[0] + 1);

    uint16_t max_l1 = 0;
    for (int s = 1; s <= steps; ++s) {
        step_lattice(frame.phase, frame.vel, k, gamma);
        step_lattice(twin_p, twin_v, k, gamma);
        frame.step_count    = (uint16_t)s;
        frame.l1_divergence = compute_l1(frame.phase, twin_p);
        if (frame.l1_divergence > max_l1) max_l1 = frame.l1_divergence;
    }

    frame.energy_proxy = compute_energy(frame.phase, frame.vel);
    frame.state_hash   = fnv1a_state(frame.phase, frame.vel);
    frame.twin_hash    = fnv1a_state(twin_p, twin_v);

    printf("ABI_BYTES=%zu SEED=%u K=%d GAMMA=%d STEPS=%d L1_FINAL=%u L1_MAX=%u ENERGY=%d HASH=%08x TWIN=%08x\n",
           sizeof(frame), seed, (int)k, (int)gamma, steps,
           (unsigned)frame.l1_divergence, (unsigned)max_l1,
           frame.energy_proxy, frame.state_hash, frame.twin_hash);
    return 0;
}
