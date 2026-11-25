#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "xgl_2.h"
#include "main/xgl_dma.h"
#include "main/xgl_studio.h"
#include "quadword.h"
#include "engine/zgs_console_float.h"
#include "engine/zgs_vec.h"
#include "zohar/zrt.h"

extern const int x1_nextAxisTable[3];

/* xglAtan2 works in single precision: pi and pi / 2 as printed by the original constants. */
#define XGL_ATAN2_PI 3.14159274f
#define XGL_ATAN2_HALF_PI 1.57079637f

/*
 * The backward copy loops below move count units from the addresses given down toward lower
 * addresses. The count is tested after each unit, as the original loops did, so a count of
 * zero is not a valid argument.
 */
static void xglMemCopyBackward(void *destination, const void *source, int count, size_t unit) {
    unsigned char *to = destination;
    const unsigned char *from = source;

    do {
        __builtin_memcpy(to, from, unit);
        count -= 1;
        to -= unit;
        from -= unit;
    } while (count != 0);
}

/* The forward counterpart for units smaller than a quadword. */
static void xglMemCopyForward(void *destination, const void *source, int count, size_t unit) {
    unsigned char *to = destination;
    const unsigned char *from = source;

    do {
        __builtin_memcpy(to, from, unit);
        count -= 1;
        to += unit;
        from += unit;
    } while (count != 0);
}

/*
 * Returns the angle of the point (x, y) in radians, in the range [-pi, pi].
 * The angle is computed from a single-precision polynomial in y / x.
 */
float x1_xglAtan2(float y, float x) {
    int reciprocal = 0;
    int quadrant = 0;
    const float coefficient1 = 0.0161657371f;
    const float coefficient2 = 0.0429096147f;
    const float coefficient3 = 0.0752896369f;
    const float coefficient4 = 0.106562637f;
    const float coefficient5 = 0.142088994f;
    const float coefficient6 = 0.199935511f;
    const float coefficient7 = 0.333331466f;
    const float unitCoefficient = 1.0f;
    float polynomial = 0.00286622578f;
    float square;

    if (y == 0.0f) {
        if (x >= 0.0f)
            return 0.0f;
        __builtin_memcpy(&reciprocal, &y, sizeof reciprocal);
        if (reciprocal < 0)
            return -XGL_ATAN2_PI;
        return XGL_ATAN2_PI;
    }
    if (x == 0.0f) {
        if (y < 0.0f)
            return -XGL_ATAN2_HALF_PI;
        return XGL_ATAN2_HALF_PI;
    }
    if (y >= 0.0f) {
        if (x >= 0.0f)
            quadrant = 0;
        else
            quadrant = 1;
    } else {
        quadrant = 2;
        if (x >= 0.0f)
            quadrant = 2;
        else
            quadrant = 3;
    }
    y = __builtin_fabsf(y);
    x = __builtin_fabsf(x);
    if (x < y) {
        y = zgs_console_div(x, y);
        reciprocal = 1;
    } else {
        y = zgs_console_div(y, x);
    }
    square = y * y;
    polynomial *= square;
    polynomial -= coefficient1;
    polynomial *= square;
    polynomial += coefficient2;
    polynomial *= square;
    polynomial -= coefficient3;
    polynomial *= square;
    polynomial += coefficient4;
    polynomial *= square;
    polynomial -= coefficient5;
    polynomial *= square;
    polynomial += coefficient6;
    polynomial *= square;
    polynomial -= coefficient7;
    polynomial *= square;
    polynomial += unitCoefficient;
    polynomial *= y;
    if (reciprocal)
        polynomial = XGL_ATAN2_HALF_PI - polynomial;
    if (quadrant == 1)
        polynomial = XGL_ATAN2_PI - polynomial;
    if (quadrant == 2)
        polynomial = -polynomial;
    if (quadrant == 3)
        polynomial = polynomial - XGL_ATAN2_PI;
    return polynomial;
}

void x1_xglMemCopy64(void *destination, const void *source, int count) {
    QuadwordCopyMatrixArray(destination, source, count);
}

/* Copies count 64-byte blocks, moving both pointers backward by 64 bytes per block. */
void x1_xglMemCopy64b(void *destination, const void *source, int count) {
    unsigned char *to = destination;
    const unsigned char *from = source;

    /* Each block is four quadwords, the one at the address first and then the three below. */
    do {
        x1_quadword_copy(to, from);
        x1_quadword_copy(to - 16, from - 16);
        x1_quadword_copy(to - 32, from - 32);
        x1_quadword_copy(to - 48, from - 48);
        count -= 1;
        to -= 64;
        from -= 64;
    } while (count != 0);
}

void x1_xglMemCopy16(void *destination, const void *source, int count) {
    QuadwordCopyArray(destination, source, count);
}

/* Copies count 16-byte quadwords, moving both pointers backward. */
void x1_xglMemCopy16b(void *destination, const void *source, int count) {
    xglMemCopyBackward(destination, source, count, 16);
}

/* Copies count 8-byte units, moving both pointers forward. */
void x1_xglMemCopy8(void *destination, const void *source, int count) {
    xglMemCopyForward(destination, source, count, 8);
}

/* Copies count 8-byte units, moving both pointers backward. */
void x1_xglMemCopy8b(void *destination, const void *source, int count) {
    xglMemCopyBackward(destination, source, count, 8);
}

/* Copies count 4-byte units, moving both pointers forward. */
void x1_xglMemCopy4(void *destination, const void *source, int count) {
    xglMemCopyForward(destination, source, count, 4);
}

/* Copies count 4-byte units, moving both pointers backward. */
void x1_xglMemCopy4b(void *destination, const void *source, int count) {
    xglMemCopyBackward(destination, source, count, 4);
}

/* Copies count 2-byte units, moving both pointers forward. */
void x1_xglMemCopy2(void *destination, const void *source, int count) {
    xglMemCopyForward(destination, source, count, 2);
}

/* Copies count 2-byte units, moving both pointers backward. */
void x1_xglMemCopy2b(void *destination, const void *source, int count) {
    xglMemCopyBackward(destination, source, count, 2);
}

void x1_xglVectorDiv(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor) {
    destination->x = zgs_console_div(numerator->x, divisor->x);
    destination->y = zgs_console_div(numerator->y, divisor->y);
    destination->z = zgs_console_div(numerator->z, divisor->z);
    destination->w = zgs_console_div(numerator->w, divisor->w);
}

void x1_xglVectorDivXYZ(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor) {
    destination->x = zgs_console_div(numerator->x, divisor->x);
    destination->y = zgs_console_div(numerator->y, divisor->y);
    destination->z = zgs_console_div(numerator->z, divisor->z);
    destination->w = numerator->w;
}

void x1_xglVectorMulAdd(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *addend) {
    destination->x = left->x * right->x + addend->x;
    destination->y = left->y * right->y + addend->y;
    destination->z = left->z * right->z + addend->z;
    destination->w = left->w * right->w + addend->w;
}

void x1_xglVectorMulAddXYZ(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *addend) {
    destination->x = left->x * right->x + addend->x;
    destination->y = left->y * right->y + addend->y;
    destination->z = left->z * right->z + addend->z;
    destination->w = left->w;
}

void x1_xglVectorMulSub(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *subtrahend) {
    destination->x = left->x * right->x - subtrahend->x;
    destination->y = left->y * right->y - subtrahend->y;
    destination->z = left->z * right->z - subtrahend->z;
    destination->w = left->w * right->w - subtrahend->w;
}

void x1_xglVectorMulSubXYZ(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *subtrahend) {
    destination->x = left->x * right->x - subtrahend->x;
    destination->y = left->y * right->y - subtrahend->y;
    destination->z = left->z * right->z - subtrahend->z;
    destination->w = left->w;
}

void x1_xglVectorDivAdd(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor, const Vector4 *addend) {
    destination->x = zgs_console_div(numerator->x, divisor->x) + addend->x;
    destination->y = zgs_console_div(numerator->y, divisor->y) + addend->y;
    destination->z = zgs_console_div(numerator->z, divisor->z) + addend->z;
    destination->w = zgs_console_div(numerator->w, divisor->w) + addend->w;
}

void x1_xglVectorDivAddXYZ(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor,
                           const Vector4 *addend) {
    destination->x = zgs_console_div(numerator->x, divisor->x) + addend->x;
    destination->y = zgs_console_div(numerator->y, divisor->y) + addend->y;
    destination->z = zgs_console_div(numerator->z, divisor->z) + addend->z;
    destination->w = numerator->w;
}

void x1_xglVectorDivSub(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor,
                        const Vector4 *subtrahend) {
    destination->x = zgs_console_div(numerator->x, divisor->x) - subtrahend->x;
    destination->y = zgs_console_div(numerator->y, divisor->y) - subtrahend->y;
    destination->z = zgs_console_div(numerator->z, divisor->z) - subtrahend->z;
    destination->w = zgs_console_div(numerator->w, divisor->w) - subtrahend->w;
}

void x1_xglVectorDivSubXYZ(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor,
                           const Vector4 *subtrahend) {
    destination->x = zgs_console_div(numerator->x, divisor->x) - subtrahend->x;
    destination->y = zgs_console_div(numerator->y, divisor->y) - subtrahend->y;
    destination->z = zgs_console_div(numerator->z, divisor->z) - subtrahend->z;
    destination->w = numerator->w;
}

void x1_xglVectorScale(Vector4 *destination, const Vector4 *source, float scale) {
    destination->x = source->x * scale;
    destination->y = source->y * scale;
    destination->z = source->z * scale;
    destination->w = source->w * scale;
}

void x1_xglVectorScaleXYZ(Vector4 *destination, const Vector4 *source, float scale) {
    destination->x = source->x * scale;
    destination->y = source->y * scale;
    destination->z = source->z * scale;
    destination->w = source->w;
}

void x1_xglVectorScaleAdd(float scale, Vector4 *destination, const Vector4 *source, const Vector4 *other) {
    destination->x = source->x * scale + other->x;
    destination->y = source->y * scale + other->y;
    destination->z = source->z * scale + other->z;
    destination->w = source->w * scale + other->w;
}

void x1_xglVectorScaleAddXYZ(float scale, Vector4 *destination, const Vector4 *source, const Vector4 *other) {
    destination->x = source->x * scale + other->x;
    destination->y = source->y * scale + other->y;
    destination->z = source->z * scale + other->z;
    destination->w = source->w;
}

void x1_xglVectorScaleSub(float scale, Vector4 *destination, const Vector4 *source, const Vector4 *other) {
    destination->x = source->x * scale - other->x;
    destination->y = source->y * scale - other->y;
    destination->z = source->z * scale - other->z;
    destination->w = source->w * scale - other->w;
}

void x1_xglVectorScaleSubXYZ(float scale, Vector4 *destination, const Vector4 *source, const Vector4 *other) {
    destination->x = source->x * scale - other->x;
    destination->y = source->y * scale - other->y;
    destination->z = source->z * scale - other->z;
    destination->w = source->w;
}

void x1_xglVectorInter(float fraction, Vector4 *destination, const Vector4 *x1_start, const Vector4 *end) {
    destination->x = (end->x - x1_start->x) * fraction + x1_start->x;
    destination->y = (end->y - x1_start->y) * fraction + x1_start->y;
    destination->z = (end->z - x1_start->z) * fraction + x1_start->z;
    destination->w = (end->w - x1_start->w) * fraction + x1_start->w;
}

void x1_xglVectorInterXYZ(float fraction, Vector4 *destination, const Vector4 *x1_start, const Vector4 *end) {
    destination->x = (end->x - x1_start->x) * fraction + x1_start->x;
    destination->y = (end->y - x1_start->y) * fraction + x1_start->y;
    destination->z = (end->z - x1_start->z) * fraction + x1_start->z;
    destination->w = end->w;
}

/* Stores the x, y, z dot product in *result; each partial sum is stored as it is built. */
void x1_xglVectorInner(float *result, const Vector4 *left, const Vector4 *right) {
    float dot = left->x * right->x;
    *result = dot;
    dot += left->y * right->y;
    *result = dot;
    dot += left->z * right->z;
    *result = dot;
}

float x1_xglVectorInner4(const Vector4 *left, const Vector4 *right) {
    return left->x * right->x + left->y * right->y + left->z * right->z + left->w * right->w;
}

/* Cross product of the xyz parts of left and right; w is copied from left. */
void x1_xglVectorOuter(Vector4 *destination, const Vector4 *left, const Vector4 *right) {
    destination->x = left->y * right->z - left->z * right->y;
    destination->y = left->z * right->x - left->x * right->z;
    destination->z = left->x * right->y - left->y * right->x;
    destination->w = left->w;
}

/* Stores the length of the xyz part of vector in *destination. */
void x1_xglVectorLength(float *destination, const Vector4 *vector) {
    /* x^2 + y^2 + z^2, summed in that order, and its square root moved by a sum with zero. */
    *destination = 0.0f + zgs_vec_length_xyz(*vector);
}

/* Returns the distance between the xyz parts of point1 and point2. */
float x1_xglPointLength(const Vector4 *point1, const Vector4 *point2) {
    return 0.0f + zgs_vec_length_xyz(zgs_vec_sub_xyz(*point1, *point2));
}

/* Returns the distance between point1 and point2 projected onto the XZ plane. */
float x1_xglPointLengthXZ(const Vector4 *point1, const Vector4 *point2) {
    /* As xglPointLength, without the square of y in the sum. */
    Vector4 difference = zgs_vec_sub_xyz(*point1, *point2);
    float x = difference.x * difference.x;
    float z = difference.z * difference.z;

    return 0.0f + zgs_vec_root(x + z);
}

/* Normalizes the xyz part of source into destination; w is copied unchanged. */
void x1_xglVectorNormal(Vector4 *destination, const Vector4 *source) {
    /* The reciprocal of a zero length is the largest finite value, so a zero vector stays
     * a zero vector. */
    *destination = zgs_vec_normalize_xyz(*source);
}

/* Clamps each component of source to [minimum, maximum] into destination. */
void x1_xglVectorClamp(Vector4 *destination, const Vector4 *source, float minimum, float maximum) {
    destination->x = source->x < minimum ? minimum : maximum < source->x ? maximum : source->x;
    destination->y = source->y < minimum ? minimum : maximum < source->y ? maximum : source->y;
    destination->z = source->z < minimum ? minimum : maximum < source->z ? maximum : source->z;
    destination->w = source->w < minimum ? minimum : maximum < source->w ? maximum : source->w;
}

/* Like xglVectorClamp, but copies the w component of source unchanged. */
void x1_xglVectorClampXYZ(Vector4 *destination, const Vector4 *source, float minimum, float maximum) {
    destination->x = source->x < minimum ? minimum : maximum < source->x ? maximum : source->x;
    destination->y = source->y < minimum ? minimum : maximum < source->y ? maximum : source->y;
    destination->z = source->z < minimum ? minimum : maximum < source->z ? maximum : source->z;
    destination->w = source->w;
}

/*
 * Stores the plane through p0, p1 and p2: xyz is the unit normal of the
 * triangle and w is minus the dot product of that normal with p0.
 */
void x1_xglPlaneParameter(Vector4 *destination, const Vector4 *p0, const Vector4 *p1, const Vector4 *p2) {
    Vector4 edge0;
    Vector4 edge1;

    edge0 = zgs_vec_sub_xyz(*p1, *p0);
    edge1 = zgs_vec_sub_xyz(*p2, *p1);

    x1_xglVectorOuter(destination, &edge0, &edge1);
    x1_xglVectorNormal(destination, destination);
    x1_xglVectorInner(&destination->w, destination, p0);
    destination->w = -destination->w;
}

/* Transforms vector by matrix into destination, all four components: row 0 times x plus
 * row 1 times y plus row 2 times z plus row 3 times w, accumulated in that order. */
void x1_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, const Vector4 *vector) {
    *destination = zgs_vec_apply(matrix, *vector);
}

/*
 * Transforms point into screen space through camera cameraId, after the
 * optional matrix (0 for none). Returns the w component of the result.
 */
float x1_xglRotTransPers(Vector4 *out, Matrix4 matrix, Vector4 *point, int cameraId) {
    StudioCamera *camera;

    x1_xglMatrixStackPush();
    camera = x1_xglStudioGetCamera2(cameraId);
    x1_xglMatrixStackLoad(camera->viewMatrix);
    if (matrix != 0) {
        x1_xglMatrixStackMul(matrix);
    }
    x1_xglMatrixStackRTPS(out, point, &camera->screenScale, &camera->screenOffset);
    x1_xglMatrixStackPop(1);
    return out->w;
}

/* Transforms count points into screen space, as xglRotTransPers does, into destination. */
void x1_xglRotTransPersN(Vector4 *destination, Matrix4 matrix, const Vector4 *points, int count, int cameraId) {
    StudioCamera *camera;

    x1_xglMatrixStackPush();
    camera = x1_xglStudioGetCamera2(cameraId);
    x1_xglMatrixStackLoad(camera->viewMatrix);
    if (matrix != 0) {
        x1_xglMatrixStackMul(matrix);
    }
    while (count > 0) {
        x1_xglMatrixStackRTPS(destination, points, &camera->screenScale, &camera->screenOffset);
        ++destination;
        ++points;
        --count;
    }
    x1_xglMatrixStackPop(1);
}

void x1_xglMatrixUnit(float matrix[4][4]) {
    /* Original local unit matrix: four quadword loads consume all 64 bytes. */
    static Matrix4 unit = {
        {1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};

    QuadwordCopyMatrix(matrix, unit);
}

void x1_xglMatrixUnit4s(Matrix4 destination) {
    /* Original local unit matrix: four quadword loads consume all 64 bytes. */
    static Matrix4 unit = {
        {1.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};

    QuadwordCopyMatrix(destination, unit);
}

/* Writes the product left * right into destination: row i of the result is left applied to
 * row i of right. Both operands are read before destination is written. */
void x1_xglMatrixMul(Matrix *destination, Matrix *left, Matrix *right) {
    zgs_vec_mul_matrix(destination->rows, left->rows, right->rows);
}

/* Writes the transpose of source into destination. */
void x1_xglMatrixReverse(Matrix4 destination, Matrix4 source) {
    Matrix4 transposed;
    int row;
    int column;

    for (row = 0; row < 4; ++row) {
        for (column = 0; column < 4; ++column) {
            transposed[row][column] = source[column][row];
        }
    }
    /* The original SDK copy reuses scratch $2 for all four rows. */
    QuadwordCopyMatrix(destination, &transposed);
}

/*
 * Writes the inverse of source into destination. The 3x3 part is inverted
 * from its cofactors, and row 3 (the translation) is transformed to match.
 */
void x1_xglMatrixInverse(Matrix4 destination, Matrix4 source) {
    Matrix4 inverseMatrix;
    float cofactor00 = source[1][1] * source[2][2] - source[1][2] * source[2][1];
    float cofactor10 = source[1][2] * source[2][0] - source[1][0] * source[2][2];
    float cofactor20 = source[1][0] * source[2][1] - source[1][1] * source[2][0];
    float cofactor01 = source[2][1] * source[0][2] - source[2][2] * source[0][1];
    float cofactor11 = source[2][2] * source[0][0] - source[2][0] * source[0][2];
    float cofactor21 = source[2][0] * source[0][1] - source[2][1] * source[0][0];
    float cofactor02 = source[0][1] * source[1][2] - source[0][2] * source[1][1];
    float cofactor12 = source[0][2] * source[1][0] - source[0][0] * source[1][2];
    float cofactor22 = source[0][0] * source[1][1] - source[0][1] * source[1][0];
    float inverse = source[0][0] * cofactor00 + source[0][1] * cofactor10;

    float x = source[3][0];
    float y = source[3][1];
    float z = source[3][2];
    float translation0 = cofactor00 * x + cofactor10 * y + cofactor20 * z;
    float translation1 = cofactor01 * x + cofactor11 * y + cofactor21 * z;
    float translation2 = cofactor02 * x + cofactor12 * y + cofactor22 * z;

    /* Completes the determinant and takes its reciprocal. The quotient and the products follow
     * the console's float unit: a singular matrix (a model scaled to 0) has the determinant 0,
     * whose reciprocal is the largest float, and its zero cofactors keep the inverse zero there,
     * where IEEE gives infinity times 0, a NaN matrix. */
    inverse += source[0][2] * cofactor20;
    inverse = zgs_console_div(1.0f, inverse);
    destination[0][3] = 0.0f;
    destination[1][3] = 0.0f;
    destination[2][3] = 0.0f;
    inverseMatrix[0][0] = zgs_console_mul(cofactor00, inverse);
    inverseMatrix[0][1] = zgs_console_mul(cofactor01, inverse);
    inverseMatrix[0][2] = zgs_console_mul(cofactor02, inverse);
    inverseMatrix[1][0] = zgs_console_mul(cofactor10, inverse);
    inverseMatrix[1][1] = zgs_console_mul(cofactor11, inverse);
    inverseMatrix[1][2] = zgs_console_mul(cofactor12, inverse);
    inverseMatrix[2][0] = zgs_console_mul(cofactor20, inverse);
    inverseMatrix[2][1] = zgs_console_mul(cofactor21, inverse);
    inverseMatrix[2][2] = zgs_console_mul(cofactor22, inverse);
    inverse = -inverse;
    inverseMatrix[3][0] = zgs_console_mul(translation0, inverse);
    inverseMatrix[3][1] = zgs_console_mul(translation1, inverse);
    inverseMatrix[3][2] = zgs_console_mul(translation2, inverse);
    destination[3][3] = 1.0f;

    /* Copies the 3x3 part of the inverse into destination. */
    destination[0][0] = inverseMatrix[0][0];
    destination[0][1] = inverseMatrix[0][1];
    destination[0][2] = inverseMatrix[0][2];
    destination[1][0] = inverseMatrix[1][0];
    destination[1][1] = inverseMatrix[1][1];
    destination[1][2] = inverseMatrix[1][2];
    destination[2][0] = inverseMatrix[2][0];
    destination[2][1] = inverseMatrix[2][1];
    destination[2][2] = inverseMatrix[2][2];
    destination[3][0] = inverseMatrix[3][0];
    destination[3][1] = inverseMatrix[3][1];
    destination[3][2] = inverseMatrix[3][2];
}

/* Writes source into destination with row i multiplied by scale[i]. */
void x1_xglMatrixScale(Matrix4 destination, Matrix4 source, const float scale[4]) {
    int column;

    for (column = 0; column < 4; ++column) {
        destination[0][column] = source[0][column] * scale[0];
        destination[1][column] = source[1][column] * scale[1];
        destination[2][column] = source[2][column] * scale[2];
        destination[3][column] = source[3][column] * scale[3];
    }
}

/* Writes source into destination with row 3 replaced by source moved by translation. */
void x1_xglMatrixTrans(Matrix4 destination, const Matrix4 source, const float translation[4]) {
    int column;

    for (column = 0; column < 4; ++column) {
        destination[0][column] = source[0][column];
        destination[1][column] = source[1][column];
        destination[2][column] = source[2][column];
        destination[3][column] = source[0][column] * translation[0] + source[1][column] * translation[1] +
                                 source[2][column] * translation[2] + source[3][column] * translation[3];
    }
}

void x1_xglMatrixRotV(Matrix *destination, Matrix *source, Vector4 *axis, float angle) {
    Vector4 oneMinusCosAxis;
    Vector4 sinAxis;
    Matrix rotation;
    float cosineForScale;
    float sine;
    float cosineForRow0;
    float cosineForRow1;
    float cosineForRow2;
    float ax;
    float ay;
    float az;
    float oneMinusCosX;
    float oneMinusCosY;
    float oneMinusCosZ;
    float sinX;
    float sinY;
    float sinZ;

    /* Scaled axis terms: (1 - cos) * axis and sin * axis. */
    cosineForScale = zgs_vec_cos(angle);
    x1_xglVectorScaleXYZ(&oneMinusCosAxis, axis, 1.0f - cosineForScale);

    sine = zgs_vec_sin(angle);
    x1_xglVectorScaleXYZ(&sinAxis, axis, sine);

    cosineForRow0 = zgs_vec_cos(angle);
    ax = axis->x;
    oneMinusCosX = oneMinusCosAxis.x;
    oneMinusCosY = oneMinusCosAxis.y;
    oneMinusCosZ = oneMinusCosAxis.z;
    ay = axis->y;
    sinY = sinAxis.y;
    sinZ = sinAxis.z;
    /* The rotation matrix, column by column: elements 0-3 are its first column. */
    rotation.elements[0] = oneMinusCosX * ax + cosineForRow0;
    rotation.elements[1] = oneMinusCosY * ax + sinZ;
    rotation.elements[2] = oneMinusCosZ * ax - sinY;
    rotation.elements[3] = 0.0f;
    rotation.elements[4] = oneMinusCosX * ay - sinZ;

    cosineForRow1 = zgs_vec_cos(angle);
    sinX = sinAxis.x;
    az = axis->z;
    rotation.elements[5] = oneMinusCosY * ay + cosineForRow1;
    rotation.elements[6] = oneMinusCosZ * ay + sinX;
    rotation.elements[7] = 0.0f;
    rotation.elements[8] = oneMinusCosX * az + sinY;
    rotation.elements[9] = oneMinusCosY * az - sinX;

    cosineForRow2 = zgs_vec_cos(angle);
    rotation.elements[10] = oneMinusCosZ * az + cosineForRow2;
    rotation.elements[11] = 0.0f;
    rotation.elements[12] = 0.0f;
    rotation.elements[13] = 0.0f;
    rotation.elements[14] = 0.0f;
    rotation.elements[15] = 1.0f;

    x1_xglMatrixMul(destination, source, &rotation);
}

/*
 * The rotations about one axis: two rows are copied and the two others are mixed by the
 * cosine c and the sine s of the angle. Both mixed rows are read before any row is written.
 */

/* Writes source rotated by angle about the X axis into destination: row 1 = row 1 * c +
 * row 2 * s, row 2 = row 2 * c - row 1 * s. */
void x1_xglMatrixRotX(Matrix4 destination, const Matrix4 source, float angle) {
    float sine = zgs_vec_sin(angle);
    float cosine = zgs_vec_cos(angle);
    Vector4 row1 = zgs_vec_row(source, 1);
    Vector4 row2 = zgs_vec_row(source, 2);

    zgs_vec_set_row(destination, 0, zgs_vec_row(source, 0));
    zgs_vec_set_row(destination, 3, zgs_vec_row(source, 3));
    zgs_vec_set_row(destination, 1, zgs_vec_add(zgs_vec_scale(row1, cosine), zgs_vec_scale(row2, sine)));
    zgs_vec_set_row(destination, 2, zgs_vec_sub(zgs_vec_scale(row2, cosine), zgs_vec_scale(row1, sine)));
}

/* Writes source rotated by angle about the Y axis into destination: row 0 = row 0 * c -
 * row 2 * s, row 2 = row 2 * c + row 0 * s. */
void x1_xglMatrixRotY(Matrix4 destination, const Matrix4 source, float angle) {
    float sine = zgs_vec_sin(angle);
    float cosine = zgs_vec_cos(angle);
    Vector4 row0 = zgs_vec_row(source, 0);
    Vector4 row2 = zgs_vec_row(source, 2);

    zgs_vec_set_row(destination, 1, zgs_vec_row(source, 1));
    zgs_vec_set_row(destination, 3, zgs_vec_row(source, 3));
    zgs_vec_set_row(destination, 0, zgs_vec_sub(zgs_vec_scale(row0, cosine), zgs_vec_scale(row2, sine)));
    zgs_vec_set_row(destination, 2, zgs_vec_add(zgs_vec_scale(row2, cosine), zgs_vec_scale(row0, sine)));
}

/* Writes source rotated by angle about the Z axis into destination: row 0 = row 0 * c +
 * row 1 * s, row 1 = row 1 * c - row 0 * s. */
void x1_xglMatrixRotZ(Matrix4 destination, const Matrix4 source, float angle) {
    float sine = zgs_vec_sin(angle);
    float cosine = zgs_vec_cos(angle);
    Vector4 row0 = zgs_vec_row(source, 0);
    Vector4 row1 = zgs_vec_row(source, 1);

    zgs_vec_set_row(destination, 2, zgs_vec_row(source, 2));
    zgs_vec_set_row(destination, 3, zgs_vec_row(source, 3));
    zgs_vec_set_row(destination, 0, zgs_vec_add(zgs_vec_scale(row0, cosine), zgs_vec_scale(row1, sine)));
    zgs_vec_set_row(destination, 1, zgs_vec_sub(zgs_vec_scale(row1, cosine), zgs_vec_scale(row0, sine)));
}

/* Writes source multiplied by the perspective projection of the given frustum into destination. */
void x1_xglMatrixFrustum(Matrix *destination, Matrix *source, float left, float right, float bottom, float top,
                         float nearPlane, float farPlane) {
    Matrix projection;

    projection.elements[0] = zgs_console_div(2.0f * nearPlane, right - left);
    projection.elements[1] = 0.0f;
    projection.elements[2] = 0.0f;
    projection.elements[3] = 0.0f;
    projection.elements[4] = 0.0f;
    projection.elements[5] = zgs_console_div(2.0f * nearPlane, top - bottom);
    projection.elements[6] = 0.0f;
    projection.elements[7] = 0.0f;
    projection.elements[8] = zgs_console_div(right + left, right - left);
    projection.elements[9] = zgs_console_div(top + bottom, top - bottom);
    projection.elements[10] = zgs_console_div(-(farPlane + nearPlane), farPlane - nearPlane);
    projection.elements[11] = -1.0f;
    projection.elements[12] = 0.0f;
    projection.elements[13] = 0.0f;
    projection.elements[14] = zgs_console_div(-(2.0f * farPlane * nearPlane), farPlane - nearPlane);
    projection.elements[15] = 0.0f;
    x1_xglMatrixMul(destination, source, &projection);
}

/*
 * The matrix stack. The original kept the current matrix in four registers of the vector
 * coprocessor and the stack in its data memory, a ring of 32 matrices: a push past the last
 * entry overwrites the first. The routines that change the current matrix are those of
 * zgs_vec.c.
 */
XglMatrixStack x1_xglMatrixStack;

void x1_xglMatrixStackUnit(void) {
    zgs_vec_matrix_identity(x1_xglMatrixStack.current);
}

/* Multiplies the current matrix by matrix: row i becomes the current matrix applied to row
 * i of matrix. */
void x1_xglMatrixStackMul(Matrix4 matrix) {
    zgs_vec_matrix_compose(x1_xglMatrixStack.current, matrix);
}

void x1_xglMatrixStackReverse(void) {
    zgs_vec_matrix_transpose(x1_xglMatrixStack.current);
}

void x1_xglMatrixStackInverse(void) {
    zgs_vec_matrix_invert(x1_xglMatrixStack.current);
}

void x1_xglMatrixStackScale(const float scale[4]) {
    zgs_vec_matrix_scale(x1_xglMatrixStack.current, zgs_vec_load(scale));
}

void x1_xglMatrixStackTrans(const float translation[4]) {
    zgs_vec_matrix_translate(x1_xglMatrixStack.current, zgs_vec_load(translation));
}

/* Rotates the current matrix by angle about axis, a unit vector. */
void x1_xglMatrixStackRotV(const float axis[4], float angle) {
    zgs_vec_matrix_rotate_axis(x1_xglMatrixStack.current, zgs_vec_load(axis), angle);
}

void x1_xglMatrixStackRotX(float angle) {
    zgs_vec_matrix_rotate_x(x1_xglMatrixStack.current, angle);
}

void x1_xglMatrixStackRotY(float angle) {
    zgs_vec_matrix_rotate_y(x1_xglMatrixStack.current, angle);
}

void x1_xglMatrixStackRotZ(float angle) {
    zgs_vec_matrix_rotate_z(x1_xglMatrixStack.current, angle);
}

void x1_xglMatrixStackFrustum(float left, float right, float bottom, float top, float nearPlane, float farPlane) {
    zgs_vec_matrix_frustum(x1_xglMatrixStack.current, zgs_vec_make(left, bottom, nearPlane, 0.0f),
                          zgs_vec_make(right, top, farPlane, 0.0f));
}

/* Stores the current matrix into matrix. */
void x1_xglMatrixStackSave(float matrix[4][4]) {
    zgs_vec_copy_matrix(matrix, x1_xglMatrixStack.current);
}

/* Makes matrix the current matrix. */
void x1_xglMatrixStackLoad(float matrix[4][4]) {
    zgs_vec_copy_matrix(x1_xglMatrixStack.current, matrix);
}

/* Pushes the current matrix and makes the identity current. */
void x1_xglMatrixStackPushUnit(void) {
    x1_xglMatrixStackPush();
    zgs_vec_matrix_identity(x1_xglMatrixStack.current);
}

/* Pushes the current matrix, which stays current. */
void x1_xglMatrixStackPush(void) {
    XglMatrixStack *stack = &x1_xglMatrixStack;

    zgs_vec_copy_matrix(stack->entries[stack->top], stack->current);
    stack->top = (stack->top + 1) % XGL_MATRIX_STACK_DEPTH;
}

/* Drops count entries and makes the entry that is then on top current. The count is taken
 * modulo the depth of the ring, as the original's 16-bit stack pointer did. */
void x1_xglMatrixStackPop(int count) {
    XglMatrixStack *stack = &x1_xglMatrixStack;

    stack->top = (stack->top - (unsigned int)count) % XGL_MATRIX_STACK_DEPTH;
    zgs_vec_copy_matrix(stack->current, stack->entries[stack->top]);
}

/* Transforms vector by the current matrix into out, all four components. */
void x1_xglMatrixStackMulVector(Vector4 *out, const Vector4 *vector) {
    *out = zgs_vec_apply(x1_xglMatrixStack.current, *vector);
}

/* The screen point of point through the current matrix with scale and offset: x and y as
 * integers with 4 fraction bits, z as an integer, and w = 1 / the w of the transformed point
 * as a float. */
void x1_xglMatrixStackRTPS(Vector4 *out, const Vector4 *point, const Vector4 *scale, const Vector4 *offset) {
    ZgsVecScreenPoint screen = zgs_vec_matrix_project(x1_xglMatrixStack.current, *point, *scale, *offset);

    __builtin_memcpy(out, &screen, sizeof(screen));
}

/* Converts the rotation part of matrix into quaternion (x, y, z, w). */
void x1_xglMatrix2Quaternion(float quaternion[4], const Matrix *matrix) {
    float diagonalX = matrix->elements[0];
    float diagonalY = matrix->elements[5];
    float diagonalZ = matrix->elements[10];
    float root;
    float scale;
    int largestAxis;
    int nextAxis;
    int lastAxis;
    int nextAxes[3];
    float *largestComponent;
    float *nextComponent;
    float *lastComponent;
    scale = (diagonalX + diagonalY) + diagonalZ;
    if (scale > 0.0f) {
        scale = zgs_console_sqrt(scale + 1.0f);
        root = 0.5f * scale;
        quaternion[3] = root;
        scale = zgs_console_div(0.5f, root + root);
        quaternion[0] = (matrix->elements[6] - matrix->elements[9]) * scale;
        quaternion[1] = (matrix->elements[8] - matrix->elements[2]) * scale;
        quaternion[2] = (matrix->elements[1] - matrix->elements[4]) * scale;
    } else {
        __builtin_memcpy(nextAxes, x1_nextAxisTable, sizeof(nextAxes));
        largestAxis = 0;
        if (diagonalX < diagonalY)
            largestAxis = 1;
        if (matrix->elements[5 * largestAxis] < diagonalZ)
            largestAxis = 2;
        nextAxis = nextAxes[largestAxis];
        lastAxis = nextAxes[nextAxis];
        largestComponent = &quaternion[largestAxis];
        root = 0.5f * zgs_console_sqrt(matrix->elements[5 * largestAxis] -
                                       (matrix->elements[5 * nextAxis] + matrix->elements[5 * lastAxis]) + 1.0f);
        *largestComponent = root;
        nextComponent = &quaternion[nextAxis];
        lastComponent = &quaternion[lastAxis];
        scale = zgs_console_div(0.5f, root + root);
        quaternion[3] = (matrix->elements[4 * nextAxis + lastAxis] - matrix->elements[4 * lastAxis + nextAxis]) * scale;
        *nextComponent =
            (matrix->elements[4 * largestAxis + nextAxis] + matrix->elements[4 * nextAxis + largestAxis]) * scale;
        *lastComponent =
            (matrix->elements[4 * largestAxis + lastAxis] + matrix->elements[4 * lastAxis + largestAxis]) * scale;
    }
}

/* Writes the rotation of the quaternion (x, y, z, w) into rows 0 to 2 of destination, and
 * (0, 0, 0, 1) into row 3. The products are taken with the doubled lanes 2x, 2y and 2z. */
void x1_xglQuaternion2Matrix(Matrix4 destination, const Vector4 *quaternion) {
    Vector4 q = *quaternion;
    Vector4 twice = zgs_vec_add(q, q);
    Vector4 by_x = zgs_vec_scale(q, twice.x);
    Vector4 by_y = zgs_vec_scale(q, twice.y);
    Vector4 by_z = zgs_vec_scale(q, twice.z);
    float xx_yy = by_x.x + by_y.y;
    float yy_zz = by_y.y + by_z.z;
    float zz_xx = by_z.z + by_x.x;
    Matrix4 rotation;

    rotation[0][0] = 1.0f - yy_zz;
    rotation[0][1] = by_x.y + by_z.w;
    rotation[0][2] = by_x.z - by_y.w;
    rotation[0][3] = 0.0f;
    rotation[1][0] = by_y.x - by_z.w;
    rotation[1][1] = 1.0f - zz_xx;
    rotation[1][2] = by_y.z + by_x.w;
    rotation[1][3] = 0.0f;
    rotation[2][0] = by_z.x + by_y.w;
    rotation[2][1] = by_z.y - by_x.w;
    rotation[2][2] = 1.0f - xx_yy;
    rotation[2][3] = 0.0f;
    zgs_vec_set_row(destination, 3, zgs_vec_origin());
    zgs_vec_set_row(destination, 0, zgs_vec_row(rotation, 0));
    zgs_vec_set_row(destination, 1, zgs_vec_row(rotation, 1));
    zgs_vec_set_row(destination, 2, zgs_vec_row(rotation, 2));
}

/* The sum of the four lanes of v as ((x + y) + z) + w, the last three moved by a sum with
 * zero first. */
static float xglSumLanes(Vector4 v) {
    return v.x + (0.0f + v.y) + (0.0f + v.z) + (0.0f + v.w);
}

/*
 * Blends the quaternions left and right by their weights into destination and
 * normalizes the result. right is negated first when the dot product of the
 * two is not positive, so the blend takes the shorter arc.
 */
void x1_xglQuaternionInterpolateLinear(Vector4 *destination, const Vector4 *left, const Vector4 *right,
                                       float left_weight, float right_weight) {
    Vector4 first = *left;
    Vector4 second = *right;
    float dot = xglSumLanes(zgs_vec_mul(first, second));
    Vector4 blend;

    if (!(0.0f < dot))
        second = zgs_vec_scale(second, 0.0f - 1.0f);
    /* left * left_weight + right * right_weight, then divided by its length. */
    blend = zgs_vec_add(zgs_vec_scale(first, left_weight), zgs_vec_scale(second, right_weight));
    *destination = zgs_vec_scale(blend, zgs_vec_quotient_root(1.0f, xglSumLanes(zgs_vec_mul(blend, blend))));
}

/* Seeds the VU0 random generator and resets the integer seed. */
void x1_xglGeometryInit(void) {
    float random_seed = 0.1f;

    x1_xglFSrand(random_seed);
    x1_xglRandSeedInit();
    /* The original then sent a packet to the vector unit that loaded the resident
     * microprogram into its instruction memory. The routines of that program are functions
     * of zgs_vec.c here, so there is nothing to load. */
}

/* Converts value to an int with the FPU's float-to-word conversion: toward zero, and a value
 * out of range gives the nearest end of the range. */
int x1_F2I(float value) {
    return zrt_float_to_int(value);
}

float x1_I2F(int value) {
    return (float)value;
}

/* Returns the sine of angle, by the polynomial of the coprocessor's resident program. */
float x1_xglSin(float angle) {
    return zgs_vec_sin(angle);
}

/* Returns the cosine of angle, by the polynomial of the coprocessor's resident program. */
float x1_xglCos(float angle) {
    return zgs_vec_cos(angle);
}

/* Defined here, not with the data above: moving it before the functions that use it changes the original code or data
 * order. */
/* Defined after its consumer to retain the original runtime table copy. */
const int x1_nextAxisTable[3] = {1, 2, 0};
