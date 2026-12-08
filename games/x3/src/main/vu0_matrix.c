#include "common.h"
#include "shared.h"
#include "main/vu0_matrix.h"
#include "vu0_macro.h"

/*
 * The current matrix of the vu0 helpers (this file, vu0_rotate.c and vu0_vector.c). The
 * original kept it in four registers of its vector unit between the calls. Row i is the
 * i-th row of the matrix. A point is transformed as row0 * x + row1 * y + row2 * z + row3 * w.
 */
Matrix4 x3_vu0CurrentMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};

/* The current matrix = the identity rows of x3_vu0IdentityMatrix. */
void x3_vu0SetCurrentIdentity(void) {
    memcpy(x3_vu0CurrentMatrix, x3_vu0IdentityMatrix, sizeof(Matrix4));
}

/* The current matrix = matrix (the original loaded the four rows into its registers). */
void x3_vu0SetCurrentMatrix(const Matrix4 matrix) {
    memmove(x3_vu0CurrentMatrix, matrix, sizeof(Matrix4));
}

/* matrix = the current matrix (the original stored its four registers). */
void x3_vu0GetCurrentMatrix(Matrix4 matrix) {
    memmove(matrix, x3_vu0CurrentMatrix, sizeof(Matrix4));
}

/* Current matrix = current x [M; (0, 0, 0, 1)] for three argument rows. Row 3 of the current matrix is
 * untouched. */
void x3_vu0CurMatrixMulRightAffine(Vector4 *rows) {
    Matrix4 m;
    int row;

    memcpy(m, rows, sizeof(Vector4) * 3);
    zgs_vec_set_row(m, 3, zgs_vec_origin());
    for (row = 0; row < 3; row++) {
        Vector4 current = zgs_vec_load(x3_vu0CurrentMatrix[row]);

        zgs_vec_store(x3_vu0CurrentMatrix[row], zgs_vec_apply(m, current));
    }
}

/* Sets the current matrix to a rotation about X by angle. 0 gives the identity. Rows: (1, 0, 0, 0),
 * (0, c, s, 0), (0, -s, c, 0), (0, 0, 0, 1), each sine and cosine added to (or taken from) a zero lane. */
void x3_vu0SetCurrentRotationX(float angle) {
    float cosine;
    float sine;

    if (angle == 0.0f) {
        x3_vu0SetCurrentIdentity();
        return;
    }
    zgs_vec_store(x3_vu0CurrentMatrix[0], zgs_vec_load(x3_vu0IdentityMatrix[0]));
    zgs_vec_store(x3_vu0CurrentMatrix[3], zgs_vec_origin());
    zgs_vec_store(x3_vu0CurrentMatrix[1], zgs_vec_make(0.0f, 0.0f, 0.0f, 0.0f));
    zgs_vec_store(x3_vu0CurrentMatrix[2], zgs_vec_make(0.0f, 0.0f, 0.0f, 0.0f));
    cosine = zgs_vec_cos(angle);
    x3_vu0CurrentMatrix[1][1] = 0.0f + cosine;
    x3_vu0CurrentMatrix[2][2] = 0.0f + cosine;
    sine = zgs_vec_sin(angle);
    x3_vu0CurrentMatrix[1][2] = 0.0f + sine;
    x3_vu0CurrentMatrix[2][1] = 0.0f - sine;
}

/* Sets the current matrix to a rotation about Y by angle. 0 gives the identity. Rows: (c, 0, -s, 0),
 * (0, 1, 0, 0), (s, 0, c, 0), (0, 0, 0, 1). */
void x3_vu0SetCurrentRotationY(float angle) {
    float cosine;
    float sine;

    if (angle == 0.0f) {
        x3_vu0SetCurrentIdentity();
        return;
    }
    zgs_vec_store(x3_vu0CurrentMatrix[1], zgs_vec_load(x3_vu0IdentityMatrix[1]));
    zgs_vec_store(x3_vu0CurrentMatrix[3], zgs_vec_origin());
    zgs_vec_store(x3_vu0CurrentMatrix[0], zgs_vec_make(0.0f, 0.0f, 0.0f, 0.0f));
    zgs_vec_store(x3_vu0CurrentMatrix[2], zgs_vec_make(0.0f, 0.0f, 0.0f, 0.0f));
    cosine = zgs_vec_cos(angle);
    x3_vu0CurrentMatrix[0][0] = 0.0f + cosine;
    x3_vu0CurrentMatrix[2][2] = 0.0f + cosine;
    sine = zgs_vec_sin(angle);
    x3_vu0CurrentMatrix[0][2] = 0.0f - sine;
    x3_vu0CurrentMatrix[2][0] = 0.0f + sine;
}

/* Sets the current matrix to a rotation about Z by angle. 0 gives the identity. Rows: (c, s, 0, 0),
 * (-s, c, 0, 0), (0, 0, 1, 0), (0, 0, 0, 1). */
void x3_vu0SetCurrentRotationZ(float angle) {
    float cosine;
    float sine;

    if (angle == 0.0f) {
        x3_vu0SetCurrentIdentity();
        return;
    }
    zgs_vec_store(x3_vu0CurrentMatrix[2], zgs_vec_load(x3_vu0IdentityMatrix[2]));
    zgs_vec_store(x3_vu0CurrentMatrix[3], zgs_vec_origin());
    zgs_vec_store(x3_vu0CurrentMatrix[0], zgs_vec_make(0.0f, 0.0f, 0.0f, 0.0f));
    zgs_vec_store(x3_vu0CurrentMatrix[1], zgs_vec_make(0.0f, 0.0f, 0.0f, 0.0f));
    cosine = zgs_vec_cos(angle);
    x3_vu0CurrentMatrix[0][0] = 0.0f + cosine;
    x3_vu0CurrentMatrix[1][1] = 0.0f + cosine;
    sine = zgs_vec_sin(angle);
    x3_vu0CurrentMatrix[0][1] = 0.0f + sine;
    x3_vu0CurrentMatrix[1][0] = 0.0f - sine;
}
