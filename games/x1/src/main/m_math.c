#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "m_math.h"
#include "main/m_math.h"
#include "main/sdv.h"
#include "engine/zgs_vec.h"

#define MMATH_PI 3.1415927f
#define MMATH_TWO_PI 6.283185f

extern float x1_srsAtan2(float deltaX, float deltaZ);

/* The default operands of the routines that accept a null vector or matrix. */
extern const Vector4 x1_McMathUnitVector;
extern const float x1_McMathUnitMatrix[4][4];

float x1_MMathMakeRandom(void) {
    return (float)x1_xglSRand() * 3.051851e-05f;
}

float x1_MMathMakeRandom2PI(void) {
    return (float)x1_xglSRand() * 0.00019175344f;
}

/* Returns the signed angle from first to second in radians, taking the shorter way round. */
float x1_MMathCalcRotNear(float first, float second) {
    float difference = fmodf(second, MMATH_TWO_PI) - fmodf(first, MMATH_TWO_PI);

    if (__builtin_fabsf(difference) > MMATH_PI) {
        if (difference < 0.0f)
            difference += MMATH_TWO_PI;
        else
            difference -= MMATH_TWO_PI;
    }
    return difference;
}

/* Returns the signed angle from first to second in radians, adjusted so its magnitude is at least pi. */
float x1_MMathCalcRotFar(float first, float second) {
    float difference = fmodf(second, MMATH_TWO_PI) - fmodf(first, MMATH_TWO_PI);

    if (__builtin_fabsf(difference) < MMATH_PI) {
        if (difference < 0.0f)
            difference += MMATH_TWO_PI;
        else
            difference -= MMATH_TWO_PI;
    }
    return difference;
}

/*
 * Evaluates a cubic Hermite curve at parameter t from the two tangents and two
 * endpoints, stores the result in destination and returns destination.
 *
 * With p2 = (0 + t) * t and p3 = p2 * t the four weights are
 *
 *   first tangent   (p3 - 2 p2) + t
 *   second tangent  p3 - p2
 *   first endpoint  (2 p3 - 3 p2) + 1
 *   second endpoint 3 p2 - 2 p3
 *
 * and the weighted sum is accumulated in that order on x, y and z. Lane w becomes 1.
 */
float *x1_MMathCalcHermite(float *destination, float parameter, HermiteVector *tangent_first,
                           HermiteVector *tangent_second, HermiteVector *endpoint_first,
                           HermiteVector *endpoint_second) {
    float square = (0.0f + parameter) * parameter;
    float cube = square * parameter;
    float twice_cube = 2.0f * cube;
    float twice_square = 2.0f * square;
    float thrice_square = 3.0f * square;
    float weight_first_endpoint = (twice_cube - thrice_square) + 1.0f;
    float weight_second_endpoint = thrice_square - twice_cube;
    float weight_first_tangent = (cube - twice_square) + parameter;
    float weight_second_tangent = cube - square;
    Vector4 t1 = zgs_vec_load(tangent_first);
    Vector4 t2 = zgs_vec_load(tangent_second);
    Vector4 e1 = zgs_vec_load(endpoint_first);
    Vector4 e2 = zgs_vec_load(endpoint_second);
    Vector4 result;

    result.x = t1.x * weight_first_tangent + t2.x * weight_second_tangent + e1.x * weight_first_endpoint +
               e2.x * weight_second_endpoint;
    result.y = t1.y * weight_first_tangent + t2.y * weight_second_tangent + e1.y * weight_first_endpoint +
               e2.y * weight_second_endpoint;
    result.z = t1.z * weight_first_tangent + t2.z * weight_second_tangent + e1.z * weight_first_endpoint +
               e2.z * weight_second_endpoint;
    result.w = 1.0f;
    zgs_vec_store(destination, result);
    return destination;
}

/*
 * The tangents of a Catmull-Rom segment: half the difference of the points around each
 * endpoint, on x, y and z.
 *
 * The original stored whole registers whose lane w it had not written, so lane w of the
 * tangents received what earlier code had left there. The port leaves lane w of the
 * tangents as it was. No reader uses it: the Hermite evaluation reads x, y and z only.
 */
void x1_MMathCalcHermitePrm(HermiteVector *tangent_start, HermiteVector *tangent_end, const HermiteVector *point_prev,
                            const HermiteVector *point_start, const HermiteVector *point_end,
                            const HermiteVector *point_next) {
    Vector4 prev = zgs_vec_load(point_prev);
    Vector4 start = zgs_vec_load(point_start);
    Vector4 end = zgs_vec_load(point_end);
    Vector4 next = zgs_vec_load(point_next);
    /* 8 as an integer with 4 fraction bits. */
    float half = zgs_vec_from_fixed(8, 4);
    Vector4 first = zgs_vec_scale_xyz(zgs_vec_sub_xyz(end, prev), half);
    Vector4 second = zgs_vec_scale_xyz(zgs_vec_sub_xyz(next, start), half);

    tangent_start->x = first.x;
    tangent_start->y = first.y;
    tangent_start->z = first.z;
    tangent_end->x = second.x;
    tangent_end->y = second.y;
    tangent_end->z = second.z;
}

void *x1_MMathDeg2RadVector(void *destination, const Vector4 *source) {
    zgs_vec_store(destination, zgs_vec_scale_xyz(zgs_vec_load(source), 0.017453292f));
    return destination;
}

/* The source holds integers in x, y and z. Lane w is copied bit for bit. */
void *x1_MMathDeg2RadVectorI(void *destination, const Vector4 *source) {
    Vector4 value = zgs_vec_load(source);

    value.x = zgs_vec_from_fixed(zgs_vec_lane_int(value.x), 0) * 0.017453292f;
    value.y = zgs_vec_from_fixed(zgs_vec_lane_int(value.y), 0) * 0.017453292f;
    value.z = zgs_vec_from_fixed(zgs_vec_lane_int(value.z), 0) * 0.017453292f;
    zgs_vec_store(destination, value);
    return destination;
}

void *x1_MMathRad2DegVector(void *destination, const Vector4 *source) {
    zgs_vec_store(destination, zgs_vec_scale_xyz(zgs_vec_load(source), 57.29578f));
    return destination;
}

/* The destination receives integers in x, y and z. Lane w is copied bit for bit. */
void *x1_MMathRad2DegVectorI(void *destination, const Vector4 *source) {
    Vector4 value = zgs_vec_load(source);

    value.x = zgs_vec_int_lane(zgs_vec_to_fixed(value.x * 57.29578f, 0));
    value.y = zgs_vec_int_lane(zgs_vec_to_fixed(value.y * 57.29578f, 0));
    value.z = zgs_vec_int_lane(zgs_vec_to_fixed(value.z * 57.29578f, 0));
    zgs_vec_store(destination, value);
    return destination;
}

/* x, y and z of source divided by their length, and w = 1. */
void *x1_MMathNormalizeVector2(void *destination, const Vector4 *source) {
    zgs_vec_store(destination, zgs_vec_with_w(zgs_vec_normalize_xyz(*source), 1.0f));
    return destination;
}

/* The lengths are moved by a sum with zero, as the original moved the square root out of
 * its quotient register. */
float x1_MMathCalcLength(const Vector4 *vector) {
    return 0.0f + zgs_vec_length_xyz(*vector);
}

float x1_MMathCalcLengthXY(const Vector4 *vector) {
    float x = vector->x * vector->x;
    float y = vector->y * vector->y;

    return 0.0f + zgs_vec_root(x + y);
}

float x1_MMathCalcLengthXZ(const Vector4 *vector) {
    float x = vector->x * vector->x;
    float z = vector->z * vector->z;

    return 0.0f + zgs_vec_root(x + z);
}

float x1_MMathCalcLengthYZ(const Vector4 *vector) {
    float y = vector->y * vector->y;
    float z = vector->z * vector->z;

    return 0.0f + zgs_vec_root(y + z);
}

float x1_MMathCalcDist(const Vector4 *first, const Vector4 *second) {
    return 0.0f + zgs_vec_length_xyz(zgs_vec_sub_xyz(*second, *first));
}

float x1_MMathCalcDistXZ(const Vector4 *first, const Vector4 *second) {
    float x = second->x - first->x;
    float z = second->z - first->z;
    float xx = x * x;
    float zz = z * z;

    return 0.0f + zgs_vec_root(xx + zz);
}

/* Stores the normalized vector from source to target in destination and returns it. */
Vector4 *x1_MMathCalcDirVector(Vector4 *destination, const Vector4 *source, const Vector4 *target) {
    *destination = zgs_vec_sub_xyz(*target, *source);
    return x1_MMathNormalizeVector2(destination, destination);
}

/* Returns the bearing in the XZ plane from `from` to `to` (srsAtan2 of the XZ offset). */
float x1_MMathCalcDir(const Vector4 *from, const Vector4 *to) {
    return x1_srsAtan2(to->x - from->x, to->z - from->z);
}

/*
 * Writes the angles from source to target into out: x from the height difference
 * and XZ length, y from the XZ offset. A null source or target uses McMathUnitVector.
 */
Vector4 *x1_MMathCalcAngle(Vector4 *out, Vector4 *source, Vector4 *target) {
    Vector4 difference;
    float xx;
    float zz;
    float lengthXZ;

    if (source == NULL)
        source = (Vector4 *)&x1_McMathUnitVector;
    if (target == NULL)
        target = (Vector4 *)&x1_McMathUnitVector;
    difference = zgs_vec_sub_xyz(*target, *source);
    xx = difference.x * difference.x;
    zz = difference.z * difference.z;
    lengthXZ = 0.0f + zgs_vec_root(xx + zz);
    *out = zgs_vec_origin();

    out->x = x1_srsAtan2(difference.y, lengthXZ);
    out->y = x1_srsAtan2(difference.x, difference.z);
    return out;
}

/* Like MMathCalcAngle, with the x and z offsets negated. */
Vector4 *x1_MMathCalcAngleCam(Vector4 *out, Vector4 *source, Vector4 *target) {
    Vector4 difference;
    float xx;
    float zz;
    float lengthXZ;

    if (source == NULL)
        source = (Vector4 *)&x1_McMathUnitVector;
    if (target == NULL)
        target = (Vector4 *)&x1_McMathUnitVector;
    difference = zgs_vec_sub_xyz(*source, *target);
    xx = difference.x * difference.x;
    zz = difference.z * difference.z;
    lengthXZ = 0.0f + zgs_vec_root(xx + zz);
    difference.y = target->y - source->y;
    *out = zgs_vec_origin();

    out->x = x1_srsAtan2(difference.y, lengthXZ);
    out->y = x1_srsAtan2(difference.x, difference.z);
    return out;
}

/* offset turned about the Y axis by the cosine and the sine: (x c + (0 + z) s, y,
 * z c + (0 - x) s). */
static Vector4 mmathTurnY(Vector4 offset, float cosine, float sine) {
    Vector4 turned = offset;

    turned.x = offset.x * cosine + (0.0f + offset.z) * sine;
    turned.z = offset.z * cosine + (0.0f - offset.x) * sine;
    return turned;
}

/* Stores base plus offset rotated about the Y axis by angle into destination. */
Vector4 *x1_MMathAddRotateVectorY(Vector4 *destination, float angle, const Vector4 *base, const Vector4 *offset) {
    float cosine = zgs_vec_cos(angle);
    float sine = zgs_vec_sin(angle);

    *destination = zgs_vec_add_xyz(*base, mmathTurnY(*offset, cosine, sine));
    return destination;
}

/*
 * The point at distance second.w from first in the direction of the angles (second.x,
 * first.w + second.y): with a = 0 + (first.w + second.y) and b = second.x,
 * first + (sin a cos b, 0 + sin b, (0 + cos a) cos b) * second.w on x, y and z.
 */
Vector4 *x1_MMathCalcOffset(Vector4 *destination, const Vector4 *first, const Vector4 *second) {
    float heading = 0.0f + (first->w + second->y);
    float pitch_cosine;
    Vector4 direction;

    direction.z = 0.0f + zgs_vec_cos(heading);
    direction.x = zgs_vec_sin(heading);
    direction.y = 0.0f + zgs_vec_sin(second->x);
    pitch_cosine = zgs_vec_cos(second->x);
    direction.x = direction.x * pitch_cosine;
    direction.z = direction.z * pitch_cosine;
    direction.w = 0.0f;
    *destination = zgs_vec_add_xyz(*first, zgs_vec_scale_xyz(direction, second->w));
    return destination;
}

/* first plus second turned about the Y axis by the angle 0 + first.w, on x, y and z. */
Vector4 *x1_MMathCalcOffsetXYZ(Vector4 *destination, const Vector4 *first, const Vector4 *second) {
    float cosine = zgs_vec_cos(0.0f + first->w);
    float sine = zgs_vec_sin(0.0f + first->w);

    *destination = zgs_vec_add_xyz(*first, mmathTurnY(*second, cosine, sine));
    return destination;
}

/* Stores (first - second) * scale in destination. */
Vector4 *x1_MMathSubVectorMulS(Vector4 *destination, const Vector4 *first, const Vector4 *second, float scale) {
    *destination = zgs_vec_scale_xyz(zgs_vec_sub_xyz(*first, *second), scale);
    return destination;
}

/* Stores (first - second) / scale in destination, as a product with the reciprocal. */
Vector4 *x1_MMathSubVectorDivS(Vector4 *destination, const Vector4 *first, const Vector4 *second, float scale) {
    *destination = zgs_vec_scale_xyz(zgs_vec_sub_xyz(*first, *second), zgs_vec_quotient(1.0f, scale));
    return destination;
}

/* Stores the component-wise quotient first / second in destination; w is copied from first. */
Vector4 *x1_MMathDivVector(Vector4 *destination, const Vector4 *first, const Vector4 *second) {
    Vector4 quotient;

    quotient.x = 0.0f + zgs_vec_quotient(first->x, second->x);
    quotient.y = 0.0f + zgs_vec_quotient(first->y, second->y);
    quotient.z = 0.0f + zgs_vec_quotient(first->z, second->z);
    quotient.w = first->w;
    *destination = quotient;
    return destination;
}

/* Divides the xyz components of source by scale and stores them in destination. */
Vector4 *x1_MMathDivVectorS(Vector4 *destination, const Vector4 *source, float scale) {
    *destination = zgs_vec_scale_xyz(*source, zgs_vec_quotient(1.0f, scale));
    return destination;
}

/* Stores the component-wise quotient first / second in destination, including w. */
Vector4 *x1_MMathDivVector4(Vector4 *destination, const Vector4 *first, const Vector4 *second) {
    Vector4 quotient;

    quotient.x = 0.0f + zgs_vec_quotient(first->x, second->x);
    quotient.y = 0.0f + zgs_vec_quotient(first->y, second->y);
    quotient.z = 0.0f + zgs_vec_quotient(first->z, second->z);
    quotient.w = 0.0f + zgs_vec_quotient(first->w, second->w);
    *destination = quotient;
    return destination;
}

/* Divides all four components of source by scale and stores them in destination. */
Vector4 *x1_MMathDivVectorS4(Vector4 *destination, const Vector4 *source, float scale) {
    *destination = zgs_vec_scale(*source, zgs_vec_quotient(1.0f, scale));
    return destination;
}

/* The two 64-bit halves of a vector: x and y, then z and w. */
static void mmathHalves(const Vector4 *vector, uint64_t halves[2]) {
    __builtin_memcpy(halves, vector, 16);
}

/*
 * Returns 1 when the x, y and z lanes of the two vectors hold the same bits, 0 otherwise.
 * The w lanes are not compared: the first test covers the low half of the difference
 * (x and y) and the second one the words z and y.
 */
short x1_MMathIsVectorEqual(const Vector4 *first, const Vector4 *second) {
    short equal;
    uint64_t left[2];
    uint64_t right[2];
    uint64_t difference[2];
    uint64_t wordsZY;

    mmathHalves(first, left);
    mmathHalves(second, right);
    difference[0] = left[0] ^ right[0];
    difference[1] = left[1] ^ right[1];
    equal = 1;
    if (difference[0] != 0)
        equal = 0;
    wordsZY = (difference[1] & 0xFFFFFFFFu) | (difference[0] & 0xFFFFFFFF00000000u);
    if (wordsZY != 0)
        equal = 0;
    return equal;
}

/* Returns 1 when the 128-bit contents of the two vectors are identical, 0 otherwise. */
short x1_MMathIsVectorEqual4(const Vector4 *first, const Vector4 *second) {
    short equal;
    uint64_t left[2];
    uint64_t right[2];

    mmathHalves(first, left);
    mmathHalves(second, right);
    equal = 1;
    if ((left[0] ^ right[0]) != 0)
        equal = 0;
    if ((left[1] ^ right[1]) != 0)
        equal = 0;
    return equal;
}

/* Returns the dot product of the xyz components of first and second. */
float x1_MMathVectorDotProduct(const Vector4 *first, const Vector4 *second) {
    return zgs_vec_dot_xyz(*first, *second);
}

/* Stores the cross product of the xyz components in destination, with w = 1. */
Vector4 *x1_MMathVectorCrossProduct(Vector4 *destination, const Vector4 *first, const Vector4 *second) {
    *destination = zgs_vec_cross_xyz(*first, *second, 1.0f);
    return destination;
}

/* Stores first * (1 - parameter) + second * parameter in the xyz components of destination. */
Vector4 *x1_MMathVectorInterpolation(Vector4 *destination, const Vector4 *first, const Vector4 *second,
                                     float parameter) {
    float rest = 1.0f - parameter;

    *destination = zgs_vec_add_xyz(zgs_vec_scale_xyz(*first, rest), zgs_vec_scale_xyz(*second, parameter));
    return destination;
}

/*
 * Stores second + ((0, 0, 1) - first) * (parameter / 512) in the xyz lanes of destination.
 * Lane w comes from first. A null second uses McMathUnitVector.
 */
Vector4 *x1_MMathSpecialVectorSub(Vector4 *destination, const Vector4 *first, const Vector4 *second, float parameter) {
    float scaled;
    Vector4 from_axis;

    if (second == NULL)
        second = (Vector4 *)&x1_McMathUnitVector;
    scaled = 0.001953125f * parameter;
    from_axis = zgs_vec_sub_xyz(zgs_vec_make(0.0f, 0.0f, 1.0f, first->w), *first);
    *destination = zgs_vec_add_xyz(zgs_vec_scale_xyz(from_axis, scaled), *second);
    return destination;
}

/* a * c + b * s and a * c - b * s on all four lanes: the two halves of a rotation. */
static Vector4 mmathTurnAdd(Vector4 a, float c, Vector4 b, float s) {
    return zgs_vec_add(zgs_vec_scale(a, c), zgs_vec_scale(b, s));
}

static Vector4 mmathTurnSub(Vector4 a, float c, Vector4 b, float s) {
    return zgs_vec_sub(zgs_vec_scale(a, c), zgs_vec_scale(b, s));
}

/*
 * The rotations about one axis. All four rows are read before out is written, and the rows
 * that do not change are copied:
 *
 *   about X  row 1 = row 1 * c + row 2 * s,  row 2 = row 2 * c - row 1 * s
 *   about Y  row 0 = row 0 * c - row 2 * s,  row 2 = row 2 * c + row 0 * s
 *   about Z  row 0 = row 0 * c + row 1 * s,  row 1 = row 1 * c - row 0 * s
 *
 * A null matrix uses McMathUnitMatrix.
 */
Matrix4 *x1_MMathRotateMatrixX(Matrix4 *out, Matrix4 *matrix, float angle) {
    float cosine;
    float sine;
    Vector4 r0, r1, r2, r3;

    if (matrix == NULL)
        matrix = (Matrix4 *)&x1_McMathUnitMatrix;
    cosine = zgs_vec_cos(angle);
    sine = zgs_vec_sin(angle);
    r0 = zgs_vec_row(*matrix, 0);
    r1 = zgs_vec_row(*matrix, 1);
    r2 = zgs_vec_row(*matrix, 2);
    r3 = zgs_vec_row(*matrix, 3);
    zgs_vec_set_row(*out, 0, r0);
    zgs_vec_set_row(*out, 3, r3);
    zgs_vec_set_row(*out, 1, mmathTurnAdd(r1, cosine, r2, sine));
    zgs_vec_set_row(*out, 2, mmathTurnSub(r2, cosine, r1, sine));
    return out;
}

Matrix4 *x1_MMathRotateMatrixY(Matrix4 *out, Matrix4 *matrix, float angle) {
    float cosine;
    float sine;
    Vector4 r0, r1, r2, r3;

    if (matrix == NULL)
        matrix = (Matrix4 *)&x1_McMathUnitMatrix;
    cosine = zgs_vec_cos(angle);
    sine = zgs_vec_sin(angle);
    r0 = zgs_vec_row(*matrix, 0);
    r1 = zgs_vec_row(*matrix, 1);
    r2 = zgs_vec_row(*matrix, 2);
    r3 = zgs_vec_row(*matrix, 3);
    zgs_vec_set_row(*out, 1, r1);
    zgs_vec_set_row(*out, 3, r3);
    zgs_vec_set_row(*out, 0, mmathTurnSub(r0, cosine, r2, sine));
    zgs_vec_set_row(*out, 2, mmathTurnAdd(r2, cosine, r0, sine));
    return out;
}

Matrix4 *x1_MMathRotateMatrixZ(Matrix4 *out, Matrix4 *matrix, float angle) {
    float cosine;
    float sine;
    Vector4 r0, r1, r2, r3;

    if (matrix == NULL)
        matrix = (Matrix4 *)&x1_McMathUnitMatrix;
    cosine = zgs_vec_cos(angle);
    sine = zgs_vec_sin(angle);
    r0 = zgs_vec_row(*matrix, 0);
    r1 = zgs_vec_row(*matrix, 1);
    r2 = zgs_vec_row(*matrix, 2);
    r3 = zgs_vec_row(*matrix, 3);
    zgs_vec_set_row(*out, 2, r2);
    zgs_vec_set_row(*out, 3, r3);
    zgs_vec_set_row(*out, 0, mmathTurnAdd(r0, cosine, r1, sine));
    zgs_vec_set_row(*out, 1, mmathTurnSub(r1, cosine, r0, sine));
    return out;
}

/* The cosines and the sines of the three angles, each taken of 0 + the angle and moved by a
 * sum with zero. */
static void mmathCosSin(const Vector4 *angles, Vector4 *cosines, Vector4 *sines) {
    Vector4 a = *angles;

    cosines->x = 0.0f + zgs_vec_cos(0.0f + a.x);
    cosines->y = 0.0f + zgs_vec_cos(0.0f + a.y);
    cosines->z = 0.0f + zgs_vec_cos(0.0f + a.z);
    sines->x = 0.0f + zgs_vec_sin(0.0f + a.x);
    sines->y = 0.0f + zgs_vec_sin(0.0f + a.y);
    sines->z = 0.0f + zgs_vec_sin(0.0f + a.z);
}

/*
 * The rotations about two and three axes: the rotation about the first axis named, then
 * the next one applied to its result, as MMathRotateMatrixX, Y and Z would in turn. Row 3
 * is copied.
 */
Matrix4 *x1_MMathRotateMatrixXY(Matrix4 *out, const Matrix4 *matrix, const Vector4 *angles) {
    Vector4 c, s;
    Vector4 r0, r1, r2, r3, row1, row2, row0;

    if (matrix == NULL)
        matrix = (Matrix4 *)&x1_McMathUnitMatrix;
    mmathCosSin(angles, &c, &s);
    r0 = zgs_vec_row(*matrix, 0);
    r1 = zgs_vec_row(*matrix, 1);
    r2 = zgs_vec_row(*matrix, 2);
    r3 = zgs_vec_row(*matrix, 3);
    /* About X. */
    row1 = mmathTurnAdd(r1, c.x, r2, s.x);
    row2 = mmathTurnSub(r2, c.x, r1, s.x);
    /* About Y. */
    row0 = mmathTurnSub(r0, c.y, row2, s.y);
    row2 = mmathTurnAdd(row2, c.y, r0, s.y);
    zgs_vec_set_row(*out, 0, row0);
    zgs_vec_set_row(*out, 1, row1);
    zgs_vec_set_row(*out, 2, row2);
    zgs_vec_set_row(*out, 3, r3);
    return out;
}

Matrix4 *x1_MMathRotateMatrixYX(Matrix4 *out, const Matrix4 *matrix, const Vector4 *angles) {
    Vector4 c, s;
    Vector4 r0, r1, r2, r3, row0, row2, row1;

    if (matrix == NULL)
        matrix = (Matrix4 *)&x1_McMathUnitMatrix;
    mmathCosSin(angles, &c, &s);
    r0 = zgs_vec_row(*matrix, 0);
    r1 = zgs_vec_row(*matrix, 1);
    r2 = zgs_vec_row(*matrix, 2);
    r3 = zgs_vec_row(*matrix, 3);
    /* About Y. */
    row0 = mmathTurnSub(r0, c.y, r2, s.y);
    row2 = mmathTurnAdd(r2, c.y, r0, s.y);
    /* About X. */
    row1 = mmathTurnAdd(r1, c.x, row2, s.x);
    row2 = mmathTurnSub(row2, c.x, r1, s.x);
    zgs_vec_set_row(*out, 0, row0);
    zgs_vec_set_row(*out, 1, row1);
    zgs_vec_set_row(*out, 2, row2);
    zgs_vec_set_row(*out, 3, r3);
    return out;
}

Matrix4 *x1_MMathRotateMatrixXYZ(Matrix4 *out, Matrix4 *matrix, const Vector4 *angles) {
    Vector4 c, s;
    Vector4 r0, r1, r2, r3, row0, row1, row2, row0z;

    if (matrix == NULL)
        matrix = (Matrix4 *)&x1_McMathUnitMatrix;
    mmathCosSin(angles, &c, &s);
    r0 = zgs_vec_row(*matrix, 0);
    r1 = zgs_vec_row(*matrix, 1);
    r2 = zgs_vec_row(*matrix, 2);
    r3 = zgs_vec_row(*matrix, 3);
    /* About X. */
    row1 = mmathTurnAdd(r1, c.x, r2, s.x);
    row2 = mmathTurnSub(r2, c.x, r1, s.x);
    /* About Y. */
    row0 = mmathTurnSub(r0, c.y, row2, s.y);
    row2 = mmathTurnAdd(row2, c.y, r0, s.y);
    /* About Z. */
    row0z = mmathTurnAdd(row0, c.z, row1, s.z);
    row1 = mmathTurnSub(row1, c.z, row0, s.z);
    zgs_vec_set_row(*out, 0, row0z);
    zgs_vec_set_row(*out, 1, row1);
    zgs_vec_set_row(*out, 2, row2);
    zgs_vec_set_row(*out, 3, r3);
    return out;
}

Matrix4 *x1_MMathRotateMatrixYXZ(Matrix4 *out, Matrix4 *matrix, const Vector4 *angles) {
    Vector4 c, s;
    Vector4 r0, r1, r2, r3, row0, row1, row2, row0z;

    if (matrix == NULL)
        matrix = (Matrix4 *)&x1_McMathUnitMatrix;
    mmathCosSin(angles, &c, &s);
    r0 = zgs_vec_row(*matrix, 0);
    r1 = zgs_vec_row(*matrix, 1);
    r2 = zgs_vec_row(*matrix, 2);
    r3 = zgs_vec_row(*matrix, 3);
    /* About Y. */
    row0 = mmathTurnSub(r0, c.y, r2, s.y);
    row2 = mmathTurnAdd(r2, c.y, r0, s.y);
    /* About X. */
    row1 = mmathTurnAdd(r1, c.x, row2, s.x);
    row2 = mmathTurnSub(row2, c.x, r1, s.x);
    /* About Z. */
    row0z = mmathTurnAdd(row0, c.z, row1, s.z);
    row1 = mmathTurnSub(row1, c.z, row0, s.z);
    zgs_vec_set_row(*out, 0, row0z);
    zgs_vec_set_row(*out, 1, row1);
    zgs_vec_set_row(*out, 2, row2);
    zgs_vec_set_row(*out, 3, r3);
    return out;
}

/* Stores matrix applied to vector in out, all four lanes. */
Vector4 *x1_MMathApplyMatrix(Vector4 *out, Matrix4 *matrix, const Vector4 *vector) {
    *out = zgs_vec_apply(*matrix, *vector);
    return out;
}

/* Stores left multiplied by right in out: row i is left applied to row i of right. */
Matrix4 *x1_MMathMulMatrix(Matrix4 *out, Matrix4 *left, Matrix4 *right) {
    zgs_vec_mul_matrix(*out, *left, *right);
    return out;
}

/* Multiplies row i of matrix by lane i of scale, storing the result in out. */
Matrix4 *x1_MMathScaleMatrix(Matrix4 *out, Matrix4 *matrix, const Vector4 *scale) {
    Vector4 s = *scale;
    Vector4 r0 = zgs_vec_row(*matrix, 0);
    Vector4 r1 = zgs_vec_row(*matrix, 1);
    Vector4 r2 = zgs_vec_row(*matrix, 2);
    Vector4 r3 = zgs_vec_row(*matrix, 3);

    zgs_vec_set_row(*out, 0, zgs_vec_scale(r0, s.x));
    zgs_vec_set_row(*out, 1, zgs_vec_scale(r1, s.y));
    zgs_vec_set_row(*out, 2, zgs_vec_scale(r2, s.z));
    zgs_vec_set_row(*out, 3, zgs_vec_scale(r3, s.w));
    return out;
}

/* Multiplies every element of matrix by scale, storing the result in out. */
Matrix4 *x1_MMathScaleMatrixS(Matrix4 *out, const Matrix4 *matrix, float scale) {
    Vector4 r0 = zgs_vec_row(*matrix, 0);
    Vector4 r1 = zgs_vec_row(*matrix, 1);
    Vector4 r2 = zgs_vec_row(*matrix, 2);
    Vector4 r3 = zgs_vec_row(*matrix, 3);

    zgs_vec_set_row(*out, 0, zgs_vec_scale(r0, scale));
    zgs_vec_set_row(*out, 1, zgs_vec_scale(r1, scale));
    zgs_vec_set_row(*out, 2, zgs_vec_scale(r2, scale));
    zgs_vec_set_row(*out, 3, zgs_vec_scale(r3, scale));
    return out;
}

/* Stores matrix multiplied by the translation matrix for translation in out: row 3 becomes
 * matrix applied to the point (translation.xyz, 1), the other rows are copied. */
Matrix4 *x1_MMathTranslateMatrix(Matrix4 *out, Matrix4 *matrix, const Vector4 *translation) {
    Vector4 moved = zgs_vec_apply_point(*matrix, *translation);

    zgs_vec_set_row(*out, 0, zgs_vec_row(*matrix, 0));
    zgs_vec_set_row(*out, 1, zgs_vec_row(*matrix, 1));
    zgs_vec_set_row(*out, 2, zgs_vec_row(*matrix, 2));
    zgs_vec_set_row(*out, 3, moved);
    return out;
}

/* Sets out to the identity rotated by the yaw (atan2 of x and z) and pitch (atan2 of y and XZ length) of direction. */
Matrix4 *x1_MMathCalcMatrixVector(Matrix4 *out, const Vector4 *direction) {
    float directionX;

    zgs_vec_identity(*out);

    directionX = direction->x;
    if (directionX == 0.0f && direction->z == 0.0f) {
        x1_MMathRotateMatrixX(out, out, x1_srsAtan2(direction->y, 0.0f));
    } else {
        x1_MMathRotateMatrixY(out, out, x1_srsAtan2(directionX, direction->z));
        x1_MMathRotateMatrixX(out, out, x1_srsAtan2(direction->y, x1_MMathCalcLengthXZ(direction)));
    }
    return out;
}

/* Stores (0, 0, 0, 1) minus row 2 of matrix in out: x, y and z negated, w = 1 - w. */
Vector4 *x1_MMathCalcVectorMatrix(Vector4 *out, const Matrix4 *matrix) {
    *out = zgs_vec_sub(zgs_vec_origin(), zgs_vec_row(*matrix, 2));
    return out;
}

/* Writes the x and y angles of the direction stored in the third column of matrix, negated, into out. */
Vector4 *x1_MMathCalcAngleMatrix(Vector4 *out, const Matrix4 *matrix) {
    Vector4 direction;

    x1_MMathCalcVectorMatrix(&direction, matrix);
    *out = zgs_vec_origin();
    out->x = x1_srsAtan2(direction.y, x1_MMathCalcLengthXZ(&direction));
    out->y = x1_srsAtan2(direction.x, direction.z);
    return out;
}

/* The point through matrix divided by its w, times the screen scale plus the screen offset,
 * on x, y and z. */
static Vector4 mmathScreen(const StudioCamera *camera, const Matrix4 *matrix, const Vector4 *point) {
    Vector4 p = zgs_vec_apply(*matrix, *point);
    float reciprocal = zgs_vec_quotient(1.0f, p.w);
    Vector4 divided = zgs_vec_scale_xyz(p, reciprocal);

    return zgs_vec_add_xyz(zgs_vec_mul_xyz(divided, camera->screenScale), camera->screenOffset);
}

/* Transforms point by matrix, divides by w and stores the screen coordinates in destination:
 * x and y as integers with 4 fraction bits, z as an integer and w = 0. */
void x1_MMathRotTransPers(Vector4 *destination, const StudioCamera *camera, const Matrix4 *matrix,
                          const Vector4 *point) {
    Vector4 screen = mmathScreen(camera, matrix, point);
    int32_t fixed[4];

    fixed[0] = zgs_vec_to_fixed(screen.x, 4);
    fixed[1] = zgs_vec_to_fixed(screen.y, 4);
    fixed[2] = zgs_vec_to_fixed(screen.z, 0);
    fixed[3] = zgs_vec_to_fixed(0.0f, 0);
    __builtin_memcpy(destination, fixed, sizeof(fixed));
}

/*
 * Like MMathRotTransPers, but also judges the divided point against the unit cube: returns
 * 0x8000 when x, y or z lies outside -1 to 1, 0 otherwise. Lane w of destination receives
 * the same value as an integer.
 */
int x1_MMathRotTransPersClip(Vector4 *destination, const StudioCamera *camera, const Matrix4 *matrix,
                             const Vector4 *point) {
    Vector4 p = zgs_vec_apply(*matrix, *point);
    float reciprocal = zgs_vec_quotient(1.0f, p.w);
    Vector4 divided = zgs_vec_scale_xyz(p, reciprocal);
    Vector4 screen = zgs_vec_add_xyz(zgs_vec_mul_xyz(divided, camera->screenScale), camera->screenOffset);
    int32_t fixed[4];
    int result = 0;

    if (divided.x > 1.0f || divided.x < -1.0f || divided.y > 1.0f || divided.y < -1.0f || divided.z > 1.0f ||
        divided.z < -1.0f)
        result = 0x8000;
    fixed[0] = zgs_vec_to_fixed(screen.x, 4);
    fixed[1] = zgs_vec_to_fixed(screen.y, 4);
    fixed[2] = zgs_vec_to_fixed(screen.z, 0);
    fixed[3] = result;
    __builtin_memcpy(destination, fixed, sizeof(fixed));
    return result;
}
