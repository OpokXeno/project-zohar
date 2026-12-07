#include "common.h"
#include "shared.h"
#include "vu0_macro.h"
#include "main/vu0_matrix.h"
#include "main/vu0_rotate.h"

float x3_srsAtan2(float x, float y);

/* a * c + b * s and a * c - b * s on all four lanes, each product rounded before the sum. */
static Vector4 vu0_turn_add(Vector4 a, float c, Vector4 b, float s) {
    return zgs_vec_add(zgs_vec_scale(a, c), zgs_vec_scale(b, s));
}

static Vector4 vu0_turn_sub(Vector4 a, float c, Vector4 b, float s) {
    return zgs_vec_sub(zgs_vec_scale(a, c), zgs_vec_scale(b, s));
}

/* Multiplies the current matrix by a rotation about X by angle (nothing for 0):
 * row 1 = row 1 * c + row 2 * s, row 2 = row 2 * c - row 1 * s. */
void x3_vu0RotateCurrentX(float angle) {
    if (angle != 0.0f) {
        float cosine = zgs_vec_cos(angle);
        float sine = zgs_vec_sin(angle);
        Vector4 row1 = zgs_vec_load(x3_vu0CurrentMatrix[1]);
        Vector4 row2 = zgs_vec_load(x3_vu0CurrentMatrix[2]);

        zgs_vec_store(x3_vu0CurrentMatrix[2], vu0_turn_sub(row2, cosine, row1, sine));
        zgs_vec_store(x3_vu0CurrentMatrix[1], vu0_turn_add(row1, cosine, row2, sine));
    }
}

/* Multiplies the current matrix by a rotation about Y by angle (nothing for 0):
 * row 0 = row 0 * c - row 2 * s, row 2 = row 2 * c + row 0 * s. */
void x3_vu0RotateCurrentY(float angle) {
    if (angle != 0.0f) {
        float cosine = zgs_vec_cos(angle);
        float sine = zgs_vec_sin(angle);
        Vector4 row0 = zgs_vec_load(x3_vu0CurrentMatrix[0]);
        Vector4 row2 = zgs_vec_load(x3_vu0CurrentMatrix[2]);

        zgs_vec_store(x3_vu0CurrentMatrix[2], vu0_turn_add(row2, cosine, row0, sine));
        zgs_vec_store(x3_vu0CurrentMatrix[0], vu0_turn_sub(row0, cosine, row2, sine));
    }
}

/* Multiplies the current matrix by a rotation about Z by angle (nothing for 0):
 * row 0 = row 0 * c + row 1 * s, row 1 = row 1 * c - row 0 * s. */
void x3_vu0RotateCurrentZ(float angle) {
    if (angle != 0.0f) {
        float cosine = zgs_vec_cos(angle);
        float sine = zgs_vec_sin(angle);
        Vector4 row0 = zgs_vec_load(x3_vu0CurrentMatrix[0]);
        Vector4 row1 = zgs_vec_load(x3_vu0CurrentMatrix[1]);

        zgs_vec_store(x3_vu0CurrentMatrix[1], vu0_turn_sub(row1, cosine, row0, sine));
        zgs_vec_store(x3_vu0CurrentMatrix[0], vu0_turn_add(row0, cosine, row1, sine));
    }
}

/* Euler rotation of the current matrix: X, then Y, then Z. */
void x3_vu0RotateCurrentXYZ(Vector4 *angles) {
    x3_vu0RotateCurrentX(angles->x);
    x3_vu0RotateCurrentY(angles->y);
    x3_vu0RotateCurrentZ(angles->z);
}

/* Same three rotations in the order Y, X, Z. */
void x3_vu0RotateCurrentYXZ(Vector4 *angles) {
    x3_vu0RotateCurrentY(angles->y);
    x3_vu0RotateCurrentX(angles->x);
    x3_vu0RotateCurrentZ(angles->z);
}

/* Same three rotations in the order Z, Y, X. */
void x3_vu0RotateCurrentZYX(Vector4 *angles) {
    x3_vu0RotateCurrentZ(angles->z);
    x3_vu0RotateCurrentY(angles->y);
    x3_vu0RotateCurrentX(angles->x);
}

/* Sets the current matrix to a Y rotation, then rotates it by X and Z. */
void x3_vu0SetCurrentRotationYXZ(Vector4 *angles) {
    x3_vu0SetCurrentRotationY(angles->y);
    x3_vu0RotateCurrentX(angles->x);
    x3_vu0RotateCurrentZ(angles->z);
}

/* Transforms a point by the current matrix (all four lanes) and makes the result row 3 of the
 * current matrix. */
void x3_vu0TransformPoint(Vector4 *point) {
    zgs_vec_store(x3_vu0CurrentMatrix[3], zgs_vec_apply(x3_vu0CurrentMatrix, zgs_vec_load(point)));
}

/* Multiplies the current matrix by a translation: identity rows 0-2 and offset as row 3. Each row of
 * the current matrix goes through that matrix. */
void x3_vu0TranslateCurrent(Vector4 *offset) {
    Matrix4 translation;
    int row;

    memcpy(translation, x3_vu0IdentityMatrix, sizeof(Vector4) * 3);
    zgs_vec_set_row(translation, 3, zgs_vec_load(offset));
    for (row = 0; row < 4; row++) {
        Vector4 current = zgs_vec_load(x3_vu0CurrentMatrix[row]);

        zgs_vec_store(x3_vu0CurrentMatrix[row], zgs_vec_apply(translation, current));
    }
}

/* Sets matrix to the rotation that turns the Z axis towards `to` - `from` (Y rotation from the
 * heading, then X from the pitch) and returns 1; for equal points it becomes the identity and the
 * result is 0. Rows 2 and 3 of matrix hold the angles and the direction until the current matrix is
 * stored over them. The zero test compares the bits of x and y and of z (a -0 is not zero). */
int x3_vu0SetRotationFromDirection(Matrix4 matrix, Vector4 *targetPoint, Vector4 *sourcePoint) {
    Vector4 *direction = (Vector4 *)matrix[3];
    float *angles;
    int result = 0;
    int zero;
    float length;
    float pitch;
    unsigned long long xyBits;
    unsigned int zBits;

    Vu0SubVectorXYZ12(direction, targetPoint, sourcePoint);
    memcpy(&xyBits, &direction->x, sizeof(xyBits));
    memcpy(&zBits, &direction->z, sizeof(zBits));
    zero = (zBits | xyBits) == 0;
    if (zero) {
        x3_vu0SetCurrentIdentity();
    } else {
        float xx;
        float zz;

        pitch = -direction->y;
        angles = matrix[2];
        xx = direction->x * direction->x;
        zz = direction->z * direction->z;
        length = 0.0f + zgs_vec_root(xx + zz);
        zgs_vec_store(angles, zgs_vec_origin());
        angles[0] = x3_srsAtan2(pitch, length);
        angles[1] = x3_srsAtan2(direction->x, direction->z);
        x3_vu0SetCurrentRotationY(angles[1]);
        x3_vu0RotateCurrentX(angles[0]);
        result = 1;
    }
    memcpy(matrix, x3_vu0CurrentMatrix, sizeof(Matrix4));
    return result;
}
