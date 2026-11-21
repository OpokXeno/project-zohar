#include "common.h"
#include "shared.h"
#include "vu0_macro.h"
#include "main/sef.h"
#include "main/vu0_matrix.h"
#include "main/vu0_rotate.h"
#include "main/m_math.h"

/* a * c + b * s and a * c - b * s on all four lanes, each product rounded before the sum. */
static Vector4 vu0_turn_add(Vector4 a, float c, Vector4 b, float s) {
    return zgs_vec_add(zgs_vec_scale(a, c), zgs_vec_scale(b, s));
}

static Vector4 vu0_turn_sub(Vector4 a, float c, Vector4 b, float s) {
    return zgs_vec_sub(zgs_vec_scale(a, c), zgs_vec_scale(b, s));
}

/* Multiplies the current matrix by a rotation about X by angle (nothing for 0):
 * row 1 = row 1 * c + row 2 * s, row 2 = row 2 * c - row 1 * s. */
void x2_vu0RotateCurrentX(float angle) {
    if (angle != 0.0f) {
        float cosine = zgs_vec_cos(angle);
        float sine = zgs_vec_sin(angle);
        Vector4 row1 = zgs_vec_load(x2_vu0CurrentMatrix[1]);
        Vector4 row2 = zgs_vec_load(x2_vu0CurrentMatrix[2]);

        zgs_vec_store(x2_vu0CurrentMatrix[2], vu0_turn_sub(row2, cosine, row1, sine));
        zgs_vec_store(x2_vu0CurrentMatrix[1], vu0_turn_add(row1, cosine, row2, sine));
    }
}

/* Multiplies the current matrix by a rotation about Y by angle (nothing for 0):
 * row 0 = row 0 * c - row 2 * s, row 2 = row 2 * c + row 0 * s. */
void x2_vu0RotateCurrentY(float angle) {
    if (angle != 0.0f) {
        float cosine = zgs_vec_cos(angle);
        float sine = zgs_vec_sin(angle);
        Vector4 row0 = zgs_vec_load(x2_vu0CurrentMatrix[0]);
        Vector4 row2 = zgs_vec_load(x2_vu0CurrentMatrix[2]);

        zgs_vec_store(x2_vu0CurrentMatrix[2], vu0_turn_add(row2, cosine, row0, sine));
        zgs_vec_store(x2_vu0CurrentMatrix[0], vu0_turn_sub(row0, cosine, row2, sine));
    }
}

/* Multiplies the current matrix by a rotation about Z by angle (nothing for 0):
 * row 0 = row 0 * c + row 1 * s, row 1 = row 1 * c - row 0 * s. */
void x2_vu0RotateCurrentZ(float angle) {
    if (angle != 0.0f) {
        float cosine = zgs_vec_cos(angle);
        float sine = zgs_vec_sin(angle);
        Vector4 row0 = zgs_vec_load(x2_vu0CurrentMatrix[0]);
        Vector4 row1 = zgs_vec_load(x2_vu0CurrentMatrix[1]);

        zgs_vec_store(x2_vu0CurrentMatrix[1], vu0_turn_sub(row1, cosine, row0, sine));
        zgs_vec_store(x2_vu0CurrentMatrix[0], vu0_turn_add(row0, cosine, row1, sine));
    }
}

/* Euler rotation of the current matrix: X, then Y, then Z. */
void x2_vu0RotateCurrentXYZ(Vector4 *angles) {
    x2_vu0RotateCurrentX(angles->x);
    x2_vu0RotateCurrentY(angles->y);
    x2_vu0RotateCurrentZ(angles->z);
}

/* Same three rotations in the order Y, X, Z. */
void x2_vu0RotateCurrentYXZ(Vector4 *angles) {
    x2_vu0RotateCurrentY(angles->y);
    x2_vu0RotateCurrentX(angles->x);
    x2_vu0RotateCurrentZ(angles->z);
}

/* Same three rotations in the order Z, Y, X. */
void x2_vu0RotateCurrentZYX(Vector4 *angles) {
    x2_vu0RotateCurrentZ(angles->z);
    x2_vu0RotateCurrentY(angles->y);
    x2_vu0RotateCurrentX(angles->x);
}

/* Sets the current matrix to a Y rotation, then rotates it by X and Z. */
void x2_vu0SetCurrentRotationYXZ(Vector4 *angles) {
    x2_vu0SetCurrentRotationY(angles->y);
    x2_vu0RotateCurrentX(angles->x);
    x2_vu0RotateCurrentZ(angles->z);
}

/* Transforms a point by the current matrix (all four lanes) and makes the result row 3 of the
 * current matrix. */
void x2_vu0TransformPoint(Vector4 *point) {
    zgs_vec_store(x2_vu0CurrentMatrix[3], zgs_vec_apply(x2_vu0CurrentMatrix, zgs_vec_load(point)));
}

/* Multiplies the current matrix by a translation: identity rows 0-2 and offset as row 3. Each row of
 * the current matrix goes through that matrix. */
void x2_vu0TranslateCurrent(Vector4 *offset) {
    Matrix4 translation;
    int row;

    memcpy(translation, x2_vu0IdentityMatrix, sizeof(Vector4) * 3);
    zgs_vec_set_row(translation, 3, zgs_vec_load(offset));
    for (row = 0; row < 4; row++) {
        Vector4 current = zgs_vec_load(x2_vu0CurrentMatrix[row]);

        zgs_vec_store(x2_vu0CurrentMatrix[row], zgs_vec_apply(translation, current));
    }
}

void x2_vu0NoOpUnused(void) {}

/* Sets matrix to the rotation that turns the Z axis towards `to` - `from` (Y rotation from the
 * heading, then X from the pitch) and returns 1; for equal points it becomes the identity and the
 * result is 0. Rows 2 and 3 of matrix hold the angles and the direction until the current matrix is
 * stored over them. The zero test compares the bits of x and y and of z (a -0 is not zero). */
int x2_vu0SetRotationFromDirection(Matrix4 matrix, Vector4 *to, Vector4 *from) {
    Vector4 *direction = (Vector4 *)matrix[3];
    float *angles;
    int result = 0;
    int zero;
    float length;
    float pitch;
    unsigned long long xyBits;
    unsigned int zBits;

    Vu0SubVectorXYZ12(direction, to, from);
    memcpy(&xyBits, &direction->x, sizeof(xyBits));
    memcpy(&zBits, &direction->z, sizeof(zBits));
    zero = (zBits | xyBits) == 0;
    if (zero) {
        x2_vu0SetCurrentIdentity();
    } else {
        float xx;
        float zz;

        pitch = -direction->y;
        angles = matrix[2];
        xx = direction->x * direction->x;
        zz = direction->z * direction->z;
        length = 0.0f + zgs_vec_root(xx + zz);
        zgs_vec_store(angles, zgs_vec_origin());
        angles[0] = x2_srsAtan2(pitch, length);
        angles[1] = x2_srsAtan2(direction->x, direction->z);
        x2_vu0SetCurrentRotationY(angles[1]);
        x2_vu0RotateCurrentX(angles[0]);
        result = 1;
    }
    memcpy(matrix, x2_vu0CurrentMatrix, sizeof(Matrix4));
    return result;
}

/* Sets the current matrix to rows 0-2 of src with the translation vector in aux as row 3, and copies it
 * to dst. Returns the distance from aux to direction. */
float x2_vu0CopyMatrixWithTranslationDist(Vector4 *dst, Matrix4 src, Vector4 *aux, Vector4 *direction) {
    float distance = x2_MMathCalcDist(aux, direction);

    memcpy(x2_vu0CurrentMatrix, src, sizeof(Vector4) * 3);
    zgs_vec_store(x2_vu0CurrentMatrix[3], zgs_vec_load(aux));
    memcpy(dst, x2_vu0CurrentMatrix, sizeof(Matrix4));
    return distance;
}
