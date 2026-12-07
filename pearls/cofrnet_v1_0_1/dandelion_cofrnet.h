/* dandelion_cofrnet.h — v1.0.0
 * Continuant-Stabilized Rational Approximation Kernel & io_uring Telemetry Ring
 * C99 ABI-compatible with no_std Rust & Julia 1.12 ccall (64-byte L1 cache-line parity).
 */
#ifndef DANDELION_COFRNET_H
#define DANDELION_COFRNET_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define COFRNET_MAX_DEPTH       16
#define COFRNET_STATUS_OK       0
#define COFRNET_STATUS_CLAMPED  1
#define COFRNET_STATUS_DIV_ZERO 253  /* Byte 253 fail-closed sentinel */
#define COFRNET_RING_MAGIC      0x434F4652U /* "COFR" */

/* 64-byte L1 cache-line aligned continuant state & telemetry frame */
typedef struct __attribute__((aligned(64))) {
    double   p_prev2;          /* P_{k-2} normalized mantissa (8 B) */
    double   p_prev1;          /* P_{k-1} normalized mantissa (8 B) */
    double   q_prev2;          /* Q_{k-2} normalized mantissa (8 B) */
    double   q_prev1;          /* Q_{k-1} normalized mantissa (8 B) */
    double   estimate;         /* Terminal ratio P_N / Q_N      (8 B) */
    double   cond_margin;      /* Min |b_k| spectral margin   (8 B) */
    int32_t  shared_exp;       /* Common log2 scale exponent  (4 B) */
    uint32_t depth;            /* Active ladder depth N       (4 B) */
    uint32_t rescale_count;    /* Number of ldexp normalizations (4 B) */
    uint8_t  status;           /* 0 = OK, 1 = Clamped, 253 = Fail-closed */
    uint8_t  reserved[3];      /* Explicit padding to 64 B    (3 B) */
} CoFrNetRung64B;

_Static_assert(sizeof(CoFrNetRung64B) == 64, "CoFrNetRung64B must be exactly 64 bytes");

/* 64-byte L1 cache-line aligned SPSC ring header for zero-copy DMA-BUF / io_uring */
typedef struct __attribute__((aligned(64))) {
    uint32_t magic;            /* COFRNET_RING_MAGIC (4 B) */
    uint32_t capacity;         /* Power-of-two slot count (4 B) */
    uint32_t mask;             /* capacity - 1 (4 B) */
    uint32_t flags;            /* 1 = io_uring fixed buffer active (4 B) */
    uint64_t head;             /* Producer write index (8 B) */
    uint64_t tail;             /* Consumer read index (8 B) */
    uint64_t dropped;          /* Backpressure drop counter (8 B) */
    uint8_t  reserved[24];     /* Explicit padding to 64 B (24 B) */
} CoFrNetRingHeader64B;

_Static_assert(sizeof(CoFrNetRingHeader64B) == 64, "CoFrNetRingHeader64B must be exactly 64 bytes");

/* Evaluate single continuant rational ladder */
int32_t cofrnet_eval_scalar(
    double x,
    const double * restrict a_w,
    const double * restrict a_b,
    const double * restrict b_w,
    const double * restrict b_b,
    uint32_t depth,
    double eps_spec,
    CoFrNetRung64B * restrict out_frame
);

/* Batch evaluation over contiguous input buffer */
int32_t cofrnet_eval_batch(
    const double * restrict x_in,
    double * restrict y_out,
    size_t len,
    const double * restrict a_w,
    const double * restrict a_b,
    const double * restrict b_w,
    const double * restrict b_b,
    uint32_t depth,
    double eps_spec
);

/* Zero-copy SPSC ring buffer & Linux io_uring fixed-buffer telemetry API */
int32_t cofrnet_ring_init(
    void *mapped_region,
    size_t region_bytes,
    uint32_t slot_capacity
);

int32_t cofrnet_ring_push_eval(
    void *mapped_region,
    double x,
    const double * restrict a_w,
    const double * restrict a_b,
    const double * restrict b_w,
    const double * restrict b_b,
    uint32_t depth,
    double eps_spec
);

int32_t cofrnet_ring_pop(
    void *mapped_region,
    CoFrNetRung64B * restrict out_frame
);

/* Stream batch evaluations into ring & flush via Linux io_uring IORING_OP_WRITE_FIXED */
int32_t cofrnet_uring_stream_batch(
    void *mapped_region,
    int sink_fd,
    const double * restrict x_in,
    size_t len,
    const double * restrict a_w,
    const double * restrict a_b,
    const double * restrict b_w,
    const double * restrict b_b,
    uint32_t depth,
    double eps_spec
);

#ifdef __cplusplus
}
#endif

#endif /* DANDELION_COFRNET_H */
