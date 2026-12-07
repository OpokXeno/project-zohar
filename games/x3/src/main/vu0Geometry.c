#include "common.h"
#include "shared.h"
#include "engine/zgs_vec.h"

/* Quaternion product lhs * rhs (not a cross product), stored in product: w = lhs.w * rhs.w - dot(lhs.xyz, rhs.xyz),
 * xyz = rhs.w * lhs.xyz + (cross(lhs, rhs) + lhs.w * rhs.xyz), summed in that order. */
AlignedVector4 *x3_vu0QuaternionMultiply(AlignedVector4 *product, AlignedVector4 *lhs, AlignedVector4 *rhs) {
    Vector4 a = zgs_vec_load(lhs);
    Vector4 b = zgs_vec_load(rhs);
    Vector4 cross = zgs_vec_cross_xyz(a, b, 0.0f);
    float dot = (a.x * b.x + a.y * b.y) + a.z * b.z;
    Vector4 result;

    result.w = a.w * b.w - dot;
    result.x = b.x * a.w + (cross.x + a.x * b.w);
    result.y = b.y * a.w + (cross.y + a.y * b.w);
    result.z = b.z * a.w + (cross.z + a.z * b.w);
    zgs_vec_store(product, result);
    return product;
}

/* Dot product of lhs and rhs over x, y, z and w, summed from x onward. */
f32 x3_vu0Dot(AlignedVector4 *lhs, AlignedVector4 *rhs) {
    Vector4 a = zgs_vec_load(lhs);
    Vector4 b = zgs_vec_load(rhs);

    return ((a.x * b.x + a.y * b.y) + a.z * b.z) + a.w * b.w;
}

/* Quaternion from axis and angle: w = cos(angle / 2), xyz = axis * sin(angle / 2). */
AlignedVector4 *x3_vu0AxisAngleToQuaternion(AlignedVector4 *quaternion, AlignedVector4 *axis, f32 angle) {
    float half = angle * 0.5f;
    Vector4 direction = zgs_vec_load(axis);
    Vector4 result;

    result.w = 1.0f * zgs_vec_cos(half);
    result = zgs_vec_with_w(zgs_vec_scale_xyz(direction, zgs_vec_sin(half)), result.w);
    zgs_vec_store(quaternion, result);
    return quaternion;
}

/* Axis and angle of a unit quaternion: angle = 2 * acos(w); the axis is xyz divided by its length. A zero
 * length gives the axis (0, 1, 0) and angle 0. */
void x3_quaternionToAxisAngle(AlignedVector4 *axis, f32 *angle, AlignedVector4 *quaternion) {
    f32 twiceAcosW = zgs_console_acos(quaternion->w) * 2.0f;
    f32 xyzLength =
        __builtin_sqrtf(quaternion->x * quaternion->x + quaternion->y * quaternion->y + quaternion->z * quaternion->z);

    if (xyzLength != 0.0f) {
        axis->x = quaternion->x / xyzLength;
        axis->y = quaternion->y / xyzLength;
        axis->z = quaternion->z / xyzLength;
        axis->w = 1.0f;
        *angle = twiceAcosW;
    } else {
        axis->x = 0.0f;
        axis->y = 1.0f;
        axis->z = 0.0f;
        axis->w = 1.0f;
        *angle = 0.0f;
    }
}