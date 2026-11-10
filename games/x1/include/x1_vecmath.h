/* Portable forms of the vector unit and quadword operations that the game code used through
 * inline assembly. Every operation here follows the documented meaning of one instruction of
 * the console's vector coprocessor (VU0 in macro mode) or of its 128-bit moves. The helpers
 * in vu0_macro.h and quadword.h are sequences of these operations in the original order. */
#ifndef X1_VECMATH_H
#define X1_VECMATH_H

/* A multiply followed by an add stays two operations with two roundings, as on the console. */
#pragma STDC FP_CONTRACT OFF

#include <float.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The register file of the vector unit, one per thread.
 *
 *   x1_vu0_vf      the 32 float registers, four lanes each in the order x, y, z, w.
 *                  Register 0 always reads (0, 0, 0, 1) and nothing writes it.
 *   x1_vu0_vi      the 16 integer registers.
 *   x1_vu0_acc     the accumulator of the multiply and add instructions.
 *   x1_vu0_q       the Q register, which receives the result of a division.
 *   x1_vu0_clip    the clipping flag (control register 18), 24 bits, the newest
 *                  judgement in the low 6 bits.
 *   x1_vu0_cmsar0  the microprogram start address (control register 27), counted in
 *                  instruction pairs of 8 bytes.
 *   x1_vu0_data    the data memory of the unit: 256 quadwords of four lanes. The resident
 *                  microprogram keeps its matrix stack in quadwords 0 to 127 and reads the
 *                  frustum planes from quadwords 128 and 129.
 *
 * A float register can hold the bits of an integer after a float to fixed conversion. Such
 * lanes are moved with byte copies and never through a float value.
 *
 * The integer registers have 16 bits. Register 13 is the matrix stack pointer of the resident
 * microprogram, counted in quadwords of the data memory.
 */
extern _Thread_local float x1_vu0_vf[32][4];
extern _Thread_local uint32_t x1_vu0_vi[16];
extern _Thread_local float x1_vu0_acc[4];
extern _Thread_local float x1_vu0_q;
extern _Thread_local uint32_t x1_vu0_clip;
extern _Thread_local uint32_t x1_vu0_cmsar0;
extern _Thread_local float x1_vu0_data[256][4];

/*
 * The entries of the resident microprogram, as byte addresses in the instruction memory of
 * the unit. The current matrix M is the four registers vf28..vf31, one column each. Every
 * routine is described at its function in x1_vecmath.c.
 */
enum {
    X1_VU0_MICRO_SIN = 0x020,                     /* vf1.x = sin(vf4.x) */
    X1_VU0_MICRO_COS = 0x0e8,                     /* vf1.x = cos(vf4.x) */
    X1_VU0_MICRO_MATRIX_STACK_UNIT = 0x108,       /* M = identity */
    X1_VU0_MICRO_MATRIX_STACK_MUL = 0x130,        /* M = M * (vf4..vf7) */
    X1_VU0_MICRO_MATRIX_STACK_REVERSE = 0x1b8,    /* M = transpose of M */
    X1_VU0_MICRO_MATRIX_STACK_INVERSE = 0x218,    /* M = inverse of the affine M */
    X1_VU0_MICRO_MATRIX_STACK_SCALE = 0x2e8,      /* M = M * diagonal(vf4) */
    X1_VU0_MICRO_MATRIX_STACK_TRANS = 0x310,      /* M = M * translation(vf4) */
    X1_VU0_MICRO_MATRIX_STACK_ROT_V = 0x338,      /* M = M * rotation about the axis vf5 by vf4.x */
    X1_VU0_MICRO_MATRIX_STACK_ROT_X = 0x3d0,      /* M = M * rotation about X by vf4.x */
    X1_VU0_MICRO_MATRIX_STACK_ROT_Y = 0x418,      /* M = M * rotation about Y by vf4.x */
    X1_VU0_MICRO_MATRIX_STACK_ROT_Z = 0x460,      /* M = M * rotation about Z by vf4.x */
    X1_VU0_MICRO_MATRIX_STACK_FRUSTUM = 0x4a8,    /* M = M * frustum of the planes in data memory */
    X1_VU0_MICRO_MATRIX_STACK_PUSH_UNIT = 0x538,  /* pushes M, then M = identity */
    X1_VU0_MICRO_MATRIX_STACK_PUSH = 0x580,       /* pushes M */
    X1_VU0_MICRO_MATRIX_STACK_POP = 0x5c8,        /* drops vi1 matrices and loads M */
    X1_VU0_MICRO_MATRIX_STACK_MUL_VECTOR = 0x620, /* vf5 = M * vf4 */
    X1_VU0_MICRO_MATRIX_STACK_RTPS = 0x648,       /* vf7 = screen point of vf4 */
    X1_VU0_MICRO_LIGHT_CALC_MATRIX = 0x6a8        /* vf20..vf27 = the two light matrices */
};

/* The quadwords of the data memory that the frustum routine reads: (left, bottom, near, 0)
 * and (right, top, far, 0). */
enum { X1_VU0_DATA_FRUSTUM_LOW = 0x80, X1_VU0_DATA_FRUSTUM_HIGH = 0x81 };

/* Starts the resident microprogram at a byte address and returns when the routine there has
 * ended. An address that is not an entry of the list above is reported and leaves the
 * registers as they were. */
void x1_vu0_micro_call(int address);

/* A 128-bit value in little-endian order: lo holds bits 0 to 63. */
typedef struct x1_quadword {
    uint64_t lo;
    uint64_t hi;
} x1_quadword;

/* Lane selection of an instruction, one bit per lane. */
enum { X1_VU0_X = 1, X1_VU0_Y = 2, X1_VU0_Z = 4, X1_VU0_W = 8, X1_VU0_XYZ = 7, X1_VU0_XYZW = 15 };

/* Lane numbers for the instructions that broadcast one lane of a register. */
enum { X1_LANE_X = 0, X1_LANE_Y = 1, X1_LANE_Z = 2, X1_LANE_W = 3 };

/*
 * An operand of a helper is an address. Most call sites pass a pointer of some type and a few
 * pass an integer that holds an address, as the original code did. Both are accepted here.
 * An address does not fit a 32-bit integer on the host, so each site of the integer form
 * needs a change in the game code. Compiling with X1_VECMATH_STRICT_ADDRESSES defined turns
 * every such site into an error, which is the way to list them.
 */
static inline void *x1_address_from_pointer(const void *pointer) {
    return (void *)(uintptr_t)pointer;
}

static inline void *x1_address_from_integer(uintptr_t address) {
    return (void *)address;
}

#ifdef X1_VECMATH_STRICT_ADDRESSES
#define X1_ADDRESS(value) (value)
#else
/* The operand is named once in the expansion, so that the compiler reports a fault in it once. */
#define X1_ADDRESS(value)                                                                                              \
    __extension__({                                                                                                    \
        __auto_type x1_address_value = (value);                                                                        \
        _Generic(x1_address_value,                                                                                     \
            char: x1_address_from_integer,                                                                             \
            signed char: x1_address_from_integer,                                                                      \
            unsigned char: x1_address_from_integer,                                                                    \
            short: x1_address_from_integer,                                                                            \
            unsigned short: x1_address_from_integer,                                                                   \
            int: x1_address_from_integer,                                                                              \
            unsigned int: x1_address_from_integer,                                                                     \
            long: x1_address_from_integer,                                                                             \
            unsigned long: x1_address_from_integer,                                                                    \
            long long: x1_address_from_integer,                                                                        \
            unsigned long long: x1_address_from_integer,                                                               \
            default: x1_address_from_pointer)(x1_address_value);                                                       \
    })
#endif

/* The bits of a float and back. */
static inline uint32_t x1_float_bits(float value) {
    uint32_t bits;
    __builtin_memcpy(&bits, &value, 4);
    return bits;
}

static inline float x1_bits_float(uint32_t bits) {
    float value;
    __builtin_memcpy(&value, &bits, 4);
    return value;
}

/* ---- Moves between memory and the float registers ---- */

/* lqc2: loads the four lanes of a register from 16 bytes of memory. */
static inline void x1_vu0_lqc2(int reg, const void *address) {
    __builtin_memcpy(x1_vu0_vf[reg], address, 16);
}

/* sqc2: stores the four lanes of a register to 16 bytes of memory. */
static inline void x1_vu0_sqc2(int reg, void *address) {
    __builtin_memcpy(address, x1_vu0_vf[reg], 16);
}

/*
 * qmtc2 of a general register that holds a 32-bit word: the word goes to lane x and its sign
 * extension to lane y. Lanes z and w would receive the upper half of the general register,
 * which no helper defines, so they are left as they were.
 */
static inline void x1_vu0_qmtc2_word(int reg, uint32_t word) {
    uint32_t extension = (word & 0x80000000u) ? 0xFFFFFFFFu : 0u;
    __builtin_memcpy(&x1_vu0_vf[reg][0], &word, 4);
    __builtin_memcpy(&x1_vu0_vf[reg][1], &extension, 4);
}

/* qmfc2 as far as a 32-bit reader sees it: the bits of lane x. */
static inline uint32_t x1_vu0_qmfc2_word(int reg) {
    uint32_t word;
    __builtin_memcpy(&word, &x1_vu0_vf[reg][0], 4);
    return word;
}

/* ---- Lane-wise arithmetic ---- */

/* vadd: d = s + t on the selected lanes. */
static inline void x1_vu0_vadd(int mask, int d, int s, int t) {
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane)) {
            float sum = x1_vu0_vf[s][lane] + x1_vu0_vf[t][lane];
            x1_vu0_vf[d][lane] = sum;
        }
    }
}

/* vsub: d = s - t on the selected lanes. */
static inline void x1_vu0_vsub(int mask, int d, int s, int t) {
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane)) {
            float difference = x1_vu0_vf[s][lane] - x1_vu0_vf[t][lane];
            x1_vu0_vf[d][lane] = difference;
        }
    }
}

/* vmul: d = s * t on the selected lanes. */
static inline void x1_vu0_vmul(int mask, int d, int s, int t) {
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane)) {
            float product = x1_vu0_vf[s][lane] * x1_vu0_vf[t][lane];
            x1_vu0_vf[d][lane] = product;
        }
    }
}

/* vaddx, vaddy, vaddz, vaddw: d = s + (one lane of t) on the selected lanes. */
static inline void x1_vu0_vadd_bc(int mask, int d, int s, int t, int from) {
    float operand = x1_vu0_vf[t][from];
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane)) {
            float sum = x1_vu0_vf[s][lane] + operand;
            x1_vu0_vf[d][lane] = sum;
        }
    }
}

/* vsubx, vsuby, vsubz, vsubw: d = s - (one lane of t) on the selected lanes. */
static inline void x1_vu0_vsub_bc(int mask, int d, int s, int t, int from) {
    float operand = x1_vu0_vf[t][from];
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane)) {
            float difference = x1_vu0_vf[s][lane] - operand;
            x1_vu0_vf[d][lane] = difference;
        }
    }
}

/* vmulx, vmuly, vmulz, vmulw: d = s * (one lane of t) on the selected lanes. */
static inline void x1_vu0_vmul_bc(int mask, int d, int s, int t, int from) {
    float operand = x1_vu0_vf[t][from];
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane)) {
            float product = x1_vu0_vf[s][lane] * operand;
            x1_vu0_vf[d][lane] = product;
        }
    }
}

/* vmulq: d = s * Q on the selected lanes. */
static inline void x1_vu0_vmulq(int mask, int d, int s) {
    float operand = x1_vu0_q;
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane)) {
            float product = x1_vu0_vf[s][lane] * operand;
            x1_vu0_vf[d][lane] = product;
        }
    }
}

/* vmulax, vmulay, vmulaz, vmulaw: ACC = s * (one lane of t) on the selected lanes. */
static inline void x1_vu0_vmula_bc(int mask, int s, int t, int from) {
    float operand = x1_vu0_vf[t][from];
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane)) {
            float product = x1_vu0_vf[s][lane] * operand;
            x1_vu0_acc[lane] = product;
        }
    }
}

/* vmaddax, vmadday, vmaddaz, vmaddaw: ACC = ACC + s * (one lane of t) on the selected lanes. */
static inline void x1_vu0_vmadda_bc(int mask, int s, int t, int from) {
    float operand = x1_vu0_vf[t][from];
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane)) {
            float product = x1_vu0_vf[s][lane] * operand;
            float sum = x1_vu0_acc[lane] + product;
            x1_vu0_acc[lane] = sum;
        }
    }
}

/* vmaddx, vmaddy, vmaddz, vmaddw: d = ACC + s * (one lane of t) on the selected lanes. */
static inline void x1_vu0_vmadd_bc(int mask, int d, int s, int t, int from) {
    float operand = x1_vu0_vf[t][from];
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane)) {
            float product = x1_vu0_vf[s][lane] * operand;
            float sum = x1_vu0_acc[lane] + product;
            x1_vu0_vf[d][lane] = sum;
        }
    }
}

/* vmadd: d = ACC + s * t on the selected lanes. */
static inline void x1_vu0_vmadd(int mask, int d, int s, int t) {
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane)) {
            float product = x1_vu0_vf[s][lane] * x1_vu0_vf[t][lane];
            float sum = x1_vu0_acc[lane] + product;
            x1_vu0_vf[d][lane] = sum;
        }
    }
}

/* vmove: d = s on the selected lanes, bit for bit. */
static inline void x1_vu0_vmove(int mask, int d, int s) {
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane))
            __builtin_memcpy(&x1_vu0_vf[d][lane], &x1_vu0_vf[s][lane], 4);
    }
}

/* vmr32: d = s rotated by one lane, so that d = (s.y, s.z, s.w, s.x) on the selected lanes. */
static inline void x1_vu0_vmr32(int mask, int d, int s) {
    float rotated[4];
    rotated[0] = x1_vu0_vf[s][1];
    rotated[1] = x1_vu0_vf[s][2];
    rotated[2] = x1_vu0_vf[s][3];
    rotated[3] = x1_vu0_vf[s][0];
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane))
            x1_vu0_vf[d][lane] = rotated[lane];
    }
}

/*
 * vdiv: Q = (one lane of s) / (one lane of t). A zero divisor does not give an infinity on
 * the vector unit. It gives the largest finite value with the sign of the quotient.
 */
static inline void x1_vu0_vdiv(int s, int s_lane, int t, int t_lane) {
    float dividend = x1_vu0_vf[s][s_lane];
    float divisor = x1_vu0_vf[t][t_lane];
    if (divisor == 0.0f) {
        uint32_t sign = (x1_float_bits(dividend) ^ x1_float_bits(divisor)) & 0x80000000u;
        x1_vu0_q = sign ? -FLT_MAX : FLT_MAX;
    } else {
        x1_vu0_q = dividend / divisor;
    }
}

/* vmula: ACC = s * t on the selected lanes. */
static inline void x1_vu0_vmula(int mask, int s, int t) {
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane)) {
            float product = x1_vu0_vf[s][lane] * x1_vu0_vf[t][lane];
            x1_vu0_acc[lane] = product;
        }
    }
}

/* vmsub: d = ACC - s * t on the selected lanes. */
static inline void x1_vu0_vmsub(int mask, int d, int s, int t) {
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane)) {
            float product = x1_vu0_vf[s][lane] * x1_vu0_vf[t][lane];
            float difference = x1_vu0_acc[lane] - product;
            x1_vu0_vf[d][lane] = difference;
        }
    }
}

/* vmsubx, vmsuby, vmsubz, vmsubw: d = ACC - s * (one lane of t) on the selected lanes. */
static inline void x1_vu0_vmsub_bc(int mask, int d, int s, int t, int from) {
    float operand = x1_vu0_vf[t][from];
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane)) {
            float product = x1_vu0_vf[s][lane] * operand;
            float difference = x1_vu0_acc[lane] - product;
            x1_vu0_vf[d][lane] = difference;
        }
    }
}

/* vaddq: d = s + Q on the selected lanes. */
static inline void x1_vu0_vaddq(int mask, int d, int s) {
    float operand = x1_vu0_q;
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane)) {
            float sum = x1_vu0_vf[s][lane] + operand;
            x1_vu0_vf[d][lane] = sum;
        }
    }
}

/* vmaddq: d = ACC + s * Q on the selected lanes. */
static inline void x1_vu0_vmaddq(int mask, int d, int s) {
    float operand = x1_vu0_q;
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane)) {
            float product = x1_vu0_vf[s][lane] * operand;
            float sum = x1_vu0_acc[lane] + product;
            x1_vu0_vf[d][lane] = sum;
        }
    }
}

/* vmaxx .. vmaxw, vminix .. vminiw: d = the larger or the smaller of s and one lane of t on
 * the selected lanes. */
static inline void x1_vu0_vmax_bc(int mask, int d, int s, int t, int from) {
    float operand = x1_vu0_vf[t][from];
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane)) {
            float value = x1_vu0_vf[s][lane];
            x1_vu0_vf[d][lane] = value < operand ? operand : value;
        }
    }
}

static inline void x1_vu0_vmini_bc(int mask, int d, int s, int t, int from) {
    float operand = x1_vu0_vf[t][from];
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane)) {
            float value = x1_vu0_vf[s][lane];
            x1_vu0_vf[d][lane] = operand < value ? operand : value;
        }
    }
}

/* A value minus itself on the selected lanes (vsub with three equal registers). The vector
 * unit has no infinity and no not-a-number, so the result is zero whatever bits the lane
 * held. */
static inline void x1_vu0_vclear(int mask, int d) {
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane))
            x1_vu0_vf[d][lane] = 0.0f;
    }
}

/* vsqrt: Q = the square root of the magnitude of one lane of t. */
static inline void x1_vu0_vsqrt(int t, int t_lane) {
    float magnitude = x1_bits_float(x1_float_bits(x1_vu0_vf[t][t_lane]) & 0x7FFFFFFFu);
    x1_vu0_q = __builtin_sqrtf(magnitude);
}

/*
 * vrsqrt: Q = (one lane of s) / the square root of the magnitude of (one lane of t). A zero
 * divisor gives the largest finite value with the sign of the dividend, as vdiv does.
 */
static inline void x1_vu0_vrsqrt(int s, int s_lane, int t, int t_lane) {
    float dividend = x1_vu0_vf[s][s_lane];
    float magnitude = x1_bits_float(x1_float_bits(x1_vu0_vf[t][t_lane]) & 0x7FFFFFFFu);
    if (magnitude == 0.0f) {
        x1_vu0_q = (x1_float_bits(dividend) & 0x80000000u) ? -FLT_MAX : FLT_MAX;
    } else {
        float root = __builtin_sqrtf(magnitude);
        x1_vu0_q = dividend / root;
    }
}

/*
 * vopmula: the first half of a cross product. ACC = (s.y * t.z, s.z * t.x, s.x * t.y) on
 * lanes x, y and z. Lane w of the accumulator is not written.
 */
static inline void x1_vu0_vopmula(int mask, int s, int t) {
    float product_x = x1_vu0_vf[s][1] * x1_vu0_vf[t][2];
    float product_y = x1_vu0_vf[s][2] * x1_vu0_vf[t][0];
    float product_z = x1_vu0_vf[s][0] * x1_vu0_vf[t][1];
    (void)mask;
    x1_vu0_acc[0] = product_x;
    x1_vu0_acc[1] = product_y;
    x1_vu0_acc[2] = product_z;
}

/*
 * vopmsub: the second half of a cross product. d = ACC - (s.y * t.z, s.z * t.x, s.x * t.y)
 * on lanes x, y and z. Lane w of d is not written. All three products are taken before d
 * is written, so d may be one of the sources.
 */
static inline void x1_vu0_vopmsub(int mask, int d, int s, int t) {
    float product_x = x1_vu0_vf[s][1] * x1_vu0_vf[t][2];
    float product_y = x1_vu0_vf[s][2] * x1_vu0_vf[t][0];
    float product_z = x1_vu0_vf[s][0] * x1_vu0_vf[t][1];
    float difference_x = x1_vu0_acc[0] - product_x;
    float difference_y = x1_vu0_acc[1] - product_y;
    float difference_z = x1_vu0_acc[2] - product_z;
    (void)mask;
    x1_vu0_vf[d][0] = difference_x;
    x1_vu0_vf[d][1] = difference_y;
    x1_vu0_vf[d][2] = difference_z;
}

/* ---- The integer and control registers ---- */

/* viaddi: integer register d = integer register s + a 5-bit signed immediate, kept in 16
 * bits. Register 0 always reads zero and nothing writes it. */
static inline void x1_vu0_viaddi(int d, int s, int immediate) {
    if (d != 0)
        x1_vu0_vi[d] = (x1_vu0_vi[s] + (uint32_t)immediate) & 0xFFFFu;
}

/* vmfir: the selected lanes of d receive the 16 bits of an integer register, sign extended
 * to 32 bits, as integer bits. */
static inline void x1_vu0_vmfir(int mask, int d, int s) {
    int32_t value = (int16_t)(x1_vu0_vi[s] & 0xFFFFu);
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane))
            __builtin_memcpy(&x1_vu0_vf[d][lane], &value, 4);
    }
}

/* ctc2 to control register 18: sets the clipping flag, which has 24 bits. */
static inline void x1_vu0_ctc2_clip(uint32_t value) {
    x1_vu0_clip = value & 0x00FFFFFFu;
}

/* cfc2 from control register 18: reads the clipping flag. */
static inline uint32_t x1_vu0_cfc2_clip(void) {
    return x1_vu0_clip;
}

/* ctc2 to an integer register: the register keeps 16 bits. Register 0 always reads zero. */
static inline void x1_vu0_ctc2_vi(int reg, uint32_t value) {
    if (reg != 0)
        x1_vu0_vi[reg] = value & 0xFFFFu;
}

/* ---- Conversions between float and fixed point ---- */

/*
 * vftoi0, vftoi4, vftoi12, vftoi15: the float times 2 to the power of the fraction bits,
 * truncated toward zero to a signed 32-bit integer. A value out of range saturates to the
 * nearest end of the range. A value that is not a number saturates by its sign.
 */
static inline int32_t x1_vu0_float_to_fixed(float value, int fraction_bits) {
    float scaled = value * (float)(1 << fraction_bits);
    if (scaled >= 2147483648.0f)
        return INT32_MAX;
    if (scaled <= -2147483648.0f)
        return INT32_MIN;
    if (scaled != scaled)
        return (x1_float_bits(value) & 0x80000000u) ? INT32_MIN : INT32_MAX;
    return (int32_t)scaled;
}

/* vitof0, vitof4, vitof12, vitof15: the signed 32-bit integer as a float, divided by 2 to the
 * power of the fraction bits. The division is exact because the divisor is a power of two. */
static inline float x1_vu0_fixed_to_float(int32_t value, int fraction_bits) {
    float converted = (float)value;
    return converted / (float)(1 << fraction_bits);
}

/* The vftoi family on the selected lanes: d receives integer bits. */
static inline void x1_vu0_vftoi(int mask, int d, int s, int fraction_bits) {
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane)) {
            int32_t fixed = x1_vu0_float_to_fixed(x1_vu0_vf[s][lane], fraction_bits);
            __builtin_memcpy(&x1_vu0_vf[d][lane], &fixed, 4);
        }
    }
}

/* The vitof family on the selected lanes: s holds integer bits. */
static inline void x1_vu0_vitof(int mask, int d, int s, int fraction_bits) {
    for (int lane = 0; lane < 4; lane++) {
        if (mask & (1 << lane)) {
            int32_t fixed;
            __builtin_memcpy(&fixed, &x1_vu0_vf[s][lane], 4);
            x1_vu0_vf[d][lane] = x1_vu0_fixed_to_float(fixed, fraction_bits);
        }
    }
}

/*
 * vclipw: judges x, y and z of s against the magnitude of lane w of t. The clipping flag moves
 * up by 6 bits and receives the new judgement: bit 0 for x above +|w|, bit 1 for x below
 * -|w|, bits 2 and 3 the same for y, bits 4 and 5 the same for z.
 */
static inline void x1_vu0_vclipw(int s, int t) {
    float limit = x1_bits_float(x1_float_bits(x1_vu0_vf[t][3]) & 0x7FFFFFFFu);
    float negative_limit = -limit;
    uint32_t judgement = 0;
    for (int lane = 0; lane < 3; lane++) {
        float value = x1_vu0_vf[s][lane];
        if (value > limit)
            judgement |= 1u << (lane * 2);
        if (value < negative_limit)
            judgement |= 2u << (lane * 2);
    }
    x1_vu0_clip = ((x1_vu0_clip << 6) | judgement) & 0x00FFFFFFu;
}

/* ---- The 128-bit moves of the main processor ---- */

/* lq: reads a quadword. */
static inline x1_quadword x1_quadword_load(const void *address) {
    x1_quadword value;
    __builtin_memcpy(&value, address, 16);
    return value;
}

/* sq: writes a quadword. */
static inline void x1_quadword_store(void *address, x1_quadword value) {
    __builtin_memcpy(address, &value, 16);
}

/* qmfc2 in full: the four lanes of a float register as a quadword, bit for bit. */
static inline x1_quadword x1_vu0_qmfc2(int reg) {
    x1_quadword value;
    __builtin_memcpy(&value, x1_vu0_vf[reg], 16);
    return value;
}

/* qmtc2 in full: the four lanes of a float register from a quadword, bit for bit. */
static inline void x1_vu0_qmtc2(int reg, x1_quadword value) {
    __builtin_memcpy(x1_vu0_vf[reg], &value, 16);
}

/*
 * The word shuffles of the main processor. A quadword is four 32-bit words, word 0 the
 * lowest. The operands are named as in the instruction: rd = op(rs, rt).
 *
 *   pextlw  rd = (rt.word0, rs.word0, rt.word1, rs.word1)
 *   pextuw  rd = (rt.word2, rs.word2, rt.word3, rs.word3)
 *   pcpyld  rd = (the low half of rt, the low half of rs)
 *   pcpyud  rd = (the high half of rs, the high half of rt)
 */
static inline x1_quadword x1_quadword_pextlw(x1_quadword rs, x1_quadword rt) {
    x1_quadword value;
    value.lo = (rt.lo & 0xFFFFFFFFu) | (rs.lo << 32);
    value.hi = (rt.lo >> 32) | (rs.lo & 0xFFFFFFFF00000000u);
    return value;
}

static inline x1_quadword x1_quadword_pextuw(x1_quadword rs, x1_quadword rt) {
    x1_quadword value;
    value.lo = (rt.hi & 0xFFFFFFFFu) | (rs.hi << 32);
    value.hi = (rt.hi >> 32) | (rs.hi & 0xFFFFFFFF00000000u);
    return value;
}

static inline x1_quadword x1_quadword_pcpyld(x1_quadword rs, x1_quadword rt) {
    x1_quadword value;
    value.lo = rt.lo;
    value.hi = rs.lo;
    return value;
}

static inline x1_quadword x1_quadword_pcpyud(x1_quadword rs, x1_quadword rt) {
    x1_quadword value;
    value.lo = rs.hi;
    value.hi = rt.hi;
    return value;
}

/* ldl and ldr of one address: reads the 64 bits of a general register from memory that
 * need not be aligned. */
static inline uint64_t x1_doubleword_load(const void *address) {
    uint64_t value;
    __builtin_memcpy(&value, address, 8);
    return value;
}

/*
 * The halfword operations of the main processor. A quadword is eight 16-bit lanes, lane 0
 * the lowest. The operands are named as in the instruction: rd = op(rs, rt).
 *
 *   pcgth   each lane of rd is all ones where the lane of rs is greater than the lane of
 *           rt as signed numbers, and zero elsewhere
 *   pextlh  rd = (rt.lane0, rs.lane0, rt.lane1, rs.lane1, rt.lane2, rs.lane2, rt.lane3,
 *           rs.lane3): the low halves of rt and rs, lane by lane
 *
 * pcgth with rs zero gives the sign of each lane of rt, and pextlh of that sign and rt
 * widens the four low lanes of rt to four signed 32-bit words.
 */
static inline x1_quadword x1_quadword_pcgth(x1_quadword rs, x1_quadword rt) {
    x1_quadword value;
    value.lo = 0;
    value.hi = 0;
    for (int lane = 0; lane < 4; lane++) {
        int16_t left_low = (int16_t)(rs.lo >> (lane * 16));
        int16_t right_low = (int16_t)(rt.lo >> (lane * 16));
        int16_t left_high = (int16_t)(rs.hi >> (lane * 16));
        int16_t right_high = (int16_t)(rt.hi >> (lane * 16));
        if (left_low > right_low)
            value.lo |= (uint64_t)0xFFFFu << (lane * 16);
        if (left_high > right_high)
            value.hi |= (uint64_t)0xFFFFu << (lane * 16);
    }
    return value;
}
static inline x1_quadword x1_quadword_pextlh(x1_quadword rs, x1_quadword rt) {
    x1_quadword value;
    value.lo = (rt.lo & 0xFFFFu) | ((rs.lo & 0xFFFFu) << 16) | (((rt.lo >> 16) & 0xFFFFu) << 32) |
               (((rs.lo >> 16) & 0xFFFFu) << 48);
    value.hi = ((rt.lo >> 32) & 0xFFFFu) | (((rs.lo >> 32) & 0xFFFFu) << 16) | (((rt.lo >> 48) & 0xFFFFu) << 32) |
               (((rs.lo >> 48) & 0xFFFFu) << 48);
    return value;
}

/* The address a number of bytes after another. */
static inline const void *x1_offset_const(const void *address, size_t bytes) {
    return (const unsigned char *)address + bytes;
}

static inline void *x1_offset(void *address, size_t bytes) {
    return (unsigned char *)address + bytes;
}

#ifdef __cplusplus
}
#endif

#endif
