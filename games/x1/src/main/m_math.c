#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "m_math.h"
#include "main/m_math.h"
#include "main/sdv.h"
#include "vu0_macro.h"

#define MMATH_PI 3.1415927f
#define MMATH_TWO_PI 6.283185f

extern float x1_srsAtan2(float deltaX, float deltaZ);

/* The default operands of the routines that accept a null vector or matrix. */
extern const Vector4 x1_McMathUnitVector;
extern const float x1_McMathUnitMatrix[4][4];

float x1_MMathMakeRandom(void) {
    return (float)x1_xglSRand() * 3.051851e-05f;
}

float x1_MMathMakeRandom2PI(void) {
    return (float)x1_xglSRand() * 0.00019175344f;
}

/* Returns the signed angle from first to second in radians, taking the shorter way round. */
float x1_MMathCalcRotNear(float first, float second) {
    float difference = fmodf(second, MMATH_TWO_PI) - fmodf(first, MMATH_TWO_PI);

    if (__builtin_fabsf(difference) > MMATH_PI) {
        if (difference < 0.0f)
            difference += MMATH_TWO_PI;
        else
            difference -= MMATH_TWO_PI;
    }
    return difference;
}

/* Returns the signed angle from first to second in radians, adjusted so its magnitude is at least pi. */
float x1_MMathCalcRotFar(float first, float second) {
    float difference = fmodf(second, MMATH_TWO_PI) - fmodf(first, MMATH_TWO_PI);

    if (__builtin_fabsf(difference) < MMATH_PI) {
        if (difference < 0.0f)
            difference += MMATH_TWO_PI;
        else
            difference -= MMATH_TWO_PI;
    }
    return difference;
}

/*
 * Evaluates a cubic Hermite curve at parameter t from the two tangents and two
 * endpoints, stores the result in destination and returns destination.
 *
 * The parameter goes to lane x of vf1. The powers of t and the four blending
 * weights are built in vf2, vf3 and vf5..vf8 before the operands are loaded.
 */
float *x1_MMathCalcHermite(float *destination, float parameter, HermiteVector *tangent_first,
                           HermiteVector *tangent_second, HermiteVector *endpoint_first,
                           HermiteVector *endpoint_second) {
    x1_vu0_qmtc2_word(1, x1_float_bits(parameter));
    x1_vu0_vadd_bc(X1_VU0_XYZ, 2, 0, 1, X1_LANE_X);
    x1_vu0_vmul_bc(X1_VU0_XYZ, 2, 2, 1, X1_LANE_X);
    x1_vu0_vmul_bc(X1_VU0_Y, 2, 2, 1, X1_LANE_X);
    x1_vu0_vadd_bc(X1_VU0_XYZW, 3, 0, 0, X1_LANE_W);
    x1_vu0_vadd_bc(X1_VU0_XYZW, 3, 3, 0, X1_LANE_W);
    x1_vu0_vmr32(X1_VU0_XYZW, 3, 3);
    x1_vu0_vmul(X1_VU0_XYZ, 3, 3, 2);
    x1_vu0_vsub_bc(X1_VU0_Y, 5, 3, 3, X1_LANE_Z);
    x1_vu0_vadd_bc(X1_VU0_Y, 5, 5, 0, X1_LANE_W);
    x1_vu0_vsub_bc(X1_VU0_Z, 6, 3, 3, X1_LANE_Y);
    x1_vu0_vsub_bc(X1_VU0_Y, 7, 2, 3, X1_LANE_X);
    x1_vu0_vadd_bc(X1_VU0_Y, 7, 7, 1, X1_LANE_X);
    x1_vu0_vsub_bc(X1_VU0_Y, 8, 2, 2, X1_LANE_X);
    x1_vu0_lqc2(1, tangent_first);
    x1_vu0_lqc2(2, tangent_second);
    x1_vu0_lqc2(3, endpoint_first);
    x1_vu0_lqc2(4, endpoint_second);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 1, 7, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZ, 2, 8, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZ, 3, 5, X1_LANE_Y);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 1, 4, 6, X1_LANE_Z);
    x1_vu0_vmove(X1_VU0_W, 1, 0);
    x1_vu0_sqc2(1, destination);
    return destination;
}

void x1_MMathCalcHermitePrm(HermiteVector *tangent_start, HermiteVector *tangent_end, const HermiteVector *point_prev,
                            const HermiteVector *point_start, const HermiteVector *point_end,
                            const HermiteVector *point_next) {
    x1_vu0_lqc2(1, point_prev);
    x1_vu0_lqc2(2, point_start);
    x1_vu0_lqc2(3, point_end);
    x1_vu0_lqc2(4, point_next);
    x1_vu0_viaddi(5, 0, 8);
    x1_vu0_vmfir(X1_VU0_X, 5, 5);
    x1_vu0_vitof(X1_VU0_X, 5, 5, 4);
    x1_vu0_vsub(X1_VU0_XYZ, 6, 3, 1);
    x1_vu0_vsub(X1_VU0_XYZ, 7, 4, 2);
    x1_vu0_vmul_bc(X1_VU0_XYZ, 6, 6, 5, X1_LANE_X);
    x1_vu0_vmul_bc(X1_VU0_XYZ, 7, 7, 5, X1_LANE_X);
    x1_vu0_sqc2(6, tangent_start);
    x1_vu0_sqc2(7, tangent_end);
}

void *x1_MMathDeg2RadVector(void *destination, const Vector4 *source) {
    x1_vu0_qmtc2_word(1, x1_float_bits(0.017453292f));
    x1_vu0_lqc2(2, source);
    x1_vu0_vmul_bc(X1_VU0_XYZ, 2, 2, 1, X1_LANE_X);
    x1_vu0_sqc2(2, destination);
    return destination;
}

void *x1_MMathDeg2RadVectorI(void *destination, const Vector4 *source) {
    x1_vu0_qmtc2_word(1, x1_float_bits(0.017453292f));
    x1_vu0_lqc2(2, source);
    x1_vu0_vitof(X1_VU0_XYZ, 2, 2, 0);
    x1_vu0_vmul_bc(X1_VU0_XYZ, 2, 2, 1, X1_LANE_X);
    x1_vu0_sqc2(2, destination);
    return destination;
}

void *x1_MMathRad2DegVector(void *destination, const Vector4 *source) {
    x1_vu0_qmtc2_word(1, x1_float_bits(57.29578f));
    x1_vu0_lqc2(2, source);
    x1_vu0_vmul_bc(X1_VU0_XYZ, 2, 2, 1, X1_LANE_X);
    x1_vu0_sqc2(2, destination);
    return destination;
}

void *x1_MMathRad2DegVectorI(void *destination, const Vector4 *source) {
    x1_vu0_qmtc2_word(1, x1_float_bits(57.29578f));
    x1_vu0_lqc2(2, source);
    x1_vu0_vmul_bc(X1_VU0_XYZ, 2, 2, 1, X1_LANE_X);
    x1_vu0_vftoi(X1_VU0_XYZ, 2, 2, 0);
    x1_vu0_sqc2(2, destination);
    return destination;
}

void *x1_MMathNormalizeVector2(void *destination, const Vector4 *source) {
    x1_vu0_lqc2(1, source);
    x1_vu0_vmul(X1_VU0_XYZ, 2, 1, 1);
    x1_vu0_vadd_bc(X1_VU0_X, 2, 2, 2, X1_LANE_Y);
    x1_vu0_vadd_bc(X1_VU0_X, 2, 2, 2, X1_LANE_Z);
    x1_vu0_vrsqrt(0, X1_LANE_W, 2, X1_LANE_X);
    x1_vu0_vmove(X1_VU0_W, 2, 0);
    x1_vu0_vmulq(X1_VU0_XYZ, 2, 1);
    x1_vu0_sqc2(2, destination);
    return destination;
}

float x1_MMathCalcLength(const Vector4 *vector) {
    float result;
    x1_vu0_lqc2(1, vector);
    x1_vu0_vmul(X1_VU0_XYZ, 1, 1, 1);
    x1_vu0_vadd_bc(X1_VU0_X, 1, 1, 1, X1_LANE_Y);
    x1_vu0_vadd_bc(X1_VU0_X, 1, 1, 1, X1_LANE_Z);
    x1_vu0_vsqrt(1, X1_LANE_X);
    x1_vu0_vaddq(X1_VU0_X, 1, 0);
    result = x1_bits_float(x1_vu0_qmfc2_word(1));
    return result;
}

float x1_MMathCalcLengthXY(const Vector4 *vector) {
    float result;
    x1_vu0_lqc2(1, vector);
    x1_vu0_vmul(X1_VU0_X | X1_VU0_Y, 1, 1, 1);
    x1_vu0_vadd_bc(X1_VU0_X, 1, 1, 1, X1_LANE_Y);
    x1_vu0_vsqrt(1, X1_LANE_X);
    x1_vu0_vaddq(X1_VU0_X, 1, 0);
    result = x1_bits_float(x1_vu0_qmfc2_word(1));
    return result;
}

float x1_MMathCalcLengthXZ(const Vector4 *vector) {
    float result;
    x1_vu0_lqc2(1, vector);
    x1_vu0_vmul(X1_VU0_X | X1_VU0_Z, 1, 1, 1);
    x1_vu0_vadd_bc(X1_VU0_X, 1, 1, 1, X1_LANE_Z);
    x1_vu0_vsqrt(1, X1_LANE_X);
    x1_vu0_vaddq(X1_VU0_X, 1, 0);
    result = x1_bits_float(x1_vu0_qmfc2_word(1));
    return result;
}

float x1_MMathCalcLengthYZ(const Vector4 *vector) {
    float result;
    x1_vu0_lqc2(1, vector);
    x1_vu0_vmul(X1_VU0_Y | X1_VU0_Z, 1, 1, 1);
    x1_vu0_vadd_bc(X1_VU0_Y, 1, 1, 1, X1_LANE_Z);
    x1_vu0_vsqrt(1, X1_LANE_Y);
    x1_vu0_vaddq(X1_VU0_X, 1, 0);
    result = x1_bits_float(x1_vu0_qmfc2_word(1));
    return result;
}

float x1_MMathCalcDist(const Vector4 *first, const Vector4 *second) {
    float result;
    x1_vu0_lqc2(1, first);
    x1_vu0_lqc2(2, second);
    x1_vu0_vsub(X1_VU0_XYZ, 1, 2, 1);
    x1_vu0_vmul(X1_VU0_XYZ, 1, 1, 1);
    x1_vu0_vadd_bc(X1_VU0_X, 1, 1, 1, X1_LANE_Y);
    x1_vu0_vadd_bc(X1_VU0_X, 1, 1, 1, X1_LANE_Z);
    x1_vu0_vsqrt(1, X1_LANE_X);
    x1_vu0_vaddq(X1_VU0_X, 1, 0);
    result = x1_bits_float(x1_vu0_qmfc2_word(1));
    return result;
}

float x1_MMathCalcDistXZ(const Vector4 *first, const Vector4 *second) {
    float result;
    x1_vu0_lqc2(1, first);
    x1_vu0_lqc2(2, second);
    x1_vu0_vsub(X1_VU0_X | X1_VU0_Z, 1, 2, 1);
    x1_vu0_vmul(X1_VU0_X | X1_VU0_Z, 1, 1, 1);
    x1_vu0_vadd_bc(X1_VU0_X, 1, 1, 1, X1_LANE_Z);
    x1_vu0_vsqrt(1, X1_LANE_X);
    x1_vu0_vaddq(X1_VU0_X, 1, 0);
    result = x1_bits_float(x1_vu0_qmfc2_word(1));
    return result;
}

/* Stores the normalized vector from source to target in destination and returns it. */
Vector4 *x1_MMathCalcDirVector(Vector4 *destination, const Vector4 *source, const Vector4 *target) {
    x1_vu0_lqc2(1, source);
    x1_vu0_lqc2(2, target);
    x1_vu0_vsub(X1_VU0_XYZ, 2, 2, 1);
    x1_vu0_sqc2(2, destination);
    return x1_MMathNormalizeVector2(destination, destination);
}

/* Returns the bearing in the XZ plane from `from` to `to` (srsAtan2 of the XZ offset). */
float x1_MMathCalcDir(const Vector4 *from, const Vector4 *to) {
    return x1_srsAtan2(to->x - from->x, to->z - from->z);
}

/*
 * Writes the angles from source to target into out: x from the height difference
 * and XZ length, y from the XZ offset. A null source or target uses McMathUnitVector.
 */
Vector4 *x1_MMathCalcAngle(Vector4 *out, Vector4 *source, Vector4 *target) {
    Vector4 difference;
    float lengthXZ = 0.0f;

    if (source == NULL)
        source = (Vector4 *)&x1_McMathUnitVector;
    if (target == NULL)
        target = (Vector4 *)&x1_McMathUnitVector;
    x1_vu0_lqc2(1, source);
    x1_vu0_lqc2(2, target);
    x1_vu0_vsub(X1_VU0_XYZ, 3, 2, 1);
    x1_vu0_vmul(X1_VU0_X | X1_VU0_Z, 4, 3, 3);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 4, 4, X1_LANE_Z);
    x1_vu0_vsqrt(4, X1_LANE_X);
    x1_vu0_sqc2(3, &difference);
    x1_vu0_sqc2(0, out);
    x1_vu0_vaddq(X1_VU0_X, 1, 0);
    lengthXZ = x1_bits_float(x1_vu0_qmfc2_word(1));

    out->x = x1_srsAtan2(difference.y, lengthXZ);
    out->y = x1_srsAtan2(difference.x, difference.z);
    return out;
}

/* Like MMathCalcAngle, with the x and z offsets negated. */
Vector4 *x1_MMathCalcAngleCam(Vector4 *out, Vector4 *source, Vector4 *target) {
    Vector4 difference;
    float lengthXZ = 0.0f;

    if (source == NULL)
        source = (Vector4 *)&x1_McMathUnitVector;
    if (target == NULL)
        target = (Vector4 *)&x1_McMathUnitVector;
    x1_vu0_lqc2(1, source);
    x1_vu0_lqc2(2, target);
    x1_vu0_vsub(X1_VU0_XYZ, 3, 1, 2);
    x1_vu0_vmul(X1_VU0_X | X1_VU0_Z, 4, 3, 3);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 4, 4, X1_LANE_Z);
    x1_vu0_vsqrt(4, X1_LANE_X);
    x1_vu0_vsub(X1_VU0_Y, 3, 2, 1);
    x1_vu0_sqc2(3, &difference);
    x1_vu0_sqc2(0, out);
    x1_vu0_vaddq(X1_VU0_X, 1, 0);
    lengthXZ = x1_bits_float(x1_vu0_qmfc2_word(1));

    out->x = x1_srsAtan2(difference.y, lengthXZ);
    out->y = x1_srsAtan2(difference.x, difference.z);
    return out;
}

/* Stores base plus offset rotated about the Y axis by angle into destination. */
Vector4 *x1_MMathAddRotateVectorY(Vector4 *destination, float angle, const Vector4 *base, const Vector4 *offset) {
    x1_vu0_qmtc2_word(6, x1_float_bits(angle));
    x1_vu0_vmove(X1_VU0_X, 4, 6);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vmove(X1_VU0_X, 5, 1);
    x1_vu0_vmove(X1_VU0_X, 4, 6);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vmove(X1_VU0_X, 6, 1);
    x1_vu0_lqc2(2, base);
    x1_vu0_lqc2(3, offset);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 3, X1_LANE_Z);
    x1_vu0_vsub_bc(X1_VU0_Z, 4, 0, 3, X1_LANE_X);
    x1_vu0_vmula_bc(X1_VU0_X | X1_VU0_Z, 3, 5, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_X | X1_VU0_Z, 3, 4, 6, X1_LANE_X);
    x1_vu0_vadd(X1_VU0_XYZ, 2, 2, 3);
    x1_vu0_sqc2(2, destination);
    return destination;
}

Vector4 *x1_MMathCalcOffset(Vector4 *destination, const Vector4 *first, const Vector4 *second) {
    x1_vu0_lqc2(5, first);
    x1_vu0_lqc2(6, second);
    x1_vu0_vadd_bc(X1_VU0_W, 7, 5, 6, X1_LANE_Y);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_W);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vadd_bc(X1_VU0_Z, 7, 0, 1, X1_LANE_X);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_W);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vmove(X1_VU0_X, 7, 1);
    x1_vu0_vmove(X1_VU0_X, 4, 6);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vadd_bc(X1_VU0_Y, 7, 0, 1, X1_LANE_X);
    x1_vu0_vmove(X1_VU0_X, 4, 6);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vmul_bc(X1_VU0_X | X1_VU0_Z, 7, 7, 1, X1_LANE_X);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 7, 6, X1_LANE_W);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 5, 5, 0, X1_LANE_W);
    x1_vu0_sqc2(5, destination);
    return destination;
}

Vector4 *x1_MMathCalcOffsetXYZ(Vector4 *destination, const Vector4 *first, const Vector4 *second) {
    x1_vu0_lqc2(5, first);
    x1_vu0_lqc2(6, second);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 5, X1_LANE_W);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vmove(X1_VU0_X, 7, 1);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 5, X1_LANE_W);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vadd_bc(X1_VU0_X, 2, 0, 6, X1_LANE_Z);
    x1_vu0_vsub_bc(X1_VU0_Z, 2, 0, 6, X1_LANE_X);
    x1_vu0_vmula_bc(X1_VU0_X | X1_VU0_Z, 6, 7, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_X | X1_VU0_Z, 6, 2, 1, X1_LANE_X);
    x1_vu0_vadd(X1_VU0_XYZ, 5, 5, 6);
    x1_vu0_sqc2(5, destination);
    return destination;
}

/* Stores (first - second) * scale in destination. */
Vector4 *x1_MMathSubVectorMulS(Vector4 *destination, const Vector4 *first, const Vector4 *second, float scale) {
    x1_vu0_qmtc2_word(3, x1_float_bits(scale));
    x1_vu0_lqc2(1, first);
    x1_vu0_lqc2(2, second);
    x1_vu0_vsub(X1_VU0_XYZ, 1, 1, 2);
    x1_vu0_vmul_bc(X1_VU0_XYZ, 1, 1, 3, X1_LANE_X);
    x1_vu0_sqc2(1, destination);
    return destination;
}

/* Stores (first - second) / scale in destination. */
Vector4 *x1_MMathSubVectorDivS(Vector4 *destination, const Vector4 *first, const Vector4 *second, float scale) {
    x1_vu0_qmtc2_word(3, x1_float_bits(scale));
    x1_vu0_lqc2(1, first);
    x1_vu0_vdiv(0, X1_LANE_W, 3, X1_LANE_X);
    x1_vu0_lqc2(2, second);
    x1_vu0_vsub(X1_VU0_XYZ, 1, 1, 2);
    x1_vu0_vmulq(X1_VU0_XYZ, 1, 1);
    x1_vu0_sqc2(1, destination);
    return destination;
}

/* Stores the component-wise quotient first / second in destination; w is copied from first. */
Vector4 *x1_MMathDivVector(Vector4 *destination, const Vector4 *first, const Vector4 *second) {
    x1_vu0_lqc2(1, first);
    x1_vu0_lqc2(2, second);
    x1_vu0_vdiv(1, X1_LANE_X, 2, X1_LANE_X);
    x1_vu0_vmove(X1_VU0_W, 3, 1);
    x1_vu0_vaddq(X1_VU0_X, 3, 0);
    x1_vu0_vdiv(1, X1_LANE_Y, 2, X1_LANE_Y);
    x1_vu0_vaddq(X1_VU0_Y, 3, 0);
    x1_vu0_vdiv(1, X1_LANE_Z, 2, X1_LANE_Z);
    x1_vu0_vaddq(X1_VU0_Z, 3, 0);
    x1_vu0_sqc2(3, destination);
    return destination;
}

/* Divides the xyz components of source by scale and stores them in destination. */
Vector4 *x1_MMathDivVectorS(Vector4 *destination, const Vector4 *source, float scale) {
    x1_vu0_qmtc2_word(2, x1_float_bits(scale));
    x1_vu0_lqc2(1, source);
    x1_vu0_vdiv(0, X1_LANE_W, 2, X1_LANE_X);
    x1_vu0_vmulq(X1_VU0_XYZ, 1, 1);
    x1_vu0_sqc2(1, destination);
    return destination;
}

/* Stores the component-wise quotient first / second in destination, including w. */
Vector4 *x1_MMathDivVector4(Vector4 *destination, const Vector4 *first, const Vector4 *second) {
    x1_vu0_lqc2(1, first);
    x1_vu0_lqc2(2, second);
    x1_vu0_vdiv(1, X1_LANE_X, 2, X1_LANE_X);
    x1_vu0_vclear(X1_VU0_W, 3);
    x1_vu0_vaddq(X1_VU0_X, 3, 0);
    x1_vu0_vdiv(1, X1_LANE_Y, 2, X1_LANE_Y);
    x1_vu0_vaddq(X1_VU0_Y, 3, 0);
    x1_vu0_vdiv(1, X1_LANE_Z, 2, X1_LANE_Z);
    x1_vu0_vaddq(X1_VU0_Z, 3, 0);
    x1_vu0_vdiv(1, X1_LANE_W, 2, X1_LANE_W);
    x1_vu0_vaddq(X1_VU0_W, 3, 3);
    x1_vu0_sqc2(3, destination);
    return destination;
}

/* Divides all four components of source by scale and stores them in destination. */
Vector4 *x1_MMathDivVectorS4(Vector4 *destination, const Vector4 *source, float scale) {
    x1_vu0_qmtc2_word(2, x1_float_bits(scale));
    x1_vu0_lqc2(1, source);
    x1_vu0_vdiv(0, X1_LANE_W, 2, X1_LANE_X);
    x1_vu0_vmulq(X1_VU0_XYZW, 1, 1);
    x1_vu0_sqc2(1, destination);
    return destination;
}

/*
 * Returns 1 when the x, y and z lanes of the two vectors hold the same bits, 0 otherwise.
 * The w lanes are not compared: the first test covers the low half of the difference
 * (x and y) and the second one the words z and y.
 */
short x1_MMathIsVectorEqual(const Vector4 *first, const Vector4 *second) {
    short equal;
    x1_quadword left = x1_quadword_load(first);
    x1_quadword right = x1_quadword_load(second);
    x1_quadword difference;
    uint64_t wordsZY;

    difference.lo = left.lo ^ right.lo;
    difference.hi = left.hi ^ right.hi;
    equal = 1;
    if (difference.lo != 0)
        equal = 0;
    wordsZY = (difference.hi & 0xFFFFFFFFu) | (difference.lo & 0xFFFFFFFF00000000u);
    if (wordsZY != 0)
        equal = 0;
    return equal;
}

/* Returns 1 when the 128-bit contents of the two vectors are identical, 0 otherwise. */
short x1_MMathIsVectorEqual4(const Vector4 *first, const Vector4 *second) {
    short equal;
    x1_quadword left = x1_quadword_load(first);
    x1_quadword right = x1_quadword_load(second);
    x1_quadword difference;

    difference.lo = left.lo ^ right.lo;
    difference.hi = left.hi ^ right.hi;
    equal = 1;
    if (difference.lo != 0)
        equal = 0;
    if (difference.hi != 0)
        equal = 0;
    return equal;
}

/* Returns the dot product of the xyz components of first and second. */
float x1_MMathVectorDotProduct(const Vector4 *first, const Vector4 *second) {
    float result;

    x1_vu0_lqc2(1, first);
    x1_vu0_lqc2(2, second);
    x1_vu0_vmul(X1_VU0_XYZ, 1, 1, 2);
    x1_vu0_vadd_bc(X1_VU0_X, 1, 1, 1, X1_LANE_Y);
    x1_vu0_vadd_bc(X1_VU0_X, 1, 1, 1, X1_LANE_Z);
    result = x1_bits_float(x1_vu0_qmfc2_word(1));
    return result;
}

/* Stores the cross product of the xyz components in destination. Lane w is set to 1, the w of register 0. */
Vector4 *x1_MMathVectorCrossProduct(Vector4 *destination, const Vector4 *first, const Vector4 *second) {
    x1_vu0_lqc2(1, first);
    x1_vu0_lqc2(2, second);
    x1_vu0_vopmula(X1_VU0_XYZ, 1, 2);
    x1_vu0_vopmsub(X1_VU0_XYZ, 1, 2, 1);
    x1_vu0_vmove(X1_VU0_W, 1, 0);
    x1_vu0_sqc2(1, destination);
    return destination;
}

/* Stores first * (1 - parameter) + second * parameter in the xyz components of destination. */
Vector4 *x1_MMathVectorInterpolation(Vector4 *destination, const Vector4 *first, const Vector4 *second,
                                     float parameter) {
    x1_vu0_qmtc2_word(3, x1_float_bits(parameter));
    x1_vu0_vsub_bc(X1_VU0_W, 3, 0, 3, X1_LANE_X);
    x1_vu0_lqc2(1, first);
    x1_vu0_lqc2(2, second);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 1, 3, X1_LANE_W);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 1, 2, 3, X1_LANE_X);
    x1_vu0_sqc2(1, destination);
    return destination;
}

/*
 * Stores second + ((0, 0, 1) - first) * (parameter / 512) in the xyz lanes of destination.
 * Lane w comes from first. A null second uses McMathUnitVector.
 */
Vector4 *x1_MMathSpecialVectorSub(Vector4 *destination, const Vector4 *first, const Vector4 *second, float parameter) {
    float scaled;

    if (second == NULL)
        second = (Vector4 *)&x1_McMathUnitVector;
    scaled = 0.001953125f * parameter;
    x1_vu0_qmtc2_word(4, x1_float_bits(scaled));
    x1_vu0_lqc2(1, first);
    x1_vu0_lqc2(2, second);
    x1_vu0_vmr32(X1_VU0_XYZW, 3, 0);
    x1_vu0_vsub(X1_VU0_XYZ, 1, 3, 1);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 1, 4, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 1, 2, 0, X1_LANE_W);
    x1_vu0_sqc2(1, destination);
    return destination;
}

/*
 * Stores matrix multiplied by a rotation about the X axis by angle in out.
 * A null matrix uses McMathUnitMatrix.
 */
Matrix4 *x1_MMathRotateMatrixX(Matrix4 *out, Matrix4 *matrix, float angle) {
    if (matrix == NULL)
        matrix = (Matrix4 *)&x1_McMathUnitMatrix;
    x1_vu0_qmtc2_word(4, x1_float_bits(angle));
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vmove(X1_VU0_X, 5, 1);
    x1_vu0_qmtc2_word(4, x1_float_bits(angle));
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vmove(X1_VU0_X, 6, 1);
    x1_vu0_lqc2(1, matrix);
    x1_vu0_lqc2(2, x1_offset_const(matrix, 16));
    x1_vu0_lqc2(3, x1_offset_const(matrix, 32));
    x1_vu0_lqc2(4, x1_offset_const(matrix, 48));
    x1_vu0_sqc2(1, out);
    x1_vu0_sqc2(4, x1_offset(out, 48));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 2, 5, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 1, 3, 6, X1_LANE_X);
    x1_vu0_sqc2(1, x1_offset(out, 16));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 3, 5, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZW, 1, 2, 6, X1_LANE_X);
    x1_vu0_sqc2(1, x1_offset(out, 32));
    return out;
}

/*
 * Stores matrix multiplied by a rotation about the Y axis by angle in out.
 * A null matrix uses McMathUnitMatrix.
 */
Matrix4 *x1_MMathRotateMatrixY(Matrix4 *out, Matrix4 *matrix, float angle) {
    if (matrix == NULL)
        matrix = (Matrix4 *)&x1_McMathUnitMatrix;
    x1_vu0_qmtc2_word(4, x1_float_bits(angle));
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vmove(X1_VU0_X, 5, 1);
    x1_vu0_qmtc2_word(4, x1_float_bits(angle));
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vmove(X1_VU0_X, 6, 1);
    x1_vu0_lqc2(1, matrix);
    x1_vu0_lqc2(2, x1_offset_const(matrix, 16));
    x1_vu0_lqc2(3, x1_offset_const(matrix, 32));
    x1_vu0_lqc2(4, x1_offset_const(matrix, 48));
    x1_vu0_sqc2(2, x1_offset(out, 16));
    x1_vu0_sqc2(4, x1_offset(out, 48));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 1, 5, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZW, 2, 3, 6, X1_LANE_X);
    x1_vu0_sqc2(2, out);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 3, 5, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 2, 1, 6, X1_LANE_X);
    x1_vu0_sqc2(2, x1_offset(out, 32));
    return out;
}

/*
 * Stores matrix multiplied by a rotation about the Z axis by angle in out.
 * A null matrix uses McMathUnitMatrix.
 */
Matrix4 *x1_MMathRotateMatrixZ(Matrix4 *out, Matrix4 *matrix, float angle) {
    if (matrix == NULL)
        matrix = (Matrix4 *)&x1_McMathUnitMatrix;
    x1_vu0_qmtc2_word(4, x1_float_bits(angle));
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vmove(X1_VU0_X, 5, 1);
    x1_vu0_qmtc2_word(4, x1_float_bits(angle));
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vmove(X1_VU0_X, 6, 1);
    x1_vu0_lqc2(1, matrix);
    x1_vu0_lqc2(2, x1_offset_const(matrix, 16));
    x1_vu0_lqc2(3, x1_offset_const(matrix, 32));
    x1_vu0_lqc2(4, x1_offset_const(matrix, 48));
    x1_vu0_sqc2(3, x1_offset(out, 32));
    x1_vu0_sqc2(4, x1_offset(out, 48));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 1, 5, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 3, 2, 6, X1_LANE_X);
    x1_vu0_sqc2(3, out);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 2, 5, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZW, 3, 1, 6, X1_LANE_X);
    x1_vu0_sqc2(3, x1_offset(out, 16));
    return out;
}

/*
 * Stores matrix multiplied by rotations about the X and Y axes, by the x and y
 * components of angles, in out.
 */
Matrix4 *x1_MMathRotateMatrixXY(Matrix4 *out, const Matrix4 *matrix, const Vector4 *angles) {
    if (matrix == NULL)
        matrix = (Matrix4 *)&x1_McMathUnitMatrix;
    x1_vu0_lqc2(7, angles);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_X);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vadd_bc(X1_VU0_X, 5, 0, 1, X1_LANE_X);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_Y);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vadd_bc(X1_VU0_Y, 5, 0, 1, X1_LANE_X);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_X);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vadd_bc(X1_VU0_X, 6, 0, 1, X1_LANE_X);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_Y);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vadd_bc(X1_VU0_Y, 6, 0, 1, X1_LANE_X);
    x1_vu0_lqc2(1, matrix);
    x1_vu0_lqc2(2, x1_offset_const(matrix, 16));
    x1_vu0_lqc2(3, x1_offset_const(matrix, 32));
    x1_vu0_lqc2(4, x1_offset_const(matrix, 48));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 2, 5, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 7, 3, 6, X1_LANE_X);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 3, 5, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZW, 3, 2, 6, X1_LANE_X);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 1, 5, X1_LANE_Y);
    x1_vu0_vmsub_bc(X1_VU0_XYZW, 8, 3, 6, X1_LANE_Y);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 3, 5, X1_LANE_Y);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 3, 1, 6, X1_LANE_Y);
    x1_vu0_sqc2(8, out);
    x1_vu0_sqc2(7, x1_offset(out, 16));
    x1_vu0_sqc2(3, x1_offset(out, 32));
    x1_vu0_sqc2(4, x1_offset(out, 48));
    return out;
}

/*
 * Stores matrix multiplied by rotations about the Y and X axes, by the y and x
 * components of angles, in out.
 */
Matrix4 *x1_MMathRotateMatrixYX(Matrix4 *out, const Matrix4 *matrix, const Vector4 *angles) {
    if (matrix == NULL)
        matrix = (Matrix4 *)&x1_McMathUnitMatrix;
    x1_vu0_lqc2(7, angles);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_X);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vadd_bc(X1_VU0_X, 5, 0, 1, X1_LANE_X);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_Y);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vadd_bc(X1_VU0_Y, 5, 0, 1, X1_LANE_X);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_X);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vadd_bc(X1_VU0_X, 6, 0, 1, X1_LANE_X);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_Y);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vadd_bc(X1_VU0_Y, 6, 0, 1, X1_LANE_X);
    x1_vu0_lqc2(1, matrix);
    x1_vu0_lqc2(2, x1_offset_const(matrix, 16));
    x1_vu0_lqc2(3, x1_offset_const(matrix, 32));
    x1_vu0_lqc2(4, x1_offset_const(matrix, 48));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 1, 5, X1_LANE_Y);
    x1_vu0_vmsub_bc(X1_VU0_XYZW, 7, 3, 6, X1_LANE_Y);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 3, 5, X1_LANE_Y);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 3, 1, 6, X1_LANE_Y);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 2, 5, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 8, 3, 6, X1_LANE_X);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 3, 5, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZW, 3, 2, 6, X1_LANE_X);
    x1_vu0_sqc2(7, out);
    x1_vu0_sqc2(8, x1_offset(out, 16));
    x1_vu0_sqc2(3, x1_offset(out, 32));
    x1_vu0_sqc2(4, x1_offset(out, 48));
    return out;
}

/* Stores matrix multiplied by rotations about X, Y and Z, by the components of angles, in out. */
Matrix4 *x1_MMathRotateMatrixXYZ(Matrix4 *out, Matrix4 *matrix, const Vector4 *angles) {
    if (matrix == NULL)
        matrix = (Matrix4 *)&x1_McMathUnitMatrix;
    x1_vu0_lqc2(7, angles);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_X);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vadd_bc(X1_VU0_X, 5, 0, 1, X1_LANE_X);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_Y);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vadd_bc(X1_VU0_Y, 5, 0, 1, X1_LANE_X);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_Z);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vadd_bc(X1_VU0_Z, 5, 0, 1, X1_LANE_X);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_X);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vadd_bc(X1_VU0_X, 6, 0, 1, X1_LANE_X);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_Y);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vadd_bc(X1_VU0_Y, 6, 0, 1, X1_LANE_X);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_Z);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vadd_bc(X1_VU0_Z, 6, 0, 1, X1_LANE_X);
    x1_vu0_lqc2(1, matrix);
    x1_vu0_lqc2(2, x1_offset_const(matrix, 16));
    x1_vu0_lqc2(3, x1_offset_const(matrix, 32));
    x1_vu0_lqc2(4, x1_offset_const(matrix, 48));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 2, 5, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 7, 3, 6, X1_LANE_X);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 3, 5, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZW, 3, 2, 6, X1_LANE_X);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 1, 5, X1_LANE_Y);
    x1_vu0_vmsub_bc(X1_VU0_XYZW, 8, 3, 6, X1_LANE_Y);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 3, 5, X1_LANE_Y);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 3, 1, 6, X1_LANE_Y);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 8, 5, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 1, 7, 6, X1_LANE_Z);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 7, 5, X1_LANE_Z);
    x1_vu0_vmsub_bc(X1_VU0_XYZW, 2, 8, 6, X1_LANE_Z);
    x1_vu0_sqc2(1, out);
    x1_vu0_sqc2(2, x1_offset(out, 16));
    x1_vu0_sqc2(3, x1_offset(out, 32));
    x1_vu0_sqc2(4, x1_offset(out, 48));
    return out;
}

/* Stores matrix multiplied by rotations about Y, X and Z, by the components of angles, in out. */
Matrix4 *x1_MMathRotateMatrixYXZ(Matrix4 *out, Matrix4 *matrix, const Vector4 *angles) {
    if (matrix == NULL)
        matrix = (Matrix4 *)&x1_McMathUnitMatrix;
    x1_vu0_lqc2(7, angles);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_X);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vadd_bc(X1_VU0_X, 5, 0, 1, X1_LANE_X);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_Y);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vadd_bc(X1_VU0_Y, 5, 0, 1, X1_LANE_X);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_Z);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vadd_bc(X1_VU0_Z, 5, 0, 1, X1_LANE_X);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_X);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vadd_bc(X1_VU0_X, 6, 0, 1, X1_LANE_X);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_Y);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vadd_bc(X1_VU0_Y, 6, 0, 1, X1_LANE_X);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 0, 7, X1_LANE_Z);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vadd_bc(X1_VU0_Z, 6, 0, 1, X1_LANE_X);
    x1_vu0_lqc2(1, matrix);
    x1_vu0_lqc2(2, x1_offset_const(matrix, 16));
    x1_vu0_lqc2(3, x1_offset_const(matrix, 32));
    x1_vu0_lqc2(4, x1_offset_const(matrix, 48));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 1, 5, X1_LANE_Y);
    x1_vu0_vmsub_bc(X1_VU0_XYZW, 7, 3, 6, X1_LANE_Y);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 3, 5, X1_LANE_Y);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 3, 1, 6, X1_LANE_Y);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 2, 5, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 8, 3, 6, X1_LANE_X);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 3, 5, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZW, 3, 2, 6, X1_LANE_X);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 7, 5, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 1, 8, 6, X1_LANE_Z);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 8, 5, X1_LANE_Z);
    x1_vu0_vmsub_bc(X1_VU0_XYZW, 2, 7, 6, X1_LANE_Z);
    x1_vu0_sqc2(1, out);
    x1_vu0_sqc2(2, x1_offset(out, 16));
    x1_vu0_sqc2(3, x1_offset(out, 32));
    x1_vu0_sqc2(4, x1_offset(out, 48));
    return out;
}

/* Stores matrix multiplied by vector in out. */
Vector4 *x1_MMathApplyMatrix(Vector4 *out, Matrix4 *matrix, const Vector4 *vector) {
    x1_vu0_lqc2(1, vector);
    x1_vu0_lqc2(2, matrix);
    x1_vu0_lqc2(3, x1_offset_const(matrix, 16));
    x1_vu0_lqc2(4, x1_offset_const(matrix, 32));
    x1_vu0_lqc2(5, x1_offset_const(matrix, 48));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 2, 1, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 3, 1, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 4, 1, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 1, 5, 1, X1_LANE_W);
    x1_vu0_sqc2(1, out);
    return out;
}

/* Stores left multiplied by right in out. */
Matrix4 *x1_MMathMulMatrix(Matrix4 *out, Matrix4 *left, Matrix4 *right) {
    x1_vu0_lqc2(2, left);
    x1_vu0_lqc2(3, x1_offset_const(left, 16));
    x1_vu0_lqc2(4, x1_offset_const(left, 32));
    x1_vu0_lqc2(5, x1_offset_const(left, 48));
    x1_vu0_lqc2(1, right);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 2, 1, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 3, 1, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 4, 1, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 6, 5, 1, X1_LANE_W);
    x1_vu0_sqc2(6, out);
    x1_vu0_lqc2(1, x1_offset_const(right, 16));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 2, 1, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 3, 1, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 4, 1, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 6, 5, 1, X1_LANE_W);
    x1_vu0_sqc2(6, x1_offset(out, 16));
    x1_vu0_lqc2(1, x1_offset_const(right, 32));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 2, 1, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 3, 1, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 4, 1, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 6, 5, 1, X1_LANE_W);
    x1_vu0_sqc2(6, x1_offset(out, 32));
    x1_vu0_lqc2(1, x1_offset_const(right, 48));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 2, 1, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 3, 1, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 4, 1, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 6, 5, 1, X1_LANE_W);
    x1_vu0_sqc2(6, x1_offset(out, 48));
    return out;
}

/* Multiplies each column of matrix by the matching component of scale, storing the result in out. */
Matrix4 *x1_MMathScaleMatrix(Matrix4 *out, Matrix4 *matrix, const Vector4 *scale) {
    x1_vu0_lqc2(5, scale);
    x1_vu0_lqc2(1, matrix);
    x1_vu0_lqc2(2, x1_offset_const(matrix, 16));
    x1_vu0_lqc2(3, x1_offset_const(matrix, 32));
    x1_vu0_lqc2(4, x1_offset_const(matrix, 48));
    x1_vu0_vmul_bc(X1_VU0_XYZW, 1, 1, 5, X1_LANE_X);
    x1_vu0_vmul_bc(X1_VU0_XYZW, 2, 2, 5, X1_LANE_Y);
    x1_vu0_vmul_bc(X1_VU0_XYZW, 3, 3, 5, X1_LANE_Z);
    x1_vu0_vmul_bc(X1_VU0_XYZW, 4, 4, 5, X1_LANE_W);
    x1_vu0_sqc2(1, out);
    x1_vu0_sqc2(2, x1_offset(out, 16));
    x1_vu0_sqc2(3, x1_offset(out, 32));
    x1_vu0_sqc2(4, x1_offset(out, 48));
    return out;
}

/* Multiplies every element of matrix by scale, storing the result in out. */
Matrix4 *x1_MMathScaleMatrixS(Matrix4 *out, const Matrix4 *matrix, float scale) {
    x1_vu0_qmtc2_word(5, x1_float_bits(scale));
    x1_vu0_lqc2(1, matrix);
    x1_vu0_lqc2(2, x1_offset_const(matrix, 16));
    x1_vu0_lqc2(3, x1_offset_const(matrix, 32));
    x1_vu0_lqc2(4, x1_offset_const(matrix, 48));
    x1_vu0_vmul_bc(X1_VU0_XYZW, 1, 1, 5, X1_LANE_X);
    x1_vu0_vmul_bc(X1_VU0_XYZW, 2, 2, 5, X1_LANE_X);
    x1_vu0_vmul_bc(X1_VU0_XYZW, 3, 3, 5, X1_LANE_X);
    x1_vu0_vmul_bc(X1_VU0_XYZW, 4, 4, 5, X1_LANE_X);
    x1_vu0_sqc2(1, out);
    x1_vu0_sqc2(2, x1_offset(out, 16));
    x1_vu0_sqc2(3, x1_offset(out, 32));
    x1_vu0_sqc2(4, x1_offset(out, 48));
    return out;
}

/* Stores matrix multiplied by the translation matrix for translation in out. */
Matrix4 *x1_MMathTranslateMatrix(Matrix4 *out, Matrix4 *matrix, const Vector4 *translation) {
    x1_vu0_lqc2(5, translation);
    x1_vu0_lqc2(1, matrix);
    x1_vu0_lqc2(2, x1_offset_const(matrix, 16));
    x1_vu0_lqc2(3, x1_offset_const(matrix, 32));
    x1_vu0_lqc2(4, x1_offset_const(matrix, 48));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 1, 5, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 2, 5, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 3, 5, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 4, 4, 0, X1_LANE_W);
    x1_vu0_sqc2(1, out);
    x1_vu0_sqc2(2, x1_offset(out, 16));
    x1_vu0_sqc2(3, x1_offset(out, 32));
    x1_vu0_sqc2(4, x1_offset(out, 48));
    return out;
}

/* Sets out to the identity rotated by the yaw (atan2 of x and z) and pitch (atan2 of y and XZ length) of direction. */
Matrix4 *x1_MMathCalcMatrixVector(Matrix4 *out, const Vector4 *direction) {
    float directionX;

    Vu0UnitMatrix(out);

    directionX = direction->x;
    if (directionX == 0.0f && direction->z == 0.0f) {
        x1_MMathRotateMatrixX(out, out, x1_srsAtan2(direction->y, 0.0f));
    } else {
        x1_MMathRotateMatrixY(out, out, x1_srsAtan2(directionX, direction->z));
        x1_MMathRotateMatrixX(out, out, x1_srsAtan2(direction->y, x1_MMathCalcLengthXZ(direction)));
    }
    return out;
}

/* Stores the negation of the third column of matrix in out. */
Vector4 *x1_MMathCalcVectorMatrix(Vector4 *out, const Matrix4 *matrix) {
    x1_vu0_lqc2(1, x1_offset_const(matrix, 32));
    x1_vu0_vsub(X1_VU0_XYZW, 2, 0, 1);
    x1_vu0_sqc2(2, out);
    return out;
}

/* Writes the x and y angles of the direction stored in the third column of matrix, negated, into out. */
Vector4 *x1_MMathCalcAngleMatrix(Vector4 *out, const Matrix4 *matrix) {
    Vector4 direction;

    x1_MMathCalcVectorMatrix(&direction, matrix);
    Vu0SetOrigin(out);
    out->x = x1_srsAtan2(direction.y, x1_MMathCalcLengthXZ(&direction));
    out->y = x1_srsAtan2(direction.x, direction.z);
    return out;
}

/* Transforms point by matrix, divides by w and stores the screen coordinates in destination. */
void x1_MMathRotTransPers(Vector4 *destination, const StudioCamera *camera, const Matrix4 *matrix,
                          const Vector4 *point) {
    x1_vu0_lqc2(1, point);
    x1_vu0_lqc2(2, matrix);
    x1_vu0_lqc2(3, x1_offset_const(matrix, 16));
    x1_vu0_lqc2(4, x1_offset_const(matrix, 32));
    x1_vu0_lqc2(5, x1_offset_const(matrix, 48));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 2, 1, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 3, 1, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 4, 1, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 1, 5, 1, X1_LANE_W);
    x1_vu0_vdiv(0, X1_LANE_W, 1, X1_LANE_W);
    x1_vu0_lqc2(2, &camera->screenScale);
    x1_vu0_lqc2(3, &camera->screenOffset);
    x1_vu0_vsub(X1_VU0_XYZW, 4, 0, 0);
    x1_vu0_vmulq(X1_VU0_XYZ, 1, 1);
    x1_vu0_vmula(X1_VU0_XYZ, 1, 2);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 4, 3, 0, X1_LANE_W);
    x1_vu0_vftoi(X1_VU0_X | X1_VU0_Y, 1, 4, 4);
    x1_vu0_vftoi(X1_VU0_Z | X1_VU0_W, 1, 4, 0);
    x1_vu0_sqc2(1, destination);
}

/* Like MMathRotTransPers, but clips the point; returns 0x8000 when the VU0 clip flags are set, 0 otherwise. */
int x1_MMathRotTransPersClip(Vector4 *destination, const StudioCamera *camera, const Matrix4 *matrix,
                             const Vector4 *point) {
    int result;

    x1_vu0_lqc2(1, point);
    x1_vu0_lqc2(2, matrix);
    x1_vu0_lqc2(3, x1_offset_const(matrix, 16));
    x1_vu0_lqc2(4, x1_offset_const(matrix, 32));
    x1_vu0_lqc2(5, x1_offset_const(matrix, 48));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 2, 1, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 3, 1, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 4, 1, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 1, 5, 1, X1_LANE_W);
    x1_vu0_vdiv(0, X1_LANE_W, 1, X1_LANE_W);
    x1_vu0_ctc2_clip(0);
    x1_vu0_lqc2(2, &camera->screenScale);
    x1_vu0_lqc2(3, &camera->screenOffset);
    x1_vu0_vmulq(X1_VU0_XYZ, 4, 1);
    x1_vu0_vclipw(4, 0);
    x1_vu0_vmula(X1_VU0_XYZ, 4, 2);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 5, 3, 0, X1_LANE_W);
    x1_vu0_vftoi(X1_VU0_X | X1_VU0_Y, 1, 5, 4);
    x1_vu0_vftoi(X1_VU0_Z, 1, 5, 0);
    result = (int)x1_vu0_cfc2_clip();
    if (result != 0)
        result = 0x8000;
    x1_vu0_qmtc2_word(2, (uint32_t)result);
    x1_vu0_vmr32(X1_VU0_W, 1, 2);
    x1_vu0_sqc2(1, destination);
    return result;
}
