// Single-precision float operations as functions over 32-bit integer bit patterns.
//
// Each function gives the bits the processor's own instruction gives in the float mode of the
// vertex stage (zrt_float_mode_enter): IEEE binary32, every result rounded toward zero, an
// operand with a zero exponent field read as zero of its sign, a result below the smallest
// normal written as zero of its sign. Infinities and NaNs follow the processor's rules: a NaN
// operand comes back quietened (the first NaN operand when both are NaNs), an invalid
// operation (infinity minus infinity, zero times infinity, zero over zero, infinity over
// infinity, the root of a negative number) gives the default NaN 0xffc00000, a division of a
// nonzero number by zero gives infinity, and an overflow gives the largest finite magnitude,
// which is what rounding toward zero makes of it.
//
// Only integer arithmetic is used, which every shading language defines exactly (wrapping u32
// arithmetic, shifts below 32). No value is ever read as a native float, so no compiler can
// fuse, regroup or round the operations in another way. One call is one operation of the C++
// code that the caller follows, in the same order.
//
// base/render/gpu/zr_soft_float.h is the same algorithm in C++, line for line.

const SF_SIGN: u32 = 0x80000000u;
const SF_ABS: u32 = 0x7fffffffu;
const SF_EXP: u32 = 0x7f800000u;
const SF_MAN: u32 = 0x007fffffu;
const SF_HIDDEN: u32 = 0x00800000u;
const SF_QUIET: u32 = 0x00400000u;
const SF_DEFAULT_NAN: u32 = 0xffc00000u;
const SF_LARGEST: u32 = 0x7f7fffffu;
const SF_ONE: u32 = 0x3f800000u;

fn sf_is_nan(a: u32) -> bool {
    return (a & SF_ABS) > SF_EXP;
}

fn sf_is_inf(a: u32) -> bool {
    return (a & SF_ABS) == SF_EXP;
}

// An operand with a zero exponent field (a zero or a denormal) reads as zero of its sign.
fn sf_daz(a: u32) -> u32 {
    if ((a & SF_EXP) == 0u) {
        return a & SF_SIGN;
    }
    return a;
}

// The NaN result of an operation with a NaN operand: the first NaN operand, quietened.
fn sf_nan2(a: u32, b: u32) -> u32 {
    if (sf_is_nan(a)) {
        return a | SF_QUIET;
    }
    return b | SF_QUIET;
}

// A finite result from its sign, its biased exponent (any value) and a significand with the
// leading one at bit 23. Above the range it is the largest magnitude, below it zero.
fn sf_pack(sign: u32, e: i32, m: u32) -> u32 {
    if (e >= 255) {
        return sign | SF_LARGEST;
    }
    if (e <= 0) {
        return sign;
    }
    return sign | (u32(e) << 23u) | (m & SF_MAN);
}

fn sf_add(a_in: u32, b_in: u32) -> u32 {
    if (sf_is_nan(a_in) || sf_is_nan(b_in)) {
        return sf_nan2(a_in, b_in);
    }
    let a = sf_daz(a_in);
    let b = sf_daz(b_in);
    if (sf_is_inf(a)) {
        if (sf_is_inf(b) && ((a ^ b) & SF_SIGN) != 0u) {
            return SF_DEFAULT_NAN;
        }
        return a;
    }
    if (sf_is_inf(b)) {
        return b;
    }
    // x is the operand of the larger magnitude.
    var x = a;
    var y = b;
    if ((b & SF_ABS) > (a & SF_ABS)) {
        x = b;
        y = a;
    }
    if ((y & SF_ABS) == 0u) {
        if ((x & SF_ABS) == 0u) {
            // Two zeros: -0 only when both are -0.
            return x & y;
        }
        return x;
    }
    let ex = (x >> 23u) & 0xffu;
    let ey = (y >> 23u) & 0xffu;
    // The significands with seven bits below them: the leading one at bit 30.
    let mx = ((x & SF_MAN) | SF_HIDDEN) << 7u;
    var my = ((y & SF_MAN) | SF_HIDDEN) << 7u;
    let d = ex - ey;
    // sticky: bits of y shifted out below the working precision.
    var sticky = 0u;
    if (d >= 32u) {
        my = 0u;
        sticky = 1u;
    } else if (d > 0u) {
        if ((my << (32u - d)) != 0u) {
            sticky = 1u;
        }
        my = my >> d;
    }
    var sum: u32;
    if (((x ^ y) & SF_SIGN) == 0u) {
        // Truncating the sum of the kept bits truncates the exact sum.
        sum = mx + my;
    } else {
        // The exact difference lies just below mx - my when bits were shifted out, and its
        // truncation is that of mx - my - 1.
        sum = mx - my - sticky;
        if (sum == 0u) {
            // x - x is +0 when rounding toward zero.
            return 0u;
        }
    }
    let p = 31u - countLeadingZeros(sum);
    var m: u32;
    if (p >= 23u) {
        m = sum >> (p - 23u);
    } else {
        m = sum << (23u - p);
    }
    return sf_pack(x & SF_SIGN, i32(ex) + i32(p) - 30, m);
}

fn sf_sub(a: u32, b: u32) -> u32 {
    if (sf_is_nan(a) || sf_is_nan(b)) {
        return sf_nan2(a, b);
    }
    return sf_add(a, b ^ SF_SIGN);
}

fn sf_mul(a_in: u32, b_in: u32) -> u32 {
    if (sf_is_nan(a_in) || sf_is_nan(b_in)) {
        return sf_nan2(a_in, b_in);
    }
    let a = sf_daz(a_in);
    let b = sf_daz(b_in);
    let sign = (a ^ b) & SF_SIGN;
    let a_zero = (a & SF_ABS) == 0u;
    let b_zero = (b & SF_ABS) == 0u;
    if (sf_is_inf(a) || sf_is_inf(b)) {
        if (a_zero || b_zero) {
            return SF_DEFAULT_NAN;
        }
        return sign | SF_EXP;
    }
    if (a_zero || b_zero) {
        return sign;
    }
    let ma = (a & SF_MAN) | SF_HIDDEN;
    let mb = (b & SF_MAN) | SF_HIDDEN;
    // The 48-bit product from 16-bit halves, as hi * 2^32 + lo.
    let a0 = ma & 0xffffu;
    let a1 = ma >> 16u;
    let b0 = mb & 0xffffu;
    let b1 = mb >> 16u;
    let p00 = a0 * b0;
    let mid = a0 * b1 + a1 * b0;
    let lo = p00 + (mid << 16u);
    var carry = 0u;
    if (lo < p00) {
        carry = 1u;
    }
    let hi = a1 * b1 + (mid >> 16u) + carry;
    var e = i32((a >> 23u) & 0xffu) + i32((b >> 23u) & 0xffu) - 127;
    var m: u32;
    if ((hi & 0x8000u) != 0u) {
        m = (hi << 8u) | (lo >> 24u);
        e = e + 1;
    } else {
        m = (hi << 9u) | (lo >> 23u);
    }
    return sf_pack(sign, e, m);
}

fn sf_div(a_in: u32, b_in: u32) -> u32 {
    if (sf_is_nan(a_in) || sf_is_nan(b_in)) {
        return sf_nan2(a_in, b_in);
    }
    let a = sf_daz(a_in);
    let b = sf_daz(b_in);
    let sign = (a ^ b) & SF_SIGN;
    let a_zero = (a & SF_ABS) == 0u;
    let b_zero = (b & SF_ABS) == 0u;
    if (sf_is_inf(a)) {
        if (sf_is_inf(b)) {
            return SF_DEFAULT_NAN;
        }
        return sign | SF_EXP;
    }
    if (sf_is_inf(b)) {
        return sign;
    }
    if (b_zero) {
        if (a_zero) {
            return SF_DEFAULT_NAN;
        }
        return sign | SF_EXP;
    }
    if (a_zero) {
        return sign;
    }
    let mb = (b & SF_MAN) | SF_HIDDEN;
    var r = (a & SF_MAN) | SF_HIDDEN;
    var e = i32((a >> 23u) & 0xffu) - i32((b >> 23u) & 0xffu) + 127;
    if (r < mb) {
        r = r << 1u;
        e = e - 1;
    }
    // Restoring division: 24 quotient bits, the rest is cut off.
    var q = 0u;
    for (var i = 0u; i < 24u; i = i + 1u) {
        q = q << 1u;
        if (r >= mb) {
            r = r - mb;
            q = q | 1u;
        }
        r = r << 1u;
    }
    return sf_pack(sign, e, q);
}

fn sf_sqrt(a_in: u32) -> u32 {
    if (sf_is_nan(a_in)) {
        return a_in | SF_QUIET;
    }
    let a = sf_daz(a_in);
    if ((a & SF_ABS) == 0u) {
        return a;
    }
    if ((a & SF_SIGN) != 0u) {
        return SF_DEFAULT_NAN;
    }
    if (sf_is_inf(a)) {
        return a;
    }
    let ea = (a >> 23u) & 0xffu;
    let m = (a & SF_MAN) | SF_HIDDEN;
    // X = m * 2^23 for an even unbiased exponent, m * 2^24 for an odd one, as hi * 2^32 + lo.
    // Its integer root has 24 bits and is the significand of the result.
    var x_hi: u32;
    var x_lo: u32;
    var e: u32;
    if ((ea & 1u) == 1u) {
        x_hi = m >> 9u;
        x_lo = m << 23u;
        e = (ea + 127u) / 2u;
    } else {
        x_hi = m >> 8u;
        x_lo = m << 24u;
        e = (ea + 126u) / 2u;
    }
    var root = 0u;
    var rem = 0u;
    for (var i = 0u; i < 24u; i = i + 1u) {
        let k = 46u - 2u * i;
        var bits: u32;
        if (k >= 32u) {
            bits = (x_hi >> (k - 32u)) & 3u;
        } else {
            bits = (x_lo >> k) & 3u;
        }
        rem = (rem << 2u) | bits;
        let trial = (root << 2u) | 1u;
        if (rem >= trial) {
            rem = rem - trial;
            root = (root << 1u) | 1u;
        } else {
            root = root << 1u;
        }
    }
    return (e << 23u) | (root & SF_MAN);
}

// 1 / x and 1 / sqrt(x), written as the stage writes them: two operations.
fn sf_rcp(a: u32) -> u32 {
    return sf_div(SF_ONE, a);
}

fn sf_rsqrt(a: u32) -> u32 {
    return sf_div(SF_ONE, sf_sqrt(a));
}

fn sf_abs(a: u32) -> u32 {
    return a & SF_ABS;
}

fn sf_neg(a: u32) -> u32 {
    return a ^ SF_SIGN;
}

// Comparisons: ordered (false when either operand is a NaN), denormals read as zero, and
// +0 equal to -0. The key orders the remaining values as unsigned integers.
fn sf_key(a: u32) -> u32 {
    let x = sf_daz(a);
    if ((x & SF_ABS) == 0u) {
        return SF_SIGN;
    }
    if ((x & SF_SIGN) != 0u) {
        return ~x;
    }
    return x | SF_SIGN;
}

fn sf_lt(a: u32, b: u32) -> bool {
    if (sf_is_nan(a) || sf_is_nan(b)) {
        return false;
    }
    return sf_key(a) < sf_key(b);
}

fn sf_le(a: u32, b: u32) -> bool {
    if (sf_is_nan(a) || sf_is_nan(b)) {
        return false;
    }
    return sf_key(a) <= sf_key(b);
}

fn sf_gt(a: u32, b: u32) -> bool {
    return sf_lt(b, a);
}

fn sf_ge(a: u32, b: u32) -> bool {
    return sf_le(b, a);
}

fn sf_eq(a: u32, b: u32) -> bool {
    if (sf_is_nan(a) || sf_is_nan(b)) {
        return false;
    }
    return sf_key(a) == sf_key(b);
}

// The selections of the stage: value < limit ? value : limit (lane_min), and
// value > 0 ? value : 0 (the light weights). The compiler makes the first the processor's
// minimum instruction, which reads its operands with denormals as zero like every other
// operation, so a denormal comes out as zero of its sign.
fn sf_lane_min(value: u32, limit: u32) -> u32 {
    return select(sf_daz(limit), sf_daz(value), sf_lt(value, limit));
}

fn sf_positive_or_zero(value: u32) -> u32 {
    return select(0u, value, sf_gt(value, 0u));
}

// Float to signed integer, cut toward zero. A NaN or a value outside the range of i32 gives
// 0x80000000, the processor's "integer indefinite". Returned as the i32's bits.
fn sf_to_i32(a_in: u32) -> u32 {
    if (sf_is_nan(a_in)) {
        return 0x80000000u;
    }
    let a = sf_daz(a_in);
    let e = (a >> 23u) & 0xffu;
    if (e < 127u) {
        return 0u;
    }
    if (e >= 158u) {
        return 0x80000000u;
    }
    let m = (a & SF_MAN) | SF_HIDDEN;
    var mag: u32;
    if (e >= 150u) {
        mag = m << (e - 150u);
    } else {
        mag = m >> (150u - e);
    }
    if ((a & SF_SIGN) != 0u) {
        return 0u - mag;
    }
    return mag;
}

// Float to unsigned integer, cut toward zero, for values from 0 up to 2^32 (the stage only
// converts values it has clamped into that range). Outside it the C++ conversion is not
// defined: this gives 0 below the range and for a NaN, and 0xffffffff above it.
fn sf_to_u32(a_in: u32) -> u32 {
    if (sf_is_nan(a_in)) {
        return 0u;
    }
    let a = sf_daz(a_in);
    let e = (a >> 23u) & 0xffu;
    if (e < 127u) {
        return 0u;
    }
    if ((a & SF_SIGN) != 0u) {
        return 0u;
    }
    if (e >= 159u) {
        return 0xffffffffu;
    }
    let m = (a & SF_MAN) | SF_HIDDEN;
    if (e >= 150u) {
        return m << (e - 150u);
    }
    return m >> (150u - e);
}

// Signed integer (its bits) to float, cut toward zero.
fn sf_from_i32(i: u32) -> u32 {
    if (i == 0u) {
        return 0u;
    }
    let sign = i & SF_SIGN;
    var mag = i;
    if (sign != 0u) {
        mag = 0u - i;
    }
    let p = 31u - countLeadingZeros(mag);
    var m: u32;
    if (p >= 23u) {
        m = mag >> (p - 23u);
    } else {
        m = mag << (23u - p);
    }
    return sign | ((127u + p) << 23u) | (m & SF_MAN);
}

// The conversions of the stage with their clamps (zr_scene.cpp).

// color_byte: clamped above to the limit (a NaN too), below to -2147483520, cut to a whole
// number and reduced to 8 bits, so a negative value wraps.
fn sf_color_byte(value: u32, limit: u32) -> u32 {
    var v = value;
    if (!sf_lt(v, limit)) {
        v = limit;
    }
    if (sf_lt(v, 0xceffffffu)) {
        v = 0xceffffffu;
    }
    return sf_to_i32(v) & 0xffu;
}

// clamp_byte: the fog byte, 0 for a value that is not above 0, 255 from 255 on.
fn sf_clamp_byte(value: u32) -> u32 {
    if (!sf_gt(value, 0u)) {
        return 0u;
    }
    if (sf_ge(value, 0x437f0000u)) {
        return 255u;
    }
    return sf_to_i32(value) & 0xffu;
}

// The depth of stage_positions: 0 for a value that is not above 0, 16777215 from there on.
fn sf_depth(value: u32) -> u32 {
    if (!sf_gt(value, 0u)) {
        return 0u;
    }
    if (sf_ge(value, 0x4b7fffffu)) {
        return 0xffffffu;
    }
    return sf_to_u32(value);
}
