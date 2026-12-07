# DandelionCoFrNet.jl — v1.0.0
# Julia 1.12 Multiple Dispatch + Zero-Copy Mmap/io_uring Ring Consumer

module DandelionCoFrNet

using Mmap

export CoFrNetRung64B, CoFrNetRingHeader64B, ContinuantLadder, CoFrNetZeroCopyRing
export eval_ladder, eval_ladder!, push_ring!, pop_ring!, stream_uring_batch!

const LIB_COFRNET = joinpath(@__DIR__, "libdandelion_cofrnet.so")
const COFRNET_RING_MAGIC = 0x434f4652

struct CoFrNetRung64B
    p_prev2::Float64
    p_prev1::Float64
    q_prev2::Float64
    q_prev1::Float64
    estimate::Float64
    cond_margin::Float64
    shared_exp::Int32
    depth::UInt32
    rescale_count::UInt32
    status::UInt8
    reserved_0::UInt8
    reserved_1::UInt8
    reserved_2::UInt8
end

@assert sizeof(CoFrNetRung64B) == 64 "ABI mismatch: CoFrNetRung64B must be 64 bytes"

struct CoFrNetRingHeader64B
    magic::UInt32
    capacity::UInt32
    mask::UInt32
    flags::UInt32
    head::UInt64
    tail::UInt64
    dropped::UInt64
    pad0::UInt64
    pad1::UInt64
    pad2::UInt64
end

@assert sizeof(CoFrNetRingHeader64B) == 64 "ABI mismatch: CoFrNetRingHeader64B must be 64 bytes"

struct ContinuantLadder{T<:Float64}
    a_w::Vector{T}
    a_b::Vector{T}
    b_w::Vector{T}
    b_b::Vector{T}
    depth::UInt32
    eps_spec::T

    function ContinuantLadder(
        a_w::Vector{Float64},
        a_b::Vector{Float64},
        b_w::Vector{Float64},
        b_b::Vector{Float64};
        eps_spec::Float64 = 1e-6
    )
        depth = UInt32(length(b_w) - 1)
        @assert 1 <= depth <= 16 "Depth must be in 1..16"
        @assert length(a_w) == depth + 1 && length(a_b) == depth + 1
        @assert length(b_b) == depth + 1
        new{Float64}(a_w, a_b, b_w, b_b, depth, eps_spec)
    end
end

mutable struct CoFrNetZeroCopyRing
    backing::Vector{UInt8}
    capacity::UInt32
end

function CoFrNetZeroCopyRing(capacity::Integer = 256)
    cap = UInt32(capacity)
    @assert cap > 0 && (cap & (cap - 1)) == 0 "Capacity must be a power of two"
    total_bytes = 64 + Int(cap) * 64
    buf = zeros(UInt8, total_bytes)
    GC.@preserve buf begin
        rc = ccall(
            (:cofrnet_ring_init, LIB_COFRNET),
            Int32,
            (Ptr{UInt8}, Csize_t, UInt32),
            pointer(buf), Csize_t(total_bytes), cap
        )
        @assert rc == 0 "cofrnet_ring_init failed with code $rc"
    end
    return CoFrNetZeroCopyRing(buf, cap)
end

function eval_ladder(ladder::ContinuantLadder, x::Float64)::CoFrNetRung64B
    frame_ref = Ref{CoFrNetRung64B}()
    GC.@preserve ladder frame_ref begin
        ccall(
            (:cofrnet_eval_scalar, LIB_COFRNET),
            Int32,
            (Float64, Ptr{Float64}, Ptr{Float64}, Ptr{Float64}, Ptr{Float64}, UInt32, Float64, Ref{CoFrNetRung64B}),
            x, pointer(ladder.a_w), pointer(ladder.a_b), pointer(ladder.b_w), pointer(ladder.b_b),
            ladder.depth, ladder.eps_spec, frame_ref
        )
    end
    return frame_ref[]
end

function eval_ladder!(y_out::Vector{Float64}, ladder::ContinuantLadder, x_in::Vector{Float64})::Int32
    @assert length(y_out) == length(x_in)
    GC.@preserve ladder x_in y_out begin
        return ccall(
            (:cofrnet_eval_batch, LIB_COFRNET),
            Int32,
            (Ptr{Float64}, Ptr{Float64}, Csize_t, Ptr{Float64}, Ptr{Float64}, Ptr{Float64}, Ptr{Float64}, UInt32, Float64),
            pointer(x_in), pointer(y_out), Csize_t(length(x_in)),
            pointer(ladder.a_w), pointer(ladder.a_b), pointer(ladder.b_w), pointer(ladder.b_b),
            ladder.depth, ladder.eps_spec
        )
    end
end

function push_ring!(ring::CoFrNetZeroCopyRing, ladder::ContinuantLadder, x::Float64)::Int32
    GC.@preserve ring ladder begin
        return ccall(
            (:cofrnet_ring_push_eval, LIB_COFRNET),
            Int32,
            (Ptr{UInt8}, Float64, Ptr{Float64}, Ptr{Float64}, Ptr{Float64}, Ptr{Float64}, UInt32, Float64),
            pointer(ring.backing), x,
            pointer(ladder.a_w), pointer(ladder.a_b), pointer(ladder.b_w), pointer(ladder.b_b),
            ladder.depth, ladder.eps_spec
        )
    end
end

function pop_ring!(ring::CoFrNetZeroCopyRing)::Union{Nothing, CoFrNetRung64B}
    frame_ref = Ref{CoFrNetRung64B}()
    GC.@preserve ring frame_ref begin
        rc = ccall(
            (:cofrnet_ring_pop, LIB_COFRNET),
            Int32,
            (Ptr{UInt8}, Ref{CoFrNetRung64B}),
            pointer(ring.backing), frame_ref
        )
        return rc == 1 ? frame_ref[] : nothing
    end
end

function stream_uring_batch!(ring::CoFrNetZeroCopyRing, ladder::ContinuantLadder, x_in::Vector{Float64}; sink_fd::Cint = Cint(-1))::Int32
    GC.@preserve ring ladder x_in begin
        return ccall(
            (:cofrnet_uring_stream_batch, LIB_COFRNET),
            Int32,
            (Ptr{UInt8}, Cint, Ptr{Float64}, Csize_t, Ptr{Float64}, Ptr{Float64}, Ptr{Float64}, Ptr{Float64}, UInt32, Float64),
            pointer(ring.backing), sink_fd, pointer(x_in), Csize_t(length(x_in)),
            pointer(ladder.a_w), pointer(ladder.a_b), pointer(ladder.b_w), pointer(ladder.b_b),
            ladder.depth, ladder.eps_spec
        )
    end
end

end # module
