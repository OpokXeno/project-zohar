#include "common.h"
#include "shared.h"

void x3_XrgMatrixToQuaternion(float quat[4], Matrix4 matrix);

#include "vu0_macro.h"

void x3_xglCurMatrixSet(Matrix4 matrix);
void x3_xglCurMatrixGet(Matrix4 matrix);
void x3_xglCurApplyVector(Vector4 *outVector, const Vector4 *vector);
void x3_xglCurSetRotateX(float value);
void x3_xglCurSetRotateY(float angle);
void x3_xglCurSetRotateZ(f32 angle);
void x3_xglCurSetTranslate(const Vector4 *vector);
void x3_xglCurSetScale(f32 scale);
void x3_xglCurSetScaleXYZ(const Vector4 *scale);
void x3_xglCurMatrixMul(Matrix4 matrix);
extern Matrix4 x3_xglRotMatrixX;
extern Matrix4 x3_xglRotMatrixY;
extern Matrix4 x3_xglRotMatrixZ;
extern Matrix4 x3_xglTranslateMatrix;
extern Matrix4 x3_xglScaleMatrix;
extern Matrix4 x3_xglScaleXYZMatrix;
void x3_xglCurMulRotateX(float angle);
void x3_xglCurMulRotateY(float angle);
void x3_xglCurMulRotateZ(float angle);
void x3_xglCurMulTranslate(float *translation);
void x3_xglCurMulScale(f32 scale);
void x3_xglCurMulScaleXYZ(const f32 scale[3]);
void x3_xglCurMulInvScaleXYZ(f32 scale[3]);
extern Matrix4 x3_xglMulRotMatrixX;
extern Matrix4 x3_xglMulRotMatrixY;
extern Matrix4 x3_xglMulRotMatrixZ;
extern Matrix4 x3_xglMulTranslateMatrix;
extern Matrix4 x3_xglMulScaleMatrix;
extern Matrix4 x3_xglMulScaleXYZMatrix;
extern Matrix4 x3_xglMulInvScaleMatrix;
void x3_xglVectorAddXYZ(Vector4 *outVector, const Vector4 *left, const Vector4 *right);
void x3_tiVu0LoadIdentityMatrix(void);
/* A four-row matrix in data; its rows load into the resident VU0 matrix. */
extern Matrix4 x3_tiVu0IdentityMatrix;

/* Quaternion from the rotation part of a row-major 4x4 matrix (Shepperd's method). */
void x3_XrgMatrixToQuaternion(float quat[4], Matrix4 matrix) {
    float trace;
    float diagRoot;
    float twiceDiagRoot;
    int maxAxis;
    int nextAxis;
    int thirdAxis;
    float *matrixFloats;
    float *bestDiag;
    float *quatMaxAxis;
    float *quatNextAxis;
    float *quatThirdAxis;
    float *diagMaxAxis;
    float *diagNextAxis;
    float *diagThirdAxis;
    float *nextMaxTerm;
    float *maxNextTerm;
    float *thirdMaxTerm;
    float *maxThirdTerm;
    float *nextThirdTerm;
    float *thirdNextTerm;

    matrixFloats = &matrix[0][0];
    trace = matrix[0][0] + matrix[1][1] + matrix[2][2] + matrix[3][3];
    if (trace >= 1.0f) {
        diagRoot = __builtin_sqrtf(trace);
        twiceDiagRoot = diagRoot + diagRoot;
        quat[3] = twiceDiagRoot * 0.25f;
        quat[0] = (matrix[1][2] - matrix[2][1]) / twiceDiagRoot;
        quat[1] = (matrix[2][0] - matrix[0][2]) / twiceDiagRoot;
        quat[2] = (matrix[0][1] - matrix[1][0]) / twiceDiagRoot;
    } else {
        if (matrix[1][1] < matrix[0][0]) {
            maxAxis = 0;
        } else {
            maxAxis = 1;
        }
        bestDiag = &matrixFloats[4 * maxAxis + maxAxis];
        if (matrix[2][2] > *bestDiag) {
            maxAxis = 2;
        }
        nextAxis = (maxAxis + 1) % 3;
        thirdAxis = (nextAxis + 1) % 3;
        diagMaxAxis = &matrixFloats[4 * maxAxis + maxAxis];
        diagNextAxis = &matrixFloats[4 * nextAxis + nextAxis];
        diagThirdAxis = &matrixFloats[4 * thirdAxis + thirdAxis];
        diagRoot = __builtin_sqrtf(*diagMaxAxis - *diagNextAxis - *diagThirdAxis + 1.0f);
        twiceDiagRoot = diagRoot + diagRoot;
        quatMaxAxis = &quat[maxAxis];
        *quatMaxAxis = twiceDiagRoot * 0.25f;
        nextMaxTerm = &matrixFloats[4 * nextAxis + maxAxis];
        maxNextTerm = &matrixFloats[4 * maxAxis + nextAxis];
        quatNextAxis = &quat[nextAxis];
        *quatNextAxis = (*nextMaxTerm + *maxNextTerm) / twiceDiagRoot;
        thirdMaxTerm = &matrixFloats[4 * thirdAxis + maxAxis];
        maxThirdTerm = &matrixFloats[4 * maxAxis + thirdAxis];
        quatThirdAxis = &quat[thirdAxis];
        *quatThirdAxis = (*thirdMaxTerm + *maxThirdTerm) / twiceDiagRoot;
        nextThirdTerm = &matrixFloats[4 * nextAxis + thirdAxis];
        thirdNextTerm = &matrixFloats[4 * thirdAxis + nextAxis];
        quat[3] = (*nextThirdTerm - *thirdNextTerm) / twiceDiagRoot;
    }
}

void x3_xglVectorOuter(Vector4 *destination, const Vector4 *left, const Vector4 *right);
void x3_xglVectorInner(float *result, const Vector4 *left, const Vector4 *right);

/* Quaternion that turns the direction left onto right: the normalized cross product is the axis and w is half the
   length term. A pair nearly opposite (length below 0.01) gives (0, 1, 0, 0) and returns 0; otherwise the result is a
   unit quaternion and it returns 1. */
int x3_XrgQuaternionFromVectors(Vector4 *quaternion, const Vector4 *left, const Vector4 *right) {
    Vector4 cross;
    float dot;
    float length;
    float inverse;

    x3_xglVectorOuter(&cross, left, right);
    x3_xglVectorInner(&dot, left, right);
    length = __builtin_sqrtf((dot + 1.0f) * 2.0f);
    if (__builtin_fabsf(length) < 0.01f) {
        cross.y = 1.0f;
        cross.x = 0.0f;
        cross.z = 0.0f;
        quaternion->y = cross.y;
        quaternion->x = cross.x;
        quaternion->z = cross.z;
        quaternion->w = 0.0f;
        return 0;
    }
    inverse = 1.0f / length;
    quaternion->x = cross.x * inverse;
    quaternion->y = cross.y * inverse;
    quaternion->z = cross.z * inverse;
    quaternion->w = 0.5f * length;
    return 1;
}

/* Copies one vector through VU0 register vf2. */
void x3_xglVectorCopy(Vector4 *outVector, const Vector4 *inVector) {
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(inVector) : "memory");
    __asm__ __volatile__("sqc2 vf2, 0(%0)" : : "r"(outVector) : "memory");
}

/* Adds the xyz parts of two vectors; w is taken from the first operand. */
void x3_xglVectorAddXYZ(Vector4 *outVector, const Vector4 *left, const Vector4 *right) {
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(left) : "memory");
    __asm__ __volatile__("lqc2 vf3, 0(%0)" : : "r"(right) : "memory");
    __asm__ __volatile__("vadd.xyz vf4, vf2, vf3" : : : "memory");
    __asm__ __volatile__("vmove.w vf4, vf2" : : : "memory");
    __asm__ __volatile__("sqc2 vf4, 0(%0)" : : "r"(outVector) : "memory");
}

/* Subtracts the xyz parts of two vectors; w is taken from the minuend. */
void x3_xglVectorSubXYZ(Vector4 *outVector, const Vector4 *minuend, const Vector4 *subtrahend) {
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(minuend) : "memory");
    __asm__ __volatile__("lqc2 vf3, 0(%0)" : : "r"(subtrahend) : "memory");
    __asm__ __volatile__("vsub.xyz vf4, vf2, vf3" : : : "memory");
    __asm__ __volatile__("vmove.w vf4, vf2" : : : "memory");
    __asm__ __volatile__("sqc2 vf4, 0(%0)" : : "r"(outVector) : "memory");
}

/* Component-wise product of two vectors. */
void x3_xglVectorMul(Vector4 *outVector, const Vector4 *left, const Vector4 *right) {
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(left) : "memory");
    __asm__ __volatile__("lqc2 vf3, 0(%0)" : : "r"(right) : "memory");
    __asm__ __volatile__("vmul.xyzw vf4, vf2, vf3" : : : "memory");
    __asm__ __volatile__("sqc2 vf4, 0(%0)" : : "r"(outVector) : "memory");
}

/* Same body as xglVectorNormal (the address suffix is a label). Normalizes the xyz part of inVector into outVector: 1 /
 * sqrt(x*x + y*y + z*z) through vrsqrt; outVector.w is copied from inVector.w. */
void x3_xglVectorNormalXyz(Vector4 *outVector, const Vector4 *inVector) {
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(inVector) : "memory");
    __asm__ __volatile__("vmul.xyz vf3, vf2, vf2" : : : "memory");
    __asm__ __volatile__("vaddy.x vf3, vf3, vf3y" : : : "memory");
    __asm__ __volatile__("vaddz.x vf3, vf3, vf3z" : : : "memory");
    __asm__ __volatile__("vrsqrt Q, vf0w, vf3x" : : : "memory");
    __asm__ __volatile__("vwaitq" : : : "memory");
    __asm__ __volatile__("vmulq.xyz vf2, vf2, Q" : : : "memory");
    __asm__ __volatile__("sqc2 vf2, 0(%0)" : : "r"(outVector) : "memory");
}

/* Copies four vectors (a 4x4 matrix) through vf2..vf5. */
void x3_xglMatrixCopy(Vector4 *outMatrix, const Vector4 *inMatrix) {
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(inMatrix) : "memory");
    __asm__ __volatile__("lqc2 vf3, 16(%0)" : : "r"(inMatrix) : "memory");
    __asm__ __volatile__("lqc2 vf4, 32(%0)" : : "r"(inMatrix) : "memory");
    __asm__ __volatile__("lqc2 vf5, 48(%0)" : : "r"(inMatrix) : "memory");
    __asm__ __volatile__("sqc2 vf2, 0(%0)" : : "r"(outMatrix) : "memory");
    __asm__ __volatile__("sqc2 vf3, 16(%0)" : : "r"(outMatrix) : "memory");
    __asm__ __volatile__("sqc2 vf4, 32(%0)" : : "r"(outMatrix) : "memory");
    __asm__ __volatile__("sqc2 vf5, 48(%0)" : : "r"(outMatrix) : "memory");
}

/* Loads the data matrix tiVu0IdentityMatrix into the VU0 current matrix (vf27..vf30). */
void x3_tiVu0LoadIdentityMatrix(void) {
    Vu0SetCurrentMatrix(x3_tiVu0IdentityMatrix);
}

/* Sets the VU0 current matrix (vf27-vf30) from a 4x4 matrix. */
void x3_xglCurMatrixSet(Matrix4 matrix) {
    Vu0SetCurrentMatrix(matrix);
}

/* Current matrix = matrix * current matrix: the four rows of matrix are multiplied by vf27-vf30 and the product is kept
 * in vf27-vf30. */
void x3_xglCurMatrixMul(Matrix4 matrix) {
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
void x3_xglCurMatrixGet(Matrix4 matrix) {
    Vu0GetCurrentMatrix(matrix);
}

/* destination = current matrix * (vector.xyz, 1); the w component is passed through. */
void x3_xglCurApplyVector(Vector4 *outVector, const Vector4 *vector) {
    __asm__ __volatile__("lqc2 vf2, 0(%1)\n\t"
                         "vmulax.xyzw ACC, vf27, vf2x\n\t"
                         "vmadday.xyzw ACC, vf28, vf2y\n\t"
                         "vmaddaz.xyzw ACC, vf29, vf2z\n\t"
                         "vmaddw.xyzw vf2, vf30, vf2w\n\t"
                         "sqc2 vf2, 0(%0)"
                         :
                         : "r"(outVector), "r"(vector)
                         : "memory");
}

/* outVector.xyz = current matrix times inVector (its w is the homogeneous term); outVector.w is copied from inVector.w.
 */
void x3_xglCurApplyVectorXYZ(Vector4 *outVector, const Vector4 *inVector) {
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(inVector) : "memory");
    __asm__ __volatile__("vmulax.xyz ACC, vf27, vf2x" : : : "memory");
    __asm__ __volatile__("vmadday.xyz ACC, vf28, vf2y" : : : "memory");
    __asm__ __volatile__("vmaddaz.xyz ACC, vf29, vf2z" : : : "memory");
    __asm__ __volatile__("vmaddw.xyz vf2, vf30, vf2w" : : : "memory");
    __asm__ __volatile__("sqc2 vf2, 0(%0)" : : "r"(outVector) : "memory");
}

/* Empty function: no statements and no caller in src. */
void x3_xglCurDummy(void) {}

/* Builds an X-axis rotation in xglRotMatrixX (cos at [1][1] and [2][2], sin at [1][2], -sin at [2][1]) and makes it the
 * current matrix. */
void x3_xglCurSetRotateX(f32 angle) {
    f32 cosine = cosf(angle);
    f32 sine = sinf(angle);

    x3_xglRotMatrixX[1][1] = cosine;
    x3_xglRotMatrixX[1][2] = sine;
    x3_xglRotMatrixX[2][1] = -sine;
    x3_xglRotMatrixX[2][2] = cosine;
    x3_xglCurMatrixSet(x3_xglRotMatrixX);
}

/* Builds a Y-axis rotation in xglRotMatrixY (cos at [0][0] and [2][2], sin at [2][0], -sin at [0][2]) and makes it the
 * current matrix. */
void x3_xglCurSetRotateY(f32 angle) {
    f32 cosine = cosf(angle);
    f32 sine = sinf(angle);

    x3_xglRotMatrixY[0][0] = cosine;
    x3_xglRotMatrixY[2][0] = sine;
    x3_xglRotMatrixY[0][2] = -sine;
    x3_xglRotMatrixY[2][2] = cosine;
    x3_xglCurMatrixSet(x3_xglRotMatrixY);
}

/* Builds a Z-axis rotation in xglRotMatrixZ (cos at [0][0] and [1][1], sin at [0][1], -sin at [1][0]) and makes it the
 * current matrix. */
void x3_xglCurSetRotateZ(f32 angle) {
    f32 cosine = cosf(angle);
    f32 sine = sinf(angle);

    x3_xglRotMatrixZ[0][0] = cosine;
    x3_xglRotMatrixZ[0][1] = sine;
    x3_xglRotMatrixZ[1][0] = -sine;
    x3_xglRotMatrixZ[1][1] = cosine;
    x3_xglCurMatrixSet(x3_xglRotMatrixZ);
}

/* Translation matrix in xglTranslateMatrix (x, y, z in row 3), made the current matrix. */
void x3_xglCurSetTranslate(const Vector4 *vector) {
    x3_xglTranslateMatrix[3][0] = vector->x;
    x3_xglTranslateMatrix[3][1] = vector->y;
    x3_xglTranslateMatrix[3][2] = vector->z;
    x3_xglCurMatrixSet(x3_xglTranslateMatrix);
}

/* Uniform scale matrix in xglScaleMatrix (scale on the diagonal), made the current matrix. */
void x3_xglCurSetScale(f32 scale) {
    x3_xglScaleMatrix[0][0] = scale;
    x3_xglScaleMatrix[1][1] = scale;
    x3_xglScaleMatrix[2][2] = scale;
    x3_xglCurMatrixSet(x3_xglScaleMatrix);
}

/* Per-axis scale matrix in xglScaleXYZMatrix (scale.x, scale.y, scale.z on the diagonal), made the current matrix. */
void x3_xglCurSetScaleXYZ(const Vector4 *scale) {
    x3_xglScaleXYZMatrix[0][0] = scale->x;
    x3_xglScaleXYZMatrix[1][1] = scale->y;
    x3_xglScaleXYZMatrix[2][2] = scale->z;
    x3_xglCurMatrixSet(x3_xglScaleXYZMatrix);
}

extern Matrix4 x3_xglLowerLeftMatrix;

/* Sets the lower-left terms [1][0], [2][0] and [2][1] of xglLowerLeftMatrix from lowerLeft[0..2] and makes it the
 * current matrix. */
void x3_xglCurMatrixSetLowerLeft(const f32 *lowerLeft) {
    Matrix4 *matrix = &x3_xglLowerLeftMatrix;

    (*matrix)[1][0] = lowerLeft[0];
    (*matrix)[2][0] = lowerLeft[1];
    (*matrix)[2][1] = lowerLeft[2];
    x3_xglCurMatrixSet(*matrix);
}

/* Rotation about X: cosine on the [1][1] and [2][2] diagonal, sine at [1][2], -sine at [2][1]. */
void x3_xglCurMulRotateX(f32 angle) {
    f32 cosine;
    f32 sine;

    cosine = cosf(angle);
    sine = sinf(angle);
    x3_xglMulRotMatrixX[2][2] = cosine;
    x3_xglMulRotMatrixX[1][1] = cosine;
    x3_xglMulRotMatrixX[1][2] = sine;
    x3_xglMulRotMatrixX[2][1] = -sine;
    x3_xglCurMatrixMul(x3_xglMulRotMatrixX);
}

/* Rotation about Y: cosine on the [0][0] and [2][2] diagonal, sine at [2][0], -sine at [0][2]. */
void x3_xglCurMulRotateY(f32 angle) {
    f32 cosine;
    f32 sine;

    cosine = cosf(angle);
    sine = sinf(angle);
    x3_xglMulRotMatrixY[2][2] = cosine;
    x3_xglMulRotMatrixY[0][0] = cosine;
    x3_xglMulRotMatrixY[2][0] = sine;
    x3_xglMulRotMatrixY[0][2] = -sine;
    x3_xglCurMatrixMul(x3_xglMulRotMatrixY);
}

/* Rotation about Z: cosine on the [0][0] and [1][1] diagonal, sine at [0][1], -sine at [1][0]. */
void x3_xglCurMulRotateZ(f32 angle) {
    f32 cosine;
    f32 sine;

    cosine = cosf(angle);
    sine = sinf(angle);
    x3_xglMulRotMatrixZ[1][1] = cosine;
    x3_xglMulRotMatrixZ[0][0] = cosine;
    x3_xglMulRotMatrixZ[0][1] = sine;
    x3_xglMulRotMatrixZ[1][0] = -sine;
    x3_xglCurMatrixMul(x3_xglMulRotMatrixZ);
}

/* Current matrix = translation matrix * current matrix; translation fills row 3 of xglMulTranslateMatrix. */
void x3_xglCurMulTranslate(float *translation) {
    x3_xglMulTranslateMatrix[3][0] = translation[0];
    x3_xglMulTranslateMatrix[3][1] = translation[1];
    x3_xglMulTranslateMatrix[3][2] = translation[2];
    x3_xglCurMatrixMul(x3_xglMulTranslateMatrix);
}

/* Current matrix = uniform scale matrix (xglMulScaleMatrix) * current matrix. */
void x3_xglCurMulScale(f32 scale) {
    x3_xglMulScaleMatrix[0][0] = scale;
    x3_xglMulScaleMatrix[1][1] = scale;
    x3_xglMulScaleMatrix[2][2] = scale;
    x3_xglCurMatrixMul(x3_xglMulScaleMatrix);
}

/* Current matrix = per-axis scale matrix (xglMulScaleXYZMatrix) * current matrix. */
void x3_xglCurMulScaleXYZ(const f32 scale[3]) {
    x3_xglMulScaleXYZMatrix[0][0] = scale[0];
    x3_xglMulScaleXYZMatrix[1][1] = scale[1];
    x3_xglMulScaleXYZMatrix[2][2] = scale[2];
    x3_xglCurMatrixMul(x3_xglMulScaleXYZMatrix);
}

/* Writes 1/x, 1/y, 1/z on the diagonal of xglMulInvScaleMatrix for each non-zero component (zero components are
 * skipped), then multiplies the current matrix by it. */
void x3_xglCurMulInvScaleXYZ(f32 scale[3]) {
    if (scale[0] != 0.0f) {
        x3_xglMulInvScaleMatrix[0][0] = 1.0f / scale[0];
    }
    if (scale[1] != 0.0f) {
        x3_xglMulInvScaleMatrix[1][1] = 1.0f / scale[1];
    }
    if (scale[2] != 0.0f) {
        x3_xglMulInvScaleMatrix[2][2] = 1.0f / scale[2];
    }
    x3_xglCurMatrixMul(x3_xglMulInvScaleMatrix);
}

/* Matrix data in .data (address order); each starts as the identity. */
Matrix4 x3_tiVu0IdentityMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};
Matrix4 x3_xglRotMatrixX = {
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};
Matrix4 x3_xglRotMatrixY = {
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};
Matrix4 x3_xglRotMatrixZ = {
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};
Matrix4 x3_xglTranslateMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};
Matrix4 x3_xglScaleMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};
Matrix4 x3_xglScaleXYZMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};
Matrix4 x3_xglLowerLeftMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};
Matrix4 x3_xglMulRotMatrixX = {
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};
Matrix4 x3_xglMulRotMatrixY = {
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};
Matrix4 x3_xglMulRotMatrixZ = {
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};
Matrix4 x3_xglMulTranslateMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};
Matrix4 x3_xglMulScaleMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};
Matrix4 x3_xglMulScaleXYZMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};
Matrix4 x3_xglMulInvScaleMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};