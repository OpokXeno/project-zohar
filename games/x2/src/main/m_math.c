#include "common.h"
#include "shared.h"
#include "main/m_math.h"
#include "main/sef.h"
#include "main/xgl_camera.h"
#include "main/sm_initilize.h"
#include "engine/zgs_vec.h"



/* Prints format with the variadic arguments args (libc, next to vsprintf; errorFatal in assert_fail.c calls it too). */
static char MOutputDebugBuffer[256];

/* Debug message, info colour ("MDMSG:" in cyan): formats message into MOutputDebugBuffer, then prints
 * that with the variadic arguments. */
void x2_MOutputDebugString(char *message, ...) {
    va_list ap;
    va_start(ap, message);

    sprintf(MOutputDebugBuffer, "\x1b[1;36mMDMSG:\x1b[m %s\n", message);
    vprintf(MOutputDebugBuffer, ap);
}

/* Debug message, warning colour ("MDMSG:" in magenta): formats message into MOutputDebugBuffer, then prints
 * that with the variadic arguments. */
void x2_MOutputDebugStringWarn(const char *message, ...) {
    va_list ap;
    va_start(ap, message);

    sprintf(MOutputDebugBuffer, "\x1b[1;35mMDMSG:\x1b[m %s\n", message);
    vprintf(MOutputDebugBuffer, ap);
}

/*
 * Mersenne Twister (MT19937): seeding, then the tempered 32-bit output of genrand_int32.
 * Parameters: state words, twist offset, word halves, tempering masks.
 */
#define MT_STATE_WORDS 624
#define MT_TWIST_OFFSET 397
#define MT_UPPER_MASK 0x80000000
#define MT_LOWER_MASK 0x7FFFFFFF
#define MT_TEMPERING_MASK_B 0x9D2C5680
#define MT_TEMPERING_MASK_C 0xEFC60000

extern int x2_MMathRandomIndex;
extern int x2_MMathRandomLastSeed;
static u32 MMathRandomState[MT_STATE_WORDS];

/* init_genrand: a zero seed means the previous seed plus 0x1571. */
void x2_MMathRandomSeed(int seed) {
    if (seed == 0) {
        seed = x2_MMathRandomLastSeed + 0x1571;
    }
    x2_MMathRandomLastSeed = seed;
    MMathRandomState[0] = seed;
    for (x2_MMathRandomIndex = 1; x2_MMathRandomIndex < MT_STATE_WORDS; x2_MMathRandomIndex++) {
        MMathRandomState[x2_MMathRandomIndex] =
            1812433253UL * (MMathRandomState[x2_MMathRandomIndex - 1] ^ (MMathRandomState[x2_MMathRandomIndex - 1] >> 30)) +
            x2_MMathRandomIndex;
    }
}

extern u32 x2_MMathRandomMag01[2];

/* genrand_int32: regenerates the 624 words when they are used up, then tempers the next one. */
u32 x2_MMathRandomNext(void) {
    u32 y;
    int kk;

    if (x2_MMathRandomIndex >= MT_STATE_WORDS) {
        if (x2_MMathRandomIndex == MT_STATE_WORDS + 1) {
            x2_MMathRandomSeed(0);
        }
        for (kk = 0; kk < MT_STATE_WORDS - MT_TWIST_OFFSET; kk++) {
            y = (MMathRandomState[kk] & MT_UPPER_MASK) | (MMathRandomState[kk + 1] & MT_LOWER_MASK);
            MMathRandomState[kk] = MMathRandomState[kk + MT_TWIST_OFFSET] ^ (y >> 1) ^ x2_MMathRandomMag01[y & 1];
        }
        for (; kk < MT_STATE_WORDS - 1; kk++) {
            y = (MMathRandomState[kk] & MT_UPPER_MASK) | (MMathRandomState[kk + 1] & MT_LOWER_MASK);
            MMathRandomState[kk] =
                MMathRandomState[kk + (MT_TWIST_OFFSET - MT_STATE_WORDS)] ^ (y >> 1) ^ x2_MMathRandomMag01[y & 1];
        }
        y = (MMathRandomState[MT_STATE_WORDS - 1] & MT_UPPER_MASK) | (MMathRandomState[0] & MT_LOWER_MASK);
        MMathRandomState[MT_STATE_WORDS - 1] =
            MMathRandomState[MT_TWIST_OFFSET - 1] ^ (y >> 1) ^ x2_MMathRandomMag01[y & 1];
        x2_MMathRandomIndex = 0;
    }
    y = MMathRandomState[x2_MMathRandomIndex++];
    y ^= y >> 11;
    y ^= (y << 7) & MT_TEMPERING_MASK_B;
    y ^= (y << 15) & MT_TEMPERING_MASK_C;
    y ^= y >> 18;
    return y;
}

/* A random integer in [0, 2^31). */
u32 x2_MMathMakeRandomInt(void) {
    return x2_MMathRandomNext() >> 1;
}

/* A random float in [0, 1): the 32-bit output scaled by 2^-32. */
f32 x2_MMathMakeRandom(void) {
    u32 bits;

    bits = x2_MMathRandomNext();
    return (f32)bits * 2.3283064e-10f;
}

/* A random float in [-1, 1): the 32-bit output scaled by 2^-31, minus 1. */
f32 x2_MMathMakeRandomSigned(void) {
    u32 bits;

    bits = x2_MMathRandomNext();
    return ((f32)bits * 4.656613e-10f) - 1.0f;
}

/* A random angle in [0, 2*pi): the 32-bit output scaled by 2*pi / 2^32. */
f32 x2_MMathMakeRandom2PI(void) {
    u32 bits;

    bits = x2_MMathRandomNext();
    return (f32)bits * 1.462918e-09f;
}

/* A random angle in [-pi, pi). */
f32 x2_MMathMakeRandomPI(void) {
    u32 bits;

    bits = x2_MMathRandomNext();
    return ((f32)bits * 1.462918e-09f) - 3.1415927f;
}


/* Shortest signed difference toAngle - fromAngle, wrapped into [-pi, pi]. */
f32 x2_MMathCalcRotNear(f32 fromAngle, f32 toAngle) {
    f32 twoPi;
    f32 result;

    twoPi = 6.2831850f;
    result = zgs_console_fmod(toAngle - fromAngle, twoPi);
    if (3.14159274f < __builtin_fabsf(result)) {
        if (result < 0.0f) {
            result = result + twoPi;
        } else {
            result = result - twoPi;
        }
    }
    return result;
}

/* Difference toAngle - fromAngle wrapped into the other half-turn (|difference| >= pi). */
f32 x2_MMathCalcRotFar(f32 fromAngle, f32 toAngle) {
    f32 twoPi;
    f32 result;

    twoPi = 6.2831850f;
    result = zgs_console_fmod(toAngle - fromAngle, twoPi);
    if (__builtin_fabsf(result) < 3.14159274f) {
        if (result < 0.0f) {
            result = result + twoPi;
        } else {
            result = result - twoPi;
        }
    }
    return result;
}

/* Unreferenced in this TU: two words, 0x319 and 0. */
const int x2_fontModeTagText[] = {0x319, 0};

/* Small data of the Mersenne Twister: the index starts past the end of the state (MT_STATE_WORDS + 1). */
int x2_MMathRandomIndex = 625;
int x2_MMathRandomLastSeed = 0;
u32 x2_MMathRandomMag01[2] = {0x00000000, 0x9908B0DF};

/*
 * MMathCalcHermite: cubic Hermite evaluation at parameter t. With p2 = (0 + t) * t and
 * p3 = p2 * t the four weights are
 *
 *   first tangent   (p3 - 2 p2) + t
 *   second tangent  p3 - p2
 *   first endpoint  (2 p3 - 3 p2) + 1
 *   second endpoint 3 p2 - 2 p3
 *
 * and the weighted sum is accumulated in that order on x, y and z; w becomes 1.
 */
float *x2_MMathCalcHermite(float *destination, HermiteVector *tangent_first, HermiteVector *tangent_second,
                        HermiteVector *endpoint_first, HermiteVector *endpoint_second, float parameter) {
    float square = (0.0f + parameter) * parameter;
    float cube = square * parameter;
    float twice_square = 2.0f * square;
    float twice_cube = 2.0f * cube;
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

/* The tangents of a Catmull-Rom segment: half the difference of the points around each endpoint, on
 * x, y and z. The original stored whole registers whose lane w it had not written; lane w of the
 * tangents is left as it was (the Hermite evaluation reads x, y and z only). */
void x2_MMathCalcHermitePrm(HermiteVector *tangent_start, HermiteVector *tangent_end, const HermiteVector *point_prev,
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

/* Float vector times the degree-to-radian factor on x, y and z; w is copied (the counterpart of
 * MMathDeg2RadVectorI). */
Vector4 *x2_MMathDeg2RadVector(Vector4 *destination, const Vector4 *source) {
    zgs_vec_store(destination, zgs_vec_scale_xyz(zgs_vec_load(source), 0.017453292f));
    return destination;
}

/* Int vector (x, y and z) converted to float, times the degree-to-radian factor; w is copied bit for bit. */
Vector4 *x2_MMathDeg2RadVectorI(Vector4 *destination, const Vector4 *source) {
    Vector4 value = zgs_vec_load(source);

    value.x = zgs_vec_from_fixed(zgs_vec_lane_int(value.x), 0) * 0.017453292f;
    value.y = zgs_vec_from_fixed(zgs_vec_lane_int(value.y), 0) * 0.017453292f;
    value.z = zgs_vec_from_fixed(zgs_vec_lane_int(value.z), 0) * 0.017453292f;
    zgs_vec_store(destination, value);
    return destination;
}

/* Float vector times the radian-to-degree factor on x, y and z; w is copied (the counterpart of
 * MMathRad2DegVectorI). */
Vector4 *x2_MMathRad2DegVector(Vector4 *destination, const Vector4 *source) {
    zgs_vec_store(destination, zgs_vec_scale_xyz(zgs_vec_load(source), 57.29578f));
    return destination;
}

/* Float vector times the radian-to-degree factor, converted to int (truncated) on x, y and z; w is
 * copied bit for bit. */
Vector4 *x2_MMathRad2DegVectorI(Vector4 *destination, const Vector4 *source) {
    Vector4 value = zgs_vec_load(source);

    value.x = zgs_vec_int_lane(zgs_vec_to_fixed(value.x * 57.29578f, 0));
    value.y = zgs_vec_int_lane(zgs_vec_to_fixed(value.y * 57.29578f, 0));
    value.z = zgs_vec_int_lane(zgs_vec_to_fixed(value.z * 57.29578f, 0));
    zgs_vec_store(destination, value);
    return destination;
}

/* x, y and z of source times 1 / sqrt(x * x + y * y + z * z), summed as (x + y) + z, and w = 1. */
Vector4 *x2_MMathNormalizeVector2(Vector4 *destination, const Vector4 *source) {
    Vector4 value = zgs_vec_load(source);
    float sum = value.x * value.x;
    float scale;

    sum = sum + value.y * value.y;
    sum = sum + value.z * value.z;
    scale = zgs_vec_quotient_root(1.0f, sum);
    value.x = value.x * scale;
    value.y = value.y * scale;
    value.z = value.z * scale;
    value.w = 1.0f;
    zgs_vec_store(destination, value);
    return destination;
}

/* Vector length over x, y and z: the root of (x * x + y * y) + z * z, moved by a sum with zero as the
 * original moved it out of its quotient register. */
float x2_MMathCalcLength(const Vector4 *vector) {
    float sum = vector->x * vector->x;

    sum = sum + vector->y * vector->y;
    sum = sum + vector->z * vector->z;
    return 0.0f + zgs_vec_root(sum);
}

/* Vector length over x and y only. */
float x2_MMathCalcLengthXY(const Vector4 *vector) {
    float x = vector->x * vector->x;
    float y = vector->y * vector->y;

    return 0.0f + zgs_vec_root(x + y);
}

/* Vector length over x and z only. */
float x2_MMathCalcLengthXZ(const Vector4 *vector) {
    float x = vector->x * vector->x;
    float z = vector->z * vector->z;

    return 0.0f + zgs_vec_root(x + z);
}

/* Vector length over y and z only. */
float x2_MMathCalcLengthYZ(const Vector4 *vector) {
    float y = vector->y * vector->y;
    float z = vector->z * vector->z;

    return 0.0f + zgs_vec_root(y + z);
}

/* Distance from first to second: the length of second - first over x, y and z. */
float x2_MMathCalcDist(const Vector4 *first, const Vector4 *second) {
    float x = second->x - first->x;
    float y = second->y - first->y;
    float z = second->z - first->z;
    float sum = x * x;

    sum = sum + y * y;
    sum = sum + z * z;
    return 0.0f + zgs_vec_root(sum);
}

/* Distance from first to second in the XZ plane. */
float x2_MMathCalcDistXZ(const Vector4 *first, const Vector4 *second) {
    float x = second->x - first->x;
    float z = second->z - first->z;
    float xx = x * x;
    float zz = z * z;

    return 0.0f + zgs_vec_root(xx + zz);
}

/* Unit vector from source towards target, stored at destination: target - source on x, y and z (w of
 * target), then normalized with w = 1. */
Vector4 *x2_MMathCalcDirVector(Vector4 *destination, const Vector4 *source, const Vector4 *target) {
    zgs_vec_store(destination, zgs_vec_sub_xyz(zgs_vec_load(target), zgs_vec_load(source)));
    return x2_MMathNormalizeVector2(destination, destination);
}

/* Heading in the XZ plane from first to second (srsAtan2 of the XZ offset). The original declared no
 * return value and left the srsAtan2 result in the float return register; it is returned here. */
float x2_MMathCalcDir(const Vector4 *first, const Vector4 *second) {
    return x2_srsAtan2(second->x - first->x, second->z - first->z);
}

/* Pitch from source to target to out.x, yaw to out.y, out.z = 0 and out.w = 1; a null source or target
 * defaults to MMathUnitVector. delta = (target.x - source.x, source.y - target.y, target.z - source.z). */
Vector4 *x2_MMathCalcAngle(Vector4 *out, const Vector4 *source, const Vector4 *target) {
    Vector4 delta;
    float horizontalLength;
    float xx;
    float zz;

    if (source == 0) {
        source = &x2_MMathUnitVector;
    }
    if (target == 0) {
        target = &x2_MMathUnitVector;
    }
    delta.x = target->x - source->x;
    delta.z = target->z - source->z;
    xx = delta.x * delta.x;
    zz = delta.z * delta.z;
    horizontalLength = 0.0f + zgs_vec_root(xx + zz);
    delta.y = source->y - target->y;
    zgs_vec_store(out, zgs_vec_origin());
    out->x = x2_srsAtan2(delta.y, horizontalLength);
    out->y = x2_srsAtan2(delta.x, delta.z);
    return out;
}

/*
 * The point at distance second.w from first in the direction of the angles (second.x, first.w +
 * second.y): with a = 0 + (first.w + second.y) and b = second.x, direction = (sin a * cos b, 0 + sin b,
 * (0 + cos a) * cos b), destination = direction * second.w + first on x, y and z, w = first.w.
 */
Vector4 *x2_MMathCalcOffset(Vector4 *destination, const Vector4 *first, const Vector4 *second) {
    Vector4 start = zgs_vec_load(first);
    Vector4 angles = zgs_vec_load(second);
    float heading = first->w + angles.y;
    float pitchCosine;
    Vector4 direction;
    Vector4 result;

    direction.z = 0.0f + zgs_vec_cos(0.0f + heading);
    direction.x = zgs_vec_sin(0.0f + heading);
    direction.y = 0.0f + zgs_vec_sin(angles.x);
    pitchCosine = zgs_vec_cos(angles.x);
    direction.x = direction.x * pitchCosine;
    direction.z = direction.z * pitchCosine;
    result.x = direction.x * angles.w + start.x * 1.0f;
    result.y = direction.y * angles.w + start.y * 1.0f;
    result.z = direction.z * angles.w + start.z * 1.0f;
    result.w = start.w;
    zgs_vec_store(destination, result);
    return destination;
}

/* first plus second turned about the Y axis by the angle 0 + first.w on x, y and z:
 * (s.x c + (0 + s.z) sn, s.y, s.z c + (0 - s.x) sn); w = first.w. */
Vector4 *x2_MMathCalcOffsetXYZ(Vector4 *destination, const Vector4 *first, const Vector4 *second) {
    Vector4 start = zgs_vec_load(first);
    Vector4 offset = zgs_vec_load(second);
    float cosine = zgs_vec_cos(0.0f + start.w);
    float sine = zgs_vec_sin(0.0f + start.w);
    Vector4 turned = offset;

    turned.x = offset.x * cosine + (0.0f + offset.z) * sine;
    turned.z = offset.z * cosine + (0.0f - offset.x) * sine;
    zgs_vec_store(destination, zgs_vec_add_xyz(start, turned));
    return destination;
}

/* (first - second) * scale on x, y and z; w = first.w. */
Vector4 *x2_MMathSubVectorMulS(Vector4 *destination, const Vector4 *first, const Vector4 *second, float scale) {
    zgs_vec_store(destination, zgs_vec_scale_xyz(zgs_vec_sub_xyz(zgs_vec_load(first), zgs_vec_load(second)), scale));
    return destination;
}

/* (first - second) times 1 / scale on x, y and z; w = first.w. */
Vector4 *x2_MMathSubVectorDivS(Vector4 *destination, const Vector4 *first, const Vector4 *second, float scale) {
    float reciprocal = zgs_vec_quotient(1.0f, scale);

    zgs_vec_store(destination,
                  zgs_vec_scale_xyz(zgs_vec_sub_xyz(zgs_vec_load(first), zgs_vec_load(second)), reciprocal));
    return destination;
}

/* Component-wise quotient first / second on x, y and z (each added to zero); w = first.w. */
Vector4 *x2_MMathDivVector(Vector4 *destination, const Vector4 *first, const Vector4 *second) {
    Vector4 a = zgs_vec_load(first);
    Vector4 b = zgs_vec_load(second);
    Vector4 quotient;

    quotient.w = a.w;
    quotient.x = 0.0f + zgs_vec_quotient(a.x, b.x);
    quotient.y = 0.0f + zgs_vec_quotient(a.y, b.y);
    quotient.z = 0.0f + zgs_vec_quotient(a.z, b.z);
    zgs_vec_store(destination, quotient);
    return destination;
}

/* source times 1 / scale on x, y and z; w = source.w. */
Vector4 *x2_MMathDivVectorS(Vector4 *destination, const Vector4 *source, float scale) {
    zgs_vec_store(destination, zgs_vec_scale_xyz(zgs_vec_load(source), zgs_vec_quotient(1.0f, scale)));
    return destination;
}

/* Component-wise quotient first / second on all four lanes (each added to zero). */
Vector4 *x2_MMathDivVector4(Vector4 *destination, const Vector4 *first, const Vector4 *second) {
    Vector4 a = zgs_vec_load(first);
    Vector4 b = zgs_vec_load(second);
    Vector4 quotient;

    quotient.x = 0.0f + zgs_vec_quotient(a.x, b.x);
    quotient.y = 0.0f + zgs_vec_quotient(a.y, b.y);
    quotient.z = 0.0f + zgs_vec_quotient(a.z, b.z);
    quotient.w = 0.0f + zgs_vec_quotient(a.w, b.w);
    zgs_vec_store(destination, quotient);
    return destination;
}

/* source times 1 / scale on all four lanes. */
Vector4 *x2_MMathDivVectorS4(Vector4 *destination, const Vector4 *source, float scale) {
    zgs_vec_store(destination, zgs_vec_scale(zgs_vec_load(source), zgs_vec_quotient(1.0f, scale)));
    return destination;
}

/* The two 64-bit halves of a vector: x and y, then z and w. */
static void mmathHalves(const Vector4 *vector, unsigned long long halves[2]) {
    memcpy(halves, vector, sizeof(unsigned long long) * 2);
}

/* Equality of the x, y and z words of two quadwords: 1 when they match, else 0. The w word is not
 * compared: the first test covers the words x and y of the difference, the second the words z and y.
 * MMathIsVectorEqual4 compares all four words. */
short x2_MMathIsVectorEqual(const Vector4 *first, const Vector4 *second) {
    short equal;
    unsigned long long left[2];
    unsigned long long right[2];
    unsigned long long difference[2];
    unsigned long long wordsZY;

    mmathHalves(first, left);
    mmathHalves(second, right);
    difference[0] = left[0] ^ right[0];
    difference[1] = left[1] ^ right[1];
    equal = 1;
    if (difference[0] != 0) {
        equal = 0;
    }
    wordsZY = (difference[1] & 0xFFFFFFFFull) | (difference[0] & 0xFFFFFFFF00000000ull);
    if (wordsZY != 0) {
        equal = 0;
    }
    return equal;
}

/* 1 when the four words of the two quadwords match, else 0. */
short x2_MMathIsVectorEqual4(const Vector4 *first, const Vector4 *second) {
    short equal;
    unsigned long long left[2];
    unsigned long long right[2];

    mmathHalves(first, left);
    mmathHalves(second, right);
    equal = 1;
    if ((left[0] ^ right[0]) != 0) {
        equal = 0;
    }
    if ((left[1] ^ right[1]) != 0) {
        equal = 0;
    }
    return equal;
}

/* Dot product of the x, y and z lanes, summed as (x + y) + z. */
float x2_MMathVectorDotProduct(const Vector4 *first, const Vector4 *second) {
    float sum = first->x * second->x;

    sum = sum + first->y * second->y;
    sum = sum + first->z * second->z;
    return sum;
}

/* Cross product of the x, y and z lanes of first and second, with w = 1. */
Vector4 *x2_MMathVectorCrossProduct(Vector4 *destination, const Vector4 *first, const Vector4 *second) {
    Vector4 a = zgs_vec_load(first);
    Vector4 b = zgs_vec_load(second);
    Vector4 cross;

    cross.x = a.y * b.z - b.y * a.z;
    cross.y = a.z * b.x - b.z * a.x;
    cross.z = a.x * b.y - b.x * a.y;
    cross.w = 1.0f;
    zgs_vec_store(destination, cross);
    return destination;
}

/* first * (1 - parameter) + second * parameter on x, y and z; w = first.w. */
Vector4 *x2_MMathVectorInterpolation(Vector4 *destination, const Vector4 *first, const Vector4 *second, float parameter) {
    float rest = 1.0f - parameter;
    Vector4 a = zgs_vec_load(first);
    Vector4 b = zgs_vec_load(second);

    zgs_vec_store(destination, zgs_vec_add_xyz(zgs_vec_scale_xyz(a, rest), zgs_vec_scale_xyz(b, parameter)));
    return destination;
}

/* a * c + b * s and a * c - b * s on all four lanes: the two halves of a rotation. */
static Vector4 mmathTurnAdd(Vector4 a, float c, Vector4 b, float s) {
    return zgs_vec_add(zgs_vec_scale(a, c), zgs_vec_scale(b, s));
}

static Vector4 mmathTurnSub(Vector4 a, float c, Vector4 b, float s) {
    return zgs_vec_sub(zgs_vec_scale(a, c), zgs_vec_scale(b, s));
}

/* matrix, or MMathUnitMatrix when it is null. */
static const float (*mmathSourceMatrix(Matrix4 *matrix))[4] {
    if (matrix == 0) {
        return x2_MMathUnitMatrix;
    }
    return *matrix;
}

/* The cosines and the sines of the three angles, each taken of 0 + the angle and added to zero. */
static void mmathCosSin(const Vector4 *angles, Vector4 *cosines, Vector4 *sines) {
    Vector4 a = zgs_vec_load(angles);

    cosines->x = 0.0f + zgs_vec_cos(0.0f + a.x);
    cosines->y = 0.0f + zgs_vec_cos(0.0f + a.y);
    cosines->z = 0.0f + zgs_vec_cos(0.0f + a.z);
    sines->x = 0.0f + zgs_vec_sin(0.0f + a.x);
    sines->y = 0.0f + zgs_vec_sin(0.0f + a.y);
    sines->z = 0.0f + zgs_vec_sin(0.0f + a.z);
}

/*
 * The rotation helpers rotate matrix (MMathUnitMatrix when null) about the axes in their name, applied
 * in name order, and store the result in out. All four rows are read before out is written:
 *
 *   about X  row 1 = row 1 * c + row 2 * s,  row 2 = row 2 * c - row 1 * s
 *   about Y  row 0 = row 0 * c - row 2 * s,  row 2 = row 2 * c + row 0 * s
 *   about Z  row 0 = row 0 * c + row 1 * s,  row 1 = row 1 * c - row 0 * s
 *
 * The single-axis forms take the cosine and sine of the angle as it is; the vector forms take them of
 * 0 + the x, y and z angles of angles, added to zero.
 */
Matrix4 *x2_MMathRotateMatrixX(Matrix4 *out, Matrix4 *matrix, float angle) {
    const float (*m)[4] = mmathSourceMatrix(matrix);
    float cosine = zgs_vec_cos(angle);
    float sine = zgs_vec_sin(angle);
    Vector4 r0 = zgs_vec_row(m, 0);
    Vector4 r1 = zgs_vec_row(m, 1);
    Vector4 r2 = zgs_vec_row(m, 2);
    Vector4 r3 = zgs_vec_row(m, 3);

    zgs_vec_set_row(*out, 0, r0);
    zgs_vec_set_row(*out, 1, mmathTurnAdd(r1, cosine, r2, sine));
    zgs_vec_set_row(*out, 2, mmathTurnSub(r2, cosine, r1, sine));
    zgs_vec_set_row(*out, 3, r3);
    return out;
}

Matrix4 *x2_MMathRotateMatrixY(Matrix4 *out, Matrix4 *matrix, float angle) {
    const float (*m)[4] = mmathSourceMatrix(matrix);
    float cosine = zgs_vec_cos(angle);
    float sine = zgs_vec_sin(angle);
    Vector4 r0 = zgs_vec_row(m, 0);
    Vector4 r1 = zgs_vec_row(m, 1);
    Vector4 r2 = zgs_vec_row(m, 2);
    Vector4 r3 = zgs_vec_row(m, 3);

    zgs_vec_set_row(*out, 0, mmathTurnSub(r0, cosine, r2, sine));
    zgs_vec_set_row(*out, 1, r1);
    zgs_vec_set_row(*out, 2, mmathTurnAdd(r2, cosine, r0, sine));
    zgs_vec_set_row(*out, 3, r3);
    return out;
}

Matrix4 *x2_MMathRotateMatrixZ(Matrix4 *out, Matrix4 *matrix, float angle) {
    const float (*m)[4] = mmathSourceMatrix(matrix);
    float cosine = zgs_vec_cos(angle);
    float sine = zgs_vec_sin(angle);
    Vector4 r0 = zgs_vec_row(m, 0);
    Vector4 r1 = zgs_vec_row(m, 1);
    Vector4 r2 = zgs_vec_row(m, 2);
    Vector4 r3 = zgs_vec_row(m, 3);

    zgs_vec_set_row(*out, 0, mmathTurnAdd(r0, cosine, r1, sine));
    zgs_vec_set_row(*out, 1, mmathTurnSub(r1, cosine, r0, sine));
    zgs_vec_set_row(*out, 2, r2);
    zgs_vec_set_row(*out, 3, r3);
    return out;
}

/* X, then Y. */
Matrix4 *x2_MMathRotateMatrixXY(Matrix4 *out, Matrix4 *matrix, const Vector4 *angles) {
    const float (*m)[4] = mmathSourceMatrix(matrix);
    Vector4 c, s;
    Vector4 r0, r1, r2, r3, row0, row1, row2;

    mmathCosSin(angles, &c, &s);
    r1 = zgs_vec_row(m, 1);
    r2 = zgs_vec_row(m, 2);
    r0 = zgs_vec_row(m, 0);
    r3 = zgs_vec_row(m, 3);
    row1 = mmathTurnAdd(r1, c.x, r2, s.x);
    row2 = mmathTurnSub(r2, c.x, r1, s.x);
    row0 = mmathTurnSub(r0, c.y, row2, s.y);
    row2 = mmathTurnAdd(row2, c.y, r0, s.y);
    zgs_vec_set_row(*out, 3, r3);
    zgs_vec_set_row(*out, 1, row1);
    zgs_vec_set_row(*out, 0, row0);
    zgs_vec_set_row(*out, 2, row2);
    return out;
}

/* Y, then X. */
Matrix4 *x2_MMathRotateMatrixYX(Matrix4 *out, Matrix4 *matrix, const Vector4 *angles) {
    const float (*m)[4] = mmathSourceMatrix(matrix);
    Vector4 c, s;
    Vector4 r0, r1, r2, r3, row0, row1, row2;

    mmathCosSin(angles, &c, &s);
    r0 = zgs_vec_row(m, 0);
    r2 = zgs_vec_row(m, 2);
    r1 = zgs_vec_row(m, 1);
    r3 = zgs_vec_row(m, 3);
    row0 = mmathTurnSub(r0, c.y, r2, s.y);
    row2 = mmathTurnAdd(r2, c.y, r0, s.y);
    row1 = mmathTurnAdd(r1, c.x, row2, s.x);
    row2 = mmathTurnSub(row2, c.x, r1, s.x);
    zgs_vec_set_row(*out, 3, r3);
    zgs_vec_set_row(*out, 0, row0);
    zgs_vec_set_row(*out, 1, row1);
    zgs_vec_set_row(*out, 2, row2);
    return out;
}

/* X, then Y, then Z. */
Matrix4 *x2_MMathRotateMatrixXYZ(Matrix4 *out, Matrix4 *matrix, const Vector4 *angles) {
    const float (*m)[4] = mmathSourceMatrix(matrix);
    Vector4 c, s;
    Vector4 r0, r1, r2, r3, row0, row1, row2, row0z;

    mmathCosSin(angles, &c, &s);
    r1 = zgs_vec_row(m, 1);
    r2 = zgs_vec_row(m, 2);
    r0 = zgs_vec_row(m, 0);
    r3 = zgs_vec_row(m, 3);
    row1 = mmathTurnAdd(r1, c.x, r2, s.x);
    row2 = mmathTurnSub(r2, c.x, r1, s.x);
    row0 = mmathTurnSub(r0, c.y, row2, s.y);
    row2 = mmathTurnAdd(row2, c.y, r0, s.y);
    row0z = mmathTurnAdd(row0, c.z, row1, s.z);
    row1 = mmathTurnSub(row1, c.z, row0, s.z);
    zgs_vec_set_row(*out, 3, r3);
    zgs_vec_set_row(*out, 2, row2);
    zgs_vec_set_row(*out, 0, row0z);
    zgs_vec_set_row(*out, 1, row1);
    return out;
}

/* Y, then X, then Z. */
Matrix4 *x2_MMathRotateMatrixYXZ(Matrix4 *out, Matrix4 *matrix, const Vector4 *angles) {
    const float (*m)[4] = mmathSourceMatrix(matrix);
    Vector4 c, s;
    Vector4 r0, r1, r2, r3, row0, row1, row2, row0z;

    mmathCosSin(angles, &c, &s);
    r0 = zgs_vec_row(m, 0);
    r2 = zgs_vec_row(m, 2);
    r1 = zgs_vec_row(m, 1);
    r3 = zgs_vec_row(m, 3);
    row0 = mmathTurnSub(r0, c.y, r2, s.y);
    row2 = mmathTurnAdd(r2, c.y, r0, s.y);
    row1 = mmathTurnAdd(r1, c.x, row2, s.x);
    row2 = mmathTurnSub(row2, c.x, r1, s.x);
    row0z = mmathTurnAdd(row0, c.z, row1, s.z);
    row1 = mmathTurnSub(row1, c.z, row0, s.z);
    zgs_vec_set_row(*out, 3, r3);
    zgs_vec_set_row(*out, 2, row2);
    zgs_vec_set_row(*out, 0, row0z);
    zgs_vec_set_row(*out, 1, row1);
    return out;
}

/* Z, then X, then Y. */
Matrix4 *x2_MMathRotateMatrixZXY(Matrix4 *out, Matrix4 *matrix, const Vector4 *angles) {
    const float (*m)[4] = mmathSourceMatrix(matrix);
    Vector4 c, s;
    Vector4 r0, r1, r2, r3, row0, row1, row2, row0y;

    mmathCosSin(angles, &c, &s);
    r0 = zgs_vec_row(m, 0);
    r1 = zgs_vec_row(m, 1);
    r2 = zgs_vec_row(m, 2);
    r3 = zgs_vec_row(m, 3);
    row0 = mmathTurnAdd(r0, c.z, r1, s.z);
    row1 = mmathTurnSub(r1, c.z, r0, s.z);
    row2 = mmathTurnSub(r2, c.x, row1, s.x);
    row1 = mmathTurnAdd(row1, c.x, r2, s.x);
    row0y = mmathTurnSub(row0, c.y, row2, s.y);
    row2 = mmathTurnAdd(row2, c.y, row0, s.y);
    zgs_vec_set_row(*out, 3, r3);
    zgs_vec_set_row(*out, 1, row1);
    zgs_vec_set_row(*out, 0, row0y);
    zgs_vec_set_row(*out, 2, row2);
    return out;
}

/* Z, then Y, then X. */
Matrix4 *x2_MMathRotateMatrixZYX(Matrix4 *out, Matrix4 *matrix, const Vector4 *angles) {
    const float (*m)[4] = mmathSourceMatrix(matrix);
    Vector4 c, s;
    Vector4 r0, r1, r2, r3, row0, row1, row2, row1x;

    mmathCosSin(angles, &c, &s);
    r1 = zgs_vec_row(m, 1);
    r0 = zgs_vec_row(m, 0);
    r2 = zgs_vec_row(m, 2);
    r3 = zgs_vec_row(m, 3);
    row1 = mmathTurnSub(r1, c.z, r0, s.z);
    row0 = mmathTurnAdd(r0, c.z, r1, s.z);
    row2 = mmathTurnAdd(r2, c.y, row0, s.y);
    row0 = mmathTurnSub(row0, c.y, r2, s.y);
    row1x = mmathTurnAdd(row1, c.x, row2, s.x);
    row2 = mmathTurnSub(row2, c.x, row1, s.x);
    zgs_vec_set_row(*out, 3, r3);
    zgs_vec_set_row(*out, 0, row0);
    zgs_vec_set_row(*out, 1, row1x);
    zgs_vec_set_row(*out, 2, row2);
    return out;
}

/* out = matrix applied to vector, all four lanes: row0 * x + row1 * y + row2 * z + row3 * w. */
Vector4 *x2_MMathApplyMatrix(Vector4 *out, Matrix4 *matrix, const Vector4 *vector) {
    zgs_vec_store(out, zgs_vec_apply(*matrix, zgs_vec_load(vector)));
    return out;
}

/*
 * out receives the product lhs x rhs in the row-vector convention of MMathApplyMatrix: row i of out is
 * rhs applied to row i of lhs. Both matrices are read before out is written. Returns out.
 */
Matrix4 *x2_MMathMulMatrix(Matrix4 *out, Matrix4 *rhs, Matrix4 *lhs) {
    zgs_vec_mul_matrix(*out, *rhs, *lhs);
    return out;
}

/* Row i of matrix times lane i of scale, all four lanes. */
Matrix4 *x2_MMathScaleMatrix(Matrix4 *out, Matrix4 *matrix, const Vector4 *scale) {
    Vector4 s = zgs_vec_load(scale);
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

/* out = matrix with rows 0..2 scaled by scale; row 3, the translation row, is copied unchanged. */
Matrix4 *x2_MMathScaleMatrixRotS(Matrix4 *out, Matrix4 *matrix, float scale) {
    Vector4 r0 = zgs_vec_row(*matrix, 0);
    Vector4 r1 = zgs_vec_row(*matrix, 1);
    Vector4 r2 = zgs_vec_row(*matrix, 2);
    Vector4 r3 = zgs_vec_row(*matrix, 3);

    zgs_vec_set_row(*out, 0, zgs_vec_scale(r0, scale));
    zgs_vec_set_row(*out, 1, zgs_vec_scale(r1, scale));
    zgs_vec_set_row(*out, 2, zgs_vec_scale(r2, scale));
    zgs_vec_set_row(*out, 3, r3);
    return out;
}

/* out = matrix scaled by scale in every row; the w of row 3 is kept. */
Matrix4 *x2_MMathScaleMatrixS(Matrix4 *out, const Matrix4 *matrix, float scale) {
    Vector4 r0 = zgs_vec_row(*matrix, 0);
    Vector4 r1 = zgs_vec_row(*matrix, 1);
    Vector4 r2 = zgs_vec_row(*matrix, 2);
    Vector4 r3 = zgs_vec_row(*matrix, 3);

    zgs_vec_set_row(*out, 0, zgs_vec_scale(r0, scale));
    zgs_vec_set_row(*out, 1, zgs_vec_scale(r1, scale));
    zgs_vec_set_row(*out, 2, zgs_vec_scale(r2, scale));
    zgs_vec_set_row(*out, 3, zgs_vec_scale_xyz(r3, scale));
    return out;
}

/* out = matrix with row 3 replaced by row0 * t.x + row1 * t.y + row2 * t.z + row3 * 1; rows 0 to 2 are
 * copied. */
Matrix4 *x2_MMathTranslateMatrix(Matrix4 *out, Matrix4 *matrix, const Vector4 *translation) {
    Vector4 t = zgs_vec_load(translation);
    Matrix4 rows;

    zgs_vec_copy_matrix(rows, *matrix);
    t.w = 1.0f;
    zgs_vec_set_row(*out, 0, zgs_vec_row(rows, 0));
    zgs_vec_set_row(*out, 1, zgs_vec_row(rows, 1));
    zgs_vec_set_row(*out, 2, zgs_vec_row(rows, 2));
    zgs_vec_set_row(*out, 3, zgs_vec_apply(rows, t));
    return out;
}

/* Pitch and yaw from source to target, roll as z of the angles, YXZ rotation over the identity;
 * a non-null position goes to row 3 with w = 1. */
Matrix4 *x2_MMathCalcLookAtMatrix(Matrix4 *out, const Vector4 *source, const Vector4 *target, const Vector4 *position,
                               float roll) {
    Vector4 angles;

    x2_MMathCalcAngle(&angles, source, target);
    angles.z = roll;
    x2_MMathRotateMatrixYXZ(out, 0, &angles);
    if (position == 0) {
        return out;
    }
    zgs_vec_set_row(*out, 3, zgs_vec_with_w(zgs_vec_load(position), 1.0f));
    return out;
}

/* out = matrix with its 3x3 block transposed (the moved elements added to zero); the fourth column and
 * row 3 are kept. */
Matrix4 *x2_MMathTransposeMatrix3(Matrix4 *out, const Matrix4 *matrix) {
    Vector4 r0 = zgs_vec_row(*matrix, 0);
    Vector4 r1 = zgs_vec_row(*matrix, 1);
    Vector4 r2 = zgs_vec_row(*matrix, 2);
    Vector4 r3 = zgs_vec_row(*matrix, 3);

    zgs_vec_set_row(*out, 0, zgs_vec_make(r0.x, 0.0f + r1.x, 0.0f + r2.x, r0.w));
    zgs_vec_set_row(*out, 1, zgs_vec_make(0.0f + r0.y, r1.y, 0.0f + r2.y, r1.w));
    zgs_vec_set_row(*out, 2, zgs_vec_make(0.0f + r0.z, 0.0f + r1.z, r2.z, r2.w));
    zgs_vec_set_row(*out, 3, r3);
    return out;
}

/* out = the full 4x4 transpose of matrix, every element added to zero. */
Matrix4 *x2_MMathTransposeMatrix(Matrix4 *out, const Matrix4 *matrix) {
    Matrix4 source;
    int row;

    zgs_vec_copy_matrix(source, *matrix);
    for (row = 0; row < 4; row++) {
        zgs_vec_set_row(*out, row,
                        zgs_vec_make(0.0f + source[0][row], 0.0f + source[1][row], 0.0f + source[2][row],
                                     0.0f + source[3][row]));
    }
    return out;
}

/* out = rotation (YX order) that turns the default direction toward target. */
Matrix4 *x2_MMathCalcMatrixVector(Matrix4 *out, const Vector4 *target) {
    Vector4 angles;

    x2_MMathCalcAngle(&angles, 0, target);
    x2_MMathRotateMatrixYX(out, 0, &angles);
    return out;
}

/* out = matrix applied to (0, 0, 1, 1): row 2 plus row 3, the transformed +Z point. */
Vector4 *x2_MMathCalcVectorMatrixZ(Vector4 *out, Matrix4 *matrix) {
    zgs_vec_store(out, zgs_vec_make(0.0f, 0.0f, 0.0f + 1.0f, 1.0f));
    x2_MMathApplyMatrix(out, matrix, out);
    return out;
}

/* out = angles from the default direction to the transformed +Z point of matrix. */
Vector4 *x2_MMathCalcAngleMatrixZ(Vector4 *out, Matrix4 *matrix) {
    Vector4 point;

    x2_MMathCalcVectorMatrixZ(&point, matrix);
    x2_MMathCalcAngle(out, 0, &point);
    return out;
}

/* Transforms point by matrix (all four lanes), divides x, y and z by w, and stores
 * divided * screenScale + screenOffset as x and y integers with 4 fraction bits, z as an integer and
 * w = 0. */
void x2_MMathRotTransPers(Vector4 *destination, const XglCamera *camera, const Matrix4 *matrix, const Vector4 *point) {
    Vector4 p = zgs_vec_apply(*matrix, zgs_vec_load(point));
    float reciprocal = zgs_vec_quotient(1.0f, p.w);
    Vector4 scale = zgs_vec_load(&camera->screen.screenScale);
    Vector4 offset = zgs_vec_load(&camera->screen.screenOffset);
    Vector4 divided = zgs_vec_scale_xyz(p, reciprocal);
    float screen[3];
    int fixed[4];

    screen[0] = divided.x * scale.x + offset.x * 1.0f;
    screen[1] = divided.y * scale.y + offset.y * 1.0f;
    screen[2] = divided.z * scale.z + offset.z * 1.0f;
    fixed[0] = zgs_vec_to_fixed(screen[0], 4);
    fixed[1] = zgs_vec_to_fixed(screen[1], 4);
    fixed[2] = zgs_vec_to_fixed(screen[2], 0);
    fixed[3] = zgs_vec_to_fixed(0.0f, 0);
    memcpy(destination, fixed, sizeof(fixed));
}

/*
 * Transforms point by matrix, projects it with the camera's screen scale and offset as
 * MMathRotTransPers does, and stores the fixed-point screen position in destination with the clip
 * mark in w: 0x8000 when x, y or z of the divided point lies outside -1 to 1, else 0. Returns that
 * mark.
 */
int x2_MMathRotTransPersClip(Vector4 *destination, const XglCamera *camera, Matrix4 *matrix, const Vector4 *point) {
    Vector4 p = zgs_vec_apply(*matrix, zgs_vec_load(point));
    float reciprocal = zgs_vec_quotient(1.0f, p.w);
    Vector4 scale = zgs_vec_load(&camera->screen.screenScale);
    Vector4 offset = zgs_vec_load(&camera->screen.screenOffset);
    Vector4 divided = zgs_vec_scale_xyz(p, reciprocal);
    float screen[3];
    int fixed[4];
    int clipped = 0;

    if (divided.x > 1.0f || divided.x < -1.0f || divided.y > 1.0f || divided.y < -1.0f || divided.z > 1.0f ||
        divided.z < -1.0f) {
        clipped = 0x8000;
    }
    screen[0] = divided.x * scale.x + offset.x * 1.0f;
    screen[1] = divided.y * scale.y + offset.y * 1.0f;
    screen[2] = divided.z * scale.z + offset.z * 1.0f;
    fixed[0] = zgs_vec_to_fixed(screen[0], 4);
    fixed[1] = zgs_vec_to_fixed(screen[1], 4);
    fixed[2] = zgs_vec_to_fixed(screen[2], 0);
    fixed[3] = clipped;
    memcpy(destination, fixed, sizeof(fixed));
    return clipped;
}

/*
 * Shortest-arc rotation quaternion from the unit vector from to the unit vector to:
 * s = sqrt(2 (1 + from.to)), xyz = (from x to) / s, w = s / 2. Nearly opposite vectors
 * (|s| < 0.01) give (0, 1, 0, 0) and return 0; otherwise returns 1.
 */
int x2_MMathQuatBetweenVectors(Vector4 *destination, const Vector4 *from, const Vector4 *to) {
    Vector4 a = zgs_vec_load(from);
    Vector4 b = zgs_vec_load(to);
    Vector4 cross;
    float sum;
    float arc;
    float reciprocal;

    sum = a.x * b.x;
    sum = sum + a.y * b.y;
    sum = sum + a.z * b.z;
    sum = sum + 1.0f;
    sum = sum + sum;
    cross.x = a.y * b.z - b.y * a.z;
    cross.y = a.z * b.x - b.z * a.x;
    cross.z = a.x * b.y - b.x * a.y;
    arc = 0.0f + zgs_vec_root(sum);
    if (__builtin_fabsf(arc) < 0.01f) {
        zgs_vec_store(destination, zgs_vec_make(0.0f, 0.0f + 1.0f, 0.0f, 0.0f));
        return 0;
    }
    /* 8 as an integer with 4 fraction bits. */
    cross.w = zgs_vec_from_fixed(8, 4) * arc;
    reciprocal = zgs_vec_quotient(1.0f, arc);
    cross.x = cross.x * reciprocal;
    cross.y = cross.y * reciprocal;
    cross.z = cross.z * reciprocal;
    zgs_vec_store(destination, cross);
    return 1;
}

/*
 * The rotation matrix of the quaternion source = (x, y, z, w), stored as four rows at destination:
 *
 *   row 0  (1 - (2yy + 2zz), 2yx + 2wz, 2zx - 2wy, 0)
 *   row 1  (2xy - 2wz, 1 - (2zz + 2xx), 2zy + 2wx, 0)
 *   row 2  (2xz + 2wy, 2yz - 2wx, 1 - (2xx + 2yy), 0)
 *   row 3  (0, 0, 0, 1)
 *
 * where 2ab is (a + a) * b. The only caller, sdvDrawAlter, passes a row block and ignores the returned
 * pointer.
 */
Vector4 *x2_MMathQuatToMatrix(Vector4 *destination, const Vector4 *source) {
    Vector4 q = zgs_vec_load(source);
    Vector4 twice = zgs_vec_add(q, q);
    Vector4 byZ = zgs_vec_scale(twice, q.z);
    Vector4 byY = zgs_vec_scale(twice, q.y);
    Vector4 byX = zgs_vec_scale(twice, q.x);
    Vector4 row0 = zgs_vec_make(0.0f, 0.0f, 0.0f, 0.0f);
    Vector4 row1 = zgs_vec_make(0.0f, 0.0f, 0.0f, 0.0f);
    Vector4 row2 = zgs_vec_make(0.0f, 0.0f, 0.0f, 0.0f);
    float sumYZ = byY.y + byZ.z;
    float sumZX = byZ.z + byX.x;
    float sumXY = byX.x + byY.y;

    row2.x = byZ.x + byY.w;
    row1.x = byY.x - byZ.w;
    row0.x = 1.0f - sumYZ;
    row2.y = byZ.y - byX.w;
    row1.y = 1.0f - sumZX;
    row0.y = byX.y + byZ.w;
    row2.z = 1.0f - sumXY;
    row1.z = byY.z + byX.w;
    row0.z = byX.z - byY.w;
    zgs_vec_store(&destination[3], zgs_vec_origin());
    zgs_vec_store(&destination[2], row2);
    zgs_vec_store(&destination[1], row1);
    zgs_vec_store(&destination[0], row0);
    return destination;
}

/* The same operations as MMathQuatToMatrix. No caller in this unit. */
Vector4 *x2_MMathQuatToMatrix_00272EC8(Vector4 *destination, const Vector4 *source) {
    return x2_MMathQuatToMatrix(destination, source);
}
