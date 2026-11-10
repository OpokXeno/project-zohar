#ifndef VU0_MACRO_H
#define VU0_MACRO_H

#include "x1_vecmath.h"

/*
 * The original's VU0 macro-mode helpers. Each one loaded its operands into fixed VU0
 * registers, ran the VU0 operation and stored the result. Here each helper is a function
 * that performs the same instructions in the same order on the register file of
 * x1_vecmath.h, so the registers hold afterwards what they held on the console. The fixed
 * registers and the load order are part of the original code: each library (xgl, MMath, nml,
 * sef, ...) has its own register convention, so the same operation written by two libraries
 * is two helpers, not one.
 *
 * All operands are loaded before the result is stored, so a destination may be one of the
 * sources. A helper that computes only some lanes stores the whole register, and the other
 * lanes of the destination receive what the register held, which is the operand loaded into
 * it.
 */

/* The bits of a 32-bit argument that the original passed in a general register. */
#define X1_VU0_WORD_BITS(value)                                                                                        \
    __extension__({                                                                                                    \
        __typeof__(value) x1_word_value = (value);                                                                     \
        uint32_t x1_word_bits;                                                                                         \
        _Static_assert(sizeof(x1_word_value) == 4, "a general register argument is one 32-bit word");                  \
        __builtin_memcpy(&x1_word_bits, &x1_word_value, 4);                                                            \
        x1_word_bits;                                                                                                  \
    })

/*
 * Vector operations through vf2/vf3, the second operand loaded first (used
 * across the game code), and the four-lane difference through vf20/vf21.
 *
 *   Vu0AddVectorXYZ(d, a, b)  d.xyz = a.xyz + b.xyz, d.w = a.w
 *   Vu0SubVectorXYZ(d, a, b)  d.xyz = a.xyz - b.xyz, d.w = a.w
 *   Vu0SubVector(d, a, b)     d = a - b
 */

static inline void x1_vu0_add_vector_xyz(void *destination, const void *first, const void *second) {
    x1_vu0_lqc2(3, second);
    x1_vu0_lqc2(2, first);
    x1_vu0_vadd(X1_VU0_XYZ, 2, 2, 3);
    x1_vu0_sqc2(2, destination);
}

static inline void x1_vu0_sub_vector_xyz(void *destination, const void *minuend, const void *subtrahend) {
    x1_vu0_lqc2(3, subtrahend);
    x1_vu0_lqc2(2, minuend);
    x1_vu0_vsub(X1_VU0_XYZ, 2, 2, 3);
    x1_vu0_sqc2(2, destination);
}

static inline void x1_vu0_sub_vector(void *destination, const void *minuend, const void *subtrahend) {
    x1_vu0_lqc2(20, minuend);
    x1_vu0_lqc2(21, subtrahend);
    x1_vu0_vsub(X1_VU0_XYZW, 20, 20, 21);
    x1_vu0_sqc2(20, destination);
}

#define Vu0AddVectorXYZ(destination, first, second)                                                                    \
    x1_vu0_add_vector_xyz(X1_ADDRESS(destination), X1_ADDRESS(first), X1_ADDRESS(second))

#define Vu0SubVectorXYZ(destination, minuend, subtrahend)                                                              \
    x1_vu0_sub_vector_xyz(X1_ADDRESS(destination), X1_ADDRESS(minuend), X1_ADDRESS(subtrahend))

#define Vu0SubVector(destination, minuend, subtrahend)                                                                 \
    x1_vu0_sub_vector(X1_ADDRESS(destination), X1_ADDRESS(minuend), X1_ADDRESS(subtrahend))

/*
 * The sef effect library's vector operations through vf1/vf2, the first
 * operand loaded first. The scale goes to lane x of vf2 as a word from a general
 * register. Its particle drawing keeps the inverse view in vf16..vf19, the particle
 * rotation in vf13..vf15 and builds the four corners of a sprite quad in
 * vf1..vf4 (centre p in vf5, half extents w and h in vf6 and vf7, in one coordinate
 * plane). The lane of the corners that neither extent touches and lane w come from p.
 *
 *   Vu0SefAddVectorXYZ(d, a, b)      d.xyz = a.xyz + b.xyz, d.w = a.w
 *   Vu0SefSubVectorXYZ(d, a, b)      d.xyz = a.xyz - b.xyz, d.w = a.w
 *   Vu0SefMulVectorXYZ(d, a, b)      d.xyz = a.xyz * b.xyz, d.w = a.w
 *   Vu0SefScaleVectorXYZ(d, v, s)    d.xyz = v.xyz * s, d.w = v.w
 *   Vu0SefScaleVectorXYZNI(d, v, s)  the same (the original differed only in timing)
 *   Vu0SefIntToFloatVector(d, v)     d = (float) v, all four lanes
 *   Vu0SefSetInverseView(m)          vf16..vf19 = m
 *   Vu0SefSetRotation(m)             vf13..vf15 = m[0..2]
 *   Vu0SefQuadCornersXY(w, h, p)     vf1..vf4 = p -/+ w on x, +/- h on y
 *   Vu0SefQuadCornersXZ(w, h, p)     vf1..vf4 = p -/+ w on x, +/- h on z
 *   Vu0SefQuadCornersYZ(w, h, p)     vf1..vf4 = p -/+ w on y, +/- h on z
 */

static inline void x1_vu0_sef_add_vector_xyz(void *destination, const void *first, const void *second) {
    x1_vu0_lqc2(1, first);
    x1_vu0_lqc2(2, second);
    x1_vu0_vadd(X1_VU0_XYZ, 1, 1, 2);
    x1_vu0_sqc2(1, destination);
}

static inline void x1_vu0_sef_sub_vector_xyz(void *destination, const void *minuend, const void *subtrahend) {
    x1_vu0_lqc2(1, minuend);
    x1_vu0_lqc2(2, subtrahend);
    x1_vu0_vsub(X1_VU0_XYZ, 1, 1, 2);
    x1_vu0_sqc2(1, destination);
}

static inline void x1_vu0_sef_mul_vector_xyz(void *destination, const void *first, const void *second) {
    x1_vu0_lqc2(1, first);
    x1_vu0_lqc2(2, second);
    x1_vu0_vmul(X1_VU0_XYZ, 1, 1, 2);
    x1_vu0_sqc2(1, destination);
}

static inline void x1_vu0_sef_scale_vector_xyz(void *destination, const void *vector, float scale) {
    x1_vu0_lqc2(1, vector);
    x1_vu0_qmtc2_word(2, x1_float_bits(scale));
    x1_vu0_vmul_bc(X1_VU0_XYZ, 1, 1, 2, X1_LANE_X);
    x1_vu0_sqc2(1, destination);
}

static inline void x1_vu0_sef_int_to_float_vector(void *destination, const void *source) {
    x1_vu0_lqc2(1, source);
    x1_vu0_vitof(X1_VU0_XYZW, 1, 1, 0);
    x1_vu0_sqc2(1, destination);
}

static inline void x1_vu0_sef_set_inverse_view(const void *matrix) {
    x1_vu0_lqc2(16, matrix);
    x1_vu0_lqc2(17, x1_offset_const(matrix, 16));
    x1_vu0_lqc2(18, x1_offset_const(matrix, 32));
    x1_vu0_lqc2(19, x1_offset_const(matrix, 48));
}

static inline void x1_vu0_sef_set_rotation(const void *matrix) {
    x1_vu0_lqc2(13, matrix);
    x1_vu0_lqc2(14, x1_offset_const(matrix, 16));
    x1_vu0_lqc2(15, x1_offset_const(matrix, 32));
}

/*
 * The quad corners in the plane of two lanes. The first lane takes the half width (minus,
 * plus, minus, plus over vf1..vf4) and the second lane the half height (plus, plus, minus,
 * minus). The remaining lanes are copied from the centre.
 */
static inline void x1_vu0_sef_quad_corners(float half_width, float half_height, const void *center, int width_lane,
                                           int height_lane) {
    int width_mask = 1 << width_lane;
    int height_mask = 1 << height_lane;
    int copied_mask = X1_VU0_XYZW & ~(width_mask | height_mask);
    x1_vu0_lqc2(5, center);
    x1_vu0_qmtc2_word(6, x1_float_bits(half_width));
    x1_vu0_qmtc2_word(7, x1_float_bits(half_height));
    x1_vu0_vmove(copied_mask, 1, 5);
    x1_vu0_vmove(copied_mask, 2, 5);
    x1_vu0_vmove(copied_mask, 3, 5);
    x1_vu0_vmove(copied_mask, 4, 5);
    x1_vu0_vsub_bc(width_mask, 1, 5, 6, X1_LANE_X);
    x1_vu0_vadd_bc(width_mask, 2, 5, 6, X1_LANE_X);
    x1_vu0_vsub_bc(width_mask, 3, 5, 6, X1_LANE_X);
    x1_vu0_vadd_bc(width_mask, 4, 5, 6, X1_LANE_X);
    x1_vu0_vadd_bc(height_mask, 1, 5, 7, X1_LANE_X);
    x1_vu0_vadd_bc(height_mask, 2, 5, 7, X1_LANE_X);
    x1_vu0_vsub_bc(height_mask, 3, 5, 7, X1_LANE_X);
    x1_vu0_vsub_bc(height_mask, 4, 5, 7, X1_LANE_X);
}

#define Vu0SefAddVectorXYZ(destination, first, second)                                                                 \
    x1_vu0_sef_add_vector_xyz(X1_ADDRESS(destination), X1_ADDRESS(first), X1_ADDRESS(second))

#define Vu0SefSubVectorXYZ(destination, minuend, subtrahend)                                                           \
    x1_vu0_sef_sub_vector_xyz(X1_ADDRESS(destination), X1_ADDRESS(minuend), X1_ADDRESS(subtrahend))

#define Vu0SefMulVectorXYZ(destination, first, second)                                                                 \
    x1_vu0_sef_mul_vector_xyz(X1_ADDRESS(destination), X1_ADDRESS(first), X1_ADDRESS(second))

#define Vu0SefScaleVectorXYZ(destination, vector, scale)                                                               \
    x1_vu0_sef_scale_vector_xyz(X1_ADDRESS(destination), X1_ADDRESS(vector), (scale))

#define Vu0SefScaleVectorXYZNI(destination, vector, scale)                                                             \
    x1_vu0_sef_scale_vector_xyz(X1_ADDRESS(destination), X1_ADDRESS(vector), (scale))

#define Vu0SefIntToFloatVector(destination, source)                                                                    \
    x1_vu0_sef_int_to_float_vector(X1_ADDRESS(destination), X1_ADDRESS(source))

#define Vu0SefSetInverseView(matrix) x1_vu0_sef_set_inverse_view(X1_ADDRESS(matrix))

#define Vu0SefSetRotation(matrix) x1_vu0_sef_set_rotation(X1_ADDRESS(matrix))

#define Vu0SefQuadCornersXY(halfWidth, halfHeight, center)                                                             \
    x1_vu0_sef_quad_corners((halfWidth), (halfHeight), X1_ADDRESS(center), X1_LANE_X, X1_LANE_Y)

#define Vu0SefQuadCornersXZ(halfWidth, halfHeight, center)                                                             \
    x1_vu0_sef_quad_corners((halfWidth), (halfHeight), X1_ADDRESS(center), X1_LANE_X, X1_LANE_Z)

#define Vu0SefQuadCornersYZ(halfWidth, halfHeight, center)                                                             \
    x1_vu0_sef_quad_corners((halfWidth), (halfHeight), X1_ADDRESS(center), X1_LANE_Y, X1_LANE_Z)

/*
 * Matrices and constants (vf0 = (0, 0, 0, 1)). A matrix is four rows of four floats in
 * vf27..vf30 and applies to the point (v.xyz, 1) in vf31: the sum of row 0 times x, row 1
 * times y, row 2 times z and row 3, accumulated in that order.
 *
 *   Vu0ApplyMatrixXYZ(d, m, v)      d.xyz = m * (v.xyz, 1), d.w = v.w
 *   Vu0ApplyMatrix33XYZ(d, m, v)    d.xyz = m (3x3) * v.xyz, d.w = v.w
 *   Vu0ApplyMatrix2XYZ(d, a, b, v)  d.xyz = b * (a * (v.xyz, 1)), d.w = v.w
 *   Vu0UnitMatrix(d)                m = identity
 *   Vu0SetOrigin(d)                 v = (0, 0, 0, 1)
 */

/* vf27..vf30 = the four rows of a matrix. */
static inline void x1_vu0_load_matrix_27_30(const void *matrix) {
    x1_vu0_lqc2(27, matrix);
    x1_vu0_lqc2(28, x1_offset_const(matrix, 16));
    x1_vu0_lqc2(29, x1_offset_const(matrix, 32));
    x1_vu0_lqc2(30, x1_offset_const(matrix, 48));
}

/* vf31 = vf27 * vf31.x + vf28 * vf31.y + vf29 * vf31.z + vf30 on the selected lanes. */
static inline void x1_vu0_transform_point_31(int mask) {
    x1_vu0_vmula_bc(mask, 27, 31, X1_LANE_X);
    x1_vu0_vmadda_bc(mask, 28, 31, X1_LANE_Y);
    x1_vu0_vmadda_bc(mask, 29, 31, X1_LANE_Z);
    x1_vu0_vmadd_bc(mask, 31, 30, 0, X1_LANE_W);
}

static inline void x1_vu0_apply_matrix_xyz(void *destination, const void *matrix, const void *vector) {
    x1_vu0_lqc2(31, vector);
    x1_vu0_load_matrix_27_30(matrix);
    x1_vu0_transform_point_31(X1_VU0_XYZ);
    x1_vu0_sqc2(31, destination);
}

static inline void x1_vu0_apply_matrix33_xyz(void *destination, const void *matrix, const void *vector) {
    x1_vu0_lqc2(31, vector);
    x1_vu0_load_matrix_27_30(matrix);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 27, 31, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZ, 28, 31, X1_LANE_Y);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 31, 29, 31, X1_LANE_Z);
    x1_vu0_sqc2(31, destination);
}

static inline void x1_vu0_apply_matrix2_xyz(void *destination, const void *first, const void *second,
                                            const void *vector) {
    x1_vu0_lqc2(31, vector);
    x1_vu0_load_matrix_27_30(first);
    x1_vu0_transform_point_31(X1_VU0_XYZ);
    x1_vu0_load_matrix_27_30(second);
    x1_vu0_transform_point_31(X1_VU0_XYZ);
    x1_vu0_sqc2(31, destination);
}

static inline void x1_vu0_unit_matrix(void *destination) {
    x1_vu0_vmr32(X1_VU0_XYZW, 1, 0);
    x1_vu0_vmr32(X1_VU0_XYZW, 2, 1);
    x1_vu0_vmr32(X1_VU0_XYZW, 3, 2);
    x1_vu0_sqc2(0, x1_offset(destination, 48));
    x1_vu0_sqc2(1, x1_offset(destination, 32));
    x1_vu0_sqc2(2, x1_offset(destination, 16));
    x1_vu0_sqc2(3, destination);
}

static inline void x1_vu0_set_origin(void *destination) {
    x1_vu0_sqc2(0, destination);
}

#define Vu0ApplyMatrixXYZ(destination, matrix, vector)                                                                 \
    x1_vu0_apply_matrix_xyz(X1_ADDRESS(destination), X1_ADDRESS(matrix), X1_ADDRESS(vector))

#define Vu0ApplyMatrix33XYZ(destination, matrix, vector)                                                               \
    x1_vu0_apply_matrix33_xyz(X1_ADDRESS(destination), X1_ADDRESS(matrix), X1_ADDRESS(vector))

#define Vu0ApplyMatrix2XYZ(destination, first, second, vector)                                                         \
    x1_vu0_apply_matrix2_xyz(X1_ADDRESS(destination), X1_ADDRESS(first), X1_ADDRESS(second), X1_ADDRESS(vector))

#define Vu0UnitMatrix(destination) x1_vu0_unit_matrix(X1_ADDRESS(destination))

#define Vu0SetOrigin(destination) x1_vu0_set_origin(X1_ADDRESS(destination))

/*
 * Resident VU0 state kept across calls: the current matrix in vf27..vf30,
 * the view scale/translation in vf25/vf26 and the clip matrices in vf12..vf19.
 *
 *   Vu0SetCurrentMatrix(m)               vf27..vf30 = m
 *   Vu0GetCurrentMatrix(m)               m = vf27..vf30
 *   Vu0ApplyCurrentMatrix(d, v)          d = current matrix * (v.xyz, 1)
 *   Vu0CurrentRotTransPersClip(f, d, v)  d = screen point of v, f = clip flags & 0x3f
 *   Vu0SetViewScaleTranslation(s, t)     vf25 = s, vf26 = t
 *   Vu0SetClipMatrices(c)                vf12..vf19 = c[0], c[1]
 *
 * The screen point: p = current matrix * (v.xyz, 1), the clip judgement of p.xyz against
 * |p.w|, then p / p.w on all four lanes, times the view scale plus the view translation.
 * The destination receives integers: x, y and w with 4 fraction bits, z with none, and then
 * w is cleared to zero.
 */

static inline void x1_vu0_get_current_matrix(void *matrix) {
    x1_vu0_sqc2(27, matrix);
    x1_vu0_sqc2(28, x1_offset(matrix, 16));
    x1_vu0_sqc2(29, x1_offset(matrix, 32));
    x1_vu0_sqc2(30, x1_offset(matrix, 48));
}

static inline void x1_vu0_apply_current_matrix(void *destination, const void *vector) {
    x1_vu0_lqc2(31, vector);
    x1_vu0_transform_point_31(X1_VU0_XYZW);
    x1_vu0_sqc2(31, destination);
}

static inline int x1_vu0_current_rot_trans_pers_clip(void *destination, const void *vector) {
    x1_vu0_clip = 0;
    x1_vu0_lqc2(31, vector);
    x1_vu0_transform_point_31(X1_VU0_XYZW);
    x1_vu0_vclipw(31, 31);
    x1_vu0_vdiv(0, X1_LANE_W, 31, X1_LANE_W);
    x1_vu0_vmulq(X1_VU0_XYZW, 31, 31);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 26, 0, X1_LANE_W);
    x1_vu0_vmadd(X1_VU0_XYZW, 31, 31, 25);
    x1_vu0_vftoi(X1_VU0_X | X1_VU0_Y | X1_VU0_W, 23, 31, 4);
    x1_vu0_vftoi(X1_VU0_Z, 23, 31, 0);
    /* vsub.w vf23, vf23, vf23: a value minus itself. The vector unit has no infinity and no
     * not-a-number, so the result is zero whatever integer bits the lane held. */
    x1_vu0_vf[23][3] = 0.0f;
    x1_vu0_sqc2(23, destination);
    return (int)(x1_vu0_clip & 0x3f);
}

static inline void x1_vu0_set_view_scale_translation(const void *scale, const void *translation) {
    x1_vu0_lqc2(25, scale);
    x1_vu0_lqc2(26, translation);
}

static inline void x1_vu0_set_clip_matrices(const void *clip) {
    for (int row = 0; row < 8; row++)
        x1_vu0_lqc2(12 + row, x1_offset_const(clip, (size_t)row * 16));
}

#define Vu0SetCurrentMatrix(matrix) x1_vu0_load_matrix_27_30(X1_ADDRESS(matrix))

#define Vu0GetCurrentMatrix(matrix) x1_vu0_get_current_matrix(X1_ADDRESS(matrix))

#define Vu0ApplyCurrentMatrix(destination, vector)                                                                     \
    x1_vu0_apply_current_matrix(X1_ADDRESS(destination), X1_ADDRESS(vector))

#define Vu0CurrentRotTransPersClip(flags, destination, vector)                                                         \
    ((void)((flags) = x1_vu0_current_rot_trans_pers_clip(X1_ADDRESS(destination), X1_ADDRESS(vector))))

#define Vu0SetViewScaleTranslation(scale, translation)                                                                 \
    x1_vu0_set_view_scale_translation(X1_ADDRESS(scale), X1_ADDRESS(translation))

#define Vu0SetClipMatrices(clip) x1_vu0_set_clip_matrices(X1_ADDRESS(clip))

/*
 * A helper of one library: nml (vf10/vf11), used by two of its TUs. The squares are summed
 * as (x + z) + y.
 *
 *   Vu0DistanceSquaredXYZ(r, a, b)  r = |b.xyz - a.xyz|^2
 */

static inline float x1_vu0_distance_squared_xyz(const void *first, const void *second) {
    x1_vu0_lqc2(10, first);
    x1_vu0_lqc2(11, second);
    x1_vu0_vsub(X1_VU0_XYZ, 10, 11, 10);
    x1_vu0_vmul(X1_VU0_XYZ, 10, 10, 10);
    x1_vu0_vadd_bc(X1_VU0_X, 10, 10, 10, X1_LANE_Z);
    x1_vu0_vadd_bc(X1_VU0_X, 10, 10, 10, X1_LANE_Y);
    return x1_bits_float(x1_vu0_qmfc2_word(10));
}

#define Vu0DistanceSquaredXYZ(result, first, second)                                                                   \
    ((void)((result) = x1_vu0_distance_squared_xyz(X1_ADDRESS(first), X1_ADDRESS(second))))

/*
 * VU0 micro subroutines. Sine and cosine are called at the byte addresses 0x20 and 0xe8
 * (Vu0CallSin and Vu0CallCos): argument in vf4, result in vf1. The others pass the
 * address / 8 in the start address register and call that.
 *
 * The routines of the resident microprogram are not ported. Each helper below sets up its
 * registers as the original did, then calls x1_vu0_micro_call, which reports the missing
 * routine, and then reads its result register. Until the routines exist the results are
 * whatever vf1 held. Every such helper is reached through X1_VU0_MICRO_TODO.
 *
 *   Vu0Sin(r, x)                 r = sin(x)
 *   Vu0Cos(r, x)                 r = cos(x)
 *   Vu0CallMicro(a)              call
 *   Vu0CallMicroArgument(a, x)   vf4 = x (a general register word), call
 *   Vu0CallMicroVector(a, v)     vf4 = *v, call
 *   Vu0CallMicroResult(r, a, x)  vf4 = x, call, r = vf1 (a general register word)
 */

static inline float X1_VU0_MICRO_TODO(Vu0Sin)(float angle) {
    x1_vu0_qmtc2_word(4, x1_float_bits(angle));
    x1_vu0_micro_call(0x20);
    return x1_bits_float(x1_vu0_qmfc2_word(1));
}

static inline float X1_VU0_MICRO_TODO(Vu0Cos)(float angle) {
    x1_vu0_qmtc2_word(4, x1_float_bits(angle));
    x1_vu0_micro_call(0xe8);
    return x1_bits_float(x1_vu0_qmfc2_word(1));
}

/* The start address register keeps 16 bits. */
static inline void X1_VU0_MICRO_TODO(Vu0CallMicro)(uint32_t address) {
    x1_vu0_cmsar0 = address & 0xFFFFu;
    x1_vu0_micro_call((int)(x1_vu0_cmsar0 * 8));
}

static inline void X1_VU0_MICRO_TODO(Vu0CallMicroArgument)(uint32_t address, uint32_t argument) {
    x1_vu0_cmsar0 = address & 0xFFFFu;
    x1_vu0_qmtc2_word(4, argument);
    x1_vu0_micro_call((int)(x1_vu0_cmsar0 * 8));
}

static inline void X1_VU0_MICRO_TODO(Vu0CallMicroVector)(uint32_t address, const void *vector) {
    x1_vu0_cmsar0 = address & 0xFFFFu;
    x1_vu0_lqc2(4, vector);
    x1_vu0_micro_call((int)(x1_vu0_cmsar0 * 8));
}

static inline uint32_t X1_VU0_MICRO_TODO(Vu0CallMicroResult)(uint32_t address, uint32_t argument) {
    x1_vu0_cmsar0 = address & 0xFFFFu;
    x1_vu0_qmtc2_word(4, argument);
    x1_vu0_micro_call((int)(x1_vu0_cmsar0 * 8));
    return x1_vu0_qmfc2_word(1);
}

#define Vu0Sin(result, angle) ((void)((result) = X1_VU0_MICRO_TODO(Vu0Sin)(angle)))

#define Vu0Cos(result, angle) ((void)((result) = X1_VU0_MICRO_TODO(Vu0Cos)(angle)))

#define Vu0CallMicro(address) X1_VU0_MICRO_TODO(Vu0CallMicro)(address)

#define Vu0CallMicroArgument(address, argument)                                                                        \
    X1_VU0_MICRO_TODO(Vu0CallMicroArgument)((address), X1_VU0_WORD_BITS(argument))

#define Vu0CallMicroVector(address, vector) X1_VU0_MICRO_TODO(Vu0CallMicroVector)((address), X1_ADDRESS(vector))

#define Vu0CallMicroResult(result, address, argument)                                                                  \
    do {                                                                                                               \
        uint32_t x1_micro_result = X1_VU0_MICRO_TODO(Vu0CallMicroResult)((address), X1_VU0_WORD_BITS(argument));       \
        _Static_assert(sizeof(result) == 4, "a general register result is one 32-bit word");                           \
        __builtin_memcpy(&(result), &x1_micro_result, 4);                                                              \
    } while (0)

#endif
