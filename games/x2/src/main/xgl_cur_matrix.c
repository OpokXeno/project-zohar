#include "common.h"
#include "shared.h"
#include "main/xgl_cur_matrix.h"

/*
 * The current matrix: the matrix the Cur functions of the libraries work with, and the scale
 * and translation of the view that the projection functions add. The original kept them in
 * registers of its vector unit between the calls. Every sum is made in the order of the
 * original's instructions: the terms of x, y and z first, the term of w last.
 */
Matrix4 x2_xglCurMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
Vector4 x2_xglCurViewScale = {1.0f, 1.0f, 1.0f, 1.0f};
Vector4 x2_xglCurViewTranslation = {0.0f, 0.0f, 0.0f, 0.0f};

/* The current matrix applied to (x, y, z, w): each of the four lanes of the result. */
void x2_xglCurTransform(float out[4], float x, float y, float z, float w) {
    float result[4];
    int lane;

    for (lane = 0; lane < 4; lane++) {
        float sum = x2_xglCurMatrix[0][lane] * x;

        sum = sum + x2_xglCurMatrix[1][lane] * y;
        sum = sum + x2_xglCurMatrix[2][lane] * z;
        result[lane] = sum + x2_xglCurMatrix[3][lane] * w;
    }
    memcpy(out, result, sizeof(result));
}

/* Sets the current matrix from a 4x4 matrix. */
void x2_xglCurMatrixSet(Matrix4 matrix) {
    memcpy(x2_xglCurMatrix, matrix, sizeof(Matrix4));
}

/* Current matrix = matrix * current matrix: each row of matrix goes through the current matrix. */
void x2_xglCurMatrixMul(Matrix4 matrix) {
    Matrix4 product;
    int row;

    for (row = 0; row < 4; row++)
        x2_xglCurTransform(product[row], matrix[row][0], matrix[row][1], matrix[row][2], matrix[row][3]);
    memcpy(x2_xglCurMatrix, product, sizeof(Matrix4));
}

/* Stores the current matrix into matrix. */
void x2_xglCurMatrixGet(Matrix4 matrix) {
    memcpy(matrix, x2_xglCurMatrix, sizeof(Matrix4));
}

/* destination = current matrix * vector, all four components. The vector's own w also multiplies row 3, and the
   transformed w is stored. */
void x2_xglCurApplyVector(Vector4 *destination, const Vector4 *vector) {
    x2_xglCurTransform(&destination->x, vector->x, vector->y, vector->z, vector->w);
}

/* Empty body: no statements, no role shown. */
void x2_xglCurDummy(void) {}

extern Matrix4 x2_xglRotMatrixX;

/* Builds an X-axis rotation in xglRotMatrixX (cos at [1][1] and [2][2], sin at [1][2], -sin at [2][1]) and makes it the
 * current matrix. */
void x2_xglCurSetRotateX(f32 angle) {
    f32 cosine = cosf(angle);
    f32 sine = sinf(angle);

    x2_xglRotMatrixX[1][1] = cosine;
    x2_xglRotMatrixX[1][2] = sine;
    x2_xglRotMatrixX[2][1] = -sine;
    x2_xglRotMatrixX[2][2] = cosine;
    x2_xglCurMatrixSet(x2_xglRotMatrixX);
}

extern Matrix4 x2_xglRotMatrixY;

/* Builds a Y-axis rotation in xglRotMatrixY (cos at [0][0] and [2][2], sin at [2][0], -sin at [0][2]) and makes it the
 * current matrix. */
void x2_xglCurSetRotateY(f32 angle) {
    f32 cosine = cosf(angle);
    f32 sine = sinf(angle);

    x2_xglRotMatrixY[0][0] = cosine;
    x2_xglRotMatrixY[2][0] = sine;
    x2_xglRotMatrixY[0][2] = -sine;
    x2_xglRotMatrixY[2][2] = cosine;
    x2_xglCurMatrixSet(x2_xglRotMatrixY);
}

extern Matrix4 x2_xglRotMatrixZ;

/* Builds a Z-axis rotation in xglRotMatrixZ (cos at [0][0] and [1][1], sin at [0][1], -sin at [1][0]) and makes it the
 * current matrix. */
void x2_xglCurSetRotateZ(f32 angle) {
    f32 cosine = cosf(angle);
    f32 sine = sinf(angle);

    x2_xglRotMatrixZ[0][0] = cosine;
    x2_xglRotMatrixZ[0][1] = sine;
    x2_xglRotMatrixZ[1][0] = -sine;
    x2_xglRotMatrixZ[1][1] = cosine;
    x2_xglCurMatrixSet(x2_xglRotMatrixZ);
}

extern Matrix4 x2_xglTranslateMatrix;

/* Translation matrix in xglTranslateMatrix (x, y, z in row 3), made the current matrix. */
void x2_xglCurSetTranslate(const Vector4 *vector) {
    x2_xglTranslateMatrix[3][0] = vector->x;
    x2_xglTranslateMatrix[3][1] = vector->y;
    x2_xglTranslateMatrix[3][2] = vector->z;
    x2_xglCurMatrixSet(x2_xglTranslateMatrix);
}

extern Matrix4 x2_xglScaleMatrix;

/* Uniform scale matrix in xglScaleMatrix (scale on the diagonal), made the current matrix. */
void x2_xglCurSetScale(f32 scale) {
    x2_xglScaleMatrix[0][0] = scale;
    x2_xglScaleMatrix[1][1] = scale;
    x2_xglScaleMatrix[2][2] = scale;
    x2_xglCurMatrixSet(x2_xglScaleMatrix);
}

extern Matrix4 x2_xglScaleXYZMatrix;

/* Per-axis scale matrix in xglScaleXYZMatrix (scale.x, scale.y, scale.z on the diagonal), made the current matrix. */
void x2_xglCurSetScaleXYZ(const Vector4 *scale) {
    x2_xglScaleXYZMatrix[0][0] = scale->x;
    x2_xglScaleXYZMatrix[1][1] = scale->y;
    x2_xglScaleXYZMatrix[2][2] = scale->z;
    x2_xglCurMatrixSet(x2_xglScaleXYZMatrix);
}

/* Identity matrices the set-functions above fill in (the original .data holds the identity). */
Matrix4 x2_xglRotMatrixX = {
    {1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
Matrix4 x2_xglRotMatrixY = {
    {1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
Matrix4 x2_xglRotMatrixZ = {
    {1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
Matrix4 x2_xglTranslateMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
Matrix4 x2_xglScaleMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
Matrix4 x2_xglScaleXYZMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
