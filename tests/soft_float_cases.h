/* The cases of the integer float library's tests: the operations by number, the processor's
 * own float operations they must reproduce, the generators of operands and the checksums of
 * the results. The generators and checksums exist twice, in C++ here and in WGSL in
 * kSoftFloatKernel below, written side by side so that both sides see the same operands.
 *
 * The reference of every operation is the processor's instruction in the float mode of the
 * vertex stage (zrt_float_mode_enter), with the expressions of base/render/services/zr_scene.cpp
 * where the stage has its own conversions with clamps. Callers must be in that float mode. */
#ifndef ZOHAR_TESTS_SOFT_FLOAT_CASES_H
#define ZOHAR_TESTS_SOFT_FLOAT_CASES_H

#include "render/gpu/zr_soft_float.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <immintrin.h>

namespace sfcase {

enum Op : uint32_t {
    /* One operand. */
    kSqrt = 0,
    kRsqrt,
    kRcp,
    kToI32,
    kToU32,
    kFromI32,
    kColorByte255,
    kColorByte128,
    kColorByte110,
    kClampByte,
    kDepth,
    kAbs,
    kNeg,
    kPositiveOrZero,
    kUnaryCount,
    /* Two operands. */
    kAdd = 32,
    kSub,
    kMul,
    kDiv,
    kLt,
    kLe,
    kGt,
    kGe,
    kEq,
    kLaneMin,
    kBinaryEnd
};

inline bool is_binary(uint32_t op) {
    return op >= kAdd;
}

inline const char *op_name(uint32_t op) {
    switch (op) {
    case kSqrt: return "sqrt";
    case kRsqrt: return "rsqrt";
    case kRcp: return "rcp";
    case kToI32: return "to_i32";
    case kToU32: return "to_u32";
    case kFromI32: return "from_i32";
    case kColorByte255: return "color_byte_255";
    case kColorByte128: return "color_byte_128";
    case kColorByte110: return "color_byte_110";
    case kClampByte: return "clamp_byte";
    case kDepth: return "depth";
    case kAbs: return "abs";
    case kNeg: return "neg";
    case kPositiveOrZero: return "positive_or_zero";
    case kAdd: return "add";
    case kSub: return "sub";
    case kMul: return "mul";
    case kDiv: return "div";
    case kLt: return "lt";
    case kLe: return "le";
    case kGt: return "gt";
    case kGe: return "ge";
    case kEq: return "eq";
    case kLaneMin: return "lane_min";
    default: return "?";
    }
}

inline float as_float(uint32_t bits) {
    float f;
    std::memcpy(&f, &bits, 4);
    return f;
}

inline uint32_t as_bits(float f) {
    uint32_t bits;
    std::memcpy(&bits, &f, 4);
    return bits;
}

/* The domain of to_u32: values whose truncation fits an unsigned 32-bit integer. Outside it
 * the C++ conversion is undefined, and the stage clamps before it converts. */
inline bool to_u32_defined(uint32_t x) {
    const float f = as_float(x);
    return f > -1.0f && f < 4294967296.0f;
}

/* zr_scene.cpp's color_byte, clamp_byte and the depth of stage_positions, as written there. */
inline uint32_t stage_color_byte(float value, float limit) {
    if (!(value < limit))
        value = limit;
    if (value < -2147483520.0f)
        value = -2147483520.0f;
    return static_cast<uint32_t>(static_cast<int32_t>(value)) & 0xFFu;
}

inline uint8_t stage_clamp_byte(float value) {
    if (!(value > 0.0f))
        return 0;
    return value >= 255.0f ? 255 : static_cast<uint8_t>(value);
}

inline uint32_t stage_depth(float sz) {
    return !(sz > 0.0f) ? 0u : sz >= 16777215.0f ? 0xFFFFFFu : static_cast<uint32_t>(sz);
}

/* The processor's result. */
inline uint32_t reference(uint32_t op, uint32_t a_bits, uint32_t b_bits) {
    const float a = as_float(a_bits), b = as_float(b_bits);
    switch (op) {
    case kSqrt: return as_bits(std::sqrt(a));
    case kRsqrt: return as_bits(1.0f / std::sqrt(a));
    case kRcp: return as_bits(1.0f / a);
    case kToI32: return static_cast<uint32_t>(_mm_cvttss_si32(_mm_set_ss(a)));
    case kToU32: return to_u32_defined(a_bits) ? static_cast<uint32_t>(a) : zr_soft_float::to_u32(a_bits);
    case kFromI32: return as_bits(static_cast<float>(static_cast<int32_t>(a_bits)));
    case kColorByte255: return stage_color_byte(a, 255.0f);
    case kColorByte128: return stage_color_byte(a, 128.0f);
    case kColorByte110: return stage_color_byte(a, 110.0f);
    case kClampByte: return stage_clamp_byte(a);
    case kDepth: return stage_depth(a);
    case kAbs: return as_bits(std::fabs(a));
    case kNeg: return as_bits(-a);
    case kPositiveOrZero: return as_bits(a > 0.0f ? a : 0.0f);
    case kAdd: return as_bits(a + b);
    case kSub: return as_bits(a - b);
    case kMul: return as_bits(a * b);
    case kDiv: return as_bits(a / b);
    case kLt: return a < b ? 1u : 0u;
    case kLe: return a <= b ? 1u : 0u;
    case kGt: return a > b ? 1u : 0u;
    case kGe: return a >= b ? 1u : 0u;
    case kEq: return a == b ? 1u : 0u;
    case kLaneMin: return as_bits(a < b ? a : b);
    default: return 0;
    }
}

/* The library's result on the processor (the host twin). */
inline uint32_t twin(uint32_t op, uint32_t a, uint32_t b) {
    namespace sf = zr_soft_float;
    switch (op) {
    case kSqrt: return sf::sqrt(a);
    case kRsqrt: return sf::rsqrt(a);
    case kRcp: return sf::rcp(a);
    case kToI32: return sf::to_i32(a);
    case kToU32: return sf::to_u32(a);
    case kFromI32: return sf::from_i32(a);
    case kColorByte255: return sf::color_byte(a, 0x437f0000u);
    case kColorByte128: return sf::color_byte(a, 0x43000000u);
    case kColorByte110: return sf::color_byte(a, 0x42dc0000u);
    case kClampByte: return sf::clamp_byte(a);
    case kDepth: return sf::depth(a);
    case kAbs: return sf::abs(a);
    case kNeg: return sf::neg(a);
    case kPositiveOrZero: return sf::positive_or_zero(a);
    case kAdd: return sf::add(a, b);
    case kSub: return sf::sub(a, b);
    case kMul: return sf::mul(a, b);
    case kDiv: return sf::div(a, b);
    case kLt: return sf::lt(a, b) ? 1u : 0u;
    case kLe: return sf::le(a, b) ? 1u : 0u;
    case kGt: return sf::gt(a, b) ? 1u : 0u;
    case kGe: return sf::ge(a, b) ? 1u : 0u;
    case kEq: return sf::eq(a, b) ? 1u : 0u;
    case kLaneMin: return sf::lane_min(a, b);
    default: return 0;
    }
}

/* Two NaN operands: the processor returns the first one quietened, but which operand of a + b
 * or a * b the compiler places first is not specified by C++ (the operations commute), so
 * either quietened operand is the reference's result. */
inline bool both_nan(uint32_t op, uint32_t a, uint32_t b) {
    return is_binary(op) && zr_soft_float::is_nan(a) && zr_soft_float::is_nan(b);
}

inline bool agrees(uint32_t op, uint32_t a, uint32_t b, uint32_t got, uint32_t want) {
    if (got == want)
        return true;
    if (both_nan(op, a, b) && op <= kDiv)
        return got == (a | zr_soft_float::kQuiet) || got == (b | zr_soft_float::kQuiet);
    return false;
}

/* ---- Operand generators (also in kSoftFloatKernel) ---- */

enum Set : uint32_t {
    kSetAll = 0,         /* one operand: every bit pattern, chunk * count + local */
    kSetUniform = 1,     /* random bit patterns */
    kSetNearExponent = 2, /* random operands whose exponents differ by at most 30 */
    kSetStructured = 3,  /* every exponent pair, sign pair and pair of 64 mantissa patterns */
    kSetExact = 4,       /* products and quotients that are exact, and their neighbours */
    kSetCancel = 5,      /* operands of equal or nearly equal magnitude */
    kSetUnaryPatterns = 6 /* one operand: every exponent, sign and mantissa pattern */
};

inline const char *set_name(uint32_t set) {
    switch (set) {
    case kSetAll: return "all";
    case kSetUniform: return "uniform";
    case kSetNearExponent: return "near-exponent";
    case kSetStructured: return "structured";
    case kSetExact: return "exact";
    case kSetCancel: return "cancel";
    case kSetUnaryPatterns: return "patterns";
    default: return "?";
    }
}

inline uint32_t hash(uint32_t x) {
    uint32_t s = x * 747796405u + 2891336453u;
    uint32_t w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;
    return (w >> 22u) ^ w;
}

inline uint32_t fmix(uint32_t h) {
    h ^= h >> 16u;
    h *= 0x85ebca6bu;
    h ^= h >> 13u;
    h *= 0xc2b2ae35u;
    h ^= h >> 16u;
    return h;
}

/* 64 mantissa patterns: zero, all ones, each single bit, each run of ones from bit 0, and
 * fixed random ones. */
inline uint32_t pattern(uint32_t k) {
    if (k == 0u)
        return 0u;
    if (k == 1u)
        return 0x7fffffu;
    if (k < 25u)
        return 1u << (k - 2u);
    if (k < 47u)
        return (1u << (k - 24u)) - 1u;
    return hash(k) & 0x7fffffu;
}

inline uint32_t clamp_exp(int32_t e, int32_t lo, int32_t hi) {
    return static_cast<uint32_t>(e < lo ? lo : e > hi ? hi : e);
}

struct Pair {
    uint32_t a, b;
};

inline Pair operands(uint32_t set, uint32_t chunk, uint32_t count, uint32_t local) {
    const uint32_t j = chunk * count + local;
    const uint32_t h0 = hash(local ^ hash(chunk * 16u + set));
    const uint32_t h1 = hash(h0 ^ 0x68e31da4u);
    const uint32_t h2 = hash(h1 ^ 0xb5297a4du);
    const uint32_t h3 = hash(h2 ^ 0x1b56c4e9u);
    Pair p = {h0, h1};
    if (set == kSetAll) {
        p.a = j;
        p.b = 0u;
    } else if (set == kSetNearExponent) {
        const int32_t ea = static_cast<int32_t>((h0 >> 23u) & 0xffu);
        const uint32_t eb = clamp_exp(ea + static_cast<int32_t>(h2 % 61u) - 30, 0, 255);
        p.b = (h1 & 0x807fffffu) | (eb << 23u);
    } else if (set == kSetStructured) {
        p.a = ((j & 1u) << 31u) | (((j >> 14u) & 0xffu) << 23u) | pattern((j >> 2u) & 63u);
        p.b = (((j >> 1u) & 1u) << 31u) | (((j >> 22u) & 0xffu) << 23u) | pattern((j >> 8u) & 63u);
    } else if (set == kSetExact) {
        const uint32_t mq = 0x800u | (h0 & 0x7ffu);
        const uint32_t mb = 0x800u | (h1 & 0x7ffu);
        uint32_t prod = mq * mb;
        if (prod < 0x800000u)
            prod = prod << 1u;
        const uint32_t man = (prod + (h2 & 3u) - 1u) & 0x7fffffu;
        const uint32_t ea = 1u + ((h2 >> 8u) % 254u);
        const uint32_t eb = clamp_exp(static_cast<int32_t>(ea) + static_cast<int32_t>((h2 >> 16u) % 41u) - 20, 1, 254);
        p.a = (h3 & 0x80000000u) | (ea << 23u) | man;
        p.b = ((h3 << 1u) & 0x80000000u) | (eb << 23u) | ((mb << 12u) & 0x7fffffu);
    } else if (set == kSetCancel) {
        const uint32_t ea = (h0 >> 23u) & 0xffu;
        const uint32_t k = h1 % 24u;
        const uint32_t low = (1u << k) - 1u;
        const uint32_t ed = h3 % 3u;
        const uint32_t eb = ea >= ed ? ea - ed : ea;
        const uint32_t man = ((h0 & 0x7fffffu) & ~low) | (h2 & low);
        p.a = h0;
        p.b = ((h0 ^ ((h3 >> 8u) << 31u)) & 0x80000000u) | (eb << 23u) | man;
    } else if (set == kSetUnaryPatterns) {
        p.a = ((j & 1u) << 31u) | (((j >> 7u) & 0xffu) << 23u) | pattern((j >> 1u) & 63u);
        p.b = 0u;
    }
    return p;
}

/* The two checksums of a result: each a bijection of the result for a fixed position, so a
 * single differing result always changes both sums. */
inline uint32_t mix1(uint32_t local, uint32_t r) {
    return fmix(r ^ hash(local));
}

inline uint32_t mix2(uint32_t local, uint32_t r) {
    return fmix((r + hash(local ^ 0x5bd1e995u)) * 0x9e3779b1u);
}

} // namespace sfcase

/* The test kernel: one operation over count operands of a set. Each workgroup adds its share of
 * the two checksums into sums. With store set it also writes every result, for finding the
 * operands of a difference. Appended to the library's source. */
static const char kSoftFloatKernel[] = R"wgsl(
struct Params {
    op: u32,
    kind: u32,
    chunk: u32,
    count: u32,
    store: u32,
    threads: u32,
    pad0: u32,
    pad1: u32,
};

@group(0) @binding(0) var<storage, read> params: Params;
@group(0) @binding(1) var<storage, read_write> sums: array<atomic<u32>, 2>;
@group(0) @binding(2) var<storage, read_write> results: array<u32>;

fn t_hash(x: u32) -> u32 {
    let s = x * 747796405u + 2891336453u;
    let w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;
    return (w >> 22u) ^ w;
}

fn t_fmix(h_in: u32) -> u32 {
    var h = h_in;
    h = h ^ (h >> 16u);
    h = h * 0x85ebca6bu;
    h = h ^ (h >> 13u);
    h = h * 0xc2b2ae35u;
    h = h ^ (h >> 16u);
    return h;
}

fn t_pattern(k: u32) -> u32 {
    if (k == 0u) {
        return 0u;
    }
    if (k == 1u) {
        return 0x7fffffu;
    }
    if (k < 25u) {
        return 1u << (k - 2u);
    }
    if (k < 47u) {
        return (1u << (k - 24u)) - 1u;
    }
    return t_hash(k) & 0x7fffffu;
}

fn t_clamp_exp(e: i32, lo: i32, hi: i32) -> u32 {
    return u32(clamp(e, lo, hi));
}

fn t_operands(kind: u32, chunk: u32, count: u32, idx: u32) -> vec2<u32> {
    let j = chunk * count + idx;
    let h0 = t_hash(idx ^ t_hash(chunk * 16u + kind));
    let h1 = t_hash(h0 ^ 0x68e31da4u);
    let h2 = t_hash(h1 ^ 0xb5297a4du);
    let h3 = t_hash(h2 ^ 0x1b56c4e9u);
    var p = vec2<u32>(h0, h1);
    if (kind == 0u) {
        p = vec2<u32>(j, 0u);
    } else if (kind == 2u) {
        let ea = i32((h0 >> 23u) & 0xffu);
        let eb = t_clamp_exp(ea + i32(h2 % 61u) - 30, 0, 255);
        p.y = (h1 & 0x807fffffu) | (eb << 23u);
    } else if (kind == 3u) {
        p.x = ((j & 1u) << 31u) | (((j >> 14u) & 0xffu) << 23u) | t_pattern((j >> 2u) & 63u);
        p.y = (((j >> 1u) & 1u) << 31u) | (((j >> 22u) & 0xffu) << 23u) | t_pattern((j >> 8u) & 63u);
    } else if (kind == 4u) {
        let mq = 0x800u | (h0 & 0x7ffu);
        let mb = 0x800u | (h1 & 0x7ffu);
        var prod = mq * mb;
        if (prod < 0x800000u) {
            prod = prod << 1u;
        }
        let man = (prod + (h2 & 3u) - 1u) & 0x7fffffu;
        let ea = 1u + ((h2 >> 8u) % 254u);
        let eb = t_clamp_exp(i32(ea) + i32((h2 >> 16u) % 41u) - 20, 1, 254);
        p.x = (h3 & 0x80000000u) | (ea << 23u) | man;
        p.y = ((h3 << 1u) & 0x80000000u) | (eb << 23u) | ((mb << 12u) & 0x7fffffu);
    } else if (kind == 5u) {
        let ea = (h0 >> 23u) & 0xffu;
        let k = h1 % 24u;
        let low = (1u << k) - 1u;
        let ed = h3 % 3u;
        var eb = ea;
        if (ea >= ed) {
            eb = ea - ed;
        }
        let man = ((h0 & 0x7fffffu) & ~low) | (h2 & low);
        p.x = h0;
        p.y = ((h0 ^ ((h3 >> 8u) << 31u)) & 0x80000000u) | (eb << 23u) | man;
    } else if (kind == 6u) {
        p = vec2<u32>(((j & 1u) << 31u) | (((j >> 7u) & 0xffu) << 23u) | t_pattern((j >> 1u) & 63u), 0u);
    }
    return p;
}

fn t_bool(b: bool) -> u32 {
    return select(0u, 1u, b);
}

fn t_apply(op: u32, a: u32, b: u32) -> u32 {
    switch (op) {
        case 0u: { return sf_sqrt(a); }
        case 1u: { return sf_rsqrt(a); }
        case 2u: { return sf_rcp(a); }
        case 3u: { return sf_to_i32(a); }
        case 4u: { return sf_to_u32(a); }
        case 5u: { return sf_from_i32(a); }
        case 6u: { return sf_color_byte(a, 0x437f0000u); }
        case 7u: { return sf_color_byte(a, 0x43000000u); }
        case 8u: { return sf_color_byte(a, 0x42dc0000u); }
        case 9u: { return sf_clamp_byte(a); }
        case 10u: { return sf_depth(a); }
        case 11u: { return sf_abs(a); }
        case 12u: { return sf_neg(a); }
        case 13u: { return sf_positive_or_zero(a); }
        case 32u: { return sf_add(a, b); }
        case 33u: { return sf_sub(a, b); }
        case 34u: { return sf_mul(a, b); }
        case 35u: { return sf_div(a, b); }
        case 36u: { return t_bool(sf_lt(a, b)); }
        case 37u: { return t_bool(sf_le(a, b)); }
        case 38u: { return t_bool(sf_gt(a, b)); }
        case 39u: { return t_bool(sf_ge(a, b)); }
        case 40u: { return t_bool(sf_eq(a, b)); }
        case 41u: { return sf_lane_min(a, b); }
        default: { return 0u; }
    }
}

var<workgroup> w1: array<u32, 256>;
var<workgroup> w2: array<u32, 256>;

@compute @workgroup_size(256)
fn check(@builtin(global_invocation_id) gid: vec3<u32>, @builtin(local_invocation_index) lid: u32) {
    let p = params;
    var s1 = 0u;
    var s2 = 0u;
    for (var idx = gid.x; idx < p.count; idx = idx + p.threads) {
        let o = t_operands(p.kind, p.chunk, p.count, idx);
        let r = t_apply(p.op, o.x, o.y);
        s1 = s1 + t_fmix(r ^ t_hash(idx));
        s2 = s2 + t_fmix((r + t_hash(idx ^ 0x5bd1e995u)) * 0x9e3779b1u);
        if (p.store != 0u) {
            results[idx] = r;
        }
    }
    w1[lid] = s1;
    w2[lid] = s2;
    workgroupBarrier();
    for (var width = 128u; width > 0u; width = width >> 1u) {
        if (lid < width) {
            w1[lid] = w1[lid] + w1[lid + width];
            w2[lid] = w2[lid] + w2[lid + width];
        }
        workgroupBarrier();
    }
    if (lid == 0u) {
        atomicAdd(&sums[0], w1[0]);
        atomicAdd(&sums[1], w2[0]);
    }
}
)wgsl";

#endif
