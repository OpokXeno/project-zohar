#include "common.h"

#include "shared.h"
#include "engine/zgs_vec.h"
#include "engine/zgs_console_float.h"

/* out = input * (axis * sin(angle / 2), cos(angle / 2)) for a unit axis. The sine scales all three lanes of the axis,
 * zeros included. */
static Vector4 *quaternionRotateAbout(Vector4 *outVector, Vector4 *inputVector, float angle, Vector4 axis) {
    float halfAngle = 0.5f;
    Vector4 a, b, cross, result;
    float dot;

    halfAngle *= angle;
    a = zgs_vec_load(inputVector);
    b.w = 1.0f * zgs_vec_cos(halfAngle);
    b = zgs_vec_with_w(zgs_vec_scale_xyz(axis, zgs_vec_sin(halfAngle)), b.w);
    cross = zgs_vec_cross_xyz(a, b, 0.0f);
    dot = (a.x * b.x + a.y * b.y) + a.z * b.z;
    result.w = a.w * b.w - dot;
    result.x = b.x * a.w + (cross.x + a.x * b.w);
    result.y = b.y * a.w + (cross.y + a.y * b.w);
    result.z = b.z * a.w + (cross.z + a.z * b.w);
    zgs_vec_store(outVector, result);
    return outVector;
}

/*
 * The weights of a spherical interpolation by blend over angle: sin((1 - blend) * angle) / sin(angle) for the start
 * and sin(angle * blend) / sin(angle) for the target.
 */
static void slerpWeights(float angle, float blend, float *startWeight, float *targetWeight) {
    float reciprocal = zgs_vec_quotient(1.0f, zgs_vec_sin(angle));
    float startSine = zgs_vec_sin((1.0f - blend) * angle);
    float targetSine = zgs_vec_sin(angle * blend);

    *startWeight = startSine * reciprocal;
    *targetWeight = targetSine * reciprocal;
}
/* Rotates the input quaternion about the X axis by angle: out = input * (axis * sin(angle / 2), cos(angle / 2)),
 * summed as in vu0QuaternionMultiply. */
Vector4 *x3_vu0QuaternionRotateAboutX(Vector4 *outVector, Vector4 *inputVector, float angle) {
    return quaternionRotateAbout(outVector, inputVector, angle, zgs_vec_make(1.0f, 0.0f, 0.0f, 1.0f));
}

/* Rotates the input quaternion about the Y axis by angle: out = input * (axis * sin(angle / 2), cos(angle / 2)),
 * summed as in vu0QuaternionMultiply. */
Vector4 *x3_vu0QuaternionRotateAboutY(Vector4 *outVector, Vector4 *inputVector, float angle) {
    return quaternionRotateAbout(outVector, inputVector, angle, zgs_vec_make(0.0f, 1.0f, 0.0f, 1.0f));
}

/* Rotates the input quaternion about the Z axis by angle: out = input * (axis * sin(angle / 2), cos(angle / 2)),
 * summed as in vu0QuaternionMultiply. */
Vector4 *x3_vu0QuaternionRotateAboutZ(Vector4 *outVector, Vector4 *inputVector, float angle) {
    return quaternionRotateAbout(outVector, inputVector, angle, zgs_vec_make(0.0f, 0.0f, 1.0f, 1.0f));
}


/* Spherical interpolation of quaternions from startVector towards endVector by blend into outVector, with its xyz
   made one unit long. The dot product includes w. A negative dot product negates the target (the shorter way round)
   but the angle is still taken from the dot product as it was. Returns 0 when the two already match (dot >= 1), else
   1. */
int x3_vu0QuaternionSlerp(AlignedVector4 *outVector, AlignedVector4 *startVector, AlignedVector4 *endVector, f32 blend) {
    Vector4 start = zgs_vec_load(startVector);
    Vector4 target = zgs_vec_load(endVector);
    Vector4 result;
    float dot = ((start.x * target.x + start.y * target.y) + start.z * target.z) + start.w * target.w;
    float startWeight, targetWeight, angle;

    if (!(0.0f <= dot)) {
        target = zgs_vec_scale(target, 0.0f - 1.0f);
    }
    if (dot >= 1.0f) {
        return 0;
    }
    angle = zgs_console_acos(dot);
    slerpWeights(angle, blend, &startWeight, &targetWeight);
    result = zgs_vec_add(zgs_vec_scale(start, startWeight), zgs_vec_scale(target, targetWeight));
    zgs_vec_store(outVector, zgs_vec_normalize_xyz(result));
    return 1;
}

/* Spherical interpolation from startVector towards endVector by blend into outVector, with its xyz made one unit long
   and w = 1 (dot product on x, y and z only). Returns 0 when the two already match (dot >= 1), else 1. */
int x3_vu0VectorSlerp(AlignedVector4 *outVector, AlignedVector4 *startVector, AlignedVector4 *endVector, f32 blend) {
    Vector4 start = zgs_vec_load(startVector);
    Vector4 target = zgs_vec_load(endVector);
    Vector4 result;
    float dot = (start.x * target.x + start.y * target.y) + start.z * target.z;
    float startWeight, targetWeight, angle;

    if (dot >= 1.0f) {
        return 0;
    }
    angle = zgs_console_acos(dot);
    slerpWeights(angle, blend, &startWeight, &targetWeight);
    result = zgs_vec_add_xyz(zgs_vec_scale_xyz(start, startWeight), zgs_vec_scale_xyz(target, targetWeight));
    result.w = 1.0f;
    zgs_vec_store(outVector, zgs_vec_normalize_xyz(result));
    return 1;
}