#include "common.h"
#include "shared.h"
#include "vu0_macro.h"
#include "main/xgl_cur_matrix.h"

/* Sets the VU0 current matrix (vf27-vf30) from a 4x4 matrix. */
void x2_xglCurMatrixSet(Matrix4 matrix) {
    Vu0SetCurrentMatrix(matrix);
}

/* Current matrix = matrix * current matrix: the four rows of matrix are multiplied by vf27-vf30 and the product is kept
 * in vf27-vf30. */
void x2_xglCurMatrixMul(Matrix4 matrix) {
    __asm__ __volatile__("lqc2 vf2, 0(%0)\n\t"
                         "lqc2 vf3, 16(%0)\n\t"
                         "lqc2 vf4, 32(%0)\n\t"
                         "lqc2 vf5, 48(%0)\n\t"
                         "vmulax.xyzw ACC, vf27, vf2x\n\t"
                         "vmadday.xyzw ACC, vf28, vf2y\n\t"
                         "vmaddaz.xyzw ACC, vf29, vf2z\n\t"
                         "vmaddw.xyzw vf2, vf30, vf2w\n\t"
                         "vmulax.xyzw ACC, vf27, vf3x\n\t"
                         "vmadday.xyzw ACC, vf28, vf3y\n\t"
                         "vmaddaz.xyzw ACC, vf29, vf3z\n\t"
                         "vmaddw.xyzw vf3, vf30, vf3w\n\t"
                         "vmulax.xyzw ACC, vf27, vf4x\n\t"
                         "vmadday.xyzw ACC, vf28, vf4y\n\t"
                         "vmaddaz.xyzw ACC, vf29, vf4z\n\t"
                         "vmaddw.xyzw vf4, vf30, vf4w\n\t"
                         "vmulax.xyzw ACC, vf27, vf5x\n\t"
                         "vmadday.xyzw ACC, vf28, vf5y\n\t"
                         "vmaddaz.xyzw ACC, vf29, vf5z\n\t"
                         "vmaddw.xyzw vf5, vf30, vf5w\n\t"
                         "vmove.xyzw vf27, vf2\n\t"
                         "vmove.xyzw vf28, vf3\n\t"
                         "vmove.xyzw vf29, vf4\n\t"
                         "vmove.xyzw vf30, vf5"
                         :
                         : "r"(matrix)
                         : "memory");
}

/* Stores the VU0 current matrix (vf27-vf30) into matrix. */
void x2_xglCurMatrixGet(Matrix4 matrix) {
    Vu0GetCurrentMatrix(matrix);
}

/* destination = current matrix * vector, all four components. The vector's own w also multiplies row 3, and the
   transformed w is stored. */
void x2_xglCurApplyVector(Vector4 *destination, const Vector4 *vector) {
    __asm__ __volatile__("lqc2 vf2, 0(%1)\n\t"
                         "vmulax.xyzw ACC, vf27, vf2x\n\t"
                         "vmadday.xyzw ACC, vf28, vf2y\n\t"
                         "vmaddaz.xyzw ACC, vf29, vf2z\n\t"
                         "vmaddw.xyzw vf2, vf30, vf2w\n\t"
                         "sqc2 vf2, 0(%0)"
                         :
                         : "r"(destination), "r"(vector)
                         : "memory");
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
