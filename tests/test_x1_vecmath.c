#include "zohar/zlog.h"
/* Checks the portable vector and quadword helpers of the Episode I code against values that
 * are computed here with plain scalar arithmetic. A standalone program: it returns non-zero
 * when a check fails. */
#include <float.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "quadword.h"
#include "vu0_macro.h"

/* The game's port header, which the build puts in front of this file, sends printf to the
 * game log. This program prints to the standard output. */
#undef printf

/* The helper headers turn contraction off for the whole file, so the expected values below
 * are computed with one rounding per operation too. */

static int checks;
static int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                                                \
        }                                                                                                              \
    } while (0)

typedef struct Vec {
    float x, y, z, w;
} Vec __attribute__((aligned(16)));

typedef float Mat[4][4] __attribute__((aligned(16)));

typedef struct IntVec {
    int32_t x, y, z, w;
} IntVec __attribute__((aligned(16)));

/* The report of a call to an address that is no microprogram routine lands here while the base
 * library is not linked into this test. Define X1_VECMATH_TEST_NO_STUB to link the real one instead. */
static int micro_reports;
#ifdef X1_VECMATH_TEST_NO_STUB
/* With the real report function, a handler counts the reports and lets the test go on. */
static bool count_report(void *user, int kind, const char *file, int line, const char *text) {
    (void)user;
    (void)kind;
    (void)file;
    (void)line;
    if (strcmp(text, "VU0 microprogram routine not ported") == 0)
        micro_reports++;
    return true;
}
#endif
#ifndef X1_VECMATH_TEST_NO_STUB
void zdbg_assert_fail(int kind, const char *file, int line, const char *text) {
    (void)kind;
    (void)file;
    (void)line;
    if (strcmp(text, "VU0 microprogram routine not ported") == 0)
        micro_reports++;
}
#endif

static int same_bits(const void *left, const void *right, size_t size) {
    return memcmp(left, right, size) == 0;
}

static int vec_is(const Vec *v, float x, float y, float z, float w) {
    Vec expected = {x, y, z, w};
    return same_bits(v, &expected, sizeof(expected));
}

static int reg_is(int reg, float x, float y, float z, float w) {
    float expected[4] = {x, y, z, w};
    return same_bits(x1_vu0_vf[reg], expected, sizeof(expected));
}

static uint32_t bits_of(float value) {
    uint32_t bits;
    memcpy(&bits, &value, 4);
    return bits;
}

/* Values whose sums and products are not exact, so that a wrong order or a fused multiply
 * and add would show. */
static const Vec A = {1.1f, -2.3f, 3.7f, 4.9f};
static const Vec B = {0.3f, 5.7f, -1.9f, 8.1f};
static const Mat M = {
    {0.9f, 0.1f, -0.3f, 0.7f},
    {-0.2f, 1.3f, 0.4f, -0.6f},
    {0.5f, -0.7f, 1.1f, 0.2f},
    {10.3f, -20.7f, 30.1f, 1.9f},
};
static const Mat N = {
    {1.7f, -0.4f, 0.3f, 0.11f},
    {0.6f, 0.8f, -1.3f, 0.13f},
    {-0.9f, 0.2f, 0.7f, 0.17f},
    {-3.3f, 4.1f, 5.9f, 0.19f},
};

/* row0 * x + row1 * y + row2 * z + row3, accumulated in that order, for one lane. */
static float transform_lane(const Mat m, int lane, float x, float y, float z) {
    float acc = m[0][lane] * x;
    float p1 = m[1][lane] * y;
    acc = acc + p1;
    float p2 = m[2][lane] * z;
    acc = acc + p2;
    float p3 = m[3][lane] * 1.0f;
    acc = acc + p3;
    return acc;
}

static void test_basic_vectors(void) {
    Vec d = {9, 9, 9, 9};

    Vu0AddVectorXYZ(&d, &A, &B);
    CHECK(vec_is(&d, A.x + B.x, A.y + B.y, A.z + B.z, A.w));
    CHECK(reg_is(3, B.x, B.y, B.z, B.w));

    Vu0SubVectorXYZ(&d, &A, &B);
    CHECK(vec_is(&d, A.x - B.x, A.y - B.y, A.z - B.z, A.w));

    Vu0SubVector(&d, &A, &B);
    CHECK(vec_is(&d, A.x - B.x, A.y - B.y, A.z - B.z, A.w - B.w));
    CHECK(reg_is(21, B.x, B.y, B.z, B.w));

    /* The destination is the first operand. */
    d = A;
    Vu0AddVectorXYZ(&d, &d, &B);
    CHECK(vec_is(&d, A.x + B.x, A.y + B.y, A.z + B.z, A.w));
    d = A;
    Vu0SubVectorXYZ(&d, &d, &B);
    CHECK(vec_is(&d, A.x - B.x, A.y - B.y, A.z - B.z, A.w));
    d = A;
    Vu0SubVector(&d, &d, &B);
    CHECK(vec_is(&d, A.x - B.x, A.y - B.y, A.z - B.z, A.w - B.w));

    /* The destination is the second operand: w still comes from the first. */
    d = B;
    Vu0AddVectorXYZ(&d, &A, &d);
    CHECK(vec_is(&d, A.x + B.x, A.y + B.y, A.z + B.z, A.w));
    d = B;
    Vu0SubVectorXYZ(&d, &A, &d);
    CHECK(vec_is(&d, A.x - B.x, A.y - B.y, A.z - B.z, A.w));
    d = B;
    Vu0SubVector(&d, &A, &d);
    CHECK(vec_is(&d, A.x - B.x, A.y - B.y, A.z - B.z, A.w - B.w));

    /* All three the same. */
    d = A;
    Vu0AddVectorXYZ(&d, &d, &d);
    CHECK(vec_is(&d, A.x + A.x, A.y + A.y, A.z + A.z, A.w));

    /* A float array as operand, as many call sites pass. */
    float array[4] __attribute__((aligned(16))) = {1, 2, 3, 4};
    Vu0AddVectorXYZ(array, array, &B);
    CHECK(array[0] == 1 + B.x && array[1] == 2 + B.y && array[2] == 3 + B.z && array[3] == 4);
}

static void test_sef_vectors(void) {
    Vec d = {9, 9, 9, 9};
    float s = 0.37f;

    Vu0SefAddVectorXYZ(&d, &A, &B);
    CHECK(vec_is(&d, A.x + B.x, A.y + B.y, A.z + B.z, A.w));
    CHECK(reg_is(2, B.x, B.y, B.z, B.w));
    Vu0SefSubVectorXYZ(&d, &A, &B);
    CHECK(vec_is(&d, A.x - B.x, A.y - B.y, A.z - B.z, A.w));
    Vu0SefMulVectorXYZ(&d, &A, &B);
    CHECK(vec_is(&d, A.x * B.x, A.y * B.y, A.z * B.z, A.w));
    Vu0SefScaleVectorXYZ(&d, &A, s);
    CHECK(vec_is(&d, A.x * s, A.y * s, A.z * s, A.w));
    Vu0SefScaleVectorXYZNI(&d, &B, s);
    CHECK(vec_is(&d, B.x * s, B.y * s, B.z * s, B.w));
    Vu0SefScaleVectorXYZ(&d, &A, 0.5f);
    CHECK(vec_is(&d, A.x * 0.5f, A.y * 0.5f, A.z * 0.5f, A.w));

    /* The scale register: the word in x, its sign extension in y. */
    Vu0SefScaleVectorXYZ(&d, &A, -2.0f);
    CHECK(vec_is(&d, A.x * -2.0f, A.y * -2.0f, A.z * -2.0f, A.w));
    CHECK(bits_of(x1_vu0_vf[2][0]) == bits_of(-2.0f) && bits_of(x1_vu0_vf[2][1]) == 0xFFFFFFFFu);
    Vu0SefScaleVectorXYZ(&d, &A, 2.0f);
    CHECK(bits_of(x1_vu0_vf[2][1]) == 0);

    /* Aliasing. */
    d = A;
    Vu0SefAddVectorXYZ(&d, &d, &B);
    CHECK(vec_is(&d, A.x + B.x, A.y + B.y, A.z + B.z, A.w));
    d = B;
    Vu0SefAddVectorXYZ(&d, &A, &d);
    CHECK(vec_is(&d, A.x + B.x, A.y + B.y, A.z + B.z, A.w));
    d = A;
    Vu0SefSubVectorXYZ(&d, &d, &B);
    CHECK(vec_is(&d, A.x - B.x, A.y - B.y, A.z - B.z, A.w));
    d = B;
    Vu0SefSubVectorXYZ(&d, &A, &d);
    CHECK(vec_is(&d, A.x - B.x, A.y - B.y, A.z - B.z, A.w));
    d = A;
    Vu0SefMulVectorXYZ(&d, &d, &B);
    CHECK(vec_is(&d, A.x * B.x, A.y * B.y, A.z * B.z, A.w));
    d = B;
    Vu0SefMulVectorXYZ(&d, &A, &d);
    CHECK(vec_is(&d, A.x * B.x, A.y * B.y, A.z * B.z, A.w));
    d = A;
    Vu0SefScaleVectorXYZ(&d, &d, s);
    CHECK(vec_is(&d, A.x * s, A.y * s, A.z * s, A.w));
    d = A;
    Vu0SefScaleVectorXYZNI(&d, &d, s);
    CHECK(vec_is(&d, A.x * s, A.y * s, A.z * s, A.w));

    /* Integers to floats on all four lanes. 16777217 is not a float: it rounds. */
    IntVec integers = {7, -3, 16777217, INT32_MIN};
    Vec converted = {0, 0, 0, 0};
    Vu0SefIntToFloatVector(&converted, &integers);
    CHECK(vec_is(&converted, 7.0f, -3.0f, (float)16777217, -2147483648.0f));
    union {
        IntVec i;
        Vec f;
    } both = {{-100, 0, INT32_MAX, 12345}};
    Vu0SefIntToFloatVector(&both, &both);
    CHECK(vec_is(&both.f, -100.0f, 0.0f, (float)INT32_MAX, 12345.0f));
}

static void test_sef_state(void) {
    Vu0SefSetInverseView(&M);
    for (int row = 0; row < 4; row++)
        CHECK(same_bits(x1_vu0_vf[16 + row], M[row], 16));
    Vu0SefSetRotation(&N);
    for (int row = 0; row < 3; row++)
        CHECK(same_bits(x1_vu0_vf[13 + row], N[row], 16));
    /* The fourth row of the rotation is not loaded: vf16 still holds the inverse view. */
    CHECK(same_bits(x1_vu0_vf[16], M[0], 16));

    float w = 0.7f, h = 1.3f;
    Vec p = {10.1f, 20.2f, 30.3f, 40.4f};

    Vu0SefQuadCornersXY(w, h, &p);
    CHECK(reg_is(5, p.x, p.y, p.z, p.w));
    CHECK(reg_is(1, p.x - w, p.y + h, p.z, p.w));
    CHECK(reg_is(2, p.x + w, p.y + h, p.z, p.w));
    CHECK(reg_is(3, p.x - w, p.y - h, p.z, p.w));
    CHECK(reg_is(4, p.x + w, p.y - h, p.z, p.w));
    CHECK(x1_vu0_vf[6][0] == w && x1_vu0_vf[7][0] == h);

    Vu0SefQuadCornersXZ(w, h, &p);
    CHECK(reg_is(1, p.x - w, p.y, p.z + h, p.w));
    CHECK(reg_is(2, p.x + w, p.y, p.z + h, p.w));
    CHECK(reg_is(3, p.x - w, p.y, p.z - h, p.w));
    CHECK(reg_is(4, p.x + w, p.y, p.z - h, p.w));

    Vu0SefQuadCornersYZ(w, h, &p);
    CHECK(reg_is(1, p.x, p.y - w, p.z + h, p.w));
    CHECK(reg_is(2, p.x, p.y + w, p.z + h, p.w));
    CHECK(reg_is(3, p.x, p.y - w, p.z - h, p.w));
    CHECK(reg_is(4, p.x, p.y + w, p.z - h, p.w));
}

static void test_matrices(void) {
    Vec d = {9, 9, 9, 9};
    Vec e;

    Vu0ApplyMatrixXYZ(&d, M, &A);
    e.x = transform_lane(M, 0, A.x, A.y, A.z);
    e.y = transform_lane(M, 1, A.x, A.y, A.z);
    e.z = transform_lane(M, 2, A.x, A.y, A.z);
    CHECK(vec_is(&d, e.x, e.y, e.z, A.w));
    /* The matrix stays in vf27..vf30 afterwards. */
    for (int row = 0; row < 4; row++)
        CHECK(same_bits(x1_vu0_vf[27 + row], M[row], 16));

    d = A;
    Vu0ApplyMatrixXYZ(&d, &M, &d);
    CHECK(vec_is(&d, e.x, e.y, e.z, A.w));

    /* The 3x3 part only: the z term is added last and reads z before the result lands. */
    float e33[3];
    for (int lane = 0; lane < 3; lane++) {
        float acc = M[0][lane] * A.x;
        float p1 = M[1][lane] * A.y;
        acc = acc + p1;
        float p2 = M[2][lane] * A.z;
        e33[lane] = acc + p2;
    }
    d = (Vec){9, 9, 9, 9};
    Vu0ApplyMatrix33XYZ(&d, M, &A);
    CHECK(vec_is(&d, e33[0], e33[1], e33[2], A.w));
    d = A;
    Vu0ApplyMatrix33XYZ(&d, M, &d);
    CHECK(vec_is(&d, e33[0], e33[1], e33[2], A.w));

    /* Two matrices in a row. */
    Vec e2;
    e2.x = transform_lane(N, 0, e.x, e.y, e.z);
    e2.y = transform_lane(N, 1, e.x, e.y, e.z);
    e2.z = transform_lane(N, 2, e.x, e.y, e.z);
    d = (Vec){9, 9, 9, 9};
    Vu0ApplyMatrix2XYZ(&d, M, N, &A);
    CHECK(vec_is(&d, e2.x, e2.y, e2.z, A.w));
    d = A;
    Vu0ApplyMatrix2XYZ(&d, M, N, &d);
    CHECK(vec_is(&d, e2.x, e2.y, e2.z, A.w));
    for (int row = 0; row < 4; row++)
        CHECK(same_bits(x1_vu0_vf[27 + row], N[row], 16));

    Mat unit;
    memset(unit, 0xAA, sizeof(unit));
    Vu0UnitMatrix(unit);
    for (int row = 0; row < 4; row++)
        for (int column = 0; column < 4; column++)
            CHECK(bits_of(unit[row][column]) == bits_of(row == column ? 1.0f : 0.0f));

    d = (Vec){9, 9, 9, 9};
    Vu0SetOrigin(&d);
    CHECK(vec_is(&d, 0.0f, 0.0f, 0.0f, 1.0f));
    CHECK(reg_is(0, 0.0f, 0.0f, 0.0f, 1.0f));
}

/* The expected screen point and clip flags, computed lane by lane. */
static int expected_screen_point(const Mat m, const Vec *scale, const Vec *translation, const Vec *v, IntVec *out) {
    float p[4];
    for (int lane = 0; lane < 4; lane++)
        p[lane] = transform_lane(m, lane, v->x, v->y, v->z);

    float limit = p[3] < 0.0f ? -p[3] : p[3];
    int flags = 0;
    if (p[0] > limit)
        flags |= 1;
    if (p[0] < -limit)
        flags |= 2;
    if (p[1] > limit)
        flags |= 4;
    if (p[1] < -limit)
        flags |= 8;
    if (p[2] > limit)
        flags |= 16;
    if (p[2] < -limit)
        flags |= 32;

    float q;
    if (p[3] == 0.0f)
        q = (bits_of(p[3]) & 0x80000000u) ? -FLT_MAX : FLT_MAX;
    else
        q = 1.0f / p[3];

    const float *s = &scale->x;
    const float *t = &translation->x;
    int32_t fixed[4];
    for (int lane = 0; lane < 4; lane++) {
        float projected = p[lane] * q;
        float acc = t[lane] * 1.0f;
        float product = projected * s[lane];
        float screen = acc + product;
        float scaled = lane == 2 ? screen : screen * 16.0f;
        if (scaled != scaled)
            fixed[lane] = (bits_of(screen) & 0x80000000u) ? INT32_MIN : INT32_MAX;
        else if (scaled >= 2147483648.0f)
            fixed[lane] = INT32_MAX;
        else if (scaled <= -2147483648.0f)
            fixed[lane] = INT32_MIN;
        else
            fixed[lane] = (int32_t)scaled;
    }
    out->x = fixed[0];
    out->y = fixed[1];
    out->z = fixed[2];
    out->w = 0;
    return flags;
}

static void test_current_matrix(void) {
    Mat read_back;
    Vec d = {9, 9, 9, 9};

    Vu0SetCurrentMatrix(M);
    for (int row = 0; row < 4; row++)
        CHECK(same_bits(x1_vu0_vf[27 + row], M[row], 16));
    memset(read_back, 0, sizeof(read_back));
    Vu0GetCurrentMatrix(read_back);
    CHECK(same_bits(read_back, M, sizeof(Mat)));

    Vu0ApplyCurrentMatrix(&d, &A);
    CHECK(vec_is(&d, transform_lane(M, 0, A.x, A.y, A.z), transform_lane(M, 1, A.x, A.y, A.z),
                 transform_lane(M, 2, A.x, A.y, A.z), transform_lane(M, 3, A.x, A.y, A.z)));
    Vec expected = d;
    d = A;
    Vu0ApplyCurrentMatrix(&d, &d);
    CHECK(same_bits(&d, &expected, 16));

    Vec scale = {320.3f, -224.7f, 8388607.5f, 1.0f};
    Vec translation = {2048.1f, 2048.9f, 8388608.0f, 0.5f};
    Vu0SetViewScaleTranslation(&scale, &translation);
    CHECK(same_bits(x1_vu0_vf[25], &scale, 16));
    CHECK(same_bits(x1_vu0_vf[26], &translation, 16));

    /* A perspective-like matrix so that w varies and the flags vary. */
    static const Mat P = {
        {1.3f, 0.0f, 0.0f, 0.0f},
        {0.0f, 1.7f, 0.0f, 0.0f},
        {0.0f, 0.0f, -1.01f, -1.0f},
        {0.1f, -0.2f, -0.3f, 0.0f},
    };
    static const Vec points[] = {
        {0.1f, 0.2f, -5.0f, 1.0f},                                     /* inside */
        {9.0f, 0.2f, -5.0f, 1.0f},                                     /* right of the volume */
        {-9.0f, -8.0f, -5.0f, 1.0f},                                   /* left and below */
        {0.1f, 7.5f, -5.0f, 77.0f},                                    /* above, and the w of the vector is not used */
        {0.1f, 0.2f, 5.0f, 1.0f},                                      /* behind the eye: negative w */
        {0.1f, 0.2f, -0.01f, 1.0f},                                    /* nearer than the near plane */
        {0.1f, 0.2f, -100.0f, 1.0f},                                   /* beyond the far plane */
        {0.5f, 0.5f, 0.0f, 1.0f},                                      /* w of exactly zero: the division saturates */
        {-0.5f, 0.5f, 0.0f, 1.0f},   {1.0e30f, -1.0e30f, -2.0f, 1.0f}, /* the conversion saturates */
    };
    Vu0SetCurrentMatrix(P);
    int seen_flags = 0;
    for (size_t i = 0; i < sizeof(points) / sizeof(points[0]); i++) {
        IntVec out = {-1, -1, -1, -1};
        IntVec want;
        int flags = -1;
        int want_flags = expected_screen_point(P, &scale, &translation, &points[i], &want);
        Vu0CurrentRotTransPersClip(flags, &out, &points[i]);
        CHECK(flags == want_flags);
        CHECK(same_bits(&out, &want, 16));
        seen_flags |= flags;

        /* The destination is the source. */
        union {
            Vec f;
            IntVec i;
        } both;
        both.f = points[i];
        flags = -1;
        Vu0CurrentRotTransPersClip(flags, &both, &both);
        CHECK(flags == want_flags);
        CHECK(same_bits(&both.i, &want, 16));
    }
    /* The points above reach every one of the six judgements. */
    CHECK(seen_flags == 0x3f);

    /* With the first matrix: plain numbers, checked against the same scalar model. */
    Vu0SetCurrentMatrix(M);
    IntVec out = {-1, -1, -1, -1}, want;
    int flags = -1;
    int want_flags = expected_screen_point(M, &scale, &translation, &A, &want);
    Vu0CurrentRotTransPersClip(flags, &out, &A);
    CHECK(flags == want_flags);
    CHECK(same_bits(&out, &want, 16));

    /* Two blocks of four rows into vf12..vf19. */
    Mat clip[2];
    memcpy(clip[0], M, sizeof(Mat));
    memcpy(clip[1], N, sizeof(Mat));
    Vu0SetClipMatrices(clip);
    for (int row = 0; row < 4; row++) {
        CHECK(same_bits(x1_vu0_vf[12 + row], M[row], 16));
        CHECK(same_bits(x1_vu0_vf[16 + row], N[row], 16));
    }
}

static void test_conversions(void) {
    CHECK(x1_vu0_float_to_fixed(1.9f, 0) == 1);
    CHECK(x1_vu0_float_to_fixed(-1.9f, 0) == -1);
    CHECK(x1_vu0_float_to_fixed(1.96875f, 4) == 31);
    CHECK(x1_vu0_float_to_fixed(-1.96875f, 4) == -31);
    CHECK(x1_vu0_float_to_fixed(0.999f, 4) == 15);
    CHECK(x1_vu0_float_to_fixed(-0.03f, 4) == 0);
    CHECK(x1_vu0_float_to_fixed(1.0f, 12) == 4096);
    CHECK(x1_vu0_float_to_fixed(-0.5f, 15) == -16384);
    CHECK(x1_vu0_float_to_fixed(2147483648.0f, 0) == INT32_MAX);
    CHECK(x1_vu0_float_to_fixed(-2147483648.0f, 0) == INT32_MIN);
    CHECK(x1_vu0_float_to_fixed(2147483520.0f, 0) == 2147483520);
    CHECK(x1_vu0_float_to_fixed(134217728.0f, 4) == INT32_MAX);
    CHECK(x1_vu0_float_to_fixed(-134217728.0f, 4) == INT32_MIN);
    CHECK(x1_vu0_float_to_fixed(FLT_MAX, 15) == INT32_MAX);
    CHECK(x1_vu0_float_to_fixed(-FLT_MAX, 15) == INT32_MIN);
    CHECK(x1_vu0_float_to_fixed(x1_bits_float(0x7FC00000u), 0) == INT32_MAX);
    CHECK(x1_vu0_float_to_fixed(x1_bits_float(0xFFC00000u), 4) == INT32_MIN);
    CHECK(x1_vu0_fixed_to_float(5, 0) == 5.0f);
    CHECK(x1_vu0_fixed_to_float(-24, 4) == -1.5f);
    CHECK(x1_vu0_fixed_to_float(4096, 12) == 1.0f);
    CHECK(x1_vu0_fixed_to_float(-16384, 15) == -0.5f);
}

static void test_distance(void) {
    float result = -1.0f;
    float dx = B.x - A.x, dy = B.y - A.y, dz = B.z - A.z;
    float xx = dx * dx, yy = dy * dy, zz = dz * dz;
    float sum = xx + zz;
    sum = sum + yy;
    Vu0DistanceSquaredXYZ(result, &A, &B);
    CHECK(bits_of(result) == bits_of(sum));
    /* vf10 keeps the difference squared and the w of the first operand. */
    CHECK(reg_is(10, sum, yy, zz, A.w));
    Vu0DistanceSquaredXYZ(result, &A, &A);
    CHECK(result == 0.0f);
}

static void test_micro_calls(void) {
    Vec marker = {123.25f, 1, 2, 3};
    float result;
    int before;

    /* Sine and cosine are routines of the resident program: argument in vf4, result in vf1.
     * The values are those of the routine's polynomial, within a few units in the last place
     * of the library's. No report. */
    memcpy(x1_vu0_vf[1], &marker, 16);
    before = micro_reports;
    result = 0.0f;
    Vu0Sin(result, 0.75f);
    CHECK(micro_reports == before);
    CHECK(result > 0.6816386f && result < 0.6816390f);
    CHECK(x1_vu0_vf[4][0] == 0.75f);
    /* Only lane x of the result register is written. */
    CHECK(x1_vu0_vf[1][0] == result && x1_vu0_vf[1][1] == 1 && x1_vu0_vf[1][2] == 2 && x1_vu0_vf[1][3] == 3);

    result = 0.0f;
    Vu0Cos(result, -0.25f);
    CHECK(micro_reports == before);
    CHECK(result > 0.9689122f && result < 0.9689126f);
    /* The cosine is the sine of the angle plus a quarter turn, which stays in vf4. */
    CHECK(x1_vu0_vf[4][0] == -0.25f + 1.5707963268f);

    /* The entries by address: the start address register holds the address / 8. */
    float angle = 1.5f;
    result = 0.0f;
    Vu0CallMicroResult(result, X1_VU0_MICRO_SIN / 8, angle);
    CHECK(micro_reports == before);
    CHECK(x1_vu0_cmsar0 == X1_VU0_MICRO_SIN / 8 && x1_vu0_vf[4][0] == 1.5f);
    CHECK(result > 0.9974948f && result < 0.9974952f);

    /* An integer argument and result carry the same bits. */
    int32_t word_argument = (int32_t)bits_of(1.5f);
    int32_t word_result = 0;
    Vu0CallMicroResult(word_result, X1_VU0_MICRO_SIN / 8, word_argument);
    CHECK((uint32_t)word_result == bits_of(result));

    /* The current matrix of the program is vf28..vf31. Unit sets the identity, a vector
     * argument in vf4 scales its columns, an angle in vf4 rotates it. */
    Vu0CallMicro(X1_VU0_MICRO_MATRIX_STACK_UNIT / 8);
    CHECK(micro_reports == before);
    CHECK(x1_vu0_cmsar0 == X1_VU0_MICRO_MATRIX_STACK_UNIT / 8);
    CHECK(reg_is(28, 1, 0, 0, 0) && reg_is(29, 0, 1, 0, 0) && reg_is(30, 0, 0, 1, 0) && reg_is(31, 0, 0, 0, 1));
    Vu0CallMicroVector(X1_VU0_MICRO_MATRIX_STACK_SCALE / 8, &B);
    CHECK(micro_reports == before);
    CHECK(x1_vu0_cmsar0 == X1_VU0_MICRO_MATRIX_STACK_SCALE / 8 && reg_is(4, B.x, B.y, B.z, B.w));
    /* A zero times a negative factor is a negative zero. */
    CHECK(reg_is(28, B.x, 0, 0, 0) && reg_is(29, 0, B.y, 0, 0) && reg_is(30, -0.0f, -0.0f, B.z, -0.0f) &&
          reg_is(31, 0, 0, 0, B.w));
    Vu0CallMicro(X1_VU0_MICRO_MATRIX_STACK_UNIT / 8);
    float turn = 0.5f;
    Vu0CallMicroArgument(X1_VU0_MICRO_MATRIX_STACK_ROT_Z / 8, turn);
    CHECK(micro_reports == before);
    CHECK(x1_vu0_cmsar0 == X1_VU0_MICRO_MATRIX_STACK_ROT_Z / 8);
    float sine = 0.0f, cosine = 0.0f;
    Vu0Sin(sine, 0.5f);
    Vu0Cos(cosine, 0.5f);
    CHECK(reg_is(28, cosine, sine, 0, 0) && reg_is(29, 0.0f - sine, cosine, 0, 0) && reg_is(30, 0, 0, 1, 0));

    /* An address that is not an entry of the program is reported and changes no register. */
    unsigned int entry = 0x1230 >> 3;
    memcpy(x1_vu0_vf[1], &marker, 16);
    before = micro_reports;
    Vu0CallMicro(entry);
    CHECK(micro_reports == before + 1);
    CHECK(x1_vu0_cmsar0 == entry);

    before = micro_reports;
    Vu0CallMicroArgument(entry + 1, angle);
    CHECK(micro_reports == before + 1);
    CHECK(x1_vu0_cmsar0 == entry + 1 && x1_vu0_vf[4][0] == 1.5f);

    before = micro_reports;
    Vu0CallMicroVector(entry + 2, &B);
    CHECK(micro_reports == before + 1);
    CHECK(x1_vu0_cmsar0 == entry + 2 && reg_is(4, B.x, B.y, B.z, B.w));

    before = micro_reports;
    result = 0.0f;
    Vu0CallMicroResult(result, entry + 3, angle);
    CHECK(micro_reports == before + 1);
    CHECK(x1_vu0_cmsar0 == entry + 3 && x1_vu0_vf[4][0] == 1.5f && result == 123.25f);
    CHECK(reg_is(1, 123.25f, 1, 2, 3));
}

static void fill(void *memory, size_t size, unsigned seed) {
    unsigned char *bytes = memory;
    for (size_t i = 0; i < size; i++)
        bytes[i] = (unsigned char)(seed + i * 7u + (i >> 3));
}

static void test_quadwords(void) {
    unsigned char source[64 + 16], destination[64 + 16], expected[64 + 16];

    /* The 128-bit value is little-endian. */
    fill(source, sizeof(source), 3);
    x1_quadword q = x1_quadword_load(source);
    uint64_t lo = 0, hi = 0;
    for (int i = 7; i >= 0; i--) {
        lo = (lo << 8) | source[i];
        hi = (hi << 8) | source[8 + i];
    }
    CHECK(q.lo == lo && q.hi == hi);
    CHECK(sizeof(x1_quadword) == 16);

    memset(destination, 0x55, sizeof(destination));
    QuadwordCopy(destination, source);
    CHECK(same_bits(destination, source, 16) && destination[16] == 0x55);

    /* One byte off any alignment. */
    memset(destination, 0x55, sizeof(destination));
    QuadwordCopy(destination + 1, source + 3);
    CHECK(same_bits(destination + 1, source + 3, 16) && destination[0] == 0x55 && destination[17] == 0x55);

    memset(destination, 0x55, sizeof(destination));
    QuadwordCopyT0(destination, source);
    CHECK(same_bits(destination, source, 16) && destination[16] == 0x55);

    /* Overlap: the 16 bytes are read before they are written. */
    memcpy(destination, source, sizeof(source));
    QuadwordCopy(destination + 4, destination);
    CHECK(same_bits(destination + 4, source, 16) && same_bits(destination, source, 4));
    memcpy(destination, source, sizeof(source));
    QuadwordCopyT0(destination, destination);
    CHECK(same_bits(destination, source, sizeof(source)));

    memset(destination, 0x55, sizeof(destination));
    QuadwordZero(destination);
    memset(expected, 0, 16);
    CHECK(same_bits(destination, expected, 16) && destination[16] == 0x55);

    memset(destination, 0x55, sizeof(destination));
    QuadwordZeroMatrix(destination);
    memset(expected, 0, 64);
    CHECK(same_bits(destination, expected, 64) && destination[64] == 0x55);

    memset(destination, 0x55, sizeof(destination));
    QuadwordCopyMatrix(destination, source);
    CHECK(same_bits(destination, source, 64) && destination[64] == 0x55);

    memset(destination, 0x55, sizeof(destination));
    QuadwordCopyMatrixT0(destination, source);
    CHECK(same_bits(destination, source, 64) && destination[64] == 0x55);

    /* A matrix copied one row up over itself. Row by row, the first row runs through all
     * four. With all loads first, every row moves up intact. */
    memcpy(destination, source, sizeof(source));
    QuadwordCopyMatrix(destination + 16, destination);
    for (int row = 0; row < 5; row++)
        CHECK(same_bits(destination + row * 16, source, 16));
    memcpy(destination, source, sizeof(source));
    QuadwordCopyMatrixT0(destination + 16, destination);
    CHECK(same_bits(destination, source, 16) && same_bits(destination + 16, source, 64));

    /* A float matrix through the array type the call sites use. */
    Mat copy;
    QuadwordCopyMatrix(copy, M);
    CHECK(same_bits(copy, M, sizeof(Mat)));
    QuadwordCopyMatrixT0(&copy, &N);
    CHECK(same_bits(copy, N, sizeof(Mat)));

    Mat merged;
    memset(merged, 0, sizeof(merged));
    QuadwordMergeMatrixPosition(merged, M, &A);
    CHECK(same_bits(merged, M, 48) && same_bits(merged[3], &A, 16));
    /* The position is a row of the destination that the copy overwrites: it is read first. */
    memcpy(merged, N, sizeof(Mat));
    QuadwordMergeMatrixPosition(merged, M, merged[0]);
    CHECK(same_bits(merged, M, 48) && same_bits(merged[3], N[0], 16));

    Vec xyz = {9, 9, 9, 77.5f};
    QuadwordCopyXyzT0(&xyz, &A);
    CHECK(vec_is(&xyz, A.x, A.y, A.z, 77.5f));
    memcpy(destination, source, sizeof(source));
    QuadwordCopyXyzT0(destination + 4, destination);
    CHECK(same_bits(destination + 4, source, 12) && same_bits(destination, source, 4) &&
          same_bits(destination + 16, source + 16, 16));

    /* Signed, little-endian, from an odd address. */
    unsigned char raw[9] = {0xEE, 0x78, 0x56, 0x34, 0x12, 0xFE, 0xFF, 0xFF, 0xFF};
    int word = 0;
    LoadWordUnaligned(word, raw + 1);
    CHECK(word == 0x12345678);
    LoadWordUnaligned(word, &raw[5]);
    CHECK(word == -2);
    x1_s64 wide = 0;
    LoadWordUnaligned(wide, raw + 5);
    CHECK(wide == -2);
}

static void test_copy_loops(void) {
    unsigned char source[64 * 3 + 16], destination[64 * 3 + 16];
    fill(source, sizeof(source), 91);

    memset(destination, 0x55, sizeof(destination));
    {
        void *d = destination;
        const void *s = source;
        int count = 5;
        QuadwordCopyArray(d, s, count);
        CHECK(count == 0);
        CHECK(d == (void *)(destination + 80) && s == (const void *)(source + 80));
        CHECK(same_bits(destination, source, 80) && destination[80] == 0x55);
    }

    memset(destination, 0x55, sizeof(destination));
    {
        x1_quadword *d = (x1_quadword *)destination;
        const float *s = (const float *)source;
        int count = 1;
        QuadwordCopyArray(d, s, count);
        CHECK(count == 0 && (unsigned char *)d == destination + 16 && (const unsigned char *)s == source + 16);
        CHECK(same_bits(destination, source, 16) && destination[16] == 0x55);
    }

    memset(destination, 0x55, sizeof(destination));
    {
        void *d = destination;
        const void *s = source;
        int count = 3;
        QuadwordCopyMatrixArray(d, s, count);
        CHECK(count == 0);
        CHECK(d == (void *)(destination + 192) && s == (const void *)(source + 192));
        CHECK(same_bits(destination, source, 192) && destination[192] == 0x55);
    }

    /* Forward over itself by one quadword: the first quadword repeats, as a forward loop does. */
    memcpy(destination, source, sizeof(source));
    {
        unsigned char *d = destination + 16;
        unsigned char *s = destination;
        unsigned int count = 4;
        QuadwordCopyArray(d, s, count);
        for (int i = 0; i < 5; i++)
            CHECK(same_bits(destination + i * 16, source, 16));
    }
}

/* A call site that passes an integer which holds an address. */
static void test_integer_address(void) {
#ifndef X1_VECMATH_STRICT_ADDRESSES
    Vec d = {9, 9, 9, 9};
    Vec from = A;
    uintptr_t destination_address = (uintptr_t)&d;
    uintptr_t source_address = (uintptr_t)&from;
    QuadwordCopy(destination_address, source_address);
    CHECK(same_bits(&d, &A, 16));
    Vec pair[2] = {A, B};
    uintptr_t pair_address = (uintptr_t)pair;
    QuadwordZero(pair_address + 16);
    CHECK(vec_is(&pair[0], A.x, A.y, A.z, A.w) && vec_is(&pair[1], 0.0f, 0.0f, 0.0f, 0.0f));
    Vu0AddVectorXYZ(destination_address, source_address, &B);
    CHECK(vec_is(&d, A.x + B.x, A.y + B.y, A.z + B.z, A.w));
#endif
}

/* The cross product halves, the integer registers, the clipping flag as a control register
 * and the word shuffles of quadwords. */
static void test_cross_and_registers(void) {
    /* vopmula then vopmsub with the operands swapped is the cross product A x B. Each lane
     * is one product minus another, with one rounding per operation. */
    x1_vu0_lqc2(1, &A);
    x1_vu0_lqc2(2, &B);
    x1_vu0_acc[3] = 77.0f;
    x1_vu0_vopmula(X1_VU0_XYZ, 1, 2);
    {
        float px = A.y * B.z;
        float py = A.z * B.x;
        float pz = A.x * B.y;
        float expected[4] = {px, py, pz, 77.0f};
        CHECK(same_bits(x1_vu0_acc, expected, 16));
        x1_vu0_vopmsub(X1_VU0_XYZ, 1, 2, 1);
        float qx = B.y * A.z;
        float qy = B.z * A.x;
        float qz = B.x * A.y;
        CHECK(reg_is(1, px - qx, py - qy, pz - qz, A.w));
    }

    /* viaddi keeps 16 bits and never writes register 0. vmfir sign extends. */
    x1_vu0_viaddi(5, 0, 8);
    CHECK(x1_vu0_vi[5] == 8);
    x1_vu0_viaddi(5, 5, -16);
    CHECK(x1_vu0_vi[5] == 0xFFF8u);
    x1_vu0_viaddi(0, 5, 3);
    CHECK(x1_vu0_vi[0] == 0);
    x1_vu0_lqc2(6, &A);
    x1_vu0_vmfir(X1_VU0_X | X1_VU0_W, 6, 5);
    {
        int32_t lanes[4];
        memcpy(lanes, x1_vu0_vf[6], 16);
        CHECK(lanes[0] == -8 && lanes[3] == -8);
        CHECK(bits_of(x1_vu0_vf[6][1]) == bits_of(A.y) && bits_of(x1_vu0_vf[6][2]) == bits_of(A.z));
    }
    /* The integer 8 with 4 fraction bits is 0.5. */
    x1_vu0_viaddi(5, 0, 8);
    x1_vu0_vmfir(X1_VU0_X, 6, 5);
    x1_vu0_vitof(X1_VU0_X, 6, 6, 4);
    CHECK(x1_vu0_vf[6][0] == 0.5f);
    x1_vu0_viaddi(5, 0, 0);

    /* The clipping flag keeps 24 bits. */
    x1_vu0_ctc2_clip(0xFFFFFFFFu);
    CHECK(x1_vu0_cfc2_clip() == 0x00FFFFFFu);
    x1_vu0_ctc2_clip(0);
    CHECK(x1_vu0_cfc2_clip() == 0);
    {
        Vec inside = {0.5f, -0.5f, 0.25f, 3.0f};
        Vec outside = {1.5f, -2.0f, 0.25f, 3.0f};
        x1_vu0_lqc2(7, &inside);
        x1_vu0_vclipw(7, 0);
        CHECK(x1_vu0_cfc2_clip() == 0);
        x1_vu0_lqc2(7, &outside);
        x1_vu0_vclipw(7, 0);
        CHECK(x1_vu0_cfc2_clip() == (1u | 8u));
        x1_vu0_ctc2_clip(0);
    }

    /* The whole register as a quadword and back. */
    {
        x1_quadword q;
        Vec back;
        x1_vu0_lqc2(8, &B);
        q = x1_vu0_qmfc2(8);
        CHECK(same_bits(&q, &B, 16));
        x1_vu0_qmtc2(9, q);
        x1_vu0_sqc2(9, &back);
        CHECK(same_bits(&back, &B, 16));
    }

    /* The word shuffles, on words that name their place. */
    {
        uint32_t s_words[4] = {0x50, 0x51, 0x52, 0x53};
        uint32_t t_words[4] = {0x70, 0x71, 0x72, 0x73};
        uint32_t out[4];
        x1_quadword rs = x1_quadword_load(s_words);
        x1_quadword rt = x1_quadword_load(t_words);
        x1_quadword rd;

        rd = x1_quadword_pextlw(rs, rt);
        x1_quadword_store(out, rd);
        CHECK(out[0] == 0x70 && out[1] == 0x50 && out[2] == 0x71 && out[3] == 0x51);
        rd = x1_quadword_pextuw(rs, rt);
        x1_quadword_store(out, rd);
        CHECK(out[0] == 0x72 && out[1] == 0x52 && out[2] == 0x73 && out[3] == 0x53);
        rd = x1_quadword_pcpyld(rs, rt);
        x1_quadword_store(out, rd);
        CHECK(out[0] == 0x70 && out[1] == 0x71 && out[2] == 0x50 && out[3] == 0x51);
        rd = x1_quadword_pcpyud(rs, rt);
        x1_quadword_store(out, rd);
        CHECK(out[0] == 0x52 && out[1] == 0x53 && out[2] == 0x72 && out[3] == 0x73);
    }
}

int main(void) {
#ifdef X1_VECMATH_TEST_NO_STUB
    zdbg_set_assert_handler(count_report, 0);
#endif
    /* Register 0 is the constant before anything ran. */
    CHECK(reg_is(0, 0.0f, 0.0f, 0.0f, 1.0f));

    test_basic_vectors();
    test_sef_vectors();
    test_sef_state();
    test_matrices();
    test_current_matrix();
    test_conversions();
    test_distance();
    test_micro_calls();
    test_quadwords();
    test_copy_loops();
    test_integer_address();
    test_cross_and_registers();

    CHECK(reg_is(0, 0.0f, 0.0f, 0.0f, 1.0f));

    printf("test_x1_vecmath: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
