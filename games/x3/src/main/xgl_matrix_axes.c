#include "common.h"
#include "shared.h"

void x3_xglMatrixFromAxes(Matrix4 matrix, const Vector4 *firstRowAxis, const Vector4 *secondRowAxis,
                       const Vector4 *thirdRowAxis);
void x3_xglVectorScaleXYZ(Vector4 *destination, const Vector4 *source, float scale);
void x3_xglVectorNormal(Vector4 *destination, const Vector4 *source);

#include "quadword.h"

/*
 * The original read the 32 floating-point registers of its second vector unit one after the
 * other through a window of the first unit's data memory, and kept none of the values. The
 * function has no effect.
 */
void x3_xglVu1ReadFloatRegisters(void) {}

/* Transposes a 4x4 matrix (the name "reverse" is a label). The source is copied first because callers pass the
 * same matrix as both arguments (xglMatrixFromAxes). */
void x3_xglMatrixTranspose(Matrix4 transposed, Matrix4 original) {
    Matrix4 originalCopy;

    QuadwordCopyMatrix(originalCopy, original);
    transposed[0][0] = originalCopy[0][0];
    transposed[0][1] = originalCopy[1][0];
    transposed[0][2] = originalCopy[2][0];
    transposed[0][3] = originalCopy[3][0];
    transposed[1][0] = originalCopy[0][1];
    transposed[1][1] = originalCopy[1][1];
    transposed[1][2] = originalCopy[2][1];
    transposed[1][3] = originalCopy[3][1];
    transposed[2][0] = originalCopy[0][2];
    transposed[2][1] = originalCopy[1][2];
    transposed[2][2] = originalCopy[2][2];
    transposed[2][3] = originalCopy[3][2];
    transposed[3][0] = originalCopy[0][3];
    transposed[3][1] = originalCopy[1][3];
    transposed[3][2] = originalCopy[2][3];
    transposed[3][3] = originalCopy[3][3];
}

/* Builds a 4x4 matrix whose rows are the normalized negated axes, with a last row of (0, 0, 0, 1). */
void x3_xglMatrixFromAxes(Matrix4 matrix, const Vector4 *firstRowAxis, const Vector4 *secondRowAxis,
                       const Vector4 *thirdRowAxis) {
    Vector4 row;
    unsigned int i;

    x3_xglVectorScaleXYZ(&row, firstRowAxis, -1.0f);
    x3_xglVectorNormal(&row, &row);
    for (i = 0; i < 4; i++) {
        float *matrixElement = matrix[0] + i;
        float *rowComponent = &row.x + i;

        *matrixElement = *rowComponent;
    }
    x3_xglVectorScaleXYZ(&row, secondRowAxis, -1.0f);
    x3_xglVectorNormal(&row, &row);
    {
        float *rowComponents = &row.x;

        for (i = 0; i < 4; i++) {
            matrix[1][i] = rowComponents[i];
        }
    }
    x3_xglVectorScaleXYZ(&row, thirdRowAxis, -1.0f);
    x3_xglVectorNormal(&row, &row);
    {
        float *rowComponents = &row.x;

        for (i = 0; i < 4; i++) {
            matrix[2][i] = rowComponents[i];
        }
    }
    matrix[3][3] = 1.0f;
    matrix[3][0] = matrix[3][1] = matrix[3][2] = 0.0f;

    x3_xglMatrixTranspose(matrix, matrix);
}