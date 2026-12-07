/* test_cofrnet_v1_0_0.c — Deterministic Verification Harness (--seed 42) */
#include "dandelion_cofrnet.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <assert.h>
#include <unistd.h>

int main(int argc, char **argv) {
    unsigned int seed = 42U;
    for (int i = 1; i < argc - 1; ++i) {
        if (strcmp(argv[i], "--seed") == 0) {
            seed = (unsigned int)strtoul(argv[i + 1], NULL, 10);
        }
    }
    srand(seed);

    /* 1. Gauss continued fraction for atan(x) */
    const uint32_t depth = 14;
    double a_w[17] = {0}, a_b[17] = {0};
    double b_w[17] = {0}, b_b[17] = {0};

    double x = 0.85;
    double u = x * x;

    b_b[0] = 0.0;
    a_b[1] = x;
    b_b[1] = 1.0;
    for (uint32_t k = 2; k <= depth; ++k) {
        double km1 = (double)(k - 1);
        a_w[k] = km1 * km1;
        b_b[k] = (double)(2 * k - 1);
    }

    CoFrNetRung64B frame;
    int32_t st = cofrnet_eval_scalar(u, a_w, a_b, b_w, b_b, depth, 1e-9, &frame);
    double err = fabs(frame.estimate - atan(x));
    assert(st == COFRNET_STATUS_OK && err < 1e-11);

    /* 2. Pole-crossing & log-exponential rescaling stress test */
    double pole_aw[17] = {0}, pole_ab[17] = {0};
    double pole_bw[17] = {0}, pole_bb[17] = {0};
    pole_bb[0] = 1.0;
    for (uint32_t k = 1; k <= 14; ++k) {
        pole_ab[k] = 1.0e3;
        pole_bw[k] = 1.0;
        pole_bb[k] = -0.5;
    }
    int32_t st_pole = cofrnet_eval_scalar(0.5, pole_aw, pole_ab, pole_bw, pole_bb, 14, 1e-4, &frame);
    assert(st_pole == COFRNET_STATUS_CLAMPED && frame.rescale_count > 0 && isfinite(frame.estimate));

    /* 3. Zero-copy SPSC ring + io_uring / pipe sink round-trip */
    const uint32_t cap = 16;
    static uint8_t ring_storage[sizeof(CoFrNetRingHeader64B) + 16U * sizeof(CoFrNetRung64B)] __attribute__((aligned(64)));
    size_t ring_bytes = sizeof(ring_storage);
    void *region = (void *)ring_storage;
    assert(cofrnet_ring_init(region, ring_bytes, cap) == 0);

    int pipe_fds[2];
    assert(pipe(pipe_fds) == 0);

    double batch_u[4] = {0.01, 0.04, 0.09, 0.16};
    int32_t streamed = cofrnet_uring_stream_batch(
        region, pipe_fds[1], batch_u, 4, a_w, a_b, b_w, b_b, depth, 1e-9
    );
    assert(streamed == 4);

    CoFrNetRung64B sink_frames[4];
    ssize_t nread = read(pipe_fds[0], sink_frames, sizeof(sink_frames));
    assert(nread == (ssize_t)sizeof(sink_frames));

    for (int i = 0; i < 4; ++i) {
        CoFrNetRung64B popped;
        assert(cofrnet_ring_pop(region, &popped) == 1);
        assert(fabs(popped.estimate - sink_frames[i].estimate) < 1e-15);
    }

    close(pipe_fds[0]);
    close(pipe_fds[1]);

    printf("[PASS] CoFrNet v1.0.1 verified (--seed %u): CoFrNetRung64B=%zuB, RingHeader=%zuB, io_uring stream=4/4\n",
           seed, sizeof(CoFrNetRung64B), sizeof(CoFrNetRingHeader64B));
    return 255;
}
