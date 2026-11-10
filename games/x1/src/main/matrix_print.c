#include "common.h"
#include "shared.h"
#include "matrix_print.h"
#include "main/matrix_print.h"
#include "vu0_macro.h"

static void MATRIX_mul3x4(Matrix4 destination, Matrix4 source, Matrix4 rotation);

const char x1_matrixPrintMatrixRowFormat[] = "\t%8.3f %8.3f %8.3f %8.3f\n";

/* Prints the four rows of a 4x4 matrix with printf. Returns the result of the last printf call. */
int x1_MATRIX_print(const float matrix[4][4]) {
    int result;
    int rowsRemaining;
    const float *rowValues;

    rowsRemaining = 3;
    rowValues = &matrix[0][0];
    do {
        rowsRemaining--;
        result = printf(x1_matrixPrintMatrixRowFormat, rowValues[0], rowValues[1], rowValues[2], rowValues[3]);
        rowValues += 4;
    } while (rowsRemaining >= 0);
    return result;
}

void x1_MATRIX_identity(float destination[4][4]) {
    float zero = 0.0f;
    float one = 1.0f;

    destination[3][3] = one;
    destination[2][2] = one;
    destination[1][1] = one;
    destination[3][2] = zero;
    destination[3][1] = zero;
    destination[3][0] = zero;
    destination[2][3] = zero;
    destination[2][1] = zero;
    destination[2][0] = zero;
    destination[1][3] = zero;
    destination[1][2] = zero;
    destination[1][0] = zero;
    destination[0][3] = zero;
    destination[0][2] = zero;
    destination[0][0] = one;
    destination[0][1] = zero;
}

/* Sets destination to the identity matrix with every [i][3] entry set to 1. */
void x1_MATRIX_identity4s(float destination[4][4]) {
    float zero = 0.0f;
    float one = 1.0f;

    destination[3][3] = one;
    destination[2][3] = one;
    destination[2][2] = one;
    destination[1][3] = one;
    destination[1][1] = one;
    destination[0][3] = one;
    destination[3][2] = zero;
    destination[3][1] = zero;
    destination[3][0] = zero;
    destination[2][1] = zero;
    destination[2][0] = zero;
    destination[1][2] = zero;
    destination[1][0] = zero;
    destination[0][2] = zero;
    destination[0][0] = one;
    destination[0][1] = zero;
}

/* Writes the 3x3 part of src scaled by each row's fourth entry, zeroes the fourth column and copies the last row. */
void x1_MATRIX_convert4(f32 (*dst)[4], f32 (*src)[4]) {
    f32 zero = 0.0f;
    dst[0][0] = src[0][3] * src[0][0];
    dst[0][1] = src[0][3] * src[0][1];
    dst[0][2] = src[0][3] * src[0][2];
    dst[1][0] = src[1][3] * src[1][0];
    dst[1][1] = src[1][3] * src[1][1];
    dst[1][2] = src[1][3] * src[1][2];
    dst[2][0] = src[2][3] * src[2][0];
    dst[2][1] = src[2][3] * src[2][1];
    dst[2][2] = src[2][3] * src[2][2];
    dst[2][3] = zero;
    dst[1][3] = zero;
    dst[0][3] = zero;
    dst[3][0] = src[3][0];
    dst[3][1] = src[3][1];
    dst[3][2] = src[3][2];
    dst[3][3] = src[3][3];
}

/* Copies source, storing in each row's fourth entry the length of the row's first three entries. */
void x1_MATRIX_convert4s(Matrix4 destination, const Matrix4 source) {
    destination[0][0] = source[0][0];
    destination[0][1] = source[0][1];
    destination[0][2] = source[0][2];
    destination[0][3] =
        __builtin_sqrtf(source[0][0] * source[0][0] + source[0][1] * source[0][1] + source[0][2] * source[0][2]);

    destination[1][0] = source[1][0];
    destination[1][1] = source[1][1];
    destination[1][2] = source[1][2];
    destination[1][3] =
        __builtin_sqrtf(source[1][0] * source[1][0] + source[1][1] * source[1][1] + source[1][2] * source[1][2]);

    destination[2][0] = source[2][0];
    destination[2][1] = source[2][1];
    destination[2][2] = source[2][2];
    destination[2][3] =
        __builtin_sqrtf(source[2][0] * source[2][0] + source[2][1] * source[2][1] + source[2][2] * source[2][2]);

    destination[3][0] = source[3][0];
    destination[3][1] = source[3][1];
    destination[3][2] = source[3][2];
    destination[3][3] = source[3][3];
}

/*
 * The matrices of this file hold one basis vector per row of four floats. The vector unit
 * keeps one row per register, lane x first. The functions named 4s work on the scaled form
 * of a matrix: rows 0 to 2 hold a rotation in lanes x, y and z and the scale of that row in
 * lane w, and row 3 holds the translation. MATRIX_convert4 turns the scaled form into a
 * plain matrix.
 */

/* Loads the four rows of matrix into vf27..vf30, multiplies lanes x, y and z of rows 0 to 2
 * by the scale in lane w of the same row and clears that lane w. */
static void loadScaledRows(Matrix4 matrix) {
    x1_vu0_lqc2(27, matrix[0]);
    x1_vu0_lqc2(28, matrix[1]);
    x1_vu0_lqc2(29, matrix[2]);
    x1_vu0_lqc2(30, matrix[3]);
    x1_vu0_vmul_bc(X1_VU0_XYZ, 27, 27, 27, X1_LANE_W);
    x1_vu0_vmul_bc(X1_VU0_XYZ, 28, 28, 28, X1_LANE_W);
    x1_vu0_vmul_bc(X1_VU0_XYZ, 29, 29, 29, X1_LANE_W);
    x1_vu0_vclear(X1_VU0_W, 27);
    x1_vu0_vclear(X1_VU0_W, 28);
    x1_vu0_vclear(X1_VU0_W, 29);
}

/*
 * Scales the rows of matrix by their w entries on VU0, multiplies them by other,
 * and stores the product in destination. matrix is overwritten with the scaled rows.
 *
 * Row i of the product is the sum over j of other[i][j] times the scaled row j of matrix.
 * The registers vf27..vf30 are the current matrix of the functions below, so this function
 * replaces the current matrix: it leaves the scaled rows 0 to 2 and row 3 of the product
 * there.
 */
void x1_MATRIX_convert4MulMatrix(Matrix4 destination, Matrix4 matrix, Matrix4 other) {
    loadScaledRows(matrix);
    x1_vu0_lqc2(2, other[0]);
    x1_vu0_lqc2(3, other[1]);
    x1_vu0_lqc2(4, other[2]);
    x1_vu0_lqc2(5, other[3]);
    x1_vu0_sqc2(27, matrix[0]);
    x1_vu0_sqc2(28, matrix[1]);
    x1_vu0_sqc2(29, matrix[2]);
    x1_vu0_sqc2(30, matrix[3]);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 27, 2, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 28, 2, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 29, 2, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 2, 30, 2, X1_LANE_W);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 27, 3, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 28, 3, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 29, 3, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 3, 30, 3, X1_LANE_W);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 27, 4, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 28, 4, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 29, 4, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 4, 30, 4, X1_LANE_W);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 27, 5, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 28, 5, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 29, 5, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 30, 30, 5, X1_LANE_W);
    x1_vu0_sqc2(2, destination[0]);
    x1_vu0_sqc2(3, destination[1]);
    x1_vu0_sqc2(4, destination[2]);
    x1_vu0_sqc2(30, destination[3]);
}

/*
 * Variant of MATRIX_convert4MulMatrix that uses the operands in the other order on VU0.
 *
 * Row i of the product is the sum over j of the scaled matrix[i][j] times row j of other.
 * matrix is not written. The product is left in vf27..vf30 and so becomes the current
 * matrix of the functions below.
 */
void x1_MATRIX_convert4MulMatrixRev(Matrix4 destination, Matrix4 matrix, Matrix4 other) {
    loadScaledRows(matrix);
    x1_vu0_lqc2(2, other[0]);
    x1_vu0_lqc2(3, other[1]);
    x1_vu0_lqc2(4, other[2]);
    x1_vu0_lqc2(5, other[3]);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 2, 27, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 3, 27, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 4, 27, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 27, 5, 27, X1_LANE_W);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 2, 28, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 3, 28, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 4, 28, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 28, 5, 28, X1_LANE_W);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 2, 29, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 3, 29, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 4, 29, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 29, 5, 29, X1_LANE_W);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 2, 30, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 3, 30, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 4, 30, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 30, 5, 30, X1_LANE_W);
    x1_vu0_sqc2(27, destination[0]);
    x1_vu0_sqc2(28, destination[1]);
    x1_vu0_sqc2(29, destination[2]);
    x1_vu0_sqc2(30, destination[3]);
}

/*
 * Multiplies the first three columns of source by the 3x3 part of rotation and keeps
 * row 3 as the translation. The fourth column becomes (0, 0, 0, 1).
 */
static void MATRIX_mul3x4(Matrix4 destination, Matrix4 source, Matrix4 rotation) {
    int column;
    float zero;
    float one;

    for (column = 0; column < 3; column++) {
        float sourceValues[4];

        sourceValues[0] = source[0][column];
        sourceValues[1] = source[1][column];
        sourceValues[2] = source[2][column];
        sourceValues[3] = source[3][column];

        destination[0][column] =
            sourceValues[0] * rotation[0][0] + sourceValues[1] * rotation[0][1] + sourceValues[2] * rotation[0][2];
        destination[1][column] =
            sourceValues[0] * rotation[1][0] + sourceValues[1] * rotation[1][1] + sourceValues[2] * rotation[1][2];
        destination[2][column] =
            sourceValues[0] * rotation[2][0] + sourceValues[1] * rotation[2][1] + sourceValues[2] * rotation[2][2];
        destination[3][column] = sourceValues[0] * rotation[3][0] + sourceValues[1] * rotation[3][1] +
                                 sourceValues[2] * rotation[3][2] + sourceValues[3];
    }
    zero = 0.0f;
    one = 1.0f;
    destination[2][3] = zero;
    destination[3][3] = one;
    destination[1][3] = zero;
    destination[0][3] = zero;
}

/*
 * Like MATRIX_mul3x4, but scales each column's xyz by the source's fourth entry
 * of that column first. The fourth column is copied from source, with [3][3] set to 1.
 */
void x1_MATRIX_mul4sx3(Matrix4 destination, Matrix4 source, Matrix4 rotation) {
    float (*scaleRows)[4] = source;
    float (*destinationRows)[4] = destination;
    float (*sourceRows)[4] = source;
    int column = 0;

    for (column = 0; column < 3; column++) {
        float sourceValues[4];
        float scale;

        sourceValues[0] = sourceRows[0][column];
        sourceValues[1] = sourceRows[1][column];
        sourceValues[2] = sourceRows[2][column];
        sourceValues[3] = sourceRows[3][column];
        destinationRows[0][column] =
            sourceValues[0] * rotation[0][0] + sourceValues[1] * rotation[0][1] + sourceValues[2] * rotation[0][2];
        destinationRows[1][column] =
            sourceValues[0] * rotation[1][0] + sourceValues[1] * rotation[1][1] + sourceValues[2] * rotation[1][2];
        destinationRows[2][column] =
            sourceValues[0] * rotation[2][0] + sourceValues[1] * rotation[2][1] + sourceValues[2] * rotation[2][2];
        scale = scaleRows[column][3];
        sourceValues[0] *= scale;
        sourceValues[1] *= scale;
        sourceValues[2] *= scale;
        destinationRows[3][column] = sourceValues[0] * rotation[3][0] + sourceValues[1] * rotation[3][1] +
                                     sourceValues[2] * rotation[3][2] + sourceValues[3];
    }
    destination[0][3] = source[0][3];
    destination[1][3] = source[1][3];
    destination[2][3] = source[2][3];
    destination[3][3] = 1.0f;
}

void x1_MATRIX_transpose4(Matrix4 destination, const Matrix4 source) {
    destination[0][0] = source[0][0];
    destination[0][1] = source[1][0];
    destination[0][2] = source[2][0];
    destination[0][3] = source[3][0];
    destination[1][0] = source[0][1];
    destination[1][1] = source[1][1];
    destination[1][2] = source[2][1];
    destination[1][3] = source[3][1];
    destination[2][0] = source[0][2];
    destination[2][1] = source[1][2];
    destination[2][2] = source[2][2];
    destination[2][3] = source[3][2];
    destination[3][0] = source[0][3];
    destination[3][1] = source[1][3];
    destination[3][2] = source[2][3];
    destination[3][3] = source[3][3];
}

void x1_MATRIX_transpose3(Matrix4 matrix) {
    float upper01 = matrix[1][0];
    float lower01 = matrix[0][1];
    float upper02 = matrix[2][0];
    float lower02 = matrix[0][2];
    float upper12 = matrix[2][1];
    float lower12 = matrix[1][2];

    matrix[1][0] = lower01;
    matrix[0][1] = upper01;
    matrix[2][0] = lower02;
    matrix[0][2] = upper02;
    matrix[2][1] = lower12;
    matrix[1][2] = upper12;
}

/* Builds the rotation matrix for angle about the axis (axisX, axisY, axisZ), which is normalized first. */
void x1_MATRIX_rotate4(Matrix4 rotation, float angle, float axisX, float axisY, float axisZ) {
    float sine = x1_xglSin(angle);
    float cosine = x1_xglCos(angle);
    float length = __builtin_sqrtf(axisX * axisX + axisY * axisY + axisZ * axisZ);
    float one = 1.0f;
    float zero = 0.0f;
    float oneMinusCos;

    axisX = axisX / length;
    axisY = axisY / length;
    axisZ = axisZ / length;
    oneMinusCos = one - cosine;
    rotation[3][3] = one;
    rotation[2][3] = zero;
    rotation[1][0] = oneMinusCos * (axisX * axisY) - axisZ * sine;
    rotation[1][3] = zero;
    rotation[0][3] = zero;
    rotation[3][2] = zero;
    rotation[3][1] = zero;
    rotation[2][0] = oneMinusCos * (axisZ * axisX) + axisY * sine;
    rotation[2][1] = oneMinusCos * (axisY * axisZ) - axisX * sine;
    rotation[2][2] = oneMinusCos * (axisZ * axisZ) + cosine;
    rotation[1][1] = oneMinusCos * (axisY * axisY) + cosine;
    rotation[1][2] = oneMinusCos * (axisY * axisZ) + axisX * sine;
    rotation[0][2] = oneMinusCos * (axisZ * axisX) - axisY * sine;
    rotation[0][0] = oneMinusCos * (axisX * axisX) + cosine;
    rotation[3][0] = zero;
    rotation[0][1] = oneMinusCos * (axisX * axisY) + axisZ * sine;
}

void x1_MATRIX_rotXYZ(void) {}

void x1_MATRIX_rotZYX(void) {}

void x1_MATRIX_rotX4(Matrix4 matrix, float angle) {
    Matrix4 rotation;

    x1_MATRIX_rotate4(rotation, angle, 1.0f, 0.0f, 0.0f);
    MATRIX_mul3x4(matrix, matrix, rotation);
}

void x1_MATRIX_rotY4(Matrix4 matrix, float angle) {
    Matrix4 rotation;

    x1_MATRIX_rotate4(rotation, angle, 0.0f, 1.0f, 0.0f);
    MATRIX_mul3x4(matrix, matrix, rotation);
}

void x1_MATRIX_rotZ4(Matrix4 matrix, float angle) {
    Matrix4 rotation;

    x1_MATRIX_rotate4(rotation, angle, 0.0f, 0.0f, 1.0f);
    MATRIX_mul3x4(matrix, matrix, rotation);
}

void x1_MATRIX_rotX4s(Matrix4 matrix, float angle) {
    Matrix4 rotation;

    x1_MATRIX_rotate4(rotation, angle, 1.0f, 0.0f, 0.0f);
    x1_MATRIX_mul4sx3(matrix, matrix, rotation);
}

void x1_MATRIX_rotY4s(Matrix4 matrix, float angle) {
    Matrix4 rotation;

    x1_MATRIX_rotate4(rotation, angle, 0.0f, 1.0f, 0.0f);
    x1_MATRIX_mul4sx3(matrix, matrix, rotation);
}

void x1_MATRIX_rotZ4s(Matrix4 matrix, float angle) {
    Matrix4 rotation;

    x1_MATRIX_rotate4(rotation, angle, 0.0f, 0.0f, 1.0f);
    x1_MATRIX_mul4sx3(matrix, matrix, rotation);
}

void x1_MATRIX_translate4(Matrix4 matrix, float x, float y, float z) {
    matrix[3][0] = matrix[0][0] * x + matrix[1][0] * y + matrix[2][0] * z + matrix[3][0];
    matrix[3][1] = matrix[0][1] * x + matrix[1][1] * y + matrix[2][1] * z + matrix[3][1];
    matrix[3][2] = matrix[0][2] * x + matrix[1][2] * y + matrix[2][2] * z + matrix[3][2];
    matrix[3][3] = matrix[0][3] * x + matrix[1][3] * y + matrix[2][3] * z + matrix[3][3];
}

/* Scales columns 0, 1 and 2 of matrix by x, y and z. */
void x1_MATRIX_scale4(Matrix4 matrix, float x, float y, float z) {
    matrix[0][0] *= x;
    matrix[1][0] *= x;
    matrix[2][0] *= x;
    matrix[3][0] *= x;
    matrix[0][1] *= y;
    matrix[1][1] *= y;
    matrix[2][1] *= y;
    matrix[3][1] *= y;
    matrix[0][2] *= z;
    matrix[1][2] *= z;
    matrix[2][2] *= z;
    matrix[3][2] *= z;
}

/* Adds a translation by (x, y, z) to the translation row, scaling each row by its fourth entry first. */
void x1_MATRIX_translate4s(Matrix4 matrix, float x, float y, float z) {
    float rowScale0 = matrix[0][3];
    float rowScale1 = matrix[1][3];
    float rowScale2 = matrix[2][3];

    matrix[3][0] =
        matrix[0][0] * rowScale0 * x + matrix[1][0] * rowScale1 * y + matrix[2][0] * rowScale2 * z + matrix[3][0];
    matrix[3][1] =
        matrix[0][1] * rowScale0 * x + matrix[1][1] * rowScale1 * y + matrix[2][1] * rowScale2 * z + matrix[3][1];
    matrix[3][2] =
        matrix[0][2] * rowScale0 * x + matrix[1][2] * rowScale1 * y + matrix[2][2] * rowScale2 * z + matrix[3][2];
}

/* Scales the fourth-column entries of rows 0 to 2 by x, y and z. */
void x1_MATRIX_scale4s(Matrix4 matrix, float x, float y, float z) {
    matrix[0][3] *= x;
    matrix[1][3] *= y;
    matrix[2][3] *= z;
}

/* Converts the rotation part of matrix to a quaternion stored as x, y, z, w. */
void x1_MATRIX_toQuat4(const float matrix[16], float quaternion[4]) {
    float components[4];
    int quatNextAxisTable[3] = {1, 2, 0};
    float trace = matrix[0 * 5] + matrix[1 * 5] + matrix[2 * 5];
    float root;
    int dominantAxis;
    int nextAxis;
    int lastAxis;

    if (trace > 0.0f) {
        root = __builtin_sqrtf(trace + 1.0f);
        quaternion[3] = root * 0.5f;
        root = 0.5f / root;
        quaternion[0] = (matrix[1 * 4 + 2] - matrix[2 * 4 + 1]) * root;
        quaternion[1] = (matrix[2 * 4 + 0] - matrix[0 * 4 + 2]) * root;
        quaternion[2] = (matrix[0 * 4 + 1] - matrix[1 * 4 + 0]) * root;
        return;
    }
    dominantAxis = 0;
    if (matrix[0 * 5] < matrix[1 * 5]) {
        dominantAxis = 1;
    }
    if (matrix[dominantAxis * 5] < matrix[2 * 5]) {
        dominantAxis = 2;
    }
    nextAxis = quatNextAxisTable[dominantAxis];
    lastAxis = quatNextAxisTable[nextAxis];
    root = __builtin_sqrtf(matrix[dominantAxis * 5] - (matrix[nextAxis * 5] + matrix[lastAxis * 5]) + 1.0f);
    components[dominantAxis] = root * 0.5f;
    if (root != 0.0f) {
        root = 0.5f / root;
    }
    components[3] = (matrix[nextAxis * 4 + lastAxis] - matrix[lastAxis * 4 + nextAxis]) * root;
    components[nextAxis] = (matrix[dominantAxis * 4 + nextAxis] + matrix[nextAxis * 4 + dominantAxis]) * root;
    components[lastAxis] = (matrix[dominantAxis * 4 + lastAxis] + matrix[lastAxis * 4 + dominantAxis]) * root;
    quaternion[0] = components[0];
    quaternion[1] = components[1];
    quaternion[2] = components[2];
    quaternion[3] = components[3];
}

/*
 * Converts a quaternion to axis-angle. The axis (quaternion xyz divided by the sine of
 * the half angle) goes to axisAngle[0..2], and -2 times the half angle to axisAngle[3].
 * The axis is not written when the sine of the half angle is within 0.000001 of zero.
 */
void x1_QUAT_toAxis(const float quaternion[4], float axisAngle[4]) {
    const float quatAxisEpsilon = 0.000001f;
    double cosine = fptodp(quaternion[3]);
    double angleDouble = acos(cosine);
    float angle = dptofp(angleDouble);
    float sine;

    axisAngle[3] = angle * -2.0f;
    sine = sinf(angle);
    if (quatAxisEpsilon < __builtin_fabsf(sine)) {
        axisAngle[0] = quaternion[0] / sine;
        axisAngle[1] = quaternion[1] / sine;
        axisAngle[2] = quaternion[2] / sine;
    }
}

static inline void quaternionDiagonalProducts(float x, float y, float z, float *xx, float *yy, float *zz) {
    *xx = x * (x + x);
    *yy = y * (y + y);
    *zz = z * (z + z);
}

static inline void quaternionCrossProducts(float x, float y, float z, float w, float *xy, float *xz, float *yz,
                                           float *wx, float *wy, float *wz) {
    *xy = x * (y + y);
    *xz = x * (z + z);
    *yz = y * (z + z);
    *wx = w * (x + x);
    *wy = w * (y + y);
    *wz = w * (z + z);
}

/* Builds the rotation matrix of the quaternion (x, y, z, w) in matrix. The fourth row and column become (0, 0, 0, 1).
 */
void x1_QUAT_toMatrix4(const float quaternion[4], Matrix4 matrix) {
    float x = quaternion[0];
    float y = quaternion[1];
    float z = quaternion[2];
    float w = quaternion[3];
    float xx;
    float yy;
    float zz;
    float xy;
    float xz;
    float yz;
    float wx;
    float wy;
    float wz;
    float zero = 0.0f;
    float one = 1.0f;

    quaternionDiagonalProducts(x, y, z, &xx, &yy, &zz);
    quaternionCrossProducts(x, y, z, w, &xy, &xz, &yz, &wx, &wy, &wz);

    matrix[0][0] = one - (yy + zz);
    matrix[3][2] = zero;
    matrix[1][1] = one - (xx + zz);
    matrix[3][1] = zero;
    matrix[1][0] = xy - wz;
    matrix[3][0] = zero;
    matrix[2][0] = xz + wy;
    matrix[2][1] = yz - wx;
    matrix[2][2] = one - (xx + yy);
    matrix[0][1] = xy + wz;
    matrix[0][2] = xz - wy;
    matrix[1][2] = yz + wx;
    matrix[2][3] = zero;
    matrix[1][3] = zero;
    matrix[3][3] = one;
    matrix[0][3] = zero;
}

/*
 * Interpolates two Vector4 quaternions into destination. second is negated when the
 * dot product is negative. Spherical weights are used when the inputs are not close.
 *
 * The angle of the spherical weights is the arc cosine of the dot product as computed, also
 * when the dot product is negative and second has been negated.
 */
void x1_QUAT_interpS(float firstWeight, float secondWeight, Vector4 *destination, const Vector4 *first,
                  const Vector4 *second) {
    const float quatInterpThreshold = 0.000001f;
    float firstX = first->x;
    float dot = firstX * second->x + first->y * second->y + first->z * second->z + first->w * second->w;
    Vector4 adjusted;
    float interpolationThreshold;

    if (dot < 0.0f) {
        adjusted.x = -second->x;
        adjusted.y = -second->y;
        adjusted.z = -second->z;
        adjusted.w = -second->w;
    } else {
        adjusted.x = second->x;
        adjusted.y = second->y;
        adjusted.z = second->z;
        adjusted.w = second->w;
    }
    interpolationThreshold = 1.0f - dot;
    if (quatInterpThreshold < interpolationThreshold) {
        double promotedDot = fptodp(dot);
        double angleDouble = acos(promotedDot);
        float angle = dptofp(angleDouble);
        float sine = sinf(angle);

        firstWeight = sinf(firstWeight * angle);
        firstWeight = firstWeight / sine;
        secondWeight = sinf(secondWeight * angle);
        firstX = first->x;
        secondWeight = secondWeight / sine;
    }
    destination->x = firstWeight * firstX + secondWeight * adjusted.x;
    destination->y = firstWeight * first->y + secondWeight * adjusted.y;
    destination->z = firstWeight * first->z + secondWeight * adjusted.z;
    destination->w = firstWeight * first->w + secondWeight * adjusted.w;
}

/* Linearly interpolates two quaternions into destination. second is negated when the dot product is negative. */
void x1_QUAT_interpL(float destination[4], const float first[4], const float second[4], float first_weight,
                  float second_weight) {
    float dot = first[0] * second[0];
    float adjusted[4];

    dot += first[1] * second[1];
    dot += first[2] * second[2];
    dot += first[3] * second[3];

    if (dot < 0.0f) {
        adjusted[0] = -second[0];
        adjusted[1] = -second[1];
        adjusted[2] = -second[2];
        adjusted[3] = -second[3];
    } else {
        adjusted[0] = second[0];
        adjusted[1] = second[1];
        adjusted[2] = second[2];
        adjusted[3] = second[3];
    }

    destination[0] = first_weight * first[0] + second_weight * adjusted[0];
    destination[1] = first_weight * first[1] + second_weight * adjusted[1];
    destination[2] = first_weight * first[2] + second_weight * adjusted[2];
    destination[3] = first_weight * first[3] + second_weight * adjusted[3];
}

/*
 * The current matrix. It lives in the registers vf27..vf30 of the vector unit, one row of
 * the matrix in memory per register, and stays there between calls. It is held in the scaled
 * form: vf27..vf29 carry the rotation in lanes x, y and z and the scale of the row in lane
 * w, and vf30 carries the translation.
 *
 * A rotation by the angle a about an axis replaces two rows of the rotation, with c the
 * cosine and s the sine of a:
 *
 *   about X  row 1 = c * row 1 + s * row 2,  row 2 = c * row 2 - s * row 1
 *   about Y  row 0 = c * row 0 - s * row 2,  row 2 = c * row 2 + s * row 0
 *   about Z  row 0 = c * row 0 + s * row 1,  row 1 = c * row 1 - s * row 0
 *
 * This puts the new rotation before the ones already held: a point is turned by the newest
 * rotation first. The angles are in radians and arrive as the bits of a float in an integer.
 * The sine and the cosine come from the resident microprogram of the vector unit.
 */

/* Loads the identity into the current VU0 matrix (vf27 to vf30). */
void x1_CUR_MATRIX_Unit(void) {
    x1_vu0_vmove(X1_VU0_XYZW, 30, 0);
    x1_vu0_vmr32(X1_VU0_XYZW, 29, 0);
    x1_vu0_vmr32(X1_VU0_XYZW, 28, 29);
    x1_vu0_vmr32(X1_VU0_XYZW, 27, 28);
}

/* Loads the identity into the current VU0 matrix, with the w entries set to 1. */
void x1_CUR_MATRIX_Unit4s(void) {
    x1_vu0_vmove(X1_VU0_XYZW, 30, 0);
    x1_vu0_vmr32(X1_VU0_XYZW, 29, 0);
    x1_vu0_vmr32(X1_VU0_XYZW, 28, 29);
    x1_vu0_vmr32(X1_VU0_XYZW, 27, 28);
    x1_vu0_vmove(X1_VU0_W, 27, 0);
    x1_vu0_vmove(X1_VU0_W, 28, 0);
    x1_vu0_vmove(X1_VU0_W, 29, 0);
}

void x1_CUR_MATRIX_Set(Matrix4 matrix) {
    Vu0SetCurrentMatrix(matrix);
}

void x1_CUR_MATRIX_Get(Matrix4 matrix) {
    Vu0GetCurrentMatrix(matrix);
}

/* Stores the translation (vf30) of the current VU0 matrix into translation, with w set to 1. */
void x1_CUR_MATRIX_GetT(Vector4 *translation) {
    x1_vu0_vmove(X1_VU0_XYZ, 20, 30);
    x1_vu0_vmove(X1_VU0_W, 20, 0);
    x1_vu0_sqc2(20, translation);
}

/* Replaces x, y and z of the translation of the current VU0 matrix. Lane w is kept. */
void x1_CUR_MATRIX_SetT(const Vector4 *translation) {
    x1_vu0_lqc2(1, translation);
    x1_vu0_vmove(X1_VU0_XYZ, 30, 1);
}

/* Replaces the rotation of the current VU0 matrix with rows 0 to 2 of rotation. The scales
 * in lane w are kept. */
void x1_CUR_MATRIX_SetR(Matrix4 rotation) {
    x1_vu0_lqc2(20, rotation[0]);
    x1_vu0_lqc2(21, rotation[1]);
    x1_vu0_lqc2(22, rotation[2]);
    x1_vu0_vmove(X1_VU0_XYZ, 27, 20);
    x1_vu0_vmove(X1_VU0_XYZ, 28, 21);
    x1_vu0_vmove(X1_VU0_XYZ, 29, 22);
}

/* Multiplies the current VU0 matrix by local, which holds a 4x3 matrix, and stores the product as the current matrix.
 *
 * Row i of the new rotation is the sum over j of local[i][j] times row j of the rotation.
 * The translation grows by the sum over j of local[3][j] times row j of the rotation times
 * the scale of that row. The scales are kept and lane w of the translation becomes 1.
 */
void x1_CUR_MATRIX_4s3(Matrix4 local) {
    x1_vu0_lqc2(20, local[0]);
    x1_vu0_lqc2(21, local[1]);
    x1_vu0_lqc2(22, local[2]);
    x1_vu0_lqc2(23, local[3]);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 27, 20, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZ, 28, 20, X1_LANE_Y);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 20, 29, 20, X1_LANE_Z);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 27, 21, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZ, 28, 21, X1_LANE_Y);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 21, 29, 21, X1_LANE_Z);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 27, 22, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZ, 28, 22, X1_LANE_Y);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 22, 29, 22, X1_LANE_Z);
    x1_vu0_vmul_bc(X1_VU0_XYZ, 24, 27, 27, X1_LANE_W);
    x1_vu0_vmul_bc(X1_VU0_XYZ, 25, 28, 28, X1_LANE_W);
    x1_vu0_vmul_bc(X1_VU0_XYZ, 26, 29, 29, X1_LANE_W);
    x1_vu0_vmove(X1_VU0_W, 30, 0);
    x1_vu0_vmove(X1_VU0_XYZ, 27, 20);
    x1_vu0_vmove(X1_VU0_XYZ, 28, 21);
    x1_vu0_vmove(X1_VU0_XYZ, 29, 22);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 24, 23, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZ, 25, 23, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZ, 26, 23, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 30, 30, 0, X1_LANE_W);
}

/* Translates the current VU0 matrix by the displacement (x, y, z): each row of the rotation
 * times its scale times the matching entry of the displacement is added to the translation. */
void x1_CUR_MATRIX_Txyz4s(const Vector4 *displacement) {
    x1_vu0_lqc2(4, displacement);
    x1_vu0_vmul_bc(X1_VU0_W, 20, 27, 4, X1_LANE_X);
    x1_vu0_vmul_bc(X1_VU0_W, 21, 28, 4, X1_LANE_Y);
    x1_vu0_vmul_bc(X1_VU0_W, 22, 29, 4, X1_LANE_Z);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 27, 20, X1_LANE_W);
    x1_vu0_vmadda_bc(X1_VU0_XYZ, 28, 21, X1_LANE_W);
    x1_vu0_vmadda_bc(X1_VU0_XYZ, 29, 22, X1_LANE_W);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 30, 30, 0, X1_LANE_W);
}

/* Rotates the current VU0 matrix about the X axis by the angle at angle. Lane w of the
 * translation becomes 1. */
void x1_CUR_MATRIX_Rx4s(const int *angle) {
    uint32_t bits;

    __builtin_memcpy(&bits, angle, 4);
    x1_vu0_qmtc2_word(4, bits);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vmove(X1_VU0_X, 20, 1);
    x1_vu0_qmtc2_word(4, bits);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 28, 20, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 9, 29, 1, X1_LANE_X);
    x1_vu0_vmove(X1_VU0_W, 30, 0);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 29, 20, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZ, 29, 28, 1, X1_LANE_X);
    x1_vu0_vmove(X1_VU0_XYZ, 28, 9);
}

/* Rotates the current VU0 matrix about the Y axis by the angle at angle. Lane w of the
 * translation becomes 1. */
void x1_CUR_MATRIX_Ry4s(const int *angle) {
    uint32_t bits;

    __builtin_memcpy(&bits, angle, 4);
    x1_vu0_qmtc2_word(4, bits);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vmove(X1_VU0_X, 20, 1);
    x1_vu0_qmtc2_word(4, bits);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 27, 20, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZ, 9, 29, 1, X1_LANE_X);
    x1_vu0_vmove(X1_VU0_W, 30, 0);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 29, 20, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 29, 27, 1, X1_LANE_X);
    x1_vu0_vmove(X1_VU0_XYZ, 27, 9);
}

/* Rotates the current VU0 matrix about the Z axis by the angle at angle. Lane w of the
 * translation becomes 1. */
void x1_CUR_MATRIX_Rz4s(const int *angle) {
    uint32_t bits;

    __builtin_memcpy(&bits, angle, 4);
    x1_vu0_qmtc2_word(4, bits);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vmove(X1_VU0_X, 22, 1);
    x1_vu0_qmtc2_word(4, bits);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 27, 22, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 9, 28, 1, X1_LANE_X);
    x1_vu0_vmove(X1_VU0_W, 30, 0);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 28, 22, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZ, 28, 27, 1, X1_LANE_X);
    x1_vu0_vmove(X1_VU0_XYZ, 27, 9);
}

/*
 * Applies three rotations to the current VU0 matrix, with the angles taken from angles[0] to angles[2].
 *
 * angles[0] turns about Z, angles[1] about Y and angles[2] about X, applied to the current
 * matrix in that order. The result equals CUR_MATRIX_Rz4s of angles[0], then CUR_MATRIX_Ry4s
 * of angles[1], then CUR_MATRIX_Rx4s of angles[2]. A point is therefore turned about X first,
 * then about Y, then about Z.
 *
 * The cosine and the sine of the X angle wait in lanes x and y of vf20 and those of the Y
 * angle in vf21 while the Z rotation is applied.
 */
void x1_CUR_MATRIX_Rzyx4s(const int *angles) {
    uint32_t bits;

    __builtin_memcpy(&bits, &angles[2], 4);
    x1_vu0_qmtc2_word(4, bits);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vmove(X1_VU0_X, 20, 1);
    x1_vu0_qmtc2_word(4, bits);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vadd_bc(X1_VU0_Y, 20, 0, 1, X1_LANE_X);

    __builtin_memcpy(&bits, &angles[1], 4);
    x1_vu0_qmtc2_word(4, bits);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vmove(X1_VU0_X, 21, 1);
    x1_vu0_qmtc2_word(4, bits);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    x1_vu0_vadd_bc(X1_VU0_Y, 21, 0, 1, X1_LANE_X);

    __builtin_memcpy(&bits, &angles[0], 4);
    x1_vu0_qmtc2_word(4, bits);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vmove(X1_VU0_X, 22, 1);
    x1_vu0_qmtc2_word(4, bits);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
    /* About Z. */
    x1_vu0_vmula_bc(X1_VU0_XYZ, 27, 22, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 9, 28, 1, X1_LANE_X);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 28, 22, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZ, 28, 27, 1, X1_LANE_X);
    /* About Y. */
    x1_vu0_vmula_bc(X1_VU0_XYZ, 9, 21, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZ, 8, 29, 21, X1_LANE_Y);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 29, 21, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 29, 9, 21, X1_LANE_Y);
    x1_vu0_vmove(X1_VU0_XYZ, 27, 8);
    /* About X. */
    x1_vu0_vmula_bc(X1_VU0_XYZ, 28, 20, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 9, 29, 20, X1_LANE_Y);
    x1_vu0_vmove(X1_VU0_W, 30, 0);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 29, 20, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZ, 29, 28, 20, X1_LANE_Y);
    x1_vu0_vmove(X1_VU0_XYZ, 28, 9);
}

/* Scales the w component of the first three VU0 matrix rows by scale.x, scale.y and scale.z. */
void x1_CUR_MATRIX_Sxyz4s(const Vector4 *scale) {
    x1_vu0_lqc2(19, scale);
    x1_vu0_vmul_bc(X1_VU0_W, 27, 27, 19, X1_LANE_X);
    x1_vu0_vmul_bc(X1_VU0_W, 28, 28, 19, X1_LANE_Y);
    x1_vu0_vmul_bc(X1_VU0_W, 29, 29, 19, X1_LANE_Z);
}
