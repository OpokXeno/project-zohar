#include "common.h"
#include "main/xgl_2.h"

/* Moves the translation of the current transform by the vector at xyz, taken in the
 * transform's own axes. Returns xyz advanced past the three floats.
 */
float *x1_MotTransXYZ(float *xyz) {
    Matrix4 matrix;
    float x;
    float y;
    float z;

    x = *xyz++;
    y = *xyz++;
    z = *xyz++;
    x1_xglMatrixStackSave(matrix);
    matrix[3][0] += matrix[0][0] * x;
    matrix[3][1] += matrix[0][1] * x;
    matrix[3][2] += matrix[0][2] * x;
    matrix[3][0] += matrix[1][0] * y;
    matrix[3][1] += matrix[1][1] * y;
    matrix[3][2] += matrix[1][2] * y;
    matrix[3][0] += matrix[2][0] * z;
    matrix[3][1] += matrix[2][1] * z;
    matrix[3][2] += matrix[2][2] * z;
    x1_xglMatrixStackLoad(matrix);
    return xyz;
}

void x1_GetMdlFileName(void) {}

void x1_MotInit(void) {}

void x1_MotCalc(void) {}

void x1_MotSetEx(void) {}
