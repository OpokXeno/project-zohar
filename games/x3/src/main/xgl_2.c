#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "main/xgl_matrix.h"
#include "main/xgl_matrix_stack.h"
#include "quadword.h"
#include "engine/zgs_console_float.h"
#include "engine/zgs_vec.h"
#include "zohar/zrt.h"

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
 * The matrix stack. The original kept the current matrix in four registers of the vector unit and the stack in its
 * data memory, a ring of 32 matrices: a push past the last entry overwrites the first. The routines that change the
 * current matrix are those of zgs_vec.c.
 */
XglMatrixStack x3_xglMatrixStack;

void x3_xglEulerFromRotation(Vector4 *euler, Vector4 *rotation);
void x3_xglVectorScale(Vector4 *scaledVector, const Vector4 *vector, float scale);
void x3_xglVectorInner(float *dotProduct, const Vector4 *left, const Vector4 *right);
void x3_xglVectorOuter(Vector4 *crossProduct, const Vector4 *first, const Vector4 *second);
void x3_xglVectorLength(float *length, const Vector4 *vector);
float x3_xglPointLength(Vector4 *from, Vector4 *to);
float x3_xglPointLengthXZ(Vector4 *from, Vector4 *to);
void x3_xglVectorNormal(Vector4 *normalizedVector, const Vector4 *vector);
void x3_xglVectorMulMat(Vector4 *transformedVector, Matrix4 matrix, const Vector4 *vector);
void x3_xglRotTransPersN(ScreenVector4 *screenPoints, Matrix4 matrix, const Vector4 *points, int pointCount, int cameraId);
void x3_xglMatrixMul(Matrix4 productMatrix, Matrix4 left, Matrix4 right);
void x3_xglMatrixInverse(Matrix4 inverseMatrix, Matrix4 matrix);
void x3_xglMatrixTrans(Matrix *translatedMatrix, Matrix *matrix, const Vector4 *translation);
void x3_xglMatrixStackUnit(void);
void x3_xglMatrixStackMul(Matrix4 matrix);
void x3_xglMatrixStackInverse(void);
void x3_xglMatrixStackScale(const Vector4 *vector);
void x3_xglMatrixStackTrans(const Vector4 *vector);
void x3_xglMatrixStackRotX(float angle);
void x3_xglMatrixStackRotY(float angle);
void x3_xglMatrixStackRotZ(float angle);
void x3_xglMatrixStackSave(Matrix4 matrix);
void x3_xglMatrixStackLoad(Matrix4 matrix);
void x3_xglMatrixStackPush(void);
void x3_xglMatrixStackPop(u32 popDepth);
void x3_xglMatrixStackMulVector(Vector4 *transformedVector, const Vector4 *vector);
void x3_xglMatrixStackRTPS(ScreenVector4 *screenPoint, const Vector4 *point, Vector4 *screenScale, Vector4 *screenOffset);
union Matrix;

#include "vu0_macro.h"

struct XglCamera;
struct XglCamera *x3_xglStudioGetCamera2(int camera_index);
/* Identity matrix and the unit matrix with w = 1 in every row, copied by xglMatrixUnit / xglMatrixUnit4s. */
extern Matrix4 x3_xglIdentityMatrix;
extern Matrix4 x3_xglUnit4sMatrix;





void x3_xglEulerFromRotation(Vector4 *euler, Vector4 *rotation) {
    Matrix4 matrix;

    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotZ(rotation->z);
    x3_xglMatrixStackRotY(rotation->y);
    x3_xglMatrixStackRotX(rotation->x);
    x3_xglMatrixStackSave(matrix);

    if (matrix[2][0] < 0.0001f && -0.0001f < matrix[2][0] && matrix[2][2] < 0.0001f && -0.0001f < matrix[2][2]) {
        *euler = *rotation;
    } else {
        euler->x = -zgs_console_asin(matrix[2][1]);
        euler->y = atan2f(matrix[2][0], matrix[2][2]);
        euler->z = atan2f(matrix[0][1], matrix[1][1]);
    }
}

/*
 * Returns the angle of the point (x, y) in radians, in the range [-pi, pi].
 * The angle is computed from a single-precision polynomial in y / x.
 */
float x3_xglAtan2(float y, float x) {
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

void x3_xglMemCopy64(void *destination, const void *source, int count) {
    QuadwordCopyMatrixArray(destination, source, count);
}

/* Copies count 64-byte blocks, moving both pointers backward by 64 bytes per block. */
void x3_xglMemCopy64b(void *destination, const void *source, int count) {
    unsigned char *to = destination;
    const unsigned char *from = source;

    /* Each block is four quadwords, the one at the address first and then the three below. */
    do {
        QuadwordCopy(to, from);
        QuadwordCopy(to - 16, from - 16);
        QuadwordCopy(to - 32, from - 32);
        QuadwordCopy(to - 48, from - 48);
        count -= 1;
        to -= 64;
        from -= 64;
    } while (count != 0);
}

void x3_xglMemCopy16(void *destination, const void *source, int count) {
    QuadwordCopyArray(destination, source, count);
}

/* Copies count 16-byte quadwords, moving both pointers backward. */
void x3_xglMemCopy16b(void *destination, const void *source, int count) {
    xglMemCopyBackward(destination, source, count, 16);
}

/* Copies count 8-byte units, moving both pointers forward. */
void x3_xglMemCopy8(void *destination, const void *source, int count) {
    xglMemCopyForward(destination, source, count, 8);
}

/* Copies count 8-byte units, moving both pointers backward. */
void x3_xglMemCopy8b(void *destination, const void *source, int count) {
    xglMemCopyBackward(destination, source, count, 8);
}

/* Copies count 4-byte units, moving both pointers forward. */
void x3_xglMemCopy4(void *destination, const void *source, int count) {
    xglMemCopyForward(destination, source, count, 4);
}

/* Copies count 4-byte units, moving both pointers backward. */
void x3_xglMemCopy4b(void *destination, const void *source, int count) {
    xglMemCopyBackward(destination, source, count, 4);
}

/* Copies count 2-byte units, moving both pointers forward. */
void x3_xglMemCopy2(void *destination, const void *source, int count) {
    xglMemCopyForward(destination, source, count, 2);
}

/* Copies count 2-byte units, moving both pointers backward. */
void x3_xglMemCopy2b(void *destination, const void *source, int count) {
    xglMemCopyBackward(destination, source, count, 2);
}

void x3_xglVectorDiv(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor) {
    destination->x = zgs_console_div(numerator->x, divisor->x);
    destination->y = zgs_console_div(numerator->y, divisor->y);
    destination->z = zgs_console_div(numerator->z, divisor->z);
    destination->w = zgs_console_div(numerator->w, divisor->w);
}

void x3_xglVectorDivXYZ(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor) {
    destination->x = zgs_console_div(numerator->x, divisor->x);
    destination->y = zgs_console_div(numerator->y, divisor->y);
    destination->z = zgs_console_div(numerator->z, divisor->z);
    destination->w = numerator->w;
}

void x3_xglVectorMulAdd(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *addend) {
    destination->x = left->x * right->x + addend->x;
    destination->y = left->y * right->y + addend->y;
    destination->z = left->z * right->z + addend->z;
    destination->w = left->w * right->w + addend->w;
}

void x3_xglVectorMulAddXYZ(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *addend) {
    destination->x = left->x * right->x + addend->x;
    destination->y = left->y * right->y + addend->y;
    destination->z = left->z * right->z + addend->z;
    destination->w = left->w;
}

void x3_xglVectorMulSub(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *subtrahend) {
    destination->x = left->x * right->x - subtrahend->x;
    destination->y = left->y * right->y - subtrahend->y;
    destination->z = left->z * right->z - subtrahend->z;
    destination->w = left->w * right->w - subtrahend->w;
}

void x3_xglVectorMulSubXYZ(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *subtrahend) {
    destination->x = left->x * right->x - subtrahend->x;
    destination->y = left->y * right->y - subtrahend->y;
    destination->z = left->z * right->z - subtrahend->z;
    destination->w = left->w;
}

void x3_xglVectorDivAdd(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor, const Vector4 *addend) {
    destination->x = zgs_console_div(numerator->x, divisor->x) + addend->x;
    destination->y = zgs_console_div(numerator->y, divisor->y) + addend->y;
    destination->z = zgs_console_div(numerator->z, divisor->z) + addend->z;
    destination->w = zgs_console_div(numerator->w, divisor->w) + addend->w;
}

void x3_xglVectorDivAddXYZ(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor,
                           const Vector4 *addend) {
    destination->x = zgs_console_div(numerator->x, divisor->x) + addend->x;
    destination->y = zgs_console_div(numerator->y, divisor->y) + addend->y;
    destination->z = zgs_console_div(numerator->z, divisor->z) + addend->z;
    destination->w = numerator->w;
}

void x3_xglVectorDivSub(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor,
                        const Vector4 *subtrahend) {
    destination->x = zgs_console_div(numerator->x, divisor->x) - subtrahend->x;
    destination->y = zgs_console_div(numerator->y, divisor->y) - subtrahend->y;
    destination->z = zgs_console_div(numerator->z, divisor->z) - subtrahend->z;
    destination->w = zgs_console_div(numerator->w, divisor->w) - subtrahend->w;
}

void x3_xglVectorDivSubXYZ(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor,
                           const Vector4 *subtrahend) {
    destination->x = zgs_console_div(numerator->x, divisor->x) - subtrahend->x;
    destination->y = zgs_console_div(numerator->y, divisor->y) - subtrahend->y;
    destination->z = zgs_console_div(numerator->z, divisor->z) - subtrahend->z;
    destination->w = numerator->w;
}

void x3_xglVectorScale(Vector4 *destination, const Vector4 *source, float scale) {
    destination->x = source->x * scale;
    destination->y = source->y * scale;
    destination->z = source->z * scale;
    destination->w = source->w * scale;
}

void x3_xglVectorScaleXYZ(Vector4 *destination, const Vector4 *source, float scale) {
    destination->x = source->x * scale;
    destination->y = source->y * scale;
    destination->z = source->z * scale;
    destination->w = source->w;
}

/* scaledSum = vector * scale + addend, all four components. */
void x3_xglVectorScaleAdd(Vector4 *scaledSum, const Vector4 *vector, const Vector4 *addend, float scale) {
    scaledSum->x = vector->x * scale + addend->x;
    scaledSum->y = vector->y * scale + addend->y;
    scaledSum->z = vector->z * scale + addend->z;
    scaledSum->w = vector->w * scale + addend->w;
}

/* scaledSum = vector * scale + addend on xyz. w is copied from vector. */
void x3_xglVectorScaleAddXYZ(Vector4 *scaledSum, const Vector4 *vector, const Vector4 *addend, float scale) {
    scaledSum->x = vector->x * scale + addend->x;
    scaledSum->y = vector->y * scale + addend->y;
    scaledSum->z = vector->z * scale + addend->z;
    scaledSum->w = vector->w;
}

/* scaledDifference = vector * scale - subtrahend, all four components. */
void x3_xglVectorScaleSub(Vector4 *scaledDifference, const Vector4 *vector, const Vector4 *subtrahend, float scale) {
    scaledDifference->x = vector->x * scale - subtrahend->x;
    scaledDifference->y = vector->y * scale - subtrahend->y;
    scaledDifference->z = vector->z * scale - subtrahend->z;
    scaledDifference->w = vector->w * scale - subtrahend->w;
}

/* scaledDifference = vector * scale - subtrahend on xyz. w is copied from vector. */
void x3_xglVectorScaleSubXYZ(Vector4 *scaledDifference, const Vector4 *vector, const Vector4 *subtrahend, float scale) {
    scaledDifference->x = vector->x * scale - subtrahend->x;
    scaledDifference->y = vector->y * scale - subtrahend->y;
    scaledDifference->z = vector->z * scale - subtrahend->z;
    scaledDifference->w = vector->w;
}

/* interpolated = (endVector - startVector) * ratio + startVector, all four components. */
void x3_xglVectorInter(Vector4 *interpolated, const Vector4 *startVector, const Vector4 *endVector, float ratio) {
    interpolated->x = (endVector->x - startVector->x) * ratio + startVector->x;
    interpolated->y = (endVector->y - startVector->y) * ratio + startVector->y;
    interpolated->z = (endVector->z - startVector->z) * ratio + startVector->z;
    interpolated->w = (endVector->w - startVector->w) * ratio + startVector->w;
}

/* interpolated = (endVector - startVector) * ratio + startVector on xyz. w is copied from endVector. */
void x3_xglVectorInterXYZ(Vector4 *interpolated, const Vector4 *startVector, const Vector4 *endVector, float ratio) {
    interpolated->x = (endVector->x - startVector->x) * ratio + startVector->x;
    interpolated->y = (endVector->y - startVector->y) * ratio + startVector->y;
    interpolated->z = (endVector->z - startVector->z) * ratio + startVector->z;
    interpolated->w = endVector->w;
}

/* Stores the x, y, z dot product in *result; each partial sum is stored as it is built. */
void x3_xglVectorInner(float *result, const Vector4 *left, const Vector4 *right) {
    float dot = left->x * right->x;
    *result = dot;
    dot += left->y * right->y;
    *result = dot;
    dot += left->z * right->z;
    *result = dot;
}

float x3_xglVectorInner4(const Vector4 *left, const Vector4 *right) {
    return left->x * right->x + left->y * right->y + left->z * right->z + left->w * right->w;
}

/* Cross product of the xyz parts of left and right; w is copied from left. */
void x3_xglVectorOuter(Vector4 *destination, const Vector4 *left, const Vector4 *right) {
    destination->x = left->y * right->z - left->z * right->y;
    destination->y = left->z * right->x - left->x * right->z;
    destination->z = left->x * right->y - left->y * right->x;
    destination->w = left->w;
}

/* crossNormal = the cross product of the xyz parts of leftVector and rightVector, times 1 / sqrt of its squared
 * length. The squares are summed as (x + z) + y. w is leftVector.w. */
void x3_xglVectorOuterNormal(Vector4 *crossNormal, const Vector4 *leftVector, const Vector4 *rightVector) {
    Vector4 cross = zgs_vec_cross_xyz(*leftVector, *rightVector, leftVector->w);
    Vector4 squares = zgs_vec_mul_xyz(cross, cross);
    float sum = squares.x + squares.z;

    sum = sum + squares.y;
    *crossNormal = zgs_vec_scale_xyz(cross, zgs_vec_quotient_root(1.0f, sum));
}

/* Cross product of the two edges of the triangle origin, firstPoint, secondPoint (not normalized):
 * (origin - firstPoint) x (secondPoint - firstPoint) on xyz. w is origin.w. */
void x3_xglTriangleOuter(Vector4 *faceCross, const Vector4 *origin, const Vector4 *firstPoint,
                      const Vector4 *secondPoint) {
    Vector4 first = zgs_vec_sub_xyz(*origin, *firstPoint);
    Vector4 second = zgs_vec_sub_xyz(*secondPoint, *firstPoint);

    *faceCross = zgs_vec_cross_xyz(first, second, first.w);
}

/* Unit normal of the triangle origin, firstPoint, secondPoint: the cross product of xglTriangleOuter times
 * 1 / sqrt of its squared length, the squares summed as (x + z) + y. w is origin.w. */
void x3_xglTriangleNormal(Vector4 *faceNormal, const Vector4 *origin, const Vector4 *firstPoint,
                       const Vector4 *secondPoint) {
    Vector4 first = zgs_vec_sub_xyz(*origin, *firstPoint);
    Vector4 second = zgs_vec_sub_xyz(*secondPoint, *firstPoint);
    Vector4 cross = zgs_vec_cross_xyz(first, second, first.w);
    Vector4 squares = zgs_vec_mul_xyz(cross, cross);
    float sum = squares.x + squares.z;

    sum = sum + squares.y;
    *faceNormal = zgs_vec_scale_xyz(cross, zgs_vec_quotient_root(1.0f, sum));
}

/* Stores the length of the xyz part of vector in *destination. */
void x3_xglVectorLength(float *destination, const Vector4 *vector) {
    /* x^2 + y^2 + z^2, summed in that order, and its square root moved by a sum with zero. */
    *destination = 0.0f + zgs_vec_length_xyz(*vector);
}

/* Distance between startPoint and endPoint: the xyz difference squared and summed as (x + y) + z, its square root
 * moved by a sum with zero. */
float x3_xglPointLength(Vector4 *startPoint, Vector4 *endPoint) {
    return 0.0f + zgs_vec_length_xyz(zgs_vec_sub_xyz(*startPoint, *endPoint));
}

/* Distance between startPoint and endPoint in the XZ plane (y is ignored). */
float x3_xglPointLengthXZ(Vector4 *startPoint, Vector4 *endPoint) {
    Vector4 difference = zgs_vec_sub_xyz(*startPoint, *endPoint);
    float x = difference.x * difference.x;
    float z = difference.z * difference.z;

    return 0.0f + zgs_vec_root(x + z);
}

/* Normalizes the xyz part of source into destination; w is copied unchanged. */
void x3_xglVectorNormal(Vector4 *destination, const Vector4 *source) {
    /* The reciprocal of a zero length is the largest finite value, so a zero vector stays
     * a zero vector. */
    *destination = zgs_vec_normalize_xyz(*source);
}

/* Clamps each component of source to [minimum, maximum] into destination. */
void x3_xglVectorClamp(Vector4 *destination, const Vector4 *source, float minimum, float maximum) {
    destination->x = source->x < minimum ? minimum : maximum < source->x ? maximum : source->x;
    destination->y = source->y < minimum ? minimum : maximum < source->y ? maximum : source->y;
    destination->z = source->z < minimum ? minimum : maximum < source->z ? maximum : source->z;
    destination->w = source->w < minimum ? minimum : maximum < source->w ? maximum : source->w;
}

/* Like xglVectorClamp, but copies the w component of source unchanged. */
void x3_xglVectorClampXYZ(Vector4 *destination, const Vector4 *source, float minimum, float maximum) {
    destination->x = source->x < minimum ? minimum : maximum < source->x ? maximum : source->x;
    destination->y = source->y < minimum ? minimum : maximum < source->y ? maximum : source->y;
    destination->z = source->z < minimum ? minimum : maximum < source->z ? maximum : source->z;
    destination->w = source->w;
}

/*
 * Stores the plane through p0, p1 and p2: xyz is the unit normal of the
 * triangle and w is minus the dot product of that normal with p0.
 */
void x3_xglPlaneParameter(Vector4 *destination, const Vector4 *p0, const Vector4 *p1, const Vector4 *p2) {
    Vector4 edge0;
    Vector4 edge1;

    edge0 = zgs_vec_sub_xyz(*p1, *p0);
    edge1 = zgs_vec_sub_xyz(*p2, *p1);

    x3_xglVectorOuter(destination, &edge0, &edge1);
    x3_xglVectorNormal(destination, destination);
    x3_xglVectorInner(&destination->w, destination, p0);
    destination->w = -destination->w;
}

/* Transforms vector by matrix into destination, all four components: row 0 times x plus
 * row 1 times y plus row 2 times z plus row 3 times w, accumulated in that order. */
void x3_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, const Vector4 *vector) {
    *destination = zgs_vec_apply(matrix, *vector);
}

float x3_xglRotTransPers(ScreenVector4 *screenPoint, float matrix[4][4], Vector4 *point, int cameraId) {
    XglCamera *camera;

    x3_xglMatrixStackPush();
    camera = x3_xglStudioGetCamera2(cameraId);
    x3_xglMatrixStackLoad(camera->volume[0].viewMatrix);
    if (matrix != 0) {
        x3_xglMatrixStackMul(matrix);
    }
    x3_xglMatrixStackRTPS(screenPoint, point, &camera->screen.screenScale, &camera->screen.screenOffset);
    x3_xglMatrixStackPop(1);
    return screenPoint->w;
}

/* Calls xglRotTransPers and rounds the screen position to whole pixels (1/16 units, origin 0x700 and 0x720). */
void x3_xglRotTransPersScreen(ScreenVector4 *screenPoint, Matrix4 matrix, Vector4 *point, int cameraId) {
    int x;
    int y;
    int xRounded;
    int yRounded;
    int xPixel;
    int yPixel;

    x3_xglRotTransPers(screenPoint, matrix, point, cameraId);
    x = screenPoint->x;
    y = screenPoint->y;
    xRounded = x;
    if (x < 0) {
        xRounded = x + 0xF;
    }
    yRounded = y;
    if (y < 0) {
        yRounded = y + 0xF;
    }
    xPixel = (xRounded >> 4) - 0x700;
    yPixel = (yRounded >> 4) - 0x720;
    screenPoint->x = xPixel;
    screenPoint->y = yPixel;
}

void x3_xglRotTransPersN(ScreenVector4 *screenPoints, Matrix4 matrix, const Vector4 *points, int pointCount,
                      int cameraId) {
    XglCamera *camera;

    x3_xglMatrixStackPush();
    camera = x3_xglStudioGetCamera2(cameraId);
    x3_xglMatrixStackLoad(camera->volume[0].viewMatrix);
    if (matrix != 0) {
        x3_xglMatrixStackMul(matrix);
    }
    {
        while (pointCount > 0) {
            x3_xglMatrixStackRTPS(screenPoints, points, &camera->screen.screenScale, &camera->screen.screenOffset);
            points++;
            screenPoints++;
            pointCount--;
        }
    }
    x3_xglMatrixStackPop(1);
}

void x3_xglMatrixUnit(Matrix4 destination) {
    QuadwordCopyMatrix(destination, x3_xglIdentityMatrix);
}

void x3_xglMatrixUnit4s(Matrix4 destination) {
    QuadwordCopyMatrix(destination, x3_xglUnit4sMatrix);
}

/* Writes the product into productMatrix: row i of the result is left applied to row i of right. Both
 * operands are read before productMatrix is written. */
void x3_xglMatrixMul(Matrix4 productMatrix, Matrix4 left, Matrix4 right) {
    zgs_vec_mul_matrix(productMatrix, left, right);
}

/* Writes the transpose of source into destination. */
void x3_xglMatrixReverse(Matrix4 destination, const Matrix *source) {
    Matrix4 transposed;
    int row;
    int column;

    for (row = 0; row < 4; ++row) {
        for (column = 0; column < 4; ++column) {
            transposed[row][column] = source->rows[column][row];
        }
    }
    QuadwordCopyMatrix(destination, &transposed);
}

/* Writes the inverse of the affine matrix into inverseMatrixOut (the two may be the same matrix): the cofactors of the 3x3 part over the determinant,
 * and the translation row moved through them and negated. */
void x3_xglMatrixInverse(Matrix4 inverseMatrixOut, Matrix4 matrix) {
    float (*destination)[4] = inverseMatrixOut;
    float (*source)[4] = matrix;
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

/* scaledMatrix = matrix with row i multiplied by lane i of scale. */
void x3_xglMatrixScale(Matrix *scaledMatrix, Matrix *matrix, const Vector4 *scale) {
    int column;

    for (column = 0; column < 4; ++column) {
        scaledMatrix->rows[0][column] = matrix->rows[0][column] * scale->x;
        scaledMatrix->rows[1][column] = matrix->rows[1][column] * scale->y;
        scaledMatrix->rows[2][column] = matrix->rows[2][column] * scale->z;
        scaledMatrix->rows[3][column] = matrix->rows[3][column] * scale->w;
    }
}

/* translatedMatrix = matrix with row 3 replaced by matrix applied to translation (all four lanes). */
void x3_xglMatrixTrans(Matrix *translatedMatrix, Matrix *matrix, const Vector4 *translation) {
    int column;

    for (column = 0; column < 4; ++column) {
        translatedMatrix->rows[0][column] = matrix->rows[0][column];
        translatedMatrix->rows[1][column] = matrix->rows[1][column];
        translatedMatrix->rows[2][column] = matrix->rows[2][column];
        translatedMatrix->rows[3][column] = matrix->rows[0][column] * translation->x +
                                            matrix->rows[1][column] * translation->y +
                                            matrix->rows[2][column] * translation->z +
                                            matrix->rows[3][column] * translation->w;
    }
}





void x3_xglMatrixRotV(Matrix *destination, Matrix *source, Vector4 *axis, float angle) {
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
    x3_xglVectorScaleXYZ(&oneMinusCosAxis, axis, 1.0f - cosineForScale);

    sine = zgs_vec_sin(angle);
    x3_xglVectorScaleXYZ(&sinAxis, axis, sine);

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

    x3_xglMatrixMul(destination->rows, source->rows, rotation.rows);
}

/* Writes source rotated by angle about the X axis into destination: row 1 = row 1 * c +
 * row 2 * s, row 2 = row 2 * c - row 1 * s. */
void x3_xglMatrixRotX(Matrix4 destination, const Matrix4 source, float angle) {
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
void x3_xglMatrixRotY(Matrix4 destination, const Matrix4 source, float angle) {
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
void x3_xglMatrixRotZ(Matrix4 destination, const Matrix4 source, float angle) {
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
void x3_xglMatrixFrustum(Matrix *destination, Matrix *source, float left, float right, float bottom, float top,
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
    x3_xglMatrixMul(destination->rows, source->rows, projection.rows);
}

void x3_xglMatrixStackUnit(void) {
    zgs_vec_matrix_identity(x3_xglMatrixStack.current);
}

/* Multiplies the current matrix by matrix: row i becomes the current matrix applied to row
 * i of matrix. */
void x3_xglMatrixStackMul(Matrix4 matrix) {
    zgs_vec_matrix_compose(x3_xglMatrixStack.current, matrix);
}

void x3_xglMatrixStackReverse(void) {
    zgs_vec_matrix_transpose(x3_xglMatrixStack.current);
}

void x3_xglMatrixStackInverse(void) {
    zgs_vec_matrix_invert(x3_xglMatrixStack.current);
}

/* Scales row i of the current matrix by lane i of vector. */
void x3_xglMatrixStackScale(const Vector4 *vector) {
    zgs_vec_matrix_scale(x3_xglMatrixStack.current, zgs_vec_load(vector));
}

/* Row 3 of the current matrix = the current matrix applied to vector. */
void x3_xglMatrixStackTrans(const Vector4 *vector) {
    zgs_vec_matrix_translate(x3_xglMatrixStack.current, zgs_vec_load(vector));
}

/* Rotates the current matrix by angle about axis, a unit vector. */
void x3_xglMatrixStackRotV(const float axis[4], float angle) {
    zgs_vec_matrix_rotate_axis(x3_xglMatrixStack.current, zgs_vec_load(axis), angle);
}

void x3_xglMatrixStackRotX(float angle) {
    zgs_vec_matrix_rotate_x(x3_xglMatrixStack.current, angle);
}

void x3_xglMatrixStackRotY(float angle) {
    zgs_vec_matrix_rotate_y(x3_xglMatrixStack.current, angle);
}

void x3_xglMatrixStackRotZ(float angle) {
    zgs_vec_matrix_rotate_z(x3_xglMatrixStack.current, angle);
}


void x3_xglMatrixStackFrustum(float left, float right, float bottom, float top, float nearPlane, float farPlane) {
    zgs_vec_matrix_frustum(x3_xglMatrixStack.current, zgs_vec_make(left, bottom, nearPlane, 0.0f),
                          zgs_vec_make(right, top, farPlane, 0.0f));
}

/* Stores the current matrix into matrix. */
void x3_xglMatrixStackSave(float matrix[4][4]) {
    zgs_vec_copy_matrix(matrix, x3_xglMatrixStack.current);
}

/* Makes matrix the current matrix. */
void x3_xglMatrixStackLoad(float matrix[4][4]) {
    zgs_vec_copy_matrix(x3_xglMatrixStack.current, matrix);
}

/* Pushes the current matrix and makes the identity current. */
void x3_xglMatrixStackPushUnit(void) {
    x3_xglMatrixStackPush();
    zgs_vec_matrix_identity(x3_xglMatrixStack.current);
}

/* Pushes the current matrix, which stays current. */
void x3_xglMatrixStackPush(void) {
    XglMatrixStack *stack = &x3_xglMatrixStack;

    zgs_vec_copy_matrix(stack->entries[stack->top], stack->current);
    stack->top = (stack->top + 1) % XGL_MATRIX_STACK_DEPTH;
}

/* Drops popDepth entries and makes the entry that is then on top current. The count is taken modulo the depth of
 * the ring, as the original's stack pointer did. */
void x3_xglMatrixStackPop(u32 popDepth) {
    XglMatrixStack *stack = &x3_xglMatrixStack;

    stack->top = (stack->top - popDepth) % XGL_MATRIX_STACK_DEPTH;
    zgs_vec_copy_matrix(stack->current, stack->entries[stack->top]);
}

/* Transforms vector by the current matrix into out, all four components. */
void x3_xglMatrixStackMulVector(Vector4 *out, const Vector4 *vector) {
    *out = zgs_vec_apply(x3_xglMatrixStack.current, *vector);
}

/* The screen point of point through the current matrix with screenScale and screenOffset: x and y as integers with
 * 4 fraction bits, z as an integer, and w = 1 / the w of the transformed point as a float. */
void x3_xglMatrixStackRTPS(ScreenVector4 *screenPoint, const Vector4 *point, Vector4 *screenScale, Vector4 *screenOffset) {
    ZgsVecScreenPoint screen = zgs_vec_matrix_project(x3_xglMatrixStack.current, *point, *screenScale, *screenOffset);

    screenPoint->x = screen.x;
    screenPoint->y = screen.y;
    screenPoint->z = screen.z;
    screenPoint->w = screen.w;
}

/* Converts the rotation part of rotationMatrix into the quaternion (x, y, z, w) held in the first four elements of
 * quaternionOut. */
void x3_xglMatrix2Quaternion(Matrix *quaternionOut, Matrix *rotationMatrix) {
    float *quaternion = quaternionOut->elements;
    const Matrix *matrix = rotationMatrix;
    float diagonalX = matrix->elements[0];
    float diagonalY = matrix->elements[5];
    float diagonalZ = matrix->elements[10];
    float root;
    float scale;
    int largestAxis;
    int nextAxis;
    int lastAxis;
    static const int nextAxisTable[3] = {1, 2, 0};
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
        __builtin_memcpy(nextAxes, nextAxisTable, sizeof(nextAxes));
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
void x3_xglQuaternion2Matrix(Matrix4 destination, const Vector4 *quaternion) {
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
void x3_xglQuaternionInterpolateLinear(Vector4 *destination, const Vector4 *left, const Vector4 *right,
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

static unsigned long long gXglRandomSeed[2];

/* PORT: the state of the generator, for a draw that runs again between two logic frames with the
 * numbers that its logic frame took (x3_StepDrawRun). */
unsigned long long x3_xglRandStateGet(void) {
    return gXglRandomSeed[0];
}

void x3_xglRandStateSet(unsigned long long state) {
    gXglRandomSeed[0] = state;
}

/* Seeds the random generator with 0x12345678. */
void x3_xglSRandInit(void) {
    gXglRandomSeed[0] = 0x12345678;
}


/* Geometry start-up: seeds the random register of the vector unit and the xglRand generator. The original then sent
 * the resident microprogram of the vector unit to its instruction memory. The routines of that program are functions
 * of zgs_vec.c here, so there is nothing to load. */
void x3_xglGeometryInit(void) {
    float randomSeed = 0.1f;

    zgs_vec_random_seed(randomSeed);
    gXglRandomSeed[0] = 0x12345678;
}

/* Wraps an angle into [-pi, pi). */
float x3_xglWrapAngleSigned(float angle) {
    while (angle < -3.1415927f) {
        angle += 6.2831855f;
    }
    while (angle >= 3.1415927f) {
        angle -= 6.2831855f;
    }
    return angle;
}

/* Wraps an angle into [0, 2 pi). */
float x3_xglWrapAnglePositive(float angle) {
    while (angle < 0.0f) {
        angle += 6.2831855f;
    }
    while (angle >= 6.2831855f) {
        angle -= 6.2831855f;
    }
    return angle;
}

/* The rotation that turns the z axis from from towards to (see xglDirectionToRotation). */
void x3_xglVectorLookRotation(Vector4 *rotation, const Vector4 *from, const Vector4 *to) {
    float dx;
    float dz;
    float dy;

    dz = to->z - from->z;
    dx = to->x - from->x;
    dy = to->y - from->y;
    rotation->y = x3_xglAtan2(dx, dz);
    rotation->x = -x3_xglAtan2(dy, __builtin_sqrtf(dx * dx + dz * dz));
    rotation->w = 1.0f;
}

/* The rotation that turns the z axis towards direction: y angle around, x angle up (negated), w = 1. */
void x3_xglDirectionToRotation(Vector4 *rotation, const Vector4 *direction) {
    float x;
    float z;
    float y;

    x = direction->x;
    z = direction->z;
    y = direction->y;
    rotation->y = x3_xglAtan2(x, z);
    rotation->x = -x3_xglAtan2(y, __builtin_sqrtf(x * x + z * z));
    rotation->w = 1.0f;
}

/* Nonzero when |value - reference| is less than |tolerance|. */
int x3_xglWithinTolerance(float measuredValue, float reference, float tolerance) {
    return __builtin_fabsf(measuredValue - reference) < __builtin_fabsf(tolerance);
}

/* Nonzero when the distance between fromPoint and toPoint is less than |radius|. */
int x3_xglPointWithinRadius(float radius, Vector4 *fromPoint, Vector4 *toPoint) {
    return x3_xglPointLength(fromPoint, toPoint) < __builtin_fabsf(radius);
}


/* Advances gXglRandomSeed one LCG step (64-bit arithmetic) and returns its bits 16..30 (15 bits). */
unsigned short x3_xglSRand(void) {
    gXglRandomSeed[0] = gXglRandomSeed[0] * 1103515245ULL + 12345ULL;
    return (gXglRandomSeed[0] >> 16) & 0x7fff;
}

/* Two steps of the gXglRandomSeed generator. Returns the first step shifted left 16 plus the second state shifted
 * right 16. The second step is computed in 32 bits, as the original did. */
unsigned int x3_xglLRand(void) {
    unsigned int first;

    first = (unsigned int)(gXglRandomSeed[0] * 1103515245ULL + 12345ULL);
    gXglRandomSeed[0] = first * 1103515245U + 12345U;
    return (first << 16) + (unsigned int)(gXglRandomSeed[0] >> 16);
}

/* .data: the identity matrix and the unit matrix with a unit w column (xglMatrixUnit4s). */
Matrix4 x3_xglIdentityMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};

Matrix4 x3_xglUnit4sMatrix = {
    {1.0f, 0.0f, 0.0f, 1.0f},
    {0.0f, 1.0f, 0.0f, 1.0f},
    {0.0f, 0.0f, 1.0f, 1.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};


