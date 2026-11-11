/* The integer float library of the card (shaders/soft_float.wgsl) on the processor.
 *
 * The same functions with the same integer algorithm, line for line, so that the algorithm can
 * be checked against the processor's own float operations without a graphics card, and so that
 * a later stage on the card has a host model of every operation. The rules are those of the
 * WGSL file: binary32 rounded toward zero, denormal operands and results as zero of their sign,
 * the processor's NaN and infinity rules. Every value is a bit pattern: nothing here computes
 * with a float.
 *
 * The WGSL source is embedded in the base as zr_gpu_shader_soft_float. */
#ifndef ZOHAR_ZR_SOFT_FLOAT_H
#define ZOHAR_ZR_SOFT_FLOAT_H

#include <bit>
#include <cstdint>

extern const char zr_gpu_shader_soft_float[];

namespace zr_soft_float {

constexpr uint32_t kSign = 0x80000000u;
constexpr uint32_t kAbs = 0x7fffffffu;
constexpr uint32_t kExp = 0x7f800000u;
constexpr uint32_t kMan = 0x007fffffu;
constexpr uint32_t kHidden = 0x00800000u;
constexpr uint32_t kQuiet = 0x00400000u;
constexpr uint32_t kDefaultNan = 0xffc00000u;
constexpr uint32_t kLargest = 0x7f7fffffu;
constexpr uint32_t kOne = 0x3f800000u;

inline uint32_t clz(uint32_t v) {
    return static_cast<uint32_t>(std::countl_zero(v));
}

inline bool is_nan(uint32_t a) {
    return (a & kAbs) > kExp;
}

inline bool is_inf(uint32_t a) {
    return (a & kAbs) == kExp;
}

inline uint32_t daz(uint32_t a) {
    if ((a & kExp) == 0u)
        return a & kSign;
    return a;
}

inline uint32_t nan2(uint32_t a, uint32_t b) {
    if (is_nan(a))
        return a | kQuiet;
    return b | kQuiet;
}

inline uint32_t pack(uint32_t sign, int32_t e, uint32_t m) {
    if (e >= 255)
        return sign | kLargest;
    if (e <= 0)
        return sign;
    return sign | (static_cast<uint32_t>(e) << 23u) | (m & kMan);
}

inline uint32_t add(uint32_t a_in, uint32_t b_in) {
    if (is_nan(a_in) || is_nan(b_in))
        return nan2(a_in, b_in);
    const uint32_t a = daz(a_in);
    const uint32_t b = daz(b_in);
    if (is_inf(a)) {
        if (is_inf(b) && ((a ^ b) & kSign) != 0u)
            return kDefaultNan;
        return a;
    }
    if (is_inf(b))
        return b;
    uint32_t x = a;
    uint32_t y = b;
    if ((b & kAbs) > (a & kAbs)) {
        x = b;
        y = a;
    }
    if ((y & kAbs) == 0u) {
        if ((x & kAbs) == 0u)
            return x & y;
        return x;
    }
    const uint32_t ex = (x >> 23u) & 0xffu;
    const uint32_t ey = (y >> 23u) & 0xffu;
    const uint32_t mx = ((x & kMan) | kHidden) << 7u;
    uint32_t my = ((y & kMan) | kHidden) << 7u;
    const uint32_t d = ex - ey;
    uint32_t sticky = 0u;
    if (d >= 32u) {
        my = 0u;
        sticky = 1u;
    } else if (d > 0u) {
        if ((my << (32u - d)) != 0u)
            sticky = 1u;
        my = my >> d;
    }
    uint32_t sum;
    if (((x ^ y) & kSign) == 0u) {
        sum = mx + my;
    } else {
        sum = mx - my - sticky;
        if (sum == 0u)
            return 0u;
    }
    const uint32_t p = 31u - clz(sum);
    uint32_t m;
    if (p >= 23u)
        m = sum >> (p - 23u);
    else
        m = sum << (23u - p);
    return pack(x & kSign, static_cast<int32_t>(ex) + static_cast<int32_t>(p) - 30, m);
}

inline uint32_t sub(uint32_t a, uint32_t b) {
    if (is_nan(a) || is_nan(b))
        return nan2(a, b);
    return add(a, b ^ kSign);
}

inline uint32_t mul(uint32_t a_in, uint32_t b_in) {
    if (is_nan(a_in) || is_nan(b_in))
        return nan2(a_in, b_in);
    const uint32_t a = daz(a_in);
    const uint32_t b = daz(b_in);
    const uint32_t sign = (a ^ b) & kSign;
    const bool a_zero = (a & kAbs) == 0u;
    const bool b_zero = (b & kAbs) == 0u;
    if (is_inf(a) || is_inf(b)) {
        if (a_zero || b_zero)
            return kDefaultNan;
        return sign | kExp;
    }
    if (a_zero || b_zero)
        return sign;
    const uint32_t ma = (a & kMan) | kHidden;
    const uint32_t mb = (b & kMan) | kHidden;
    const uint32_t a0 = ma & 0xffffu;
    const uint32_t a1 = ma >> 16u;
    const uint32_t b0 = mb & 0xffffu;
    const uint32_t b1 = mb >> 16u;
    const uint32_t p00 = a0 * b0;
    const uint32_t mid = a0 * b1 + a1 * b0;
    const uint32_t lo = p00 + (mid << 16u);
    uint32_t carry = 0u;
    if (lo < p00)
        carry = 1u;
    const uint32_t hi = a1 * b1 + (mid >> 16u) + carry;
    int32_t e = static_cast<int32_t>((a >> 23u) & 0xffu) + static_cast<int32_t>((b >> 23u) & 0xffu) - 127;
    uint32_t m;
    if ((hi & 0x8000u) != 0u) {
        m = (hi << 8u) | (lo >> 24u);
        e = e + 1;
    } else {
        m = (hi << 9u) | (lo >> 23u);
    }
    return pack(sign, e, m);
}

inline uint32_t div(uint32_t a_in, uint32_t b_in) {
    if (is_nan(a_in) || is_nan(b_in))
        return nan2(a_in, b_in);
    const uint32_t a = daz(a_in);
    const uint32_t b = daz(b_in);
    const uint32_t sign = (a ^ b) & kSign;
    const bool a_zero = (a & kAbs) == 0u;
    const bool b_zero = (b & kAbs) == 0u;
    if (is_inf(a)) {
        if (is_inf(b))
            return kDefaultNan;
        return sign | kExp;
    }
    if (is_inf(b))
        return sign;
    if (b_zero) {
        if (a_zero)
            return kDefaultNan;
        return sign | kExp;
    }
    if (a_zero)
        return sign;
    const uint32_t mb = (b & kMan) | kHidden;
    uint32_t r = (a & kMan) | kHidden;
    int32_t e = static_cast<int32_t>((a >> 23u) & 0xffu) - static_cast<int32_t>((b >> 23u) & 0xffu) + 127;
    if (r < mb) {
        r = r << 1u;
        e = e - 1;
    }
    uint32_t q = 0u;
    for (uint32_t i = 0u; i < 24u; i = i + 1u) {
        q = q << 1u;
        if (r >= mb) {
            r = r - mb;
            q = q | 1u;
        }
        r = r << 1u;
    }
    return pack(sign, e, q);
}

inline uint32_t sqrt(uint32_t a_in) {
    if (is_nan(a_in))
        return a_in | kQuiet;
    const uint32_t a = daz(a_in);
    if ((a & kAbs) == 0u)
        return a;
    if ((a & kSign) != 0u)
        return kDefaultNan;
    if (is_inf(a))
        return a;
    const uint32_t ea = (a >> 23u) & 0xffu;
    const uint32_t m = (a & kMan) | kHidden;
    uint32_t x_hi, x_lo, e;
    if ((ea & 1u) == 1u) {
        x_hi = m >> 9u;
        x_lo = m << 23u;
        e = (ea + 127u) / 2u;
    } else {
        x_hi = m >> 8u;
        x_lo = m << 24u;
        e = (ea + 126u) / 2u;
    }
    uint32_t root = 0u;
    uint32_t rem = 0u;
    for (uint32_t i = 0u; i < 24u; i = i + 1u) {
        const uint32_t k = 46u - 2u * i;
        uint32_t bits;
        if (k >= 32u)
            bits = (x_hi >> (k - 32u)) & 3u;
        else
            bits = (x_lo >> k) & 3u;
        rem = (rem << 2u) | bits;
        const uint32_t trial = (root << 2u) | 1u;
        if (rem >= trial) {
            rem = rem - trial;
            root = (root << 1u) | 1u;
        } else {
            root = root << 1u;
        }
    }
    return (e << 23u) | (root & kMan);
}

inline uint32_t rcp(uint32_t a) {
    return div(kOne, a);
}

inline uint32_t rsqrt(uint32_t a) {
    return div(kOne, sqrt(a));
}

inline uint32_t abs(uint32_t a) {
    return a & kAbs;
}

inline uint32_t neg(uint32_t a) {
    return a ^ kSign;
}

inline uint32_t key(uint32_t a) {
    const uint32_t x = daz(a);
    if ((x & kAbs) == 0u)
        return kSign;
    if ((x & kSign) != 0u)
        return ~x;
    return x | kSign;
}

inline bool lt(uint32_t a, uint32_t b) {
    if (is_nan(a) || is_nan(b))
        return false;
    return key(a) < key(b);
}

inline bool le(uint32_t a, uint32_t b) {
    if (is_nan(a) || is_nan(b))
        return false;
    return key(a) <= key(b);
}

inline bool gt(uint32_t a, uint32_t b) {
    return lt(b, a);
}

inline bool ge(uint32_t a, uint32_t b) {
    return le(b, a);
}

inline bool eq(uint32_t a, uint32_t b) {
    if (is_nan(a) || is_nan(b))
        return false;
    return key(a) == key(b);
}

inline uint32_t lane_min(uint32_t value, uint32_t limit) {
    return lt(value, limit) ? daz(value) : daz(limit);
}

inline uint32_t positive_or_zero(uint32_t value) {
    return gt(value, 0u) ? value : 0u;
}

inline uint32_t to_i32(uint32_t a_in) {
    if (is_nan(a_in))
        return 0x80000000u;
    const uint32_t a = daz(a_in);
    const uint32_t e = (a >> 23u) & 0xffu;
    if (e < 127u)
        return 0u;
    if (e >= 158u)
        return 0x80000000u;
    const uint32_t m = (a & kMan) | kHidden;
    uint32_t mag;
    if (e >= 150u)
        mag = m << (e - 150u);
    else
        mag = m >> (150u - e);
    if ((a & kSign) != 0u)
        return 0u - mag;
    return mag;
}

inline uint32_t to_u32(uint32_t a_in) {
    if (is_nan(a_in))
        return 0u;
    const uint32_t a = daz(a_in);
    const uint32_t e = (a >> 23u) & 0xffu;
    if (e < 127u)
        return 0u;
    if ((a & kSign) != 0u)
        return 0u;
    if (e >= 159u)
        return 0xffffffffu;
    const uint32_t m = (a & kMan) | kHidden;
    if (e >= 150u)
        return m << (e - 150u);
    return m >> (150u - e);
}

inline uint32_t from_i32(uint32_t i) {
    if (i == 0u)
        return 0u;
    const uint32_t sign = i & kSign;
    uint32_t mag = i;
    if (sign != 0u)
        mag = 0u - i;
    const uint32_t p = 31u - clz(mag);
    uint32_t m;
    if (p >= 23u)
        m = mag >> (p - 23u);
    else
        m = mag << (23u - p);
    return sign | ((127u + p) << 23u) | (m & kMan);
}

inline uint32_t color_byte(uint32_t value, uint32_t limit) {
    uint32_t v = value;
    if (!lt(v, limit))
        v = limit;
    if (lt(v, 0xceffffffu))
        v = 0xceffffffu;
    return to_i32(v) & 0xffu;
}

inline uint32_t clamp_byte(uint32_t value) {
    if (!gt(value, 0u))
        return 0u;
    if (ge(value, 0x437f0000u))
        return 255u;
    return to_i32(value) & 0xffu;
}

inline uint32_t depth(uint32_t value) {
    if (!gt(value, 0u))
        return 0u;
    if (ge(value, 0x4b7fffffu))
        return 0xffffffu;
    return to_u32(value);
}

} // namespace zr_soft_float

#endif
