#include "common.h"
#include "main/nml_model_set.h"
#include "main/xgl_camera.h"
#include "shared.h"
#include "main/xgl_2.h"

#include "quadword.h"

#include "vu0_macro.h"
#include "zohar/zrt.h"
#include "main/xgl_studio.h"

static unsigned long long iRandSeed;

/* PORT: the state of the generator, for a draw that runs again between two logic frames with the
 * numbers that its logic frame took (x2_StepDrawRun). */
unsigned long long x2_xglRandStateGet(void) {
    return iRandSeed;
}

void x2_xglRandStateSet(unsigned long long state) {
    iRandSeed = state;
}

unsigned short x2_xglSRand(void) {
    iRandSeed = iRandSeed * 1103515245ULL + 12345ULL;
    return (iRandSeed >> 16) & 0x7fff;
}

/* Two steps of the iRandSeed generator; returns the first step shifted left 16 plus the second state shifted right 16.
 */
unsigned int x2_xglLRand(void) {
    unsigned int first;

    first = (unsigned int)(iRandSeed * 1103515245ULL + 12345ULL);
    iRandSeed = first * 1103515245U + 12345U;
    return (first << 16) + (unsigned int)(iRandSeed >> 16);
}

/* Next VU0 random value as a float: vrnext advances R, and the low 32 bits of vf1 are the result. */
float x2_xglFRand(void) {
    return zgs_vec_random_next();
}

void x2_xglFSrand(float seed) {
    zgs_vec_random_seed(seed);
}

int x2_F2I(f32 value) {
    return zrt_float_to_int(value);
}

f32 x2_I2F(register int value) {
    return (f32)value;
}


void x2_xglEulerFromRotation(Vector4 *euler, Vector4 *rotation) {
    Matrix4 matrix;

    x2_xglMatrixStackUnit();
    x2_xglMatrixStackRotZ(rotation->z);
    x2_xglMatrixStackRotY(rotation->y);
    x2_xglMatrixStackRotX(rotation->x);
    x2_xglMatrixStackSave(matrix);

    if (matrix[2][0] < 0.0001f && -0.0001f < matrix[2][0] && matrix[2][2] < 0.0001f && -0.0001f < matrix[2][2]) {
        *euler = *rotation;
    } else {
        euler->x = -zgs_console_asin(matrix[2][1]);
        euler->y = atan2f(matrix[2][0], matrix[2][2]);
        euler->z = atan2f(matrix[0][1], matrix[1][1]);
    }
}

float x2_xglAtan2(float y, float x) {
    float s;
    float r = 0.0028662258f;
    int swap = 0;
    int quadrant = 0;
    int *bits = (int *)&y;

    if (y == 0.0f) {
        if (0.0f <= x) {
            return 0.0f;
        }
        if (*bits & 0x80000000) {
            return -3.1415927f;
        }
        return 3.1415927f;
    }
    if (x == 0.0f) {
        if (y < 0.0f) {
            return -1.5707964f;
        }
        return 1.5707964f;
    }
    if (0.0f <= y) {
        if (0.0f <= x) {
            quadrant = 0;
        } else {
            quadrant = 1;
        }
    } else {
        if (0.0f <= x) {
            quadrant = 2;
        } else {
            quadrant = 3;
        }
    }
    y = __builtin_fabsf(y);
    x = __builtin_fabsf(x);
    if (y > x) {
        y = zgs_console_div(x, y);
        swap = 1;
    } else {
        y = zgs_console_div(y, x);
    }

    s = y * y;
    r = r * s;
    r = r - 0.016165737f;
    r = r * s;
    r = r + 0.042909615f;
    r = r * s;
    r = r - 0.075289637f;
    r = r * s;
    r = r + 0.10656264f;
    r = r * s;
    r = r - 0.14208899f;
    r = r * s;
    r = r + 0.19993551f;
    r = r * s;
    r = r - 0.33333147f;
    r = r * s;
    r = r + 1.0f;
    r = r * y;

    if (swap) {
        r = 1.5707964f - r;
    }
    if (quadrant == 1) {
        r = 3.1415927f - r;
    }
    if (quadrant == 2) {
        r = -r;
    }
    if (quadrant == 3) {
        r = r - 3.1415927f;
    }
    return r;
}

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

void x2_xglMemCopy64(void *destination, const void *source, int count) {
    register void *dst = destination;
    register const void *src = source;
    register int remaining = count;

    QuadwordCopyMatrixArray(dst, src, remaining);
}

void x2_xglMemCopy64b(void *destination, const void *source, int count) {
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

void x2_xglMemCopy16(void *destination, const void *source, int count) {
    register void *dst = destination;
    register const void *src = source;
    register int remaining = count;

    QuadwordCopyArray(dst, src, remaining);
}

typedef unsigned int XglQuadword __attribute__((mode(TI)));

void x2_xglMemCopy16b(u8 *destination, const u8 *source, int count) {
    xglMemCopyBackward(destination, source, count, 16);
}

void x2_xglMemCopy8(u8 *destination, const u8 *source, int count) {
    xglMemCopyForward(destination, source, count, 8);
}

void x2_xglMemCopy8b(u8 *destination, const u8 *source, int count) {
    xglMemCopyBackward(destination, source, count, 8);
}

void x2_xglMemCopy4(u8 *destination, const u8 *source, int count) {
    xglMemCopyForward(destination, source, count, 4);
}

void x2_xglMemCopy4b(u8 *destination, const u8 *source, int count) {
    xglMemCopyBackward(destination, source, count, 4);
}

void x2_xglMemCopy2(u8 *destination, const u8 *source, int count) {
    xglMemCopyForward(destination, source, count, 2);
}

void x2_xglMemCopy2b(u8 *destination, const u8 *source, int count) {
    xglMemCopyBackward(destination, source, count, 2);
}

float x2_xglSin(register float angle) {
    return zgs_vec_sin(angle);
}

float x2_xglCos(register float angle) {
    return zgs_vec_cos(angle);
}

void x2_xglVectorDiv(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor) {
    destination->x = zgs_console_div(numerator->x, divisor->x);
    destination->y = zgs_console_div(numerator->y, divisor->y);
    destination->z = zgs_console_div(numerator->z, divisor->z);
    destination->w = zgs_console_div(numerator->w, divisor->w);
}

void x2_xglVectorDivXYZ(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor) {
    destination->x = zgs_console_div(numerator->x, divisor->x);
    destination->y = zgs_console_div(numerator->y, divisor->y);
    destination->z = zgs_console_div(numerator->z, divisor->z);
    destination->w = numerator->w;
}

void x2_xglVectorMulAdd(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *addend) {
    destination->x = left->x * right->x + addend->x;
    destination->y = left->y * right->y + addend->y;
    destination->z = left->z * right->z + addend->z;
    destination->w = left->w * right->w + addend->w;
}

void x2_xglVectorMulAddXYZ(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *addend) {
    destination->x = left->x * right->x + addend->x;
    destination->y = left->y * right->y + addend->y;
    destination->z = left->z * right->z + addend->z;
    destination->w = left->w;
}

void x2_xglVectorMulSub(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *subtrahend) {
    destination->x = left->x * right->x - subtrahend->x;
    destination->y = left->y * right->y - subtrahend->y;
    destination->z = left->z * right->z - subtrahend->z;
    destination->w = left->w * right->w - subtrahend->w;
}

void x2_xglVectorMulSubXYZ(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *subtrahend) {
    destination->x = left->x * right->x - subtrahend->x;
    destination->y = left->y * right->y - subtrahend->y;
    destination->z = left->z * right->z - subtrahend->z;
    destination->w = left->w;
}

void x2_xglVectorDivAdd(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor, const Vector4 *addend) {
    destination->x = zgs_console_div(numerator->x, divisor->x) + addend->x;
    destination->y = zgs_console_div(numerator->y, divisor->y) + addend->y;
    destination->z = zgs_console_div(numerator->z, divisor->z) + addend->z;
    destination->w = zgs_console_div(numerator->w, divisor->w) + addend->w;
}

void x2_xglVectorDivAddXYZ(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor, const Vector4 *addend) {
    destination->x = zgs_console_div(numerator->x, divisor->x) + addend->x;
    destination->y = zgs_console_div(numerator->y, divisor->y) + addend->y;
    destination->z = zgs_console_div(numerator->z, divisor->z) + addend->z;
    destination->w = numerator->w;
}

void x2_xglVectorDivSub(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor,
                     const Vector4 *subtrahend) {
    destination->x = zgs_console_div(numerator->x, divisor->x) - subtrahend->x;
    destination->y = zgs_console_div(numerator->y, divisor->y) - subtrahend->y;
    destination->z = zgs_console_div(numerator->z, divisor->z) - subtrahend->z;
    destination->w = zgs_console_div(numerator->w, divisor->w) - subtrahend->w;
}

void x2_xglVectorDivSubXYZ(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor,
                        const Vector4 *subtrahend) {
    destination->x = zgs_console_div(numerator->x, divisor->x) - subtrahend->x;
    destination->y = zgs_console_div(numerator->y, divisor->y) - subtrahend->y;
    destination->z = zgs_console_div(numerator->z, divisor->z) - subtrahend->z;
    destination->w = numerator->w;
}

void x2_xglVectorScale(Vector4 *destination, const Vector4 *source, float scale) {
    destination->x = source->x * scale;
    destination->y = source->y * scale;
    destination->z = source->z * scale;
    destination->w = source->w * scale;
}

void x2_xglVectorScaleXYZ(Vector4 *destination, const Vector4 *source, float scale) {
    destination->x = source->x * scale;
    destination->y = source->y * scale;
    destination->z = source->z * scale;
    destination->w = source->w;
}

void x2_xglVectorScaleAdd(Vector4 *destination, const Vector4 *source, float scale, const Vector4 *addend) {
    destination->x = source->x * scale + addend->x;
    destination->y = source->y * scale + addend->y;
    destination->z = source->z * scale + addend->z;
    destination->w = source->w * scale + addend->w;
}

void x2_xglVectorScaleAddXYZ(Vector4 *destination, const Vector4 *source, float scale, const Vector4 *addend) {
    destination->x = source->x * scale + addend->x;
    destination->y = source->y * scale + addend->y;
    destination->z = source->z * scale + addend->z;
    destination->w = source->w;
}

void x2_xglVectorScaleSub(Vector4 *destination, const Vector4 *source, float scale, const Vector4 *subtrahend) {
    destination->x = source->x * scale - subtrahend->x;
    destination->y = source->y * scale - subtrahend->y;
    destination->z = source->z * scale - subtrahend->z;
    destination->w = source->w * scale - subtrahend->w;
}

void x2_xglVectorScaleSubXYZ(Vector4 *destination, const Vector4 *source, float scale, const Vector4 *subtrahend) {
    destination->x = source->x * scale - subtrahend->x;
    destination->y = source->y * scale - subtrahend->y;
    destination->z = source->z * scale - subtrahend->z;
    destination->w = source->w;
}

void x2_xglVectorInter(Vector4 *destination, const Vector4 *from, const Vector4 *to, float t) {
    destination->x = (to->x - from->x) * t + from->x;
    destination->y = (to->y - from->y) * t + from->y;
    destination->z = (to->z - from->z) * t + from->z;
    destination->w = (to->w - from->w) * t + from->w;
}

void x2_xglVectorInterXYZ(Vector4 *destination, const Vector4 *from, const Vector4 *to, float t) {
    destination->x = (to->x - from->x) * t + from->x;
    destination->y = (to->y - from->y) * t + from->y;
    destination->z = (to->z - from->z) * t + from->z;
    destination->w = to->w;
}

void x2_xglVectorInner(float *destination, const Vector4 *left, const Vector4 *right) {
    *destination = left->x * right->x;
    *destination = *destination + left->y * right->y;
    *destination = *destination + left->z * right->z;
}

float x2_xglVectorInner4(const Vector4 *left, const Vector4 *right) {
    float dot = 0;

    dot = left->x * right->x + left->y * right->y + left->z * right->z + left->w * right->w;
    return dot;
}

void x2_xglVectorOuter(Vector4 *destination, const Vector4 *first, const Vector4 *second) {
    destination->x = first->y * second->z - first->z * second->y;
    destination->y = first->z * second->x - first->x * second->z;
    destination->z = first->x * second->y - first->y * second->x;
    destination->w = first->w;
}

/* The outer product of two vectors scaled to unit length. The reciprocal of a zero length is
 * the largest finite value, so the product of parallel vectors stays a zero vector. */
void x2_xglVectorOuterNormal(Vector4 *destination, const Vector4 *first, const Vector4 *second) {
    *destination = zgs_vec_normalize_xyz(zgs_vec_cross_xyz(*first, *second, first->w));
}

/* The outer product of the two edges of a triangle that meet at second: (first - second) x
 * (third - second). w is that of first. */
void x2_xglPlaneOuter(Vector4 *destination, const Vector4 *first, const Vector4 *second, const Vector4 *third) {
    Vector4 a = zgs_vec_sub_xyz(*first, *second);
    Vector4 b = zgs_vec_sub_xyz(*third, *second);

    *destination = zgs_vec_cross_xyz(a, b, a.w);
}

/* The unit normal of the triangle a, b, c: the outer product of its edges at b, scaled to
 * unit length. */
void x2_xglPlaneNormal(Vector4 *normal, Vector4 *a, Vector4 *b, Vector4 *c) {
    Vector4 first = zgs_vec_sub_xyz(*a, *b);
    Vector4 second = zgs_vec_sub_xyz(*c, *b);

    *normal = zgs_vec_normalize_xyz(zgs_vec_cross_xyz(first, second, first.w));
}

void x2_xglVectorLength(float *destination, const Vector4 *vector) {
    /* x^2 + y^2 + z^2, summed in that order, and its square root moved by a sum with zero. */
    *destination = 0.0f + zgs_vec_length_xyz(*vector);
}

float x2_xglPointLength(Vector4 *from, Vector4 *to) {
    return 0.0f + zgs_vec_length_xyz(zgs_vec_sub_xyz(*from, *to));
}

float x2_xglPointLengthXZ(Vector4 *from, Vector4 *to) {
    /* As xglPointLength, without the square of y in the sum. */
    Vector4 difference = zgs_vec_sub_xyz(*from, *to);
    float x = difference.x * difference.x;
    float z = difference.z * difference.z;

    return 0.0f + zgs_vec_root(x + z);
}

void x2_xglVectorNormal(Vector4 *destination, const Vector4 *source) {
    /* The reciprocal of a zero length is the largest finite value, so a zero vector stays
     * a zero vector. */
    *destination = zgs_vec_normalize_xyz(*source);
}

/* Clamps each component of source to [minimum, maximum] into destination. */
void x2_xglVectorClamp(Vector4 *destination, const Vector4 *source, float minimum, float maximum) {
    destination->x = source->x < minimum ? minimum : source->x > maximum ? maximum : source->x;
    destination->y = source->y < minimum ? minimum : source->y > maximum ? maximum : source->y;
    destination->z = source->z < minimum ? minimum : source->z > maximum ? maximum : source->z;
    destination->w = source->w < minimum ? minimum : source->w > maximum ? maximum : source->w;
}

/* Like xglVectorClamp, but copies the w component of source unchanged. */
void x2_xglVectorClampXYZ(Vector4 *destination, const Vector4 *source, float minimum, float maximum) {
    destination->x = source->x < minimum ? minimum : source->x > maximum ? maximum : source->x;
    destination->y = source->y < minimum ? minimum : source->y > maximum ? maximum : source->y;
    destination->z = source->z < minimum ? minimum : source->z > maximum ? maximum : source->z;
    destination->w = source->w;
}

void x2_xglPlaneParameter(Vector4 *plane, const Vector4 *a, const Vector4 *b, const Vector4 *c) {
    Vector4 edge1;
    Vector4 edge2;

    x2_xglVectorSubXYZ(&edge1, b, a);
    x2_xglVectorSubXYZ(&edge2, c, b);
    x2_xglVectorOuter(plane, &edge1, &edge2);
    x2_xglVectorNormal(plane, plane);
    x2_xglVectorInner(&plane->w, plane, a);
    plane->w = -plane->w;
}

void x2_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, const Vector4 *vector) {
    *destination = zgs_vec_apply(matrix, *vector);
}

float x2_xglRotTransPers(ScreenVector4 *destination, float matrix[4][4], Vector4 *point, int cameraId) {
    XglCamera *camera;

    x2_xglMatrixStackPush();
    camera = x2_xglStudioGetCamera2(cameraId);
    x2_xglMatrixStackLoad(camera->volume[0].viewMatrix);
    if (matrix != 0) {
        x2_xglMatrixStackMul(matrix);
    }
    x2_xglMatrixStackRTPS(destination, point, &camera->screen.screenScale, &camera->screen.screenOffset);
    x2_xglMatrixStackPop(1);
    return *(&destination->w);
}

/* The studio camera fields this function reads: the screen offset and scale and the view matrix. */

void x2_xglRotTransPersN(ScreenVector4 *destination, Matrix4 matrix, const Vector4 *source, int count, int cameraId) {
    XglCamera *camera;

    x2_xglMatrixStackPush();
    camera = x2_xglStudioGetCamera2(cameraId);
    x2_xglMatrixStackLoad(camera->volume[0].viewMatrix);
    if (matrix != 0) {
        x2_xglMatrixStackMul(matrix);
    }
    {
        while (count > 0) {
            x2_xglMatrixStackRTPS(destination, source, &camera->screen.screenScale, &camera->screen.screenOffset);
            source++;
            destination++;
            count--;
        }
    }
    x2_xglMatrixStackPop(1);
}

void x2_xglMatrixCopy(void *destination, const void *source);

void x2_xglMatrixUnit(Matrix4 destination) {
    x2_xglMatrixCopy(destination, x2_xglIdentityMatrix);
}

void x2_xglMatrixUnit4s(Matrix4 destination) {
    x2_xglMatrixCopy(destination, x2_xglUnit4sMatrix);
}

void x2_xglMatrixMul(Matrix4 destination, Matrix4 left, Matrix4 right) {
    zgs_vec_mul_matrix(destination, left, right);
}

/* destination = the transpose of source. */
void x2_xglMatrixReverse(Matrix4 destination, const Matrix *source) {
    int i;
    int j;
    Matrix4 work;

    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            work[i][j] = source->rows[j][i];
        }
    }
    x2_xglMatrixCopy(destination, work);
}

void x2_xglMatrixInverse(Matrix *destination, Matrix *source) {
    float cofactor[16];
    float inverseDeterminant;

    cofactor[0] = source->elements[5] * source->elements[10] - source->elements[6] * source->elements[9];
    cofactor[1] = source->elements[9] * source->elements[2] - source->elements[10] * source->elements[1];
    cofactor[2] = source->elements[1] * source->elements[6] - source->elements[2] * source->elements[5];
    cofactor[3] = 0.0f;
    cofactor[4] = source->elements[6] * source->elements[8] - source->elements[4] * source->elements[10];
    cofactor[5] = source->elements[10] * source->elements[0] - source->elements[8] * source->elements[2];
    cofactor[6] = source->elements[2] * source->elements[4] - source->elements[0] * source->elements[6];
    cofactor[7] = 0.0f;
    cofactor[8] = source->elements[4] * source->elements[9] - source->elements[5] * source->elements[8];
    cofactor[9] = source->elements[8] * source->elements[1] - source->elements[9] * source->elements[0];
    cofactor[10] = source->elements[0] * source->elements[5] - source->elements[1] * source->elements[4];
    cofactor[11] = 0.0f;
    cofactor[12] =
        cofactor[0] * source->elements[12] + cofactor[4] * source->elements[13] + cofactor[8] * source->elements[14];
    cofactor[13] =
        cofactor[1] * source->elements[12] + cofactor[5] * source->elements[13] + cofactor[9] * source->elements[14];
    cofactor[14] =
        cofactor[2] * source->elements[12] + cofactor[6] * source->elements[13] + cofactor[10] * source->elements[14];
    cofactor[15] = 1.0f;
    inverseDeterminant = source->elements[0] * cofactor[0];
    inverseDeterminant += source->elements[1] * cofactor[4];
    inverseDeterminant += source->elements[2] * cofactor[8];
    inverseDeterminant = zgs_console_div(1.0f, inverseDeterminant);

    destination->elements[0] = cofactor[0] * inverseDeterminant;
    destination->elements[1] = cofactor[1] * inverseDeterminant;
    destination->elements[2] = cofactor[2] * inverseDeterminant;
    destination->elements[3] = 0.0f;
    destination->elements[4] = cofactor[4] * inverseDeterminant;
    destination->elements[5] = cofactor[5] * inverseDeterminant;
    destination->elements[6] = cofactor[6] * inverseDeterminant;
    destination->elements[7] = 0.0f;
    destination->elements[8] = cofactor[8] * inverseDeterminant;
    destination->elements[9] = cofactor[9] * inverseDeterminant;
    destination->elements[10] = cofactor[10] * inverseDeterminant;
    destination->elements[11] = 0.0f;

    inverseDeterminant = -inverseDeterminant;
    destination->elements[12] = cofactor[12] * inverseDeterminant;
    destination->elements[13] = cofactor[13] * inverseDeterminant;
    destination->elements[14] = cofactor[14] * inverseDeterminant;
    destination->elements[15] = 1.0f;
}

void x2_xglMatrixScale(Matrix *destination, Matrix *source, const Vector4 *scale) {
    int column;

    for (column = 0; column < 4; column++) {
        destination->rows[0][column] = source->rows[0][column] * scale->x;
        destination->rows[1][column] = source->rows[1][column] * scale->y;
        destination->rows[2][column] = source->rows[2][column] * scale->z;
        destination->rows[3][column] = source->rows[3][column] * scale->w;
    }
}

void x2_xglMatrixTrans(Matrix *destination, Matrix *source, const Vector4 *translation) {
    int column;

    for (column = 0; column < 4; column++) {
        destination->rows[0][column] = source->rows[0][column];
        destination->rows[1][column] = source->rows[1][column];
        destination->rows[2][column] = source->rows[2][column];
        destination->rows[3][column] =
            source->rows[0][column] * translation->x + source->rows[1][column] * translation->y +
            source->rows[2][column] * translation->z + source->rows[3][column] * translation->w;
    }
}

void x2_xglMatrixRotV(Matrix *destination, Matrix *source, Vector4 *axis, float angle) {
    Vector4 oneMinusCosAxis;
    Vector4 sinAxis;
    Matrix rotation;

    /* Scaled axis terms: (1 - cos) * axis and sin * axis. */
    x2_xglVectorScaleXYZ(&oneMinusCosAxis, axis, 1.0f - x2_xglCos(angle));
    x2_xglVectorScaleXYZ(&sinAxis, axis, x2_xglSin(angle));

    rotation.elements[0] = oneMinusCosAxis.x * axis->x + x2_xglCos(angle);
    rotation.elements[1] = oneMinusCosAxis.y * axis->x + sinAxis.z;
    rotation.elements[2] = oneMinusCosAxis.z * axis->x - sinAxis.y;
    rotation.elements[3] = 0.0f;
    rotation.elements[4] = oneMinusCosAxis.x * axis->y - sinAxis.z;
    rotation.elements[5] = oneMinusCosAxis.y * axis->y + x2_xglCos(angle);
    rotation.elements[6] = oneMinusCosAxis.z * axis->y + sinAxis.x;
    rotation.elements[7] = 0.0f;
    rotation.elements[8] = oneMinusCosAxis.x * axis->z + sinAxis.y;
    rotation.elements[9] = oneMinusCosAxis.y * axis->z - sinAxis.x;
    rotation.elements[10] = oneMinusCosAxis.z * axis->z + x2_xglCos(angle);
    rotation.elements[11] = 0.0f;
    rotation.elements[12] = 0.0f;
    rotation.elements[13] = 0.0f;
    rotation.elements[14] = 0.0f;
    rotation.elements[15] = 1.0f;

    x2_xglMatrixMul(destination->rows, source->rows, rotation.rows);
}

void x2_xglMatrixRotX(Matrix4 destination, Matrix4 source, float angle) {
    float sine = zgs_vec_sin(angle);
    float cosine = zgs_vec_cos(angle);
    Vector4 row1 = zgs_vec_row(source, 1);
    Vector4 row2 = zgs_vec_row(source, 2);

    zgs_vec_set_row(destination, 0, zgs_vec_row(source, 0));
    zgs_vec_set_row(destination, 3, zgs_vec_row(source, 3));
    zgs_vec_set_row(destination, 1, zgs_vec_add(zgs_vec_scale(row1, cosine), zgs_vec_scale(row2, sine)));
    zgs_vec_set_row(destination, 2, zgs_vec_sub(zgs_vec_scale(row2, cosine), zgs_vec_scale(row1, sine)));
}

void x2_xglMatrixRotY(Matrix4 destination, Matrix4 source, float angle) {
    float sine = zgs_vec_sin(angle);
    float cosine = zgs_vec_cos(angle);
    Vector4 row0 = zgs_vec_row(source, 0);
    Vector4 row2 = zgs_vec_row(source, 2);

    zgs_vec_set_row(destination, 1, zgs_vec_row(source, 1));
    zgs_vec_set_row(destination, 3, zgs_vec_row(source, 3));
    zgs_vec_set_row(destination, 0, zgs_vec_sub(zgs_vec_scale(row0, cosine), zgs_vec_scale(row2, sine)));
    zgs_vec_set_row(destination, 2, zgs_vec_add(zgs_vec_scale(row2, cosine), zgs_vec_scale(row0, sine)));
}

void x2_xglMatrixRotZ(Matrix4 destination, Matrix4 source, float angle) {
    float sine = zgs_vec_sin(angle);
    float cosine = zgs_vec_cos(angle);
    Vector4 row0 = zgs_vec_row(source, 0);
    Vector4 row1 = zgs_vec_row(source, 1);

    zgs_vec_set_row(destination, 2, zgs_vec_row(source, 2));
    zgs_vec_set_row(destination, 3, zgs_vec_row(source, 3));
    zgs_vec_set_row(destination, 0, zgs_vec_add(zgs_vec_scale(row0, cosine), zgs_vec_scale(row1, sine)));
    zgs_vec_set_row(destination, 1, zgs_vec_sub(zgs_vec_scale(row1, cosine), zgs_vec_scale(row0, sine)));
}

void x2_xglMatrixFrustum(Matrix *destination, Matrix *source, float left, float right, float bottom, float top,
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
    x2_xglMatrixMul(destination->rows, source->rows, projection.rows);
}

/*
 * The matrix stack. The original kept the current matrix in four registers of the vector
 * coprocessor and the stack in its data memory, a ring of 32 matrices: a push past the last
 * entry overwrites the first. The routines that change the current matrix are those of the
 * engine's vector library.
 */
XglMatrixStack x2_xglMatrixStack;

void x2_xglMatrixStackUnit(void) {
    zgs_vec_matrix_identity(x2_xglMatrixStack.current);
}

void x2_xglMatrixStackMul(Matrix4 matrix) {
    zgs_vec_matrix_compose(x2_xglMatrixStack.current, matrix);
}

void x2_xglMatrixStackReverse(void) {
    zgs_vec_matrix_transpose(x2_xglMatrixStack.current);
}

void x2_xglMatrixStackInverse(void) {
    zgs_vec_matrix_invert(x2_xglMatrixStack.current);
}

void x2_xglMatrixStackScale(const Vector4 *vector) {
    zgs_vec_matrix_scale(x2_xglMatrixStack.current, *vector);
}

void x2_xglMatrixStackTrans(const Vector4 *vector) {
    zgs_vec_matrix_translate(x2_xglMatrixStack.current, *vector);
}

/* Rotates the current matrix by angle about vector, a unit vector. */
void x2_xglMatrixStackRotV(const Vector4 *vector, float angle) {
    zgs_vec_matrix_rotate_axis(x2_xglMatrixStack.current, *vector, angle);
}

void x2_xglMatrixStackRotX(float angle) {
    zgs_vec_matrix_rotate_x(x2_xglMatrixStack.current, angle);
}

void x2_xglMatrixStackRotY(float angle) {
    zgs_vec_matrix_rotate_y(x2_xglMatrixStack.current, angle);
}

void x2_xglMatrixStackRotZ(float angle) {
    zgs_vec_matrix_rotate_z(x2_xglMatrixStack.current, angle);
}

void x2_xglMatrixStackFrustum(float left, float right, float bottom, float top, float nearPlane, float farPlane) {
    zgs_vec_matrix_frustum(x2_xglMatrixStack.current, zgs_vec_make(left, bottom, nearPlane, 0.0f),
                          zgs_vec_make(right, top, farPlane, 0.0f));
}

void x2_xglMatrixStackSave(float matrix[4][4]) {
    zgs_vec_copy_matrix(matrix, x2_xglMatrixStack.current);
}

void x2_xglMatrixStackLoad(float matrix[4][4]) {
    zgs_vec_copy_matrix(x2_xglMatrixStack.current, matrix);
}

void x2_xglMatrixStackPushUnit(void) {
    x2_xglMatrixStackPush();
    zgs_vec_matrix_identity(x2_xglMatrixStack.current);
}

void x2_xglMatrixStackPush(void) {
    XglMatrixStack *stack = &x2_xglMatrixStack;

    zgs_vec_copy_matrix(stack->entries[stack->top], stack->current);
    stack->top = (stack->top + 1) % XGL_MATRIX_STACK_DEPTH;
}

/* Drops value entries and makes the entry that is then on top current. The count is taken
 * modulo the depth of the ring, as the original's 16-bit stack pointer did. */
void x2_xglMatrixStackPop(u32 value) {
    XglMatrixStack *stack = &x2_xglMatrixStack;

    stack->top = (stack->top - value) % XGL_MATRIX_STACK_DEPTH;
    zgs_vec_copy_matrix(stack->current, stack->entries[stack->top]);
}

void x2_xglMatrixStackMulVector(Vector4 *destination, const Vector4 *source) {
    *destination = zgs_vec_apply(x2_xglMatrixStack.current, *source);
}

/* The screen point of point through the current matrix with scale and offset: x and y as
 * integers with 4 fraction bits, z as an integer, and w = 1 / the w of the transformed point
 * as a float. */
void x2_xglMatrixStackRTPS(ScreenVector4 *destination, const Vector4 *point, Vector4 *screenScale, Vector4 *screenOffset) {
    ZgsVecScreenPoint screen = zgs_vec_matrix_project(x2_xglMatrixStack.current, *point, *screenScale, *screenOffset);

    __builtin_memcpy(destination, &screen, sizeof(screen));
}


void x2_xglMatrix2Quaternion(Matrix *quaternion, Matrix *source) {
    float trace;

    trace = source->elements[0] + source->elements[5] + source->elements[10];
    if (trace > 0.0f) {
        register Matrix *alias = quaternion;
        register float w;

        alias->elements[3] = zgs_console_library_sqrt(trace + 1.0f) * 0.5f;
        w = quaternion->elements[3];
        trace = zgs_console_div(0.5f, w + w);
        quaternion->elements[0] = (source->elements[6] - source->elements[9]) * trace;
        quaternion->elements[1] = (source->elements[8] - source->elements[2]) * trace;
        quaternion->elements[2] = (source->elements[1] - source->elements[4]) * trace;
    } else {
        int nextAxisTable[3] = {1, 2, 0};
        int largestAxis = 0;
        int nextAxis;
        int lastAxis;
        register float *largestComponent;
        register float *base;
        register float w;

        if (source->elements[0] < source->elements[5]) {
            largestAxis = 1;
        }
        if (source->elements[largestAxis * 5] < source->elements[10]) {
            largestAxis = 2;
        }
        nextAxis = nextAxisTable[largestAxis];
        lastAxis = nextAxisTable[nextAxis];
        base = quaternion->elements;
        largestComponent = base + largestAxis;
        *largestComponent =
            zgs_console_library_sqrt(source->elements[largestAxis * 5] -
                                     (source->elements[nextAxis * 5] + source->elements[lastAxis * 5]) + 1.0f) *
            0.5f;
        w = quaternion->elements[largestAxis];
        trace = zgs_console_div(0.5f, w + w);
        quaternion->elements[3] =
            (source->elements[nextAxis * 4 + lastAxis] - source->elements[lastAxis * 4 + nextAxis]) * trace;
        quaternion->elements[nextAxis] =
            (source->elements[largestAxis * 4 + nextAxis] + source->elements[nextAxis * 4 + largestAxis]) * trace;
        quaternion->elements[lastAxis] =
            (source->elements[largestAxis * 4 + lastAxis] + source->elements[lastAxis * 4 + largestAxis]) * trace;
    }
}

void x2_xglQuaternion2Matrix(Matrix4 destination, const Vector4 *quaternion) {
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
 * Blends the quaternions first and second by their weights into destination and normalizes
 * the result. second is negated first when the dot product of the two is not positive, so
 * the blend takes the shorter arc.
 */
void x2_xglQuaternionInterpolateLinear(Vector4 *destination, const Vector4 *first, const Vector4 *second,
                                    float weightFirst, float weightSecond) {
    Vector4 a = *first;
    Vector4 b = *second;
    float dot = xglSumLanes(zgs_vec_mul(a, b));
    Vector4 blend;

    if (!(0.0f < dot))
        b = zgs_vec_scale(b, 0.0f - 1.0f);
    /* first * weightFirst + second * weightSecond, then divided by its length. */
    blend = zgs_vec_add(zgs_vec_scale(a, weightFirst), zgs_vec_scale(b, weightSecond));
    *destination = zgs_vec_scale(blend, zgs_vec_quotient_root(1.0f, xglSumLanes(zgs_vec_mul(blend, blend))));
}

void x2_xglRandSeedInit(void) {
    iRandSeed = 0x12345678ULL;
}

/* Seeds the two random generators. The original also sent the resident program of the vector
 * coprocessor (sine, cosine and the matrix stack routines) to it here: those routines are
 * functions of the engine's vector library. */
void x2_xglGeometryInit(void) {
    x2_xglFSrand(0.1f);
    iRandSeed = 0x12345678ULL;
}

/* Copies a matrix. The original declared it without parameters and took them from the
 * argument registers. */
void x2_xglMatrixCopy(void *destination, const void *source) {
    QuadwordCopyMatrix(destination, source);
}

void x2_xglVectorSubXYZ(register Vector4 *destination, register const Vector4 *left, register const Vector4 *right) {
    Vu0SubVectorXYZ(destination, left, right);
}

Matrix4 x2_xglIdentityMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};

Matrix4 x2_xglUnit4sMatrix = {
    {1.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
