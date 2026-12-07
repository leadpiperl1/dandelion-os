/* dandelion_cofrnet.c — v1.0.1
 * Continuant-Stabilized Rational Approximation & Linux io_uring Fixed-Buffer Streamer
 */
#define _GNU_SOURCE
#include "dandelion_cofrnet.h"
#include <math.h>
#include <float.h>
#include <string.h>
#include <stdatomic.h>
#include <unistd.h>

#if defined(__linux__)
#include <sys/syscall.h>
#include <sys/mman.h>
#include <sys/uio.h>
#include <linux/io_uring.h>
#endif

static inline double spectral_clamp(double b, double eps_spec, uint8_t *status_flag) {
    double mag = fabs(b);
    if (mag < eps_spec) {
        *status_flag = COFRNET_STATUS_CLAMPED;
        return (b >= 0.0) ? eps_spec : -eps_spec;
    }
    return b;
}

int32_t cofrnet_eval_scalar(
    double x,
    const double * restrict a_w,
    const double * restrict a_b,
    const double * restrict b_w,
    const double * restrict b_b,
    uint32_t depth,
    double eps_spec,
    CoFrNetRung64B * restrict out_frame
) {
    if (depth == 0 || depth > COFRNET_MAX_DEPTH || !out_frame) {
        if (out_frame) out_frame->status = COFRNET_STATUS_DIV_ZERO;
        return COFRNET_STATUS_DIV_ZERO;
    }

    uint8_t status = COFRNET_STATUS_OK;
    double b0 = b_w[0] * x + b_b[0];

    double p_prev2 = 1.0;
    double p_prev1 = b0;
    double q_prev2 = 0.0;
    double q_prev1 = 1.0;

    int32_t shared_exp = 0;
    uint32_t rescale_count = 0;
    double min_margin = DBL_MAX;

    for (uint32_t k = 1; k <= depth; ++k) {
        double ak = a_w[k] * x + a_b[k];
        double bk_raw = b_w[k] * x + b_b[k];
        double raw_mag = fabs(bk_raw);
        if (raw_mag < min_margin) {
            min_margin = raw_mag;
        }
        double bk = spectral_clamp(bk_raw, eps_spec, &status);

        double p_curr = bk * p_prev1 + ak * p_prev2;
        double q_curr = bk * q_prev1 + ak * q_prev2;

        double peak = fmax(fabs(p_curr), fabs(q_curr));
        if (peak > 1.0e12 || (peak > 0.0 && peak < 1.0e-12)) {
            int exp_shift = 0;
            frexp(peak, &exp_shift);
            p_curr  = ldexp(p_curr,  -exp_shift);
            q_curr  = ldexp(q_curr,  -exp_shift);
            p_prev1 = ldexp(p_prev1, -exp_shift);
            q_prev1 = ldexp(q_prev1, -exp_shift);
            shared_exp += exp_shift;
            rescale_count++;
        }

        p_prev2 = p_prev1;
        p_prev1 = p_curr;
        q_prev2 = q_prev1;
        q_prev1 = q_curr;
    }

    double estimate = 0.0;
    if (fabs(q_prev1) < DBL_MIN) {
        status = COFRNET_STATUS_DIV_ZERO;
        estimate = 0.0;
    } else {
        estimate = p_prev1 / q_prev1;
    }

    out_frame->p_prev2       = p_prev2;
    out_frame->p_prev1       = p_prev1;
    out_frame->q_prev2       = q_prev2;
    out_frame->q_prev1       = q_prev1;
    out_frame->estimate      = estimate;
    out_frame->cond_margin   = min_margin;
    out_frame->shared_exp    = shared_exp;
    out_frame->depth         = depth;
    out_frame->rescale_count = rescale_count;
    out_frame->status        = status;
    out_frame->reserved[0]   = 0;
    out_frame->reserved[1]   = 0;
    out_frame->reserved[2]   = 0;

    return (int32_t)status;
}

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
) {
    CoFrNetRung64B frame;
    int32_t worst_status = COFRNET_STATUS_OK;

    for (size_t i = 0; i < len; ++i) {
        int32_t st = cofrnet_eval_scalar(
            x_in[i], a_w, a_b, b_w, b_b, depth, eps_spec, &frame
        );
        y_out[i] = frame.estimate;
        if (st > worst_status) {
            worst_status = st;
        }
    }
    return worst_status;
}

int32_t cofrnet_ring_init(
    void *mapped_region,
    size_t region_bytes,
    uint32_t slot_capacity
) {
    if (!mapped_region || slot_capacity == 0 || (slot_capacity & (slot_capacity - 1)) != 0) {
        return -1;
    }
    size_t required = sizeof(CoFrNetRingHeader64B) + (size_t)slot_capacity * sizeof(CoFrNetRung64B);
    if (region_bytes < required) {
        return -2;
    }
    memset(mapped_region, 0, required);
    CoFrNetRingHeader64B *hdr = (CoFrNetRingHeader64B *)mapped_region;
    hdr->magic    = COFRNET_RING_MAGIC;
    hdr->capacity = slot_capacity;
    hdr->mask     = slot_capacity - 1;
    hdr->flags    = 0;
    atomic_store_explicit((_Atomic uint64_t *)&hdr->head, 0ULL, memory_order_relaxed);
    atomic_store_explicit((_Atomic uint64_t *)&hdr->tail, 0ULL, memory_order_release);
    return 0;
}

int32_t cofrnet_ring_push_eval(
    void *mapped_region,
    double x,
    const double * restrict a_w,
    const double * restrict a_b,
    const double * restrict b_w,
    const double * restrict b_b,
    uint32_t depth,
    double eps_spec
) {
    CoFrNetRingHeader64B *hdr = (CoFrNetRingHeader64B *)mapped_region;
    if (!hdr || hdr->magic != COFRNET_RING_MAGIC) {
        return -1;
    }
    uint64_t head = atomic_load_explicit((_Atomic uint64_t *)&hdr->head, memory_order_relaxed);
    uint64_t tail = atomic_load_explicit((_Atomic uint64_t *)&hdr->tail, memory_order_acquire);

    if ((head - tail) >= (uint64_t)hdr->capacity) {
        hdr->dropped++;
        return -3; /* Ring full backpressure */
    }

    CoFrNetRung64B *slots = (CoFrNetRung64B *)((uint8_t *)mapped_region + sizeof(CoFrNetRingHeader64B));
    CoFrNetRung64B *target = &slots[head & (uint64_t)hdr->mask];

    int32_t st = cofrnet_eval_scalar(x, a_w, a_b, b_w, b_b, depth, eps_spec, target);
    atomic_store_explicit((_Atomic uint64_t *)&hdr->head, head + 1ULL, memory_order_release);
    return st;
}

int32_t cofrnet_ring_pop(
    void *mapped_region,
    CoFrNetRung64B * restrict out_frame
) {
    CoFrNetRingHeader64B *hdr = (CoFrNetRingHeader64B *)mapped_region;
    if (!hdr || hdr->magic != COFRNET_RING_MAGIC || !out_frame) {
        return -1;
    }
    uint64_t tail = atomic_load_explicit((_Atomic uint64_t *)&hdr->tail, memory_order_relaxed);
    uint64_t head = atomic_load_explicit((_Atomic uint64_t *)&hdr->head, memory_order_acquire);

    if (tail == head) {
        return 0; /* Empty */
    }

    const CoFrNetRung64B *slots = (const CoFrNetRung64B *)((const uint8_t *)mapped_region + sizeof(CoFrNetRingHeader64B));
    *out_frame = slots[tail & (uint64_t)hdr->mask];
    atomic_store_explicit((_Atomic uint64_t *)&hdr->tail, tail + 1ULL, memory_order_release);
    return 1; /* 1 frame popped */
}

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
) {
    CoFrNetRingHeader64B *hdr = (CoFrNetRingHeader64B *)mapped_region;
    if (!hdr || hdr->magic != COFRNET_RING_MAGIC) {
        return -1;
    }

    size_t pushed = 0;
    for (size_t i = 0; i < len; ++i) {
        int32_t st = cofrnet_ring_push_eval(mapped_region, x_in[i], a_w, a_b, b_w, b_b, depth, eps_spec);
        if (st < 0) break;
        pushed++;
    }

    if (sink_fd < 0 || pushed == 0) {
        return (int32_t)pushed;
    }

#if defined(__linux__) && defined(__NR_io_uring_setup) && defined(__NR_io_uring_enter)
    struct io_uring_params p;
    memset(&p, 0, sizeof(p));
    int ring_fd = (int)syscall(__NR_io_uring_setup, 8U, &p);
    if (ring_fd >= 0) {
        size_t sq_sz = p.sq_off.array + p.sq_entries * sizeof(uint32_t);
        size_t cq_sz = p.cq_off.cqes + p.cq_entries * sizeof(struct io_uring_cqe);
        size_t ring_sz = (sq_sz > cq_sz) ? sq_sz : cq_sz;

        uint8_t *sq_ptr = mmap(NULL, ring_sz, PROT_READ | PROT_WRITE,
                               MAP_SHARED | MAP_POPULATE, ring_fd, IORING_OFF_SQ_RING);
        struct io_uring_sqe *sqes = mmap(NULL, p.sq_entries * sizeof(struct io_uring_sqe),
                                         PROT_READ | PROT_WRITE,
                                         MAP_SHARED | MAP_POPULATE, ring_fd, IORING_OFF_SQES);

        if (sq_ptr != MAP_FAILED && sqes != MAP_FAILED) {
            size_t total_bytes = sizeof(CoFrNetRingHeader64B) + (size_t)hdr->capacity * sizeof(CoFrNetRung64B);
            struct iovec iov = { .iov_base = mapped_region, .iov_len = total_bytes };
            int reg_ok = (int)syscall(__NR_io_uring_register, ring_fd, IORING_REGISTER_BUFFERS, &iov, 1U);

            uint32_t *sq_tail = (uint32_t *)(sq_ptr + p.sq_off.tail);
            uint32_t *sq_mask = (uint32_t *)(sq_ptr + p.sq_off.ring_mask);
            uint32_t *sq_array = (uint32_t *)(sq_ptr + p.sq_off.array);

            uint32_t tail = *sq_tail;
            uint32_t idx = tail & *sq_mask;
            struct io_uring_sqe *sqe = &sqes[idx];
            memset(sqe, 0, sizeof(*sqe));

            CoFrNetRung64B *slots = (CoFrNetRung64B *)((uint8_t *)mapped_region + sizeof(CoFrNetRingHeader64B));
            size_t write_bytes = pushed * sizeof(CoFrNetRung64B);

            if (reg_ok == 0) {
                hdr->flags |= 1U;
                sqe->opcode    = IORING_OP_WRITE_FIXED;
                sqe->buf_index = 0;
            } else {
                sqe->opcode    = IORING_OP_WRITE;
            }
            sqe->fd   = sink_fd;
            sqe->addr = (uint64_t)(uintptr_t)slots;
            sqe->len  = (uint32_t)write_bytes;
            sqe->off  = (uint64_t)-1; /* Current file offset / stream pipe */

            sq_array[idx] = idx;
            atomic_store_explicit((_Atomic uint32_t *)sq_tail, tail + 1U, memory_order_release);

            syscall(__NR_io_uring_enter, ring_fd, 1U, 1U, IORING_ENTER_GETEVENTS, NULL, 0UL);
        }
        if (sqes != MAP_FAILED) munmap(sqes, p.sq_entries * sizeof(struct io_uring_sqe));
        if (sq_ptr != MAP_FAILED) munmap(sq_ptr, ring_sz);
        close(ring_fd);
        return (int32_t)pushed;
    }
#endif
    /* POSIX fallback if io_uring is restricted by container seccomp */
    CoFrNetRung64B *slots = (CoFrNetRung64B *)((uint8_t *)mapped_region + sizeof(CoFrNetRingHeader64B));
    ssize_t wr = write(sink_fd, slots, pushed * sizeof(CoFrNetRung64B));
    (void)wr;
    return (int32_t)pushed;
}
