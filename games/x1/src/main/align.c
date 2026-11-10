#include "common.h"
#include "shared.h"
#include "align.h"
#include "main/matrix_print.h"
#include "vu0_macro.h"

/* The CUR_MATRIX_* helpers are defined in matrix_print.c. Their angle
 * arguments point at float values stored as int bit patterns. */
extern void x1_CUR_MATRIX_Unit(void);
void x1_alignXYAxis(void) {}

/*
 * The direction split into the sines and cosines of two angles, on the vector unit. One lane
 * of the direction is negated first. With h the length of the direction in the plane of the
 * first rotation, l its whole length and k = 1 + 1 / l:
 *
 *   alignComponentsX   components = (x / h, -y / h, z * k, h * k)
 *
 * so that y and x give the sine and cosine of the heading, and z and w are the sine and
 * cosine of the pitch times a common factor, which the arc tangent of the pair does not
 * see. The factor is 1 + 1 / l and not 1 / l because the reciprocal is added to lane w of
 * register 0, which is 1. Each quotient is a product with a reciprocal square root, and h is
 * the reciprocal of 1 / h.
 */
static void alignComponentsX(Vector4 *components, const Vector4 *direction) {
    x1_vu0_lqc2(1, direction);
    x1_vu0_vsub_bc(X1_VU0_Y, 11, 0, 0, X1_LANE_W);
    x1_vu0_vmul(X1_VU0_XYZ, 2, 1, 1);
    x1_vu0_vmul(X1_VU0_Y, 1, 1, 11);
    x1_vu0_vadd_bc(X1_VU0_X, 3, 2, 2, X1_LANE_Y);
    x1_vu0_vrsqrt(0, X1_LANE_W, 3, X1_LANE_X);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 3, 2, X1_LANE_Z);
    x1_vu0_vaddq(X1_VU0_X, 5, 0);
    x1_vu0_vrsqrt(0, X1_LANE_W, 4, X1_LANE_X);
    x1_vu0_vmul_bc(X1_VU0_X | X1_VU0_Y, 10, 1, 5, X1_LANE_X);
    x1_vu0_vaddq(X1_VU0_W, 5, 0);
    x1_vu0_vdiv(0, X1_LANE_W, 5, X1_LANE_X);
    x1_vu0_vmul_bc(X1_VU0_Z, 10, 1, 5, X1_LANE_W);
    x1_vu0_vmulq(X1_VU0_W, 10, 5);
    x1_vu0_sqc2(10, components);
}

/*
 * The same for the two other axes. The plane of the first rotation is that of y and z and
 * the negated lane is z (for the Y axis) or x (for the Z axis):
 *
 *   components = (x * k, y / h, z / h, h * k), with the negated lane negated
 */
static void alignComponentsYZ(Vector4 *components, const Vector4 *direction, int negated_lane) {
    int negated_mask = 1 << negated_lane;

    x1_vu0_lqc2(1, direction);
    x1_vu0_vsub_bc(negated_mask, 11, 0, 0, X1_LANE_W);
    x1_vu0_vmul(X1_VU0_XYZ, 2, 1, 1);
    x1_vu0_vmul(negated_mask, 1, 1, 11);
    x1_vu0_vadd_bc(X1_VU0_Z, 3, 2, 2, X1_LANE_Y);
    x1_vu0_vrsqrt(0, X1_LANE_W, 3, X1_LANE_Z);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 2, 3, X1_LANE_Z);
    x1_vu0_vaddq(X1_VU0_X, 5, 0);
    x1_vu0_vrsqrt(0, X1_LANE_W, 4, X1_LANE_X);
    x1_vu0_vmul_bc(X1_VU0_Y | X1_VU0_Z, 10, 1, 5, X1_LANE_X);
    x1_vu0_vaddq(X1_VU0_W, 5, 0);
    x1_vu0_vdiv(0, X1_LANE_W, 5, X1_LANE_X);
    x1_vu0_vmul_bc(X1_VU0_X, 10, 1, 5, X1_LANE_W);
    x1_vu0_vmulq(X1_VU0_W, 10, 5);
    x1_vu0_sqc2(10, components);
}

/*
 * Gives the yaw/pitch Euler pair that turns the local X axis onto direction.
 * alignComponentsX leaves the heading's sin/cos in components.y/x and the
 * pitch's sin/cos in components.z/w; euler->x is 0 and euler->w is 1.
 */
void x1_alignXAxisEuler(const Vector4 *direction, Vector4 *euler) {
    Vector4 components;
    float pitch;

    alignComponentsX(&components, direction);

    euler->w = 1.0f;
    euler->z = x1_xglAtan2(components.y, components.x);
    pitch = x1_xglAtan2(components.z, components.w);
    euler->x = 0.0f;
    euler->y = pitch;
}

/* Each angle is written as a float (atan2) and read back as its bit pattern
 * by the CUR_MATRIX_R*4s helpers. */
typedef union {
    float value[3];
    int bits[3];
} AlignRotationAngles;

/* Writes into matrix the rotation (Y, then Z) that turns the X axis onto
 * direction. */
void x1_alignXAxis(const Vector4 *direction, Matrix4 matrix) {
    AlignRotationAngles rotation_angles;
    Vector4 components;

    alignComponentsX(&components, direction);

    rotation_angles.value[0] = 0.0f;
    rotation_angles.value[1] = x1_xglAtan2(components.z, components.w);
    rotation_angles.value[2] = x1_xglAtan2(components.y, components.x);
    x1_CUR_MATRIX_Unit();
    x1_CUR_MATRIX_Ry4s(&rotation_angles.bits[1]);
    x1_CUR_MATRIX_Rz4s(&rotation_angles.bits[2]);
    x1_CUR_MATRIX_Get(matrix);
}

/* Writes into matrix the rotation (X, then Z) that turns the Y axis onto
 * direction. */
void x1_alignYAxis(const Vector4 *direction, Matrix4 matrix) {
    AlignRotationAngles rotation_angles;
    Vector4 components;

    alignComponentsYZ(&components, direction, X1_LANE_Z);

    rotation_angles.value[0] = x1_xglAtan2(components.z, components.y);
    rotation_angles.value[1] = 0.0f;
    rotation_angles.value[2] = x1_xglAtan2(components.x, components.w);
    x1_CUR_MATRIX_Unit();
    x1_CUR_MATRIX_Rx4s(&rotation_angles.bits[0]);
    x1_CUR_MATRIX_Rz4s(&rotation_angles.bits[2]);
    x1_CUR_MATRIX_Get(matrix);
}

/* Writes into matrix the rotation (X, then Y) that turns the Z axis onto
 * direction. */
void x1_alignZAxis(const Vector4 *direction, Matrix4 matrix) {
    AlignRotationAngles rotation_angles;
    Vector4 components;

    alignComponentsYZ(&components, direction, X1_LANE_X);

    rotation_angles.value[0] = x1_xglAtan2(components.y, components.z);
    rotation_angles.value[1] = x1_xglAtan2(components.x, components.w);
    rotation_angles.value[2] = 0.0f;
    x1_CUR_MATRIX_Unit();
    x1_CUR_MATRIX_Rx4s(&rotation_angles.bits[0]);
    x1_CUR_MATRIX_Ry4s(&rotation_angles.bits[1]);
    x1_CUR_MATRIX_Get(matrix);
}
