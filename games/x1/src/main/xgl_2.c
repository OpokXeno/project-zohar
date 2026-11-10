#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "xgl_2.h"
#include "main/xgl_dma.h"
#include "main/xgl_studio.h"
#include "quadword.h"
#include "vu0_macro.h"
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
        y = x / y;
        reciprocal = 1;
    } else {
        y = y / x;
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
    destination->x = numerator->x / divisor->x;
    destination->y = numerator->y / divisor->y;
    destination->z = numerator->z / divisor->z;
    destination->w = numerator->w / divisor->w;
}

void x1_xglVectorDivXYZ(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor) {
    destination->x = numerator->x / divisor->x;
    destination->y = numerator->y / divisor->y;
    destination->z = numerator->z / divisor->z;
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
    destination->x = numerator->x / divisor->x + addend->x;
    destination->y = numerator->y / divisor->y + addend->y;
    destination->z = numerator->z / divisor->z + addend->z;
    destination->w = numerator->w / divisor->w + addend->w;
}

void x1_xglVectorDivAddXYZ(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor,
                           const Vector4 *addend) {
    destination->x = numerator->x / divisor->x + addend->x;
    destination->y = numerator->y / divisor->y + addend->y;
    destination->z = numerator->z / divisor->z + addend->z;
    destination->w = numerator->w;
}

void x1_xglVectorDivSub(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor,
                        const Vector4 *subtrahend) {
    destination->x = numerator->x / divisor->x - subtrahend->x;
    destination->y = numerator->y / divisor->y - subtrahend->y;
    destination->z = numerator->z / divisor->z - subtrahend->z;
    destination->w = numerator->w / divisor->w - subtrahend->w;
}

void x1_xglVectorDivSubXYZ(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor,
                           const Vector4 *subtrahend) {
    destination->x = numerator->x / divisor->x - subtrahend->x;
    destination->y = numerator->y / divisor->y - subtrahend->y;
    destination->z = numerator->z / divisor->z - subtrahend->z;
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
    uint32_t bits;

    /* vf3.x = x^2 + y^2 + z^2, summed in that order. vf4.x = its square root. */
    x1_vu0_lqc2(3, vector);
    x1_vu0_vmul(X1_VU0_XYZ, 3, 3, 3);
    x1_vu0_vadd_bc(X1_VU0_X, 3, 3, 3, X1_LANE_Y);
    x1_vu0_vadd_bc(X1_VU0_X, 3, 3, 3, X1_LANE_Z);
    x1_vu0_vsqrt(3, X1_LANE_X);
    x1_vu0_vaddq(X1_VU0_X, 4, 0);
    bits = x1_vu0_qmfc2_word(4);
    __builtin_memcpy(destination, &bits, 4);
}

/* Returns the distance between the xyz parts of point1 and point2. */
float x1_xglPointLength(const Vector4 *point1, const Vector4 *point2) {
    /* vf2 = point1 - point2, vf3.x = the sum of its squares, vf4.x = the square root. */
    x1_vu0_lqc2(2, point1);
    x1_vu0_lqc2(3, point2);
    x1_vu0_vsub(X1_VU0_XYZ, 2, 2, 3);
    x1_vu0_vmul(X1_VU0_XYZ, 3, 2, 2);
    x1_vu0_vadd_bc(X1_VU0_X, 3, 3, 3, X1_LANE_Y);
    x1_vu0_vadd_bc(X1_VU0_X, 3, 3, 3, X1_LANE_Z);
    x1_vu0_vsqrt(3, X1_LANE_X);
    x1_vu0_vaddq(X1_VU0_X, 4, 0);
    return x1_bits_float(x1_vu0_qmfc2_word(4));
}

/* Returns the distance between point1 and point2 projected onto the XZ plane. */
float x1_xglPointLengthXZ(const Vector4 *point1, const Vector4 *point2) {
    /* As xglPointLength, without the square of y in the sum. */
    x1_vu0_lqc2(2, point1);
    x1_vu0_lqc2(3, point2);
    x1_vu0_vsub(X1_VU0_XYZ, 2, 2, 3);
    x1_vu0_vmul(X1_VU0_XYZ, 3, 2, 2);
    x1_vu0_vadd_bc(X1_VU0_X, 3, 3, 3, X1_LANE_Z);
    x1_vu0_vsqrt(3, X1_LANE_X);
    x1_vu0_vaddq(X1_VU0_X, 4, 0);
    return x1_bits_float(x1_vu0_qmfc2_word(4));
}

/* Normalizes the xyz part of source into destination; w is copied unchanged. */
void x1_xglVectorNormal(Vector4 *destination, const Vector4 *source) {
    /* Q = 1 / the length, and the vector unit gives the largest finite value for a length of
     * zero. A zero vector therefore stays a zero vector. */
    x1_vu0_lqc2(2, source);
    x1_vu0_vmul(X1_VU0_XYZ, 3, 2, 2);
    x1_vu0_vadd_bc(X1_VU0_X, 3, 3, 3, X1_LANE_Y);
    x1_vu0_vadd_bc(X1_VU0_X, 3, 3, 3, X1_LANE_Z);
    x1_vu0_vrsqrt(0, X1_LANE_W, 3, X1_LANE_X);
    x1_vu0_vmulq(X1_VU0_XYZ, 2, 2);
    x1_vu0_sqc2(2, destination);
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

    Vu0SubVectorXYZ(&edge0, p1, p0);

    Vu0SubVectorXYZ(&edge1, p2, p1);

    x1_xglVectorOuter(destination, &edge0, &edge1);
    x1_xglVectorNormal(destination, destination);
    x1_xglVectorInner(&destination->w, destination, p0);
    destination->w = -destination->w;
}

/* Transforms vector by matrix into destination, all four components. */
void x1_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, const Vector4 *vector) {
    /* The rows of the matrix in vf27..vf30: row 0 times x plus row 1 times y plus row 2 times
     * z plus row 3 times w, accumulated in that order. */
    x1_vu0_lqc2(1, vector);
    x1_vu0_load_matrix_27_30(matrix);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 27, 1, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 28, 1, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 29, 1, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 31, 30, 1, X1_LANE_W);
    x1_vu0_sqc2(31, destination);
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

/* Writes the product left * right into destination. */
void x1_xglMatrixMul(Matrix *destination, Matrix *left, Matrix *right) {
    /* The rows of right in vf2..vf5 and the rows of left in vf27..vf30. Row i of the result
     * is left applied to row i of right. The last row is built in vf30, which the sum reads
     * as its last operand. */
    x1_vu0_lqc2(2, right);
    x1_vu0_lqc2(3, x1_offset_const(right, 16));
    x1_vu0_lqc2(4, x1_offset_const(right, 32));
    x1_vu0_lqc2(5, x1_offset_const(right, 48));
    x1_vu0_load_matrix_27_30(left);
    for (int row = 2; row <= 5; row++) {
        x1_vu0_vmula_bc(X1_VU0_XYZW, 27, row, X1_LANE_X);
        x1_vu0_vmadda_bc(X1_VU0_XYZW, 28, row, X1_LANE_Y);
        x1_vu0_vmadda_bc(X1_VU0_XYZW, 29, row, X1_LANE_Z);
        x1_vu0_vmadd_bc(X1_VU0_XYZW, row == 5 ? 30 : row, 30, row, X1_LANE_W);
    }
    x1_vu0_sqc2(2, destination);
    x1_vu0_sqc2(3, x1_offset(destination, 16));
    x1_vu0_sqc2(4, x1_offset(destination, 32));
    x1_vu0_sqc2(30, x1_offset(destination, 48));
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

    /* Completes the determinant and takes its reciprocal. */
    inverse += source[0][2] * cofactor20;
    inverse = 1.0f / inverse;
    destination[0][3] = 0.0f;
    destination[1][3] = 0.0f;
    destination[2][3] = 0.0f;
    inverseMatrix[0][0] = cofactor00 * inverse;
    inverseMatrix[0][1] = cofactor01 * inverse;
    inverseMatrix[0][2] = cofactor02 * inverse;
    inverseMatrix[1][0] = cofactor10 * inverse;
    inverseMatrix[1][1] = cofactor11 * inverse;
    inverseMatrix[1][2] = cofactor12 * inverse;
    inverseMatrix[2][0] = cofactor20 * inverse;
    inverseMatrix[2][1] = cofactor21 * inverse;
    inverseMatrix[2][2] = cofactor22 * inverse;
    inverse = -inverse;
    inverseMatrix[3][0] = translation0 * inverse;
    inverseMatrix[3][1] = translation1 * inverse;
    inverseMatrix[3][2] = translation2 * inverse;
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
    Vu0CallMicroResult(cosineForScale, X1_VU0_MICRO_COS / 8, angle);
    x1_xglVectorScaleXYZ(&oneMinusCosAxis, axis, 1.0f - cosineForScale);

    Vu0CallMicroResult(sine, X1_VU0_MICRO_SIN / 8, angle);
    x1_xglVectorScaleXYZ(&sinAxis, axis, sine);

    Vu0CallMicroResult(cosineForRow0, X1_VU0_MICRO_COS / 8, angle);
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

    Vu0CallMicroResult(cosineForRow1, X1_VU0_MICRO_COS / 8, angle);
    sinX = sinAxis.x;
    az = axis->z;
    rotation.elements[5] = oneMinusCosY * ay + cosineForRow1;
    rotation.elements[6] = oneMinusCosZ * ay + sinX;
    rotation.elements[7] = 0.0f;
    rotation.elements[8] = oneMinusCosX * az + sinY;
    rotation.elements[9] = oneMinusCosY * az - sinX;

    Vu0CallMicroResult(cosineForRow2, X1_VU0_MICRO_COS / 8, angle);
    rotation.elements[10] = oneMinusCosZ * az + cosineForRow2;
    rotation.elements[11] = 0.0f;
    rotation.elements[12] = 0.0f;
    rotation.elements[13] = 0.0f;
    rotation.elements[14] = 0.0f;
    rotation.elements[15] = 1.0f;

    x1_xglMatrixMul(destination, source, &rotation);
}

/* Writes source rotated by angle about the X axis into destination. */
void x1_xglMatrixRotX(Matrix4 destination, const Matrix4 source, float angle) {
    /* Lanes z and w of the pair are loaded into the unit and not used. */
    float cosSin[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float sine;
    float cosine;
    x1_quadword row;

    Vu0CallMicroResult(sine, X1_VU0_MICRO_SIN / 8, angle);
    cosSin[1] = sine;
    Vu0CallMicroResult(cosine, X1_VU0_MICRO_COS / 8, angle);
    cosSin[0] = cosine;

    /* Rows 0 and 3 are copied. vf1 = (cosine, sine), and the two other rows are mixed. */
    row = x1_quadword_load(x1_offset_const(source, 0));
    x1_vu0_lqc2(28, x1_offset_const(source, 16));
    x1_vu0_lqc2(29, x1_offset_const(source, 32));
    x1_vu0_lqc2(1, cosSin);
    x1_quadword_store(x1_offset(destination, 0), row);
    row = x1_quadword_load(x1_offset_const(source, 48));
    x1_quadword_store(x1_offset(destination, 48), row);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 28, 1, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 27, 29, 1, X1_LANE_Y);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 29, 1, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZW, 30, 28, 1, X1_LANE_Y);
    x1_vu0_sqc2(27, x1_offset(destination, 16));
    x1_vu0_sqc2(30, x1_offset(destination, 32));
}

/* Writes source rotated by angle about the Y axis into destination. */
void x1_xglMatrixRotY(Matrix4 destination, const Matrix4 source, float angle) {
    /* Lanes z and w of the pair are loaded into the unit and not used. */
    float cosSin[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float sine;
    float cosine;
    x1_quadword row;

    Vu0CallMicroResult(sine, X1_VU0_MICRO_SIN / 8, angle);
    cosSin[1] = sine;
    Vu0CallMicroResult(cosine, X1_VU0_MICRO_COS / 8, angle);
    cosSin[0] = cosine;

    /* Rows 1 and 3 are copied. vf1 = (cosine, sine), and the two other rows are mixed. */
    row = x1_quadword_load(x1_offset_const(source, 16));
    x1_vu0_lqc2(27, x1_offset_const(source, 0));
    x1_vu0_lqc2(29, x1_offset_const(source, 32));
    x1_vu0_lqc2(1, cosSin);
    x1_quadword_store(x1_offset(destination, 16), row);
    row = x1_quadword_load(x1_offset_const(source, 48));
    x1_quadword_store(x1_offset(destination, 48), row);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 27, 1, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZW, 28, 29, 1, X1_LANE_Y);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 29, 1, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 30, 27, 1, X1_LANE_Y);
    x1_vu0_sqc2(28, destination);
    x1_vu0_sqc2(30, x1_offset(destination, 32));
}

/* Writes source rotated by angle about the Z axis into destination. */
void x1_xglMatrixRotZ(Matrix4 destination, const Matrix4 source, float angle) {
    /* Lanes z and w of the pair are loaded into the unit and not used. */
    float cosSin[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float sine;
    float cosine;
    x1_quadword row;

    Vu0CallMicroResult(sine, X1_VU0_MICRO_SIN / 8, angle);
    cosSin[1] = sine;
    Vu0CallMicroResult(cosine, X1_VU0_MICRO_COS / 8, angle);
    cosSin[0] = cosine;

    /* Rows 2 and 3 are copied. vf1 = (cosine, sine), and the two other rows are mixed. */
    row = x1_quadword_load(x1_offset_const(source, 32));
    x1_vu0_lqc2(27, x1_offset_const(source, 0));
    x1_vu0_lqc2(28, x1_offset_const(source, 16));
    x1_vu0_lqc2(1, cosSin);
    x1_quadword_store(x1_offset(destination, 32), row);
    row = x1_quadword_load(x1_offset_const(source, 48));
    x1_quadword_store(x1_offset(destination, 48), row);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 27, 1, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 29, 28, 1, X1_LANE_Y);
    x1_vu0_vmula_bc(X1_VU0_XYZW, 28, 1, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZW, 30, 27, 1, X1_LANE_Y);
    x1_vu0_sqc2(29, destination);
    x1_vu0_sqc2(30, x1_offset(destination, 16));
}

/* Writes source multiplied by the perspective projection of the given frustum into destination. */
void x1_xglMatrixFrustum(Matrix *destination, Matrix *source, float left, float right, float bottom, float top,
                         float nearPlane, float farPlane) {
    Matrix projection;

    projection.elements[0] = (2.0f * nearPlane) / (right - left);
    projection.elements[1] = 0.0f;
    projection.elements[2] = 0.0f;
    projection.elements[3] = 0.0f;
    projection.elements[4] = 0.0f;
    projection.elements[5] = (2.0f * nearPlane) / (top - bottom);
    projection.elements[6] = 0.0f;
    projection.elements[7] = 0.0f;
    projection.elements[8] = (right + left) / (right - left);
    projection.elements[9] = (top + bottom) / (top - bottom);
    projection.elements[10] = -(farPlane + nearPlane) / (farPlane - nearPlane);
    projection.elements[11] = -1.0f;
    projection.elements[12] = 0.0f;
    projection.elements[13] = 0.0f;
    projection.elements[14] = -(2.0f * farPlane * nearPlane) / (farPlane - nearPlane);
    projection.elements[15] = 0.0f;
    x1_xglMatrixMul(destination, source, &projection);
}

void x1_xglMatrixStackUnit(void) {
    unsigned int entry = X1_VU0_MICRO_MATRIX_STACK_UNIT >> 3;

    Vu0CallMicro(entry);
}

/* Calls the VU0 micro routine that multiplies the matrix stack by matrix. */
void x1_xglMatrixStackMul(Matrix4 matrix) {
    unsigned int entry = X1_VU0_MICRO_MATRIX_STACK_MUL >> 3;

    x1_vu0_cmsar0 = entry;
    x1_vu0_lqc2(4, matrix);
    x1_vu0_lqc2(5, x1_offset_const(matrix, 16));
    x1_vu0_lqc2(6, x1_offset_const(matrix, 32));
    x1_vu0_lqc2(7, x1_offset_const(matrix, 48));
    x1_vu0_micro_call((int)(x1_vu0_cmsar0 * 8));
}

void x1_xglMatrixStackReverse(void) {
    unsigned int entry = X1_VU0_MICRO_MATRIX_STACK_REVERSE >> 3;

    Vu0CallMicro(entry);
}

void x1_xglMatrixStackInverse(void) {
    unsigned int entry = X1_VU0_MICRO_MATRIX_STACK_INVERSE >> 3;

    Vu0CallMicro(entry);
}

void x1_xglMatrixStackScale(const float scale[4]) {
    unsigned int entry = X1_VU0_MICRO_MATRIX_STACK_SCALE >> 3;

    Vu0CallMicroVector(entry, scale);
}

void x1_xglMatrixStackTrans(const float translation[4]) {
    unsigned int entry = X1_VU0_MICRO_MATRIX_STACK_TRANS >> 3;

    Vu0CallMicroVector(entry, translation);
}

/* Calls the VU0 micro routine that rotates the matrix stack by angle about axis. */
void x1_xglMatrixStackRotV(const float axis[4], float angle) {
    unsigned int entry = X1_VU0_MICRO_MATRIX_STACK_ROT_V >> 3;

    x1_vu0_cmsar0 = entry;
    x1_vu0_lqc2(5, axis);
    x1_vu0_qmtc2_word(4, x1_float_bits(angle));
    x1_vu0_micro_call((int)(x1_vu0_cmsar0 * 8));
}

void x1_xglMatrixStackRotX(float angle) {
    unsigned int entry = X1_VU0_MICRO_MATRIX_STACK_ROT_X >> 3;

    Vu0CallMicroArgument(entry, angle);
}

void x1_xglMatrixStackRotY(float angle) {
    unsigned int entry = X1_VU0_MICRO_MATRIX_STACK_ROT_Y >> 3;

    Vu0CallMicroArgument(entry, angle);
}

void x1_xglMatrixStackRotZ(float angle) {
    unsigned int entry = X1_VU0_MICRO_MATRIX_STACK_ROT_Z >> 3;

    Vu0CallMicroArgument(entry, angle);
}

void x1_xglMatrixStackFrustum(float left, float right, float bottom, float top, float nearPlane, float farPlane) {
    /* the quadword pair in VU0 data memory the microprogram reads */
    float *low = x1_vu0_data[X1_VU0_DATA_FRUSTUM_LOW];
    float *high = x1_vu0_data[X1_VU0_DATA_FRUSTUM_HIGH];
    unsigned int entry = X1_VU0_MICRO_MATRIX_STACK_FRUSTUM >> 3;

    x1_vu0_cmsar0 = entry;
    low[0] = left;
    low[1] = bottom;
    low[2] = nearPlane;
    high[0] = right;
    high[1] = top;
    high[2] = farPlane;
    high[3] = 0;
    low[3] = 0;
    x1_vu0_micro_call((int)(x1_vu0_cmsar0 * 8));
}

/* Stores the VU0 current matrix (vf28-vf31) into matrix. */
void x1_xglMatrixStackSave(float matrix[4][4]) {
    x1_vu0_sqc2(28, matrix);
    x1_vu0_sqc2(29, x1_offset(matrix, 16));
    x1_vu0_sqc2(30, x1_offset(matrix, 32));
    x1_vu0_sqc2(31, x1_offset(matrix, 48));
}

/* Loads matrix into the VU0 current matrix (vf28-vf31). */
void x1_xglMatrixStackLoad(float matrix[4][4]) {
    x1_vu0_lqc2(28, matrix);
    x1_vu0_lqc2(29, x1_offset_const(matrix, 16));
    x1_vu0_lqc2(30, x1_offset_const(matrix, 32));
    x1_vu0_lqc2(31, x1_offset_const(matrix, 48));
}

void x1_xglMatrixStackPushUnit(void) {
    unsigned int entry = X1_VU0_MICRO_MATRIX_STACK_PUSH_UNIT >> 3;

    Vu0CallMicro(entry);
}

void x1_xglMatrixStackPush(void) {
    unsigned int entry = X1_VU0_MICRO_MATRIX_STACK_PUSH >> 3;

    Vu0CallMicro(entry);
}

/* Calls the VU0 micro routine that pops count entries off the matrix stack. */
void x1_xglMatrixStackPop(int count) {
    unsigned int entry = X1_VU0_MICRO_MATRIX_STACK_POP >> 3;

    /* The count goes to integer register 1 of the unit, which the routine reads. */
    x1_vu0_cmsar0 = entry;
    x1_vu0_ctc2_vi(1, (uint32_t)count);
    x1_vu0_micro_call((int)(x1_vu0_cmsar0 * 8));
}

/* Transforms vector by the VU0 matrix stack into out. */
void x1_xglMatrixStackMulVector(Vector4 *out, const Vector4 *vector) {
    unsigned int entry = X1_VU0_MICRO_MATRIX_STACK_MUL_VECTOR >> 3;

    x1_vu0_cmsar0 = entry;
    x1_vu0_lqc2(4, vector);
    x1_vu0_micro_call((int)(x1_vu0_cmsar0 * 8));
    x1_vu0_sqc2(5, out);
}

/* Transforms point into screen space with the VU0 RTPS micro routine, using scale and offset. */
void x1_xglMatrixStackRTPS(Vector4 *out, const Vector4 *point, const Vector4 *scale, const Vector4 *offset) {
    unsigned int entry = X1_VU0_MICRO_MATRIX_STACK_RTPS >> 3;

    x1_vu0_cmsar0 = entry;
    x1_vu0_lqc2(4, point);
    x1_vu0_lqc2(5, scale);
    x1_vu0_lqc2(6, offset);
    x1_vu0_micro_call((int)(x1_vu0_cmsar0 * 8));
    x1_vu0_sqc2(7, out);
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
        scale = __builtin_sqrtf(scale + 1.0f);
        root = 0.5f * scale;
        quaternion[3] = root;
        scale = 0.5f / (root + root);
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
        root = 0.5f * __builtin_sqrtf(matrix->elements[5 * largestAxis] -
                                      (matrix->elements[5 * nextAxis] + matrix->elements[5 * lastAxis]) + 1.0f);
        *largestComponent = root;
        nextComponent = &quaternion[nextAxis];
        lastComponent = &quaternion[lastAxis];
        scale = 0.5f / (root + root);
        quaternion[3] = (matrix->elements[4 * nextAxis + lastAxis] - matrix->elements[4 * lastAxis + nextAxis]) * scale;
        *nextComponent =
            (matrix->elements[4 * largestAxis + nextAxis] + matrix->elements[4 * nextAxis + largestAxis]) * scale;
        *lastComponent =
            (matrix->elements[4 * largestAxis + lastAxis] + matrix->elements[4 * lastAxis + largestAxis]) * scale;
    }
}

void x1_xglQuaternion2Matrix(Matrix4 destination, const Vector4 *quaternion) {
    /* vf27..vf29 start as the rows of the identity without lane w, which is cleared. */
    x1_vu0_lqc2(31, quaternion);
    x1_vu0_vadd_bc(X1_VU0_X, 27, 0, 0, X1_LANE_W);
    x1_vu0_vadd_bc(X1_VU0_Y, 28, 0, 0, X1_LANE_W);
    x1_vu0_vadd_bc(X1_VU0_Z, 29, 0, 0, X1_LANE_W);
    /* vf14 = 2q, and vf15, vf16, vf17 = q times 2x, 2y and 2z. */
    x1_vu0_vadd(X1_VU0_XYZW, 14, 31, 31);
    x1_vu0_vclear(X1_VU0_W, 27);
    x1_vu0_vclear(X1_VU0_W, 28);
    x1_vu0_vclear(X1_VU0_W, 29);
    x1_vu0_vmul_bc(X1_VU0_XYZW, 15, 31, 14, X1_LANE_X);
    x1_vu0_vmul_bc(X1_VU0_XYZW, 16, 31, 14, X1_LANE_Y);
    x1_vu0_vmul_bc(X1_VU0_XYZW, 17, 31, 14, X1_LANE_Z);
    /* vf20 = (2xx + 2yy, 2yy + 2zz, 2zz + 2xx), which the diagonal subtracts from 1. */
    x1_vu0_vadd_bc(X1_VU0_X, 20, 15, 16, X1_LANE_Y);
    x1_vu0_vadd_bc(X1_VU0_Y, 20, 16, 17, X1_LANE_Z);
    x1_vu0_vadd_bc(X1_VU0_Z, 20, 17, 15, X1_LANE_X);
    x1_vu0_vsub_bc(X1_VU0_Z, 27, 15, 16, X1_LANE_W);
    x1_vu0_vadd_bc(X1_VU0_Y, 27, 15, 17, X1_LANE_W);
    x1_vu0_vsub_bc(X1_VU0_X, 27, 27, 20, X1_LANE_Y);
    x1_vu0_vsub_bc(X1_VU0_X, 28, 16, 17, X1_LANE_W);
    x1_vu0_vadd_bc(X1_VU0_Z, 28, 16, 15, X1_LANE_W);
    x1_vu0_vsub_bc(X1_VU0_Y, 28, 28, 20, X1_LANE_Z);
    x1_vu0_vsub_bc(X1_VU0_Y, 29, 17, 15, X1_LANE_W);
    x1_vu0_vadd_bc(X1_VU0_X, 29, 17, 16, X1_LANE_W);
    x1_vu0_vsub_bc(X1_VU0_Z, 29, 29, 20, X1_LANE_X);
    x1_vu0_sqc2(0, x1_offset(destination, 48));
    x1_vu0_sqc2(27, destination);
    x1_vu0_sqc2(28, x1_offset(destination, 16));
    x1_vu0_sqc2(29, x1_offset(destination, 32));
}

/*
 * Blends the quaternions left and right by their weights into destination and
 * normalizes the result. right is negated first when the dot product of the
 * two is not positive, so the blend takes the shorter arc.
 */
void x1_xglQuaternionInterpolateLinear(Vector4 *destination, const Vector4 *left, const Vector4 *right,
                                       float left_weight, float right_weight) {
    float dot;

    x1_vu0_qmtc2_word(10, x1_float_bits(left_weight));
    x1_vu0_qmtc2_word(11, x1_float_bits(right_weight));
    x1_vu0_lqc2(20, left);
    x1_vu0_lqc2(21, right);
    /* vf26.x = the dot product of the two, summed as ((x + y) + z) + w. vf1.x = -1. */
    x1_vu0_vmul(X1_VU0_XYZW, 18, 20, 21);
    x1_vu0_vsub_bc(X1_VU0_X, 1, 0, 0, X1_LANE_W);
    x1_vu0_vadd_bc(X1_VU0_X, 23, 0, 18, X1_LANE_Y);
    x1_vu0_vadd_bc(X1_VU0_X, 24, 0, 18, X1_LANE_Z);
    x1_vu0_vadd_bc(X1_VU0_X, 25, 0, 18, X1_LANE_W);
    x1_vu0_vmula_bc(X1_VU0_X, 18, 0, X1_LANE_W);
    x1_vu0_vmadda_bc(X1_VU0_X, 23, 0, X1_LANE_W);
    x1_vu0_vmadda_bc(X1_VU0_X, 24, 0, X1_LANE_W);
    x1_vu0_vmadd_bc(X1_VU0_X, 26, 25, 0, X1_LANE_W);
    dot = x1_bits_float(x1_vu0_qmfc2_word(26));
    if (!(0.0f < dot))
        x1_vu0_vmul_bc(X1_VU0_XYZW, 21, 21, 1, X1_LANE_X);
    /* vf22 = left * left_weight + right * right_weight, then divided by its length. */
    x1_vu0_vmul_bc(X1_VU0_XYZW, 20, 20, 10, X1_LANE_X);
    x1_vu0_vmul_bc(X1_VU0_XYZW, 21, 21, 11, X1_LANE_X);
    x1_vu0_vadd(X1_VU0_XYZW, 22, 20, 21);
    x1_vu0_vmul(X1_VU0_XYZW, 19, 22, 22);
    x1_vu0_vadd_bc(X1_VU0_X, 23, 0, 19, X1_LANE_Y);
    x1_vu0_vadd_bc(X1_VU0_X, 24, 0, 19, X1_LANE_Z);
    x1_vu0_vadd_bc(X1_VU0_X, 25, 0, 19, X1_LANE_W);
    x1_vu0_vmula_bc(X1_VU0_X, 19, 0, X1_LANE_W);
    x1_vu0_vmadda_bc(X1_VU0_X, 23, 0, X1_LANE_W);
    x1_vu0_vmadda_bc(X1_VU0_X, 24, 0, X1_LANE_W);
    x1_vu0_vmadd_bc(X1_VU0_X, 26, 25, 0, X1_LANE_W);
    x1_vu0_vrsqrt(0, X1_LANE_W, 26, X1_LANE_X);
    x1_vu0_vmulq(X1_VU0_XYZW, 22, 22);
    x1_vu0_sqc2(22, destination);
}

/* Seeds the VU0 random generator and resets the integer seed. */
void x1_xglGeometryInit(void) {
    float random_seed = 0.1f;

    x1_xglFSrand(random_seed);
    x1_xglRandSeedInit();
    /* The original then sent a packet to the vector unit that loaded the resident
     * microprogram into its instruction memory. The routines of that program are functions
     * of x1_vecmath.c here, so there is nothing to load. */
}

/* Converts value to an int with the FPU's float-to-word conversion: toward zero, and a value
 * out of range gives the nearest end of the range. */
int x1_F2I(float value) {
    return zrt_float_to_int(value);
}

float x1_I2F(int value) {
    return (float)value;
}

/* Returns the sine of angle, computed by the VU0 sine micro routine. */
float x1_xglSin(float angle) {
    unsigned int entry = X1_VU0_MICRO_SIN >> 3;
    float result;

    Vu0CallMicroResult(result, entry, angle);
    return result;
}

/* Returns the cosine of angle, computed by the VU0 cosine micro routine. */
float x1_xglCos(float angle) {
    unsigned int entry = X1_VU0_MICRO_COS >> 3;
    float result;

    Vu0CallMicroResult(result, entry, angle);
    return result;
}

/* Defined here, not with the data above: moving it before the functions that use it changes the original code or data
 * order. */
/* Defined after its consumer to retain the original runtime table copy. */
const int x1_nextAxisTable[3] = {1, 2, 0};
