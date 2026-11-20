#include "common.h"
#include "shared.h"
#include "main/nml_packet_add.h"
#include "main/xgl_cur_matrix.h"

/* The current matrix helpers of the model library: the same current matrix as the Cur
 * functions of xgl_cur_matrix.c. */

void x2__CurMatrixSet(Matrix4 *matrix) {
    memcpy(x2_xglCurMatrix, matrix, sizeof(Matrix4));
}

/* destination = current matrix applied to the point (x, y, z, 1) of vector. */
void x2__CurApplyMatrix(void *destination, const void *vector) {
    const float *v = vector;

    x2_xglCurTransform(destination, v[0], v[1], v[2], 1.0f);
}

/* Applies the first three rows of the current matrix to vector, all four lanes, without the
 * fourth row. */
void x2__CurApplyMatrix33(void *destination, const void *vector) {
    const float *v = vector;
    float result[4];
    int lane;

    for (lane = 0; lane < 4; lane++) {
        float sum = x2_xglCurMatrix[0][lane] * v[0];

        sum = sum + x2_xglCurMatrix[1][lane] * v[1];
        result[lane] = sum + x2_xglCurMatrix[2][lane] * v[2];
    }
    memcpy(destination, result, sizeof(result));
}

/* Current matrix = matrix * current matrix. */
void x2__CurMatrixMul(Matrix4 matrix) {
    x2_xglCurMatrixMul(matrix);
}
