#include "common.h"
#include "shared.h"
#include "main/xgl_cur_matrix.h"
#include "engine/zgs_vec.h"

/*
 * The current matrix: the matrix the Cur functions of the libraries work with, and the scale
 * and translation of the view that the projection functions add (cur_matrix_asm.c,
 * model_calc_clip.c). The original kept them in registers of its vector unit between the
 * calls. Every sum is made in the order of the original's instructions: the terms of x, y and
 * z first, the term of w last.
 */
Matrix4 x3_xglCurMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
Vector4 x3_xglCurViewScale = {1.0f, 1.0f, 1.0f, 1.0f};
Vector4 x3_xglCurViewTranslation = {0.0f, 0.0f, 0.0f, 0.0f};

/* The current matrix applied to (x, y, z, w): each of the four lanes of the result. */
void x3_xglCurTransform(float out[4], float x, float y, float z, float w) {
    float result[4];
    int lane;

    for (lane = 0; lane < 4; lane++) {
        float sum = x3_xglCurMatrix[0][lane] * x;

        sum = sum + x3_xglCurMatrix[1][lane] * y;
        sum = sum + x3_xglCurMatrix[2][lane] * z;
        result[lane] = sum + x3_xglCurMatrix[3][lane] * w;
    }
    memcpy(out, result, sizeof(result));
}

void x3_XrgMatrixToQuaternion(float quat[4], Matrix4 matrix);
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
        diagRoot = zgs_console_sqrt(trace);
        twiceDiagRoot = diagRoot + diagRoot;
        quat[3] = twiceDiagRoot * 0.25f;
        quat[0] = zgs_console_div(matrix[1][2] - matrix[2][1], twiceDiagRoot);
        quat[1] = zgs_console_div(matrix[2][0] - matrix[0][2], twiceDiagRoot);
        quat[2] = zgs_console_div(matrix[0][1] - matrix[1][0], twiceDiagRoot);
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
        diagRoot = zgs_console_sqrt(*diagMaxAxis - *diagNextAxis - *diagThirdAxis + 1.0f);
        twiceDiagRoot = diagRoot + diagRoot;
        quatMaxAxis = &quat[maxAxis];
        *quatMaxAxis = twiceDiagRoot * 0.25f;
        nextMaxTerm = &matrixFloats[4 * nextAxis + maxAxis];
        maxNextTerm = &matrixFloats[4 * maxAxis + nextAxis];
        quatNextAxis = &quat[nextAxis];
        *quatNextAxis = zgs_console_div(*nextMaxTerm + *maxNextTerm, twiceDiagRoot);
        thirdMaxTerm = &matrixFloats[4 * thirdAxis + maxAxis];
        maxThirdTerm = &matrixFloats[4 * maxAxis + thirdAxis];
        quatThirdAxis = &quat[thirdAxis];
        *quatThirdAxis = zgs_console_div(*thirdMaxTerm + *maxThirdTerm, twiceDiagRoot);
        nextThirdTerm = &matrixFloats[4 * nextAxis + thirdAxis];
        thirdNextTerm = &matrixFloats[4 * thirdAxis + nextAxis];
        quat[3] = zgs_console_div(*nextThirdTerm - *thirdNextTerm, twiceDiagRoot);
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
    length = zgs_console_sqrt((dot + 1.0f) * 2.0f);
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
    inverse = zgs_console_div(1.0f, length);
    quaternion->x = cross.x * inverse;
    quaternion->y = cross.y * inverse;
    quaternion->z = cross.z * inverse;
    quaternion->w = 0.5f * length;
    return 1;
}

/* Copies one vector. */
void x3_xglVectorCopy(Vector4 *outVector, const Vector4 *inVector) {
    *outVector = *inVector;
}

/* Adds the xyz parts of two vectors. w is taken from the first operand. */
void x3_xglVectorAddXYZ(Vector4 *outVector, const Vector4 *left, const Vector4 *right) {
    Vector4 result;

    result.x = left->x + right->x;
    result.y = left->y + right->y;
    result.z = left->z + right->z;
    result.w = left->w;
    *outVector = result;
}

/* Subtracts the xyz parts of two vectors. w is taken from the minuend. */
void x3_xglVectorSubXYZ(Vector4 *outVector, const Vector4 *minuend, const Vector4 *subtrahend) {
    Vector4 result;

    result.x = minuend->x - subtrahend->x;
    result.y = minuend->y - subtrahend->y;
    result.z = minuend->z - subtrahend->z;
    result.w = minuend->w;
    *outVector = result;
}

/* Component-wise product of two vectors. */
void x3_xglVectorMul(Vector4 *outVector, const Vector4 *left, const Vector4 *right) {
    Vector4 result;

    result.x = left->x * right->x;
    result.y = left->y * right->y;
    result.z = left->z * right->z;
    result.w = left->w * right->w;
    *outVector = result;
}

/* The vector's x, y and z scaled to length 1: 1 / sqrt(x * x + y * y + z * z), summed as (x + y) + z.
 * w stays. */
void x3_xglVectorNormalXyz(Vector4 *outVector, const Vector4 *inVector) {
    Vector4 result = *inVector;
    float square = inVector->x * inVector->x;
    float scale;

    square = square + inVector->y * inVector->y;
    square = square + inVector->z * inVector->z;
    scale = zgs_console_div(1.0f, zgs_console_library_sqrt(square));
    result.x = result.x * scale;
    result.y = result.y * scale;
    result.z = result.z * scale;
    *outVector = result;
}

/* Copies four vectors (a 4x4 matrix). */
void x3_xglMatrixCopy(Vector4 *outMatrix, const Vector4 *inMatrix) {
    memmove(outMatrix, inMatrix, 4 * sizeof(Vector4));
}

/* Makes the data matrix tiVu0IdentityMatrix the current matrix. */
void x3_tiVu0LoadIdentityMatrix(void) {
    x3_xglCurMatrixSet(x3_tiVu0IdentityMatrix);
}

/* Sets the current matrix from a 4x4 matrix. */
void x3_xglCurMatrixSet(Matrix4 matrix) {
    memmove(x3_xglCurMatrix, matrix, sizeof(Matrix4));
}

/* Current matrix = matrix * current matrix: each row of matrix goes through the current matrix. */
void x3_xglCurMatrixMul(Matrix4 matrix) {
    Matrix4 product;
    int row;

    for (row = 0; row < 4; row++)
        x3_xglCurTransform(product[row], matrix[row][0], matrix[row][1], matrix[row][2], matrix[row][3]);
    memcpy(x3_xglCurMatrix, product, sizeof(Matrix4));
}

/* Stores the current matrix into matrix. */
void x3_xglCurMatrixGet(Matrix4 matrix) {
    memmove(matrix, x3_xglCurMatrix, sizeof(Matrix4));
}

/* destination = current matrix * vector, all four components. The vector's own w multiplies row 3, and the
 * transformed w is stored. */
void x3_xglCurApplyVector(Vector4 *outVector, const Vector4 *vector) {
    float result[4];

    x3_xglCurTransform(result, vector->x, vector->y, vector->z, vector->w);
    memcpy(outVector, result, sizeof(result));
}

/* outVector.xyz = current matrix times inVector (its w is the homogeneous term). outVector.w is copied from
 * inVector.w. */
void x3_xglCurApplyVectorXYZ(Vector4 *outVector, const Vector4 *inVector) {
    float result[4];
    float w = inVector->w;

    x3_xglCurTransform(result, inVector->x, inVector->y, inVector->z, w);
    result[3] = w;
    memcpy(outVector, result, sizeof(result));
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