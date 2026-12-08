#include "common.h"
#include "shared.h"
#include <math.h>
#include "engine/zgs_vec.h"

/* Quaternion of a rotation by angle about the X axis: w = cos(angle / 2), x = sin(angle / 2). */
AlignedVector4 *x3_quaternionFromAngleX(AlignedVector4 *quaternion, f32 angle) {
    float half = angle * 0.5f;
    Vector4 result = zgs_vec_make(0.0f, 0.0f, 0.0f, 0.0f);

    result.w = 1.0f * zgs_vec_cos(half);
    result.x = 0.0f + zgs_vec_sin(half);
    zgs_vec_store(quaternion, result);
    return quaternion;
}

/* Quaternion of a rotation by angle about the Y axis: w = cos(angle / 2), y = sin(angle / 2). */
AlignedVector4 *x3_quaternionFromAngleY(AlignedVector4 *quaternion, f32 angle) {
    float half = angle * 0.5f;
    Vector4 result = zgs_vec_make(0.0f, 0.0f, 0.0f, 0.0f);

    result.w = 1.0f * zgs_vec_cos(half);
    result.y = 0.0f + zgs_vec_sin(half);
    zgs_vec_store(quaternion, result);
    return quaternion;
}

/* Quaternion of a rotation by angle about the Z axis: w = cos(angle / 2), z = sin(angle / 2). */
AlignedVector4 *x3_quaternionFromAngleZ(AlignedVector4 *quaternion, f32 angle) {
    float half = angle * 0.5f;
    Vector4 result = zgs_vec_make(0.0f, 0.0f, 0.0f, 0.0f);

    result.w = 1.0f * zgs_vec_cos(half);
    result.z = 0.0f + zgs_vec_sin(half);
    zgs_vec_store(quaternion, result);
    return quaternion;
}

/* Shortest-arc quaternion that turns the unit vector from into to: xyz = cross(from, to) / s and w = s / 2, with
 * s = sqrt(2 * (dot(from, to) + 1)). When from and to are opposite (s under 0.01) it stores (0, 1, 0, 0) and returns
 * 0. */
int x3_quaternionFromToRotation(AlignedVector4 *quaternion, AlignedVector4 *fromVector, AlignedVector4 *toVector) {
    Vector4 from = zgs_vec_load(fromVector);
    Vector4 to = zgs_vec_load(toVector);
    float sum = ((from.x * to.x + from.y * to.y) + from.z * to.z) + 1.0f;
    float sumLength;
    float reciprocal;
    Vector4 cross;

    sum = sum + sum;
    sumLength = 0.0f + zgs_vec_root(sum);
    cross = zgs_vec_cross_xyz(from, to, 0.0f);
    if (fabsf(sumLength) < 0.01f) {
        zgs_vec_store(quaternion, zgs_vec_make(0.0f, 1.0f, 0.0f, 0.0f));
        return 0;
    }
    reciprocal = zgs_vec_quotient(1.0f, sumLength);
    cross.w = 0.5f * sumLength;
    zgs_vec_store(quaternion, zgs_vec_scale_xyz(cross, reciprocal));
    return 1;
}

/* quaternion = left * q(axis, angle), where q(axis, angle) = (axis * sin(angle / 2), cos(angle / 2)). The product
 * sums as in vu0QuaternionMultiply. */
AlignedVector4 *x3_quaternionMulAxisAngle(AlignedVector4 *quaternion, AlignedVector4 *left, AlignedVector4 *axis,
                                       f32 angle) {
    float half = angle * 0.5f;
    Vector4 a = zgs_vec_load(left);
    Vector4 direction = zgs_vec_load(axis);
    Vector4 b, cross, result;
    float dot;

    b.w = 1.0f * zgs_vec_cos(half);
    b = zgs_vec_with_w(zgs_vec_scale_xyz(direction, zgs_vec_sin(half)), b.w);
    cross = zgs_vec_cross_xyz(a, b, 0.0f);
    dot = (a.x * b.x + a.y * b.y) + a.z * b.z;
    result.w = a.w * b.w - dot;
    result.x = b.x * a.w + (cross.x + a.x * b.w);
    result.y = b.y * a.w + (cross.y + a.y * b.w);
    result.z = b.z * a.w + (cross.z + a.z * b.w);
    zgs_vec_store(quaternion, result);
    return quaternion;
}

/* Row 0 of the rotation matrix of quaternion (x, y, z, w): (1 - 2yy - 2zz, 2yx + 2zw, 2zx - 2yw, 1), each product
 * taken of the doubled component. */
AlignedVector4 *x3_quatRotationRowX(AlignedVector4 *rotationRow, AlignedVector4 *quaternion) {
    Vector4 q = zgs_vec_load(quaternion);
    Vector4 twice = zgs_vec_add(q, q);
    Vector4 row;

    row.y = (0.0f + twice.y * q.x) + twice.z * q.w;
    row.z = (0.0f + twice.z * q.x) - twice.y * q.w;
    row.x = (1.0f - twice.y * q.y) - twice.z * q.z;
    row.w = 1.0f;
    zgs_vec_store(rotationRow, row);
    return rotationRow;
}

/* Row 1 of the rotation matrix of quaternion (x, y, z, w): (2xy - 2zw, 1 - 2xx - 2zz, 2zy + 2xw, 1). */
AlignedVector4 *x3_quatRotationRowY(AlignedVector4 *rotationRow, AlignedVector4 *quaternion) {
    Vector4 q = zgs_vec_load(quaternion);
    Vector4 twice = zgs_vec_add(q, q);
    Vector4 row;

    row.z = (0.0f + twice.z * q.y) + twice.x * q.w;
    row.x = (0.0f + twice.x * q.y) - twice.z * q.w;
    row.y = (1.0f - twice.x * q.x) - twice.z * q.z;
    row.w = 1.0f;
    zgs_vec_store(rotationRow, row);
    return rotationRow;
}

/* Row 2 of the rotation matrix of quaternion (x, y, z, w): (2xz + 2yw, 2yz - 2xw, 1 - 2xx - 2yy, 1). */
AlignedVector4 *x3_quatRotationRowZ(AlignedVector4 *rotationRow, AlignedVector4 *quaternion) {
    Vector4 q = zgs_vec_load(quaternion);
    Vector4 twice = zgs_vec_add(q, q);
    Vector4 row;

    row.x = (0.0f + twice.x * q.z) + twice.y * q.w;
    row.y = (0.0f + twice.y * q.z) - twice.x * q.w;
    row.z = (1.0f - twice.x * q.x) - twice.y * q.y;
    row.w = 1.0f;
    zgs_vec_store(rotationRow, row);
    return rotationRow;
}