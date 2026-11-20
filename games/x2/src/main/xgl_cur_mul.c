#include "common.h"
#include "shared.h"
#include "main/xgl_cur_mul.h"
#include "main/xgl_cur_matrix.h"

extern Matrix4 x2_xglMulRotMatrixX;
extern Matrix4 x2_xglMulRotMatrixY;
extern Matrix4 x2_xglMulRotMatrixZ;
extern Matrix4 x2_xglMulTranslateMatrix;
extern Matrix4 x2_xglMulScaleMatrix;
extern Matrix4 x2_xglMulScaleXYZMatrix;

/* Rotation about X: cosine on the [1][1] and [2][2] diagonal, sine at [1][2], -sine at [2][1]. */
void x2_xglCurMulRotateX(f32 angle) {
    f32 cosine;
    f32 sine;

    cosine = cosf(angle);
    sine = sinf(angle);
    x2_xglMulRotMatrixX[2][2] = cosine;
    x2_xglMulRotMatrixX[1][1] = cosine;
    x2_xglMulRotMatrixX[1][2] = sine;
    x2_xglMulRotMatrixX[2][1] = -sine;
    x2_xglCurMatrixMul(x2_xglMulRotMatrixX);
}

/* Rotation about Y: cosine on the [0][0] and [2][2] diagonal, sine at [2][0], -sine at [0][2]. */
void x2_xglCurMulRotateY(f32 angle) {
    f32 cosine;
    f32 sine;

    cosine = cosf(angle);
    sine = sinf(angle);
    x2_xglMulRotMatrixY[2][2] = cosine;
    x2_xglMulRotMatrixY[0][0] = cosine;
    x2_xglMulRotMatrixY[2][0] = sine;
    x2_xglMulRotMatrixY[0][2] = -sine;
    x2_xglCurMatrixMul(x2_xglMulRotMatrixY);
}

/* Rotation about Z: cosine on the [0][0] and [1][1] diagonal, sine at [0][1], -sine at [1][0]. */
void x2_xglCurMulRotateZ(f32 angle) {
    f32 cosine;
    f32 sine;

    cosine = cosf(angle);
    sine = sinf(angle);
    x2_xglMulRotMatrixZ[1][1] = cosine;
    x2_xglMulRotMatrixZ[0][0] = cosine;
    x2_xglMulRotMatrixZ[0][1] = sine;
    x2_xglMulRotMatrixZ[1][0] = -sine;
    x2_xglCurMatrixMul(x2_xglMulRotMatrixZ);
}

/* Current matrix = translation matrix * current matrix; translation fills row 3 of xglMulTranslateMatrix. */
void x2_xglCurMulTranslate(float *translation) {
    x2_xglMulTranslateMatrix[3][0] = translation[0];
    x2_xglMulTranslateMatrix[3][1] = translation[1];
    x2_xglMulTranslateMatrix[3][2] = translation[2];
    x2_xglCurMatrixMul(x2_xglMulTranslateMatrix);
}

/* Current matrix = uniform scale matrix (xglMulScaleMatrix) * current matrix. */
void x2_xglCurMulScale(f32 scale) {
    x2_xglMulScaleMatrix[0][0] = scale;
    x2_xglMulScaleMatrix[1][1] = scale;
    x2_xglMulScaleMatrix[2][2] = scale;
    x2_xglCurMatrixMul(x2_xglMulScaleMatrix);
}

/* Current matrix = per-axis scale matrix (xglMulScaleXYZMatrix) * current matrix. */
void x2_xglCurMulScaleXYZ(const f32 scale[3]) {
    x2_xglMulScaleXYZMatrix[0][0] = scale[0];
    x2_xglMulScaleXYZMatrix[1][1] = scale[1];
    x2_xglMulScaleXYZMatrix[2][2] = scale[2];
    x2_xglCurMatrixMul(x2_xglMulScaleXYZMatrix);
}

extern Matrix4 x2_xglMulInvScaleMatrix;

/* Writes 1/x, 1/y, 1/z on the diagonal of xglMulInvScaleMatrix for each non-zero component (zero components are
 * skipped), then multiplies the current matrix by it. */
void x2_xglCurMulInvScaleXYZ(f32 scale[3]) {
    if (scale[0] != 0.0f) {
        x2_xglMulInvScaleMatrix[0][0] = 1.0f / scale[0];
    }
    if (scale[1] != 0.0f) {
        x2_xglMulInvScaleMatrix[1][1] = 1.0f / scale[1];
    }
    if (scale[2] != 0.0f) {
        x2_xglMulInvScaleMatrix[2][2] = 1.0f / scale[2];
    }
    x2_xglCurMatrixMul(x2_xglMulInvScaleMatrix);
}

/* Data of this TU: seven 4x4 matrices, each the identity at its original address, in address order. */
Matrix4 x2_xglMulRotMatrixX = {
    {1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
Matrix4 x2_xglMulRotMatrixY = {
    {1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
Matrix4 x2_xglMulRotMatrixZ = {
    {1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
Matrix4 x2_xglMulTranslateMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
Matrix4 x2_xglMulScaleMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
Matrix4 x2_xglMulScaleXYZMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
Matrix4 x2_xglMulInvScaleMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
