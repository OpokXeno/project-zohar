#ifndef VU0_MACRO_H
#define VU0_MACRO_H

/*
 * The vector helpers of the game code that work from memory to memory, on the vector library
 * (engine/zgs_vec.h). The original wrote each one as a single statement of inline assembly
 * for the console's vector unit, and had several helpers for one operation where libraries
 * used different registers. Each gives the same single precision result as the statement it
 * replaces: the same operations in the same order.
 *
 * Every address may be any memory of the right size, and the destination may be an operand.
 *
 * The helpers of the original that kept values in the vector unit's registers between
 * statements (the current matrix, the view of the effect library, the clip matrices, the
 * calls of the resident program other than sine and cosine) are not here: each file that
 * used them holds that state itself.
 *
 *   Vu0AddVectorXYZ(d, a, b)         d.xyz = a.xyz + b.xyz, d.w = a.w
 *   Vu0SubVectorXYZ(d, a, b)         d.xyz = a.xyz - b.xyz, d.w = a.w
 *   Vu0SubVector(d, a, b)            d = a - b
 *   Vu0AddVector(d, a, b)            d = a + b
 *   Vu0MulVector(d, a, b)            d = a * b, all four lanes
 *   Vu0SefMulVectorXYZ(d, a, b)      d.xyz = a.xyz * b.xyz, d.w = a.w
 *   Vu0SefScaleVectorXYZ(d, v, s)    d.xyz = v.xyz * s, d.w = v.w
 *   Vu0SefIntToFloatVector(d, v)     d = (float) v, all four lanes
 *   Vu0ApplyMatrixXYZ(d, m, v)       d.xyz = m * (v.xyz, 1), d.w = v.w
 *   Vu0ApplyMatrix33XYZ(d, m, v)     d.xyz = m (3x3) * v.xyz, d.w = v.w
 *   Vu0ApplyMatrix2XYZ(d, a, b, v)   d.xyz = b * (a * (v.xyz, 1)), d.w = v.w
 *   Vu0UnitMatrix(d)                 d = identity
 *   Vu0CopyUnitMatrix(d, s)          d = rows 0 to 2 of s, row 3 = (0, 0, 0, 1)
 *   Vu0SetOrigin(d)                  d = (0, 0, 0, 1)
 *   Vu0MMathCopyPoint(d, v)          d = (v.xyz, 1)
 *   Vu0MMathSetTranslation(m, p)     row 3 of m = (p.xyz, 1)
 *   Vu0DistanceSquaredXYZ(r, a, b)   r = |b.xyz - a.xyz|^2
 *   Vu0Sin(r, x), Vu0Cos(r, x)       r = the sine or the cosine of x, by the resident program's polynomial
 */

#include "engine/zgs_vec.h"

static inline void Vu0AddVectorXYZ(void *destination, const void *first, const void *second) {
    zgs_vec_store(destination, zgs_vec_add_xyz(zgs_vec_load(first), zgs_vec_load(second)));
}

static inline void Vu0SubVectorXYZ(void *destination, const void *minuend, const void *subtrahend) {
    zgs_vec_store(destination, zgs_vec_sub_xyz(zgs_vec_load(minuend), zgs_vec_load(subtrahend)));
}

static inline void Vu0SubVector(void *destination, const void *minuend, const void *subtrahend) {
    zgs_vec_store(destination, zgs_vec_sub(zgs_vec_load(minuend), zgs_vec_load(subtrahend)));
}

static inline void Vu0AddVector(void *destination, const void *first, const void *second) {
    zgs_vec_store(destination, zgs_vec_add(zgs_vec_load(first), zgs_vec_load(second)));
}

static inline void Vu0MulVector(void *destination, const void *first, const void *second) {
    zgs_vec_store(destination, zgs_vec_mul(zgs_vec_load(first), zgs_vec_load(second)));
}

static inline void Vu0SefMulVectorXYZ(void *destination, const void *first, const void *second) {
    zgs_vec_store(destination, zgs_vec_mul_xyz(zgs_vec_load(first), zgs_vec_load(second)));
}

static inline void Vu0SefScaleVectorXYZ(void *destination, const void *vector, float scale) {
    zgs_vec_store(destination, zgs_vec_scale_xyz(zgs_vec_load(vector), scale));
}

static inline void Vu0SefIntToFloatVector(void *destination, const void *source) {
    int32_t lanes[4];

    __builtin_memcpy(lanes, source, sizeof(lanes));
    zgs_vec_store(destination, zgs_vec_make((float)lanes[0], (float)lanes[1], (float)lanes[2], (float)lanes[3]));
}

/* The forms that differed only in their registers or in how they waited for the vector unit. */
#define Vu0SubVectorXYZ12(destination, minuend, subtrahend) Vu0SubVectorXYZ(destination, minuend, subtrahend)
#define Vu0SefAddVectorXYZ(destination, first, second) Vu0AddVectorXYZ(destination, first, second)
#define Vu0SefSubVectorXYZ(destination, minuend, subtrahend) Vu0SubVectorXYZ(destination, minuend, subtrahend)
#define Vu0SefScaleVectorXYZNI(destination, vector, scale) Vu0SefScaleVectorXYZ(destination, vector, scale)

#define Vu0ApplyMatrixXYZ(destination, matrix, vector) zgs_vec_apply_matrix_xyz(destination, matrix, vector)
#define Vu0ApplyMatrix33XYZ(destination, matrix, vector) zgs_vec_apply_matrix33_xyz(destination, matrix, vector)
#define Vu0ApplyMatrix2XYZ(destination, first, second, vector)                                                         \
    zgs_vec_apply_matrix2_xyz(destination, first, second, vector)

static inline void Vu0UnitMatrix(void *destination) {
    zgs_vec_identity((float (*)[4])destination);
}

static inline void Vu0CopyUnitMatrix(void *destination, const void *source) {
    Vector4 rows[3];

    __builtin_memcpy(rows, source, sizeof(rows));
    __builtin_memcpy(destination, rows, sizeof(rows));
    zgs_vec_store((unsigned char *)destination + 48, zgs_vec_origin());
}

static inline void Vu0SetOrigin(void *destination) {
    zgs_vec_store(destination, zgs_vec_origin());
}

static inline void Vu0MMathCopyPoint(void *destination, const void *source) {
    zgs_vec_store(destination, zgs_vec_with_w(zgs_vec_load(source), 1.0f));
}

static inline void Vu0MMathSetTranslation(void *matrix, const void *point) {
    zgs_vec_store((unsigned char *)matrix + 48, zgs_vec_with_w(zgs_vec_load(point), 1.0f));
}

#define Vu0DistanceSquaredXYZ(result, first, second)                                                                   \
    ((result) = zgs_vec_distance_squared_xyz(zgs_vec_load(first), zgs_vec_load(second)))

#define Vu0Sin(result, angle) ((result) = zgs_vec_sin(angle))
#define Vu0SinNI(result, angle) ((result) = zgs_vec_sin(angle))
#define Vu0Cos(result, angle) ((result) = zgs_vec_cos(angle))

#endif
