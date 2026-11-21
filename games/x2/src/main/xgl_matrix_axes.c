#include "common.h"
#include "shared.h"
#include "main/xgl_matrix_axes.h"
#include "main/xgl_2.h"

/*
 * The original read the 32 floating-point registers of its second vector unit one after the
 * other through a window of the first unit's data memory, and kept none of the values. The
 * function has no effect.
 */
void x2_xglVu1ReadFloatRegisters(void) {}

#include "quadword.h"

/* Transposes a 4x4 matrix. The source is copied first because callers pass the
 * same matrix as both arguments (xglMatrixFromAxes). */
void x2_xglMatrixReverseInPlace(Matrix4 destination, Matrix4 source) {
    Matrix4 source_copy;

    QuadwordCopyMatrix(source_copy, source);
    destination[0][0] = source_copy[0][0];
    destination[0][1] = source_copy[1][0];
    destination[0][2] = source_copy[2][0];
    destination[0][3] = source_copy[3][0];
    destination[1][0] = source_copy[0][1];
    destination[1][1] = source_copy[1][1];
    destination[1][2] = source_copy[2][1];
    destination[1][3] = source_copy[3][1];
    destination[2][0] = source_copy[0][2];
    destination[2][1] = source_copy[1][2];
    destination[2][2] = source_copy[2][2];
    destination[2][3] = source_copy[3][2];
    destination[3][0] = source_copy[0][3];
    destination[3][1] = source_copy[1][3];
    destination[3][2] = source_copy[2][3];
    destination[3][3] = source_copy[3][3];
}

/* Builds a 4x4 matrix whose rows are the normalized negated axes, with a last row of (0, 0, 0, 1). */
void x2_xglMatrixFromAxes(Matrix4 matrix, const Vector4 *axis0, const Vector4 *axis1, const Vector4 *axis2) {
    Vector4 row;
    unsigned int i;

    x2_xglVectorScaleXYZ(&row, axis0, -1.0f);
    x2_xglVectorNormal(&row, &row);
    for (i = 0; i < 4; i++) {
        float *dst = matrix[0] + i;
        float *src = &row.x + i;

        *dst = *src;
    }
    x2_xglVectorScaleXYZ(&row, axis1, -1.0f);
    x2_xglVectorNormal(&row, &row);
    {
        float *src = &row.x;

        for (i = 0; i < 4; i++) {
            matrix[1][i] = src[i];
        }
    }
    x2_xglVectorScaleXYZ(&row, axis2, -1.0f);
    x2_xglVectorNormal(&row, &row);
    {
        float *src = &row.x;

        for (i = 0; i < 4; i++) {
            matrix[2][i] = src[i];
        }
    }
    matrix[3][3] = 1.0f;
    matrix[3][0] = matrix[3][1] = matrix[3][2] = 0.0f;

    x2_xglMatrixReverseInPlace(matrix, matrix);
}
