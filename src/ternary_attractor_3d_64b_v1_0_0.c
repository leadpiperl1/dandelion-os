/*
 * ternary_attractor_3d_64b_v1_0_0.c
 * Dandelion v5.7.0 — 3D Balanced-Ternary Strange-Attractor Lattice (3x3x3 Torus)
 * Pure ISO C99, zero floating-point arithmetic, zero heap, exact 64-byte ABI.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DIM_L  3
#define VOX_N  27

typedef struct {
    int8_t   grid[VOX_N];     /* 27B: balanced ternary {-1, 0, +1} on 3x3x3 torus */
    int8_t   vel[VOX_N];      /* 27B: discrete local momentum {-1, 0, +1} */
    int8_t   coupling_k;      /*  1B: 6-neighbor von Neumann coupling gain */
    int8_t   damping_gamma;   /*  1B: Landauer damping coefficient */
    uint16_t step_count;      /*  2B: iteration counter (offset 56) */
    uint16_t l1_divergence;   /*  2B: L1 distance to 1-trit perturbed twin (offset 58) */
    uint32_t state_hash;      /*  4B: FNV-1a 32-bit hash of (grid, vel) (offset 60) */
} TernaryLattice3DFrame64B;

/* Strict C99 compile-time 64-byte ABI assertion */
typedef char assert_3d_frame_is_64_bytes[(sizeof(TernaryLattice3DFrame64B) == 64) ? 1 : -1];

static inline int8_t sgn_trit(int32_t x) {
    return (int8_t)((x > 0) - (x < 0));
}

static inline int idx3d(int x, int y, int z) {
    int mx = (x + DIM_L) % DIM_L;
    int my = (y + DIM_L) % DIM_L;
    int mz = (z + DIM_L) % DIM_L;
    return (mx * DIM_L + my) * DIM_L + mz;
}

static uint32_t fnv1a_state(const int8_t grid[VOX_N], const int8_t vel[VOX_N]) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < VOX_N; ++i) {
        int tmp = grid[i] + 1;
        h ^= (uint8_t)tmp;
        h *= 16777619u;
    }
    for (int i = 0; i < VOX_N; ++i) {
        int tmp = vel[i] + 1;
        h ^= (uint8_t)tmp;
        h *= 16777619u;
    }
    return h;
}

static void step_3d(int8_t grid[VOX_N], int8_t vel[VOX_N],
                    int8_t k, int8_t gamma) {
    int8_t next_g[VOX_N];
    int8_t next_v[VOX_N];
    for (int x = 0; x < DIM_L; ++x) {
        for (int y = 0; y < DIM_L; ++y) {
            for (int z = 0; z < DIM_L; ++z) {
                int i = (x * DIM_L + y) * DIM_L + z;
                int32_t nbrs = (int32_t)grid[idx3d(x - 1, y, z)] +
                               (int32_t)grid[idx3d(x + 1, y, z)] +
                               (int32_t)grid[idx3d(x, y - 1, z)] +
                               (int32_t)grid[idx3d(x, y + 1, z)] +
                               (int32_t)grid[idx3d(x, y, z - 1)] +
                               (int32_t)grid[idx3d(x, y, z + 1)];
                int32_t fold = (int32_t)grid[idx3d(x + 1, y + 2, z + 1)] *
                               (int32_t)grid[idx3d(x + 2, y + 1, z + 2)];
                int32_t drive = (int32_t)k * nbrs - (int32_t)gamma * (int32_t)grid[i]
                                + (int32_t)vel[i] + fold;
                next_v[i] = sgn_trit(drive);
                next_g[i] = sgn_trit((int32_t)grid[i] + (int32_t)next_v[i]);
            }
        }
    }
    memcpy(grid, next_g, VOX_N);
    memcpy(vel, next_v, VOX_N);
}

static int32_t compute_energy(const int8_t grid[VOX_N], const int8_t vel[VOX_N]) {
    int32_t e = 0;
    for (int x = 0; x < DIM_L; ++x) {
        for (int y = 0; y < DIM_L; ++y) {
            for (int z = 0; z < DIM_L; ++z) {
                int i = (x * DIM_L + y) * DIM_L + z;
                int32_t dx = (int32_t)grid[i] - (int32_t)grid[idx3d(x + 1, y, z)];
                int32_t dy = (int32_t)grid[i] - (int32_t)grid[idx3d(x, y + 1, z)];
                int32_t dz = (int32_t)grid[i] - (int32_t)grid[idx3d(x, y, z + 1)];
                e += dx * dx + dy * dy + dz * dz + (int32_t)vel[i] * (int32_t)vel[i];
            }
        }
    }
    return e;
}

static uint16_t compute_l1(const int8_t a[VOX_N], const int8_t b[VOX_N]) {
    uint16_t d = 0;
    for (int i = 0; i < VOX_N; ++i) {
        int32_t diff = (int32_t)a[i] - (int32_t)b[i];
        d += (uint16_t)(diff < 0 ? -diff : diff);
    }
    return d;
}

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
    int8_t k      = (argc > 2) ? (int8_t)atoi(argv[2]) : 0;
    int8_t gamma  = (argc > 3) ? (int8_t)atoi(argv[3]) : 0;
    int steps     = (argc > 4) ? atoi(argv[4]) : 256;

    TernaryLattice3DFrame64B frame;
    memset(&frame, 0, sizeof(frame));
    frame.coupling_k    = k;
    frame.damping_gamma = gamma;

    uint32_t rng = seed ? seed : 42u;
    for (int i = 0; i < VOX_N; ++i) {
        frame.grid[i] = (int8_t)((int32_t)(xorshift32(&rng) % 3u) - 1);
        frame.vel[i]  = (int8_t)((int32_t)(xorshift32(&rng) % 3u) - 1);
    }

    int8_t twin_g[VOX_N], twin_v[VOX_N];
    memcpy(twin_g, frame.grid, VOX_N);
    memcpy(twin_v, frame.vel, VOX_N);
    /* Perturb center voxel (1,1,1) -> index 13 by exactly 1 trit */
    twin_g[13] = (twin_g[13] == 1) ? 0 : (int8_t)(twin_g[13] + 1);

    uint16_t max_l1 = 0;
    for (int s = 1; s <= steps; ++s) {
        step_3d(frame.grid, frame.vel, k, gamma);
        step_3d(twin_g, twin_v, k, gamma);
        frame.step_count    = (uint16_t)s;
        frame.l1_divergence = compute_l1(frame.grid, twin_g);
        if (frame.l1_divergence > max_l1) max_l1 = frame.l1_divergence;
    }

    int32_t energy    = compute_energy(frame.grid, frame.vel);
    frame.state_hash  = fnv1a_state(frame.grid, frame.vel);
    uint32_t twin_h   = fnv1a_state(twin_g, twin_v);

    printf("ABI_BYTES=%zu SEED=%u K=%d GAMMA=%d STEPS=%d L1_FINAL=%u L1_MAX=%u ENERGY=%d HASH=%08x TWIN=%08x\n",
           sizeof(frame), seed, (int)k, (int)gamma, steps,
           (unsigned)frame.l1_divergence, (unsigned)max_l1,
           energy, frame.state_hash, twin_h);
    return 0;
}
