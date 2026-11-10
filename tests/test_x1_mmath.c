/* The game math library (m_math.c) and the line, culling and clip tests of face_point.c.
 *
 * Every result is compared with a reference that is computed here in double precision from
 * the documented operation, or bit for bit where the operation is exact. The program runs in
 * the float mode of the game threads. A standalone program: it returns non-zero when a check
 * fails.
 *
 * A matrix in memory is four rows of four floats. The vector unit holds one row per register
 * and treats it as a column, so a vector v is transformed as row0 * v.x + row1 * v.y +
 * row2 * v.z + row3 * v.w.
 *
 * face_point.c is compiled as a part of this file, which gives the checks access to its
 * static clip tests and to the list of culling volumes. Two statements of that file outside
 * the part that is checked here do not pass the compiler policy for game code yet: a call
 * of a function that no header declares and an address kept in a 32-bit integer. The
 * declaration and the pragma below let the file compile here.
 *
 * Built by hand with the flags of the game code:
 *   tests/test_x1_mmath.c games/x1/src/main/m_math.c games/x1/src/main/xgl_2.c
 *   games/x1/port/x1_vecmath.c games/x1/port/x1_random.c games/x1/port/x1_compat.c
 * and the base libraries. */
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "xgl_2.h"
#include "main/xgl_studio.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "zohar/zrt.h"

void x1_nmlModelSetMapLastEntry(int map, int entry);

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wint-to-pointer-cast"
#include "../games/x1/src/main/face_point.c"
#pragma clang diagnostic pop

#undef printf

#define PI 3.14159265358979323846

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

/* ---- Stand-ins for the parts of the game that are not ported ---- */

const Vector4 x1_McMathUnitVector = {0.0f, 0.0f, 0.0f, 1.0f};
const float x1_McMathUnitMatrix[4][4] = {
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};

/* The effect library's table arc tangent. The math library only passes values through it,
 * so the library function stands in, and the references below call it too. */
static int atan2_calls;
float x1_srsAtan2(float x, float y) {
    atan2_calls++;
    return atan2f(x, y);
}

/* The studio: one camera for every sub window, or none. */
static StudioCamera test_camera;
static int camera_present = 1;
StudioCamera *x1_xglStudioGetActiveCamera(void) {
    return camera_present ? &test_camera : 0;
}
StudioCamera *x1_xglStudioSelectGetActiveCamera(int index) {
    (void)index;
    return camera_present ? &test_camera : 0;
}

StudioCamera *x1_xglStudioGetCamera2(int index) {
    (void)index;
    return &test_camera;
}

int x1_g_aSubWindow[SUB_WINDOW_COUNT];
const char x1_nmlEmptyName[4] = "";
s32 cullingExistFlag[1];
void x1_nmlModelSetMapLastEntry(int map, int entry) {
    (void)map;
    (void)entry;
}

/* The render state, which the vector math file reads for its screen functions. */
struct {
    unsigned char unmodeled_00[4];
    short width;
    short height;
    unsigned char unmodeled_08[0x54];
} x1_sRender;

/* ---- The functions of the math library, which no shared header declares ---- */

float x1_MMathMakeRandom(void);
float x1_MMathMakeRandom2PI(void);
float x1_MMathCalcRotNear(float first, float second);
float x1_MMathCalcRotFar(float first, float second);
float *x1_MMathCalcHermite(float *destination, float parameter, HermiteVector *tangent_first,
                           HermiteVector *tangent_second, HermiteVector *endpoint_first,
                           HermiteVector *endpoint_second);
void x1_MMathCalcHermitePrm(HermiteVector *tangent_start, HermiteVector *tangent_end, const HermiteVector *point_prev,
                            const HermiteVector *point_start, const HermiteVector *point_end,
                            const HermiteVector *point_next);
void *x1_MMathDeg2RadVector(void *destination, const Vector4 *source);
void *x1_MMathDeg2RadVectorI(void *destination, const Vector4 *source);
void *x1_MMathRad2DegVector(void *destination, const Vector4 *source);
void *x1_MMathRad2DegVectorI(void *destination, const Vector4 *source);
void *x1_MMathNormalizeVector2(void *destination, const Vector4 *source);
float x1_MMathCalcLength(const Vector4 *vector);
float x1_MMathCalcLengthXY(const Vector4 *vector);
float x1_MMathCalcLengthXZ(const Vector4 *vector);
float x1_MMathCalcLengthYZ(const Vector4 *vector);
float x1_MMathCalcDist(const Vector4 *first, const Vector4 *second);
float x1_MMathCalcDistXZ(const Vector4 *first, const Vector4 *second);
Vector4 *x1_MMathCalcDirVector(Vector4 *destination, const Vector4 *source, const Vector4 *target);
void x1_MMathCalcDir(const Vector4 *from, const Vector4 *to);
Vector4 *x1_MMathCalcAngle(Vector4 *out, Vector4 *source, Vector4 *target);
Vector4 *x1_MMathCalcAngleCam(Vector4 *out, Vector4 *source, Vector4 *target);
Vector4 *x1_MMathAddRotateVectorY(Vector4 *destination, float angle, const Vector4 *base, const Vector4 *offset);
Vector4 *x1_MMathCalcOffset(Vector4 *destination, const Vector4 *first, const Vector4 *second);
Vector4 *x1_MMathCalcOffsetXYZ(Vector4 *destination, const Vector4 *first, const Vector4 *second);
Vector4 *x1_MMathSubVectorMulS(Vector4 *destination, const Vector4 *first, const Vector4 *second, float scale);
Vector4 *x1_MMathSubVectorDivS(Vector4 *destination, const Vector4 *first, const Vector4 *second, float scale);
Vector4 *x1_MMathDivVector(Vector4 *destination, const Vector4 *first, const Vector4 *second);
Vector4 *x1_MMathDivVectorS(Vector4 *destination, const Vector4 *source, float scale);
Vector4 *x1_MMathDivVector4(Vector4 *destination, const Vector4 *first, const Vector4 *second);
Vector4 *x1_MMathDivVectorS4(Vector4 *destination, const Vector4 *source, float scale);
short x1_MMathIsVectorEqual(const Vector4 *first, const Vector4 *second);
short x1_MMathIsVectorEqual4(const Vector4 *first, const Vector4 *second);
float x1_MMathVectorDotProduct(const Vector4 *first, const Vector4 *second);
Vector4 *x1_MMathVectorCrossProduct(Vector4 *destination, const Vector4 *first, const Vector4 *second);
Vector4 *x1_MMathVectorInterpolation(Vector4 *destination, const Vector4 *first, const Vector4 *second,
                                     float parameter);
Vector4 *x1_MMathSpecialVectorSub(Vector4 *destination, const Vector4 *first, const Vector4 *second, float parameter);
Matrix4 *x1_MMathRotateMatrixX(Matrix4 *out, Matrix4 *matrix, float angle);
Matrix4 *x1_MMathRotateMatrixY(Matrix4 *out, Matrix4 *matrix, float angle);
Matrix4 *x1_MMathRotateMatrixZ(Matrix4 *out, Matrix4 *matrix, float angle);
Matrix4 *x1_MMathRotateMatrixXY(Matrix4 *out, const Matrix4 *matrix, const Vector4 *angles);
Matrix4 *x1_MMathRotateMatrixYX(Matrix4 *out, const Matrix4 *matrix, const Vector4 *angles);
Matrix4 *x1_MMathRotateMatrixXYZ(Matrix4 *out, Matrix4 *matrix, const Vector4 *angles);
Matrix4 *x1_MMathRotateMatrixYXZ(Matrix4 *out, Matrix4 *matrix, const Vector4 *angles);
Vector4 *x1_MMathApplyMatrix(Vector4 *out, Matrix4 *matrix, const Vector4 *vector);
Matrix4 *x1_MMathMulMatrix(Matrix4 *out, Matrix4 *left, Matrix4 *right);
Matrix4 *x1_MMathScaleMatrix(Matrix4 *out, Matrix4 *matrix, const Vector4 *scale);
Matrix4 *x1_MMathScaleMatrixS(Matrix4 *out, const Matrix4 *matrix, float scale);
Matrix4 *x1_MMathTranslateMatrix(Matrix4 *out, Matrix4 *matrix, const Vector4 *translation);
Matrix4 *x1_MMathCalcMatrixVector(Matrix4 *out, const Vector4 *direction);
Vector4 *x1_MMathCalcVectorMatrix(Vector4 *out, const Matrix4 *matrix);
Vector4 *x1_MMathCalcAngleMatrix(Vector4 *out, const Matrix4 *matrix);
void x1_MMathRotTransPers(Vector4 *destination, const StudioCamera *camera, const Matrix4 *matrix,
                          const Vector4 *point);
int x1_MMathRotTransPersClip(Vector4 *destination, const StudioCamera *camera, const Matrix4 *matrix,
                             const Vector4 *point);

/* ---- References in double precision ---- */

typedef double DMat[4][4];
typedef float FMat[4][4] __attribute__((aligned(16)));
typedef Vector4 Vec __attribute__((aligned(16)));

/* The single-precision results are rounded toward zero, and the sine and cosine of the
 * vector unit are polynomials. */
#define EPS 2e-5
#define TRIG_EPS 2e-5

static int close_to(double value, double expected, double eps) {
    double scale = fabs(expected) > 1.0 ? fabs(expected) : 1.0;
    return fabs(value - expected) <= eps * scale;
}

static int vec_close(const Vector4 *v, double x, double y, double z, double w, double eps) {
    return close_to(v->x, x, eps) && close_to(v->y, y, eps) && close_to(v->z, z, eps) && close_to(v->w, w, eps);
}

static int same_bits(const void *left, const void *right, size_t size) {
    return memcmp(left, right, size) == 0;
}

static void d_from(DMat d, const FMat m) {
    for (int i = 0; i < 4; i++)
        for (int k = 0; k < 4; k++)
            d[i][k] = m[i][k];
}

static void d_copy(DMat d, const DMat m) {
    memcpy(d, m, sizeof(DMat));
}

static int mat_close(const FMat m, const DMat d, double eps) {
    for (int i = 0; i < 4; i++)
        for (int k = 0; k < 4; k++)
            if (!close_to(m[i][k], d[i][k], eps))
                return 0;
    return 1;
}

/* out = row0 * v.x + row1 * v.y + row2 * v.z + row3 * v.w */
static void d_apply(double out[4], const DMat m, const double v[4]) {
    double r[4];
    for (int k = 0; k < 4; k++)
        r[k] = m[0][k] * v[0] + m[1][k] * v[1] + m[2][k] * v[2] + m[3][k] * v[3];
    memcpy(out, r, sizeof(r));
}

/* Row i of the product is the row i of right transformed by left. */
static void d_mul(DMat out, const DMat left, const DMat right) {
    DMat r;
    for (int i = 0; i < 4; i++)
        d_apply(r[i], left, right[i]);
    memcpy(out, r, sizeof(r));
}

/* The three rotations: two rows are mixed by the cosine and the sine, the others stay. */
static void d_rot_x(DMat out, const DMat m, double angle) {
    DMat r;
    double c = cos(angle), s = sin(angle);
    d_copy(r, m);
    for (int k = 0; k < 4; k++) {
        r[1][k] = m[1][k] * c + m[2][k] * s;
        r[2][k] = m[2][k] * c - m[1][k] * s;
    }
    d_copy(out, r);
}

static void d_rot_y(DMat out, const DMat m, double angle) {
    DMat r;
    double c = cos(angle), s = sin(angle);
    d_copy(r, m);
    for (int k = 0; k < 4; k++) {
        r[0][k] = m[0][k] * c - m[2][k] * s;
        r[2][k] = m[2][k] * c + m[0][k] * s;
    }
    d_copy(out, r);
}

static void d_rot_z(DMat out, const DMat m, double angle) {
    DMat r;
    double c = cos(angle), s = sin(angle);
    d_copy(r, m);
    for (int k = 0; k < 4; k++) {
        r[0][k] = m[0][k] * c + m[1][k] * s;
        r[1][k] = m[1][k] * c - m[0][k] * s;
    }
    d_copy(out, r);
}

static const Vec A = {1.1f, -2.3f, 3.7f, 4.9f};
static const Vec B = {0.3f, 5.7f, -1.9f, 8.1f};
static const FMat M = {
    {0.9f, 0.1f, -0.3f, 0.7f},
    {-0.2f, 1.3f, 0.4f, -0.6f},
    {0.5f, -0.7f, 1.1f, 0.2f},
    {10.3f, -20.7f, 30.1f, 1.9f},
};
static const FMat N = {
    {1.7f, -0.4f, 0.3f, 0.11f},
    {0.6f, 0.8f, -1.3f, 0.13f},
    {-0.9f, 0.2f, 0.7f, 0.17f},
    {-3.3f, 4.1f, 5.9f, 0.19f},
};

static double d_len3(double x, double y, double z) {
    return sqrt(x * x + y * y + z * z);
}

/* ---- The math library ---- */

static double d_rot_near(double first, double second, int far) {
    double difference = fmod(second, 2.0 * PI) - fmod(first, 2.0 * PI);
    if (far ? fabs(difference) < PI : fabs(difference) > PI)
        difference += difference < 0.0 ? 2.0 * PI : -2.0 * PI;
    return difference;
}

static void test_scalars(void) {
    static const float angles[][2] = {{0.1f, 0.4f},  {0.2f, 6.0f},   {6.1f, 0.3f},
                                      {-3.0f, 3.0f}, {7.5f, -8.25f}, {1.0f, 1.0f}};

    for (int i = 0; i < 64; i++) {
        float unit = x1_MMathMakeRandom();
        float turn = x1_MMathMakeRandom2PI();
        CHECK(unit >= 0.0f && unit <= 1.0001f);
        CHECK(turn >= 0.0f && turn <= 6.2833f);
    }
    for (size_t i = 0; i < sizeof(angles) / sizeof(angles[0]); i++) {
        CHECK(
            close_to(x1_MMathCalcRotNear(angles[i][0], angles[i][1]), d_rot_near(angles[i][0], angles[i][1], 0), EPS));
        CHECK(close_to(x1_MMathCalcRotFar(angles[i][0], angles[i][1]), d_rot_near(angles[i][0], angles[i][1], 1), EPS));
    }
    CHECK(fabsf(x1_MMathCalcRotNear(0.2f, 6.0f)) <= 3.1416f);
    CHECK(fabsf(x1_MMathCalcRotFar(0.1f, 0.4f)) >= 3.1415f);
}

static void test_hermite(void) {
    HermiteVector t1 = {1.5f, -0.5f, 2.0f, 9.0f}, t2 = {-1.0f, 2.5f, 0.5f, 9.0f};
    HermiteVector p1 = {0.0f, 1.0f, -2.0f, 9.0f}, p2 = {4.0f, -3.0f, 6.0f, 9.0f};
    static const float parameters[] = {0.0f, 0.25f, 0.5f, 0.8f, 1.0f};
    Vec out;

    for (size_t i = 0; i < sizeof(parameters) / sizeof(parameters[0]); i++) {
        double t = parameters[i];
        double h00 = 2 * t * t * t - 3 * t * t + 1, h01 = 3 * t * t - 2 * t * t * t;
        double h10 = t * t * t - 2 * t * t + t, h11 = t * t * t - t * t;
        float *returned = x1_MMathCalcHermite(&out.x, parameters[i], &t1, &t2, &p1, &p2);
        CHECK(returned == &out.x);
        CHECK(vec_close(&out, t1.x * h10 + t2.x * h11 + p1.x * h00 + p2.x * h01,
                        t1.y * h10 + t2.y * h11 + p1.y * h00 + p2.y * h01,
                        t1.z * h10 + t2.z * h11 + p1.z * h00 + p2.z * h01, 1.0, EPS));
    }
    /* The curve starts at the first end point and ends at the second one. */
    x1_MMathCalcHermite(&out.x, 0.0f, &t1, &t2, &p1, &p2);
    CHECK(out.x == p1.x && out.y == p1.y && out.z == p1.z);
    x1_MMathCalcHermite(&out.x, 1.0f, &t1, &t2, &p1, &p2);
    CHECK(vec_close(&out, p2.x, p2.y, p2.z, 1.0, EPS));

    /* The tangents of a segment are half the difference of the neighbours. Exact. */
    {
        HermiteVector prev = {1.0f, 2.0f, 3.0f, 0.0f}, start = {2.0f, 4.0f, 8.0f, 0.0f};
        HermiteVector end = {5.0f, -2.0f, 7.0f, 0.0f}, next = {9.0f, 1.0f, -1.0f, 0.0f};
        HermiteVector ts, te;
        x1_MMathCalcHermitePrm(&ts, &te, &prev, &start, &end, &next);
        CHECK(ts.x == 2.0f && ts.y == -2.0f && ts.z == 2.0f);
        CHECK(te.x == 3.5f && te.y == -1.5f && te.z == -4.5f);
    }
}

static void test_vectors(void) {
    Vec d = {9, 9, 9, 9};
    Vec ints;
    int32_t words[4] = {90, -180, 45, 7};
    int32_t out_words[4];

    CHECK(x1_MMathDeg2RadVector(&d, &A) == &d);
    CHECK(vec_close(&d, A.x * PI / 180, A.y * PI / 180, A.z * PI / 180, A.w, EPS));
    memcpy(&ints, words, 16);
    x1_MMathDeg2RadVectorI(&d, &ints);
    CHECK(close_to(d.x, PI / 2, EPS) && close_to(d.y, -PI, EPS) && close_to(d.z, PI / 4, EPS));
    CHECK(same_bits(&d.w, &words[3], 4));
    x1_MMathRad2DegVector(&d, &A);
    CHECK(vec_close(&d, A.x * 180 / PI, A.y * 180 / PI, A.z * 180 / PI, A.w, EPS));
    x1_MMathRad2DegVectorI(&d, &A);
    memcpy(out_words, &d, 16);
    CHECK(out_words[0] == 63 && out_words[1] == -131 && out_words[2] == 211);
    CHECK(same_bits(&d.w, &A.w, 4));

    {
        double length = d_len3(A.x, A.y, A.z);
        x1_MMathNormalizeVector2(&d, &A);
        CHECK(vec_close(&d, A.x / length, A.y / length, A.z / length, 1.0, EPS));
        CHECK(close_to(x1_MMathCalcLength(&A), length, EPS));
        CHECK(close_to(x1_MMathCalcLengthXY(&A), d_len3(A.x, A.y, 0), EPS));
        CHECK(close_to(x1_MMathCalcLengthXZ(&A), d_len3(A.x, 0, A.z), EPS));
        CHECK(close_to(x1_MMathCalcLengthYZ(&A), d_len3(0, A.y, A.z), EPS));
        CHECK(close_to(x1_MMathCalcDist(&A, &B), d_len3(B.x - A.x, B.y - A.y, B.z - A.z), EPS));
        CHECK(close_to(x1_MMathCalcDistXZ(&A, &B), d_len3(B.x - A.x, 0, B.z - A.z), EPS));
    }
    {
        Vec three = {3.0f, 0.0f, 4.0f, 0.0f};
        CHECK(x1_MMathCalcLength(&three) == 5.0f && x1_MMathCalcLengthXZ(&three) == 5.0f);
        CHECK(x1_MMathCalcLengthXY(&three) == 3.0f && x1_MMathCalcLengthYZ(&three) == 4.0f);
    }
    {
        double dx = B.x - A.x, dy = B.y - A.y, dz = B.z - A.z, length = d_len3(dx, dy, dz);
        CHECK(x1_MMathCalcDirVector(&d, &A, &B) == &d);
        CHECK(vec_close(&d, dx / length, dy / length, dz / length, 1.0, EPS));
    }

    x1_MMathSubVectorMulS(&d, &A, &B, 2.5f);
    CHECK(vec_close(&d, (A.x - B.x) * 2.5, (A.y - B.y) * 2.5, (A.z - B.z) * 2.5, A.w, EPS));
    x1_MMathSubVectorDivS(&d, &A, &B, 2.5f);
    CHECK(vec_close(&d, (A.x - B.x) / 2.5, (A.y - B.y) / 2.5, (A.z - B.z) / 2.5, A.w, EPS));
    x1_MMathDivVector(&d, &A, &B);
    CHECK(vec_close(&d, A.x / B.x, A.y / B.y, A.z / B.z, A.w, EPS));
    x1_MMathDivVectorS(&d, &A, 4.0f);
    CHECK(d.x == A.x / 4.0f && d.y == A.y / 4.0f && d.z == A.z / 4.0f && d.w == A.w);
    x1_MMathDivVector4(&d, &A, &B);
    CHECK(vec_close(&d, A.x / B.x, A.y / B.y, A.z / B.z, A.w / B.w, EPS));
    x1_MMathDivVectorS4(&d, &A, 4.0f);
    CHECK(d.x == A.x / 4.0f && d.y == A.y / 4.0f && d.z == A.z / 4.0f && d.w == A.w / 4.0f);
    /* A zero divisor gives the largest finite value, not an infinity. */
    x1_MMathDivVectorS(&d, &A, 0.0f);
    CHECK(d.x == A.x * FLT_MAX || d.x == FLT_MAX);
    CHECK(d.x == d.x && d.x <= FLT_MAX);

    {
        Vec same = A, other_w = A, other_z = A, other_y = A, other_x = A;
        other_w.w = 0.0f;
        other_z.z = 0.0f;
        other_y.y = 0.0f;
        other_x.x = 0.0f;
        CHECK(x1_MMathIsVectorEqual(&A, &same) == 1 && x1_MMathIsVectorEqual4(&A, &same) == 1);
        CHECK(x1_MMathIsVectorEqual(&A, &other_w) == 1 && x1_MMathIsVectorEqual4(&A, &other_w) == 0);
        CHECK(x1_MMathIsVectorEqual(&A, &other_z) == 0 && x1_MMathIsVectorEqual4(&A, &other_z) == 0);
        CHECK(x1_MMathIsVectorEqual(&A, &other_y) == 0 && x1_MMathIsVectorEqual4(&A, &other_y) == 0);
        CHECK(x1_MMathIsVectorEqual(&A, &other_x) == 0 && x1_MMathIsVectorEqual4(&A, &other_x) == 0);
    }

    CHECK(close_to(x1_MMathVectorDotProduct(&A, &B), (double)A.x * B.x + (double)A.y * B.y + (double)A.z * B.z, EPS));
    x1_MMathVectorCrossProduct(&d, &A, &B);
    CHECK(vec_close(&d, (double)A.y * B.z - (double)A.z * B.y, (double)A.z * B.x - (double)A.x * B.z,
                    (double)A.x * B.y - (double)A.y * B.x, 1.0, EPS));
    {
        Vec ex = {1, 0, 0, 5}, ey = {0, 1, 0, 6};
        x1_MMathVectorCrossProduct(&d, &ex, &ey);
        CHECK(d.x == 0.0f && d.y == 0.0f && d.z == 1.0f && d.w == 1.0f);
    }

    x1_MMathVectorInterpolation(&d, &A, &B, 0.3f);
    CHECK(vec_close(&d, A.x * 0.7 + B.x * 0.3, A.y * 0.7 + B.y * 0.3, A.z * 0.7 + B.z * 0.3, A.w, EPS));
    x1_MMathVectorInterpolation(&d, &A, &B, 0.0f);
    CHECK(d.x == A.x && d.y == A.y && d.z == A.z);
    x1_MMathVectorInterpolation(&d, &A, &B, 1.0f);
    CHECK(d.x == B.x && d.y == B.y && d.z == B.z);

    /* second + ((0, 0, 1) - first) * parameter / 512, and the origin for a null second. */
    x1_MMathSpecialVectorSub(&d, &A, &B, 256.0f);
    CHECK(vec_close(&d, B.x + (0 - A.x) * 0.5, B.y + (0 - A.y) * 0.5, B.z + (1 - A.z) * 0.5, A.w, EPS));
    x1_MMathSpecialVectorSub(&d, &A, 0, 256.0f);
    CHECK(vec_close(&d, (0 - A.x) * 0.5, (0 - A.y) * 0.5, (1 - A.z) * 0.5, A.w, EPS));
}

static void test_angles(void) {
    Vec d = {9, 9, 9, 9};
    Vec from = A, to = B;
    double dx = B.x - A.x, dy = B.y - A.y, dz = B.z - A.z;
    int calls;

    calls = atan2_calls;
    x1_MMathCalcDir(&A, &B);
    CHECK(atan2_calls == calls + 1);

    CHECK(x1_MMathCalcAngle(&d, &from, &to) == &d);
    CHECK(vec_close(&d, atan2(dy, d_len3(dx, 0, dz)), atan2(dx, dz), 0.0, 1.0, EPS));
    /* A null operand is the origin. */
    x1_MMathCalcAngle(&d, 0, &to);
    CHECK(vec_close(&d, atan2(B.y, d_len3(B.x, 0, B.z)), atan2(B.x, B.z), 0.0, 1.0, EPS));
    x1_MMathCalcAngle(&d, &from, 0);
    CHECK(vec_close(&d, atan2(-A.y, d_len3(A.x, 0, A.z)), atan2(-A.x, -A.z), 0.0, 1.0, EPS));

    /* The camera form negates the x and z offsets. */
    x1_MMathCalcAngleCam(&d, &from, &to);
    CHECK(vec_close(&d, atan2(dy, d_len3(dx, 0, dz)), atan2(-dx, -dz), 0.0, 1.0, EPS));

    /* base + offset turned about Y. */
    {
        double angle = 0.7, c = cos(angle), s = sin(angle);
        CHECK(x1_MMathAddRotateVectorY(&d, 0.7f, &A, &B) == &d);
        CHECK(vec_close(&d, A.x + B.x * c + B.z * s, A.y + B.y, A.z + B.z * c - B.x * s, A.w, TRIG_EPS));
        x1_MMathAddRotateVectorY(&d, 0.0f, &A, &B);
        CHECK(vec_close(&d, A.x + B.x, A.y + B.y, A.z + B.z, A.w, EPS));
    }
    /* first + the direction of the pitch second.x and the yaw first.w + second.y, times
     * the distance second.w. */
    {
        Vec first = {1.0f, 2.0f, 3.0f, 0.4f}, second = {0.3f, 0.5f, 7.0f, 2.5f};
        double yaw = 0.4 + 0.5, pitch = 0.3;
        x1_MMathCalcOffset(&d, &first, &second);
        CHECK(vec_close(&d, 1.0 + sin(yaw) * cos(pitch) * 2.5, 2.0 + sin(pitch) * 2.5,
                        3.0 + cos(yaw) * cos(pitch) * 2.5, 0.4, TRIG_EPS));
    }
    /* first + second turned about Y by first.w. */
    {
        Vec first = {1.0f, 2.0f, 3.0f, 0.4f}, second = {0.3f, 0.5f, 7.0f, 2.5f};
        double c = cos(0.4), s = sin(0.4);
        x1_MMathCalcOffsetXYZ(&d, &first, &second);
        CHECK(vec_close(&d, 1.0 + 0.3 * c + 7.0 * s, 2.5, 3.0 + 7.0 * c - 0.3 * s, 0.4, TRIG_EPS));
    }
}

static void test_matrices(void) {
    FMat out, in;
    DMat dm, dn, expected;
    Vec angles = {0.3f, -0.8f, 1.2f, 0.0f};
    Vec d;

    d_from(dm, M);
    d_from(dn, N);

    memcpy(in, M, sizeof(in));
    CHECK(x1_MMathRotateMatrixX(&out, &in, 0.6f) == &out);
    d_rot_x(expected, dm, 0.6);
    CHECK(mat_close(out, expected, TRIG_EPS));
    CHECK(same_bits(out[0], M[0], 16) && same_bits(out[3], M[3], 16));
    x1_MMathRotateMatrixY(&out, &in, 0.6f);
    d_rot_y(expected, dm, 0.6);
    CHECK(mat_close(out, expected, TRIG_EPS));
    CHECK(same_bits(out[1], M[1], 16) && same_bits(out[3], M[3], 16));
    x1_MMathRotateMatrixZ(&out, &in, 0.6f);
    d_rot_z(expected, dm, 0.6);
    CHECK(mat_close(out, expected, TRIG_EPS));
    CHECK(same_bits(out[2], M[2], 16) && same_bits(out[3], M[3], 16));

    /* In place, and a null matrix is the unit matrix. */
    x1_MMathRotateMatrixX(&in, &in, 0.6f);
    d_rot_x(expected, dm, 0.6);
    CHECK(mat_close(in, expected, TRIG_EPS));
    memcpy(in, M, sizeof(in));
    {
        DMat unit = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
        x1_MMathRotateMatrixY(&out, 0, -1.1f);
        d_rot_y(expected, unit, -1.1);
        CHECK(mat_close(out, expected, TRIG_EPS));
        x1_MMathRotateMatrixXYZ(&out, 0, &angles);
        d_rot_x(expected, unit, angles.x);
        d_rot_y(expected, expected, angles.y);
        d_rot_z(expected, expected, angles.z);
        CHECK(mat_close(out, expected, TRIG_EPS));
    }

    x1_MMathRotateMatrixXY(&out, &in, &angles);
    d_rot_x(expected, dm, angles.x);
    d_rot_y(expected, expected, angles.y);
    CHECK(mat_close(out, expected, TRIG_EPS));
    x1_MMathRotateMatrixYX(&out, &in, &angles);
    d_rot_y(expected, dm, angles.y);
    d_rot_x(expected, expected, angles.x);
    CHECK(mat_close(out, expected, TRIG_EPS));
    x1_MMathRotateMatrixXYZ(&out, &in, &angles);
    d_rot_x(expected, dm, angles.x);
    d_rot_y(expected, expected, angles.y);
    d_rot_z(expected, expected, angles.z);
    CHECK(mat_close(out, expected, TRIG_EPS));
    x1_MMathRotateMatrixYXZ(&out, &in, &angles);
    d_rot_y(expected, dm, angles.y);
    d_rot_x(expected, expected, angles.x);
    d_rot_z(expected, expected, angles.z);
    CHECK(mat_close(out, expected, TRIG_EPS));

    {
        double v[4] = {A.x, A.y, A.z, A.w}, r[4];
        d_apply(r, dm, v);
        CHECK(x1_MMathApplyMatrix(&d, &in, &A) == &d);
        CHECK(vec_close(&d, r[0], r[1], r[2], r[3], EPS));
    }
    {
        FMat right;
        memcpy(right, N, sizeof(right));
        d_mul(expected, dm, dn);
        CHECK(x1_MMathMulMatrix(&out, &in, &right) == &out);
        CHECK(mat_close(out, expected, EPS));
        /* The destination may be either operand. */
        x1_MMathMulMatrix(&right, &in, &right);
        CHECK(mat_close(right, expected, EPS));
        memcpy(right, N, sizeof(right));
        memcpy(out, M, sizeof(out));
        x1_MMathMulMatrix(&out, &out, &right);
        CHECK(mat_close(out, expected, EPS));
    }

    x1_MMathScaleMatrix(&out, &in, &A);
    for (int i = 0; i < 4; i++) {
        float scale = i == 0 ? A.x : i == 1 ? A.y : i == 2 ? A.z : A.w;
        for (int k = 0; k < 4; k++)
            CHECK(out[i][k] == M[i][k] * scale);
    }
    x1_MMathScaleMatrixS(&out, &in, 1.7f);
    for (int i = 0; i < 4; i++)
        for (int k = 0; k < 4; k++)
            CHECK(out[i][k] == M[i][k] * 1.7f);

    {
        double v[4] = {A.x, A.y, A.z, 1.0}, r[4];
        d_apply(r, dm, v);
        x1_MMathTranslateMatrix(&out, &in, &A);
        CHECK(same_bits(out, M, 48));
        CHECK(vec_close((const Vector4 *)out[3], r[0], r[1], r[2], r[3], EPS));
    }

    /* The third row negated, with w = 1 - w. */
    x1_MMathCalcVectorMatrix(&d, &in);
    /* The last lane is computed at run time in the game's rounding mode. The expected value here may be
     * folded by the compiler with ordinary rounding, so it is compared within one unit in the last place. */
    CHECK(d.x == -M[2][0] && d.y == -M[2][1] && d.z == -M[2][2] && fabsf(d.w - (1.0f - M[2][3])) <= 2e-7f);
    x1_MMathCalcAngleMatrix(&d, &in);
    CHECK(vec_close(&d, atan2(-M[2][1], d_len3(M[2][0], 0, M[2][2])), atan2(-M[2][0], -M[2][2]), 0.0, 1.0, EPS));

    /* The matrix of a direction: the unit matrix turned by the yaw about Y, then by the
     * pitch about X. A vertical direction only pitches. */
    {
        DMat unit = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
        Vec direction = {1.0f, 2.0f, 3.0f, 0.0f}, vertical = {0.0f, 2.0f, 0.0f, 0.0f};
        CHECK(x1_MMathCalcMatrixVector(&out, &direction) == &out);
        d_rot_y(expected, unit, atan2(1.0, 3.0));
        d_rot_x(expected, expected, atan2(2.0, d_len3(1.0, 0, 3.0)));
        CHECK(mat_close(out, expected, TRIG_EPS));
        x1_MMathCalcMatrixVector(&out, &vertical);
        d_rot_x(expected, unit, atan2(2.0, 0.0));
        CHECK(mat_close(out, expected, TRIG_EPS));
    }
}

static void test_projection(void) {
    static const FMat view = {
        {1.5f, 0.0f, 0.0f, 0.0f},
        {0.0f, 2.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, -1.0f, -1.0f},
        {0.0f, 0.0f, -2.0f, 0.0f},
    };
    FMat matrix;
    DMat dv;
    Vec inside = {1.0f, -0.5f, -8.0f, 1.0f}, outside = {30.0f, 0.5f, -8.0f, 1.0f};
    Vec d;
    int32_t words[4];

    memset(&test_camera, 0, sizeof(test_camera));
    test_camera.screenScale = (Vector4){320.0f, -224.0f, 1000.0f, 0.0f};
    test_camera.screenOffset = (Vector4){2048.0f, 2048.0f, 5000.0f, 0.0f};
    memcpy(matrix, view, sizeof(matrix));
    d_from(dv, view);

    for (int i = 0; i < 2; i++) {
        const Vec *point = i == 0 ? &inside : &outside;
        double v[4] = {point->x, point->y, point->z, point->w}, r[4], sx, sy, sz;
        int clipped, expected_clip;

        d_apply(r, dv, v);
        sx = r[0] / r[3] * 320.0 + 2048.0;
        sy = r[1] / r[3] * -224.0 + 2048.0;
        sz = r[2] / r[3] * 1000.0 + 5000.0;
        expected_clip = fabs(r[0] / r[3]) > 1.0 || fabs(r[1] / r[3]) > 1.0 || fabs(r[2] / r[3]) > 1.0;

        x1_MMathRotTransPers(&d, &test_camera, &matrix, point);
        memcpy(words, &d, 16);
        /* x and y with 4 fraction bits, z as an integer, 0 in w. */
        CHECK(abs(words[0] - (int32_t)(sx * 16.0)) <= 1 && abs(words[1] - (int32_t)(sy * 16.0)) <= 1);
        CHECK(abs(words[2] - (int32_t)sz) <= 1 && words[3] == 0);

        x1_vu0_ctc2_clip(0x123456);
        clipped = x1_MMathRotTransPersClip(&d, &test_camera, &matrix, point);
        memcpy(words, &d, 16);
        CHECK(clipped == (expected_clip ? 0x8000 : 0));
        CHECK(abs(words[0] - (int32_t)(sx * 16.0)) <= 1 && abs(words[1] - (int32_t)(sy * 16.0)) <= 1);
        CHECK(abs(words[2] - (int32_t)sz) <= 1 && words[3] == clipped);
    }
    CHECK(x1_MMathRotTransPersClip(&d, &test_camera, &matrix, &inside) == 0);
    CHECK(x1_MMathRotTransPersClip(&d, &test_camera, &matrix, &outside) == 0x8000);
}

/* ---- The line and plane functions of face_point.c ---- */

static void test_face_point(void) {
    Vec d = {9, 9, 9, 9};

    /* The plane y = 2 and a line that crosses it half way. */
    {
        Vec normal = {0.0f, 1.0f, 0.0f, 0.0f}, plane_point = {0.0f, 2.0f, 0.0f, 0.0f};
        Vec start = {1.0f, 0.0f, 3.0f, 1.0f}, end = {5.0f, 4.0f, 7.0f, 1.0f};
        x1__FacePoint(&d, &start, &end, &normal, &plane_point);
        CHECK(d.x == 3.0f && d.y == 2.0f && d.z == 5.0f);
    }
    /* A general case. The plane point is moved along the normal by normal.w * start.w. */
    {
        Vec normal = {0.3f, 0.8f, -0.5f, 0.25f}, plane_point = {1.0f, -2.0f, 4.0f, 0.0f};
        Vec start = {-3.0f, 6.0f, 1.0f, 2.0f}, end = {4.0f, -9.0f, 2.5f, 1.0f};
        double offset = 0.25 * 2.0;
        double c[3] = {1.0 + 0.3 * offset, -2.0 + 0.8 * offset, 4.0 - 0.5 * offset};
        double dir[3] = {7.0, -15.0, 1.5};
        double n_start = 0.3 * -3.0 + 0.8 * 6.0 - 0.5 * 1.0;
        double n_c = 0.3 * c[0] + 0.8 * c[1] - 0.5 * c[2];
        double n_dir = 0.3 * dir[0] + 0.8 * dir[1] - 0.5 * dir[2];
        double t = (n_c - n_start) / n_dir;
        x1__FacePoint(&d, &start, &end, &normal, &plane_point);
        CHECK(close_to(d.x, -3.0 + t * dir[0], 5e-5) && close_to(d.y, 6.0 + t * dir[1], 5e-5) &&
              close_to(d.z, 1.0 + t * dir[2], 5e-5));
        /* The point lies on the moved plane. */
        CHECK(fabs(0.3 * d.x + 0.8 * d.y - 0.5 * d.z - n_c) < 1e-4);
    }
    /* The line check: both end points are moved by half the plane point's w times their
     * offsets and along the normal, then (end - start) . (plane point - start). */
    {
        Vec offset_start = {0.5f, 0.0f, -1.0f, 0.0f}, offset_end = {-0.25f, 1.0f, 0.5f, 0.0f};
        Vec start = {1.0f, 2.0f, 3.0f, 0.0f}, end = {4.0f, -1.0f, 6.0f, 0.0f};
        Vec plane_point = {2.0f, 0.5f, -3.0f, 4.0f}, normal = {0.0f, 1.0f, 0.0f, 0.5f};
        double half = 4.0 * 0.5, along = 0.5 * 4.0 * 0.5;
        double s[3] = {1.0 - 0.5 * half, 2.0 - 0.0 * half + along, 3.0 + 1.0 * half};
        double e[3] = {4.0 + 0.25 * half, -1.0 - 1.0 * half + along, 6.0 - 0.5 * half};
        double expected = (e[0] - s[0]) * (2.0 - s[0]) + (e[1] - s[1]) * (0.5 - s[1]) + (e[2] - s[2]) * (-3.0 - s[2]);
        CHECK(close_to(x1__CheckLine(&offset_start, &offset_end, &start, &end, &plane_point, &normal), expected, EPS));
    }
}

/* ---- The clip tests ---- */

/*
 * The view volume of the checks: a box in front of a camera that looks along -Z. Each of the
 * six planes is one lane of one clip matrix and gives the distance of a point to the outer
 * side: x - 10, -x - 10 and y - 5 in the second matrix, -y - 5, z + 1 and -z - 100 in the
 * first one. A sphere is clipped when its centre is at least its radius outside of a plane.
 */
static void set_view_volume(void) {
    memset(&test_camera, 0, sizeof(test_camera));
    test_camera.clipMatrices[1][0][0] = 1.0f;
    test_camera.clipMatrices[1][3][0] = -10.0f;
    test_camera.clipMatrices[1][0][1] = -1.0f;
    test_camera.clipMatrices[1][3][1] = -10.0f;
    test_camera.clipMatrices[1][1][2] = 1.0f;
    test_camera.clipMatrices[1][3][2] = -5.0f;
    test_camera.clipMatrices[0][1][0] = -1.0f;
    test_camera.clipMatrices[0][3][0] = -5.0f;
    test_camera.clipMatrices[0][2][1] = 1.0f;
    test_camera.clipMatrices[0][3][1] = 1.0f;
    test_camera.clipMatrices[0][2][2] = -1.0f;
    test_camera.clipMatrices[0][3][2] = -100.0f;
    for (int i = 0; i < 4; i++)
        test_camera.occlusionTransform[i][i] = 1.0f;
}

static int ref_clip(double x, double y, double z, double radius) {
    double distance[6] = {x - 10.0, -x - 10.0, y - 5.0, -y - 5.0, z + 1.0, -z - 100.0};
    for (int i = 0; i < 6; i++)
        if (!(distance[i] < radius))
            return 1;
    return 0;
}

static void test_clip(void) {
    static const Vec spheres[] = {
        {0.0f, 0.0f, -50.0f, 2.0f},   /* in the middle */
        {9.0f, 4.0f, -2.0f, 0.5f},    /* inside, near a corner */
        {11.0f, 0.0f, -50.0f, 2.0f},  /* centre outside on the right, the sphere reaches in */
        {12.5f, 0.0f, -50.0f, 2.0f},  /* fully outside on the right */
        {-12.5f, 0.0f, -50.0f, 2.0f}, /* left */
        {0.0f, 7.5f, -50.0f, 2.0f},   /* above */
        {0.0f, -7.5f, -50.0f, 2.0f},  /* below */
        {0.0f, 0.0f, 1.5f, 2.0f},     /* behind the near plane */
        {0.0f, 0.0f, -103.0f, 2.0f},  /* beyond the far plane */
        {0.0f, 0.0f, -101.0f, 2.0f},  /* across the far plane */
        {12.0f, 0.0f, -50.0f, 2.0f},  /* exactly its radius outside: clipped */
        {0.0f, 0.0f, -50.0f, 0.0f},   /* a point inside */
        {10.0f, 0.0f, -50.0f, 0.0f},  /* a point on a plane: clipped */
    };
    static const int expected[] = {0, 0, 0, 1, 1, 1, 1, 1, 1, 0, 1, 0, 1};
    static const FMat shift_x = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {20, 0, 0, 1}};
    static const FMat shift_back = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {-20, 1, 0, 1}};
    /* A turn by a quarter about Y with a scale of 2 and a translation. The w lanes of the
     * first three rows are not zero: the tests clear them. */
    static const FMat turn = {{0, 0, -2, 7}, {0, 2, 0, 8}, {2, 0, 0, 9}, {1, -1, -30, 1}};
    FMat first, second;
    DMat d_first, d_second, product;

    set_view_volume();
    s_inCulling.count = 0;
    camera_present = 1;

    for (size_t i = 0; i < sizeof(spheres) / sizeof(spheres[0]); i++) {
        const Vec *sphere = &spheres[i];
        CHECK(ref_clip(sphere->x, sphere->y, sphere->z, sphere->w) == expected[i]);
        _ModelCalcClipInit(test_camera.clipMatrices);
        CHECK(_ModelCalcClip(sphere) == expected[i]);
        CHECK(x1_nmlModelCalcClip(sphere) == expected[i]);
        CHECK(x1_nmlModelCalcClipNoCulling(sphere) == expected[i]);
        CHECK(x1_nmlModelCalcClipStudio(sphere, 2) == expected[i]);
    }

    /* The tests with one and two matrices in front, against the plain test of the
     * transformed centre. */
    memcpy(first, turn, sizeof(first));
    memcpy(second, shift_x, sizeof(second));
    d_from(d_first, first);
    d_from(d_second, second);
    for (int row = 0; row < 3; row++) {
        d_first[row][3] = 0.0;
        d_second[row][3] = 0.0;
    }
    d_mul(product, d_first, d_second);
    for (size_t i = 0; i < sizeof(spheres) / sizeof(spheres[0]); i++) {
        const Vec *sphere = &spheres[i];
        double v[4] = {sphere->x, sphere->y, sphere->z, 1.0}, r[4];
        int reference;

        d_apply(r, d_first, v);
        reference = ref_clip(r[0], r[1], r[2], sphere->w);
        _ModelCalcClipInit(test_camera.clipMatrices);
        CHECK(_ModelCalcClipMat1(sphere, &first) == reference);

        d_apply(r, product, v);
        reference = ref_clip(r[0], r[1], r[2], sphere->w);
        _ModelCalcClipInit(test_camera.clipMatrices);
        CHECK(_ModelCalcClipMat2(sphere, &first, &second) == reference);
    }
    /* Hand-built cases: a sphere in the middle is moved out by a translation and back in by
     * a second one. */
    memcpy(first, shift_x, sizeof(first));
    memcpy(second, shift_back, sizeof(second));
    _ModelCalcClipInit(test_camera.clipMatrices);
    CHECK(_ModelCalcClipMat1(&spheres[0], &first) == 1);
    CHECK(_ModelCalcClipMat2(&spheres[0], &first, &second) == 0);
    CHECK(x1_nmlModelCalcClipMat1(&spheres[0], &first) == 1);
    CHECK(x1_nmlModelCalcClipMat2(&spheres[0], &first, &second) == 0);
    /* A turned sphere: (0, 0, -50) goes to (-100 + 1, -1, -30), far out on the left. */
    memcpy(first, turn, sizeof(first));
    for (int row = 0; row < 3; row++)
        first[row][3] = 0.0f;
    CHECK(x1_nmlModelCalcClipMat1(&spheres[0], &first) == 1);
    {
        Vec near_axis = {5.0f, 1.0f, 2.0f, 1.0f};
        /* (5, 1, 2) goes to (4 + 1, 2 - 1, -10 - 30). */
        CHECK(x1_nmlModelCalcClipMat1(&near_axis, &first) == 0);
    }

    /* All sub windows: bit i for a window that clips, 0x80 when every tested one does. */
    x1_g_aSubWindow[0] = 1;
    x1_g_aSubWindow[1] = 0;
    x1_g_aSubWindow[2] = 1;
    x1_g_aSubWindow[3] = 0;
    memcpy(first, shift_x, sizeof(first));
    memcpy(second, shift_back, sizeof(second));
    CHECK(x1_nmlModelCalcClipMat1AllCam(&spheres[0], &first) == 1);
    CHECK(x1_nmlModelCalcClipMat1AllCam(&spheres[0], &second) == 1);
    {
        FMat unit = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
        CHECK(x1_nmlModelCalcClipMat1AllCam(&spheres[0], &unit) == 0);
    }
    CHECK(x1_nmlModelCalcClipMat2AllCam(&spheres[0], &first, &second) == 0);
    CHECK(x1_nmlModelCalcClipMat2AllCam(&spheres[0], &first, &first) == (1 | 4 | CLIP_ALL_VIEWS_CLIPPED));

    /* Without a camera nothing is clipped. */
    camera_present = 0;
    CHECK(x1_nmlModelCalcClip(&spheres[3]) == 0 && x1_nmlModelCalcClipMat1(&spheres[0], &first) == 0);
    camera_present = 1;
}

/* ---- The culling volumes ---- */

/* The occluder of the checks: a square of side 10 at the distance 10 in front of the camera.
 * A sphere is hidden when it lies behind the square, at least its radius inside each of the
 * four planes through the eye and an edge. */
static int ref_occluded(double x, double y, double z, double radius) {
    static const double corners[4][3] = {{-5, -5, 10}, {5, -5, 10}, {5, 5, 10}, {-5, 5, 10}};
    double depth = -z;

    if (depth - radius < 10.0)
        return 0;
    for (int i = 0; i < 4; i++) {
        const double *a = corners[i], *b = corners[(i + 1) % 4];
        double n[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        double length = d_len3(n[0], n[1], n[2]);
        double inside = (n[0] * x + n[1] * y + n[2] * depth) / length;
        /* The normal of the edge plane points to the centre line of the pyramid. */
        if (n[2] < 0.0)
            inside = -inside;
        if (inside < radius)
            return 0;
    }
    return 1;
}

static void test_culling(void) {
    static const Vec corners[4] = {{-5, -5, -10, 1}, {5, -5, -10, 1}, {5, 5, -10, 1}, {-5, 5, -10, 1}};
    static const Vec spheres[] = {
        {0.0f, 0.0f, -20.0f, 1.0f},  /* behind the middle of the square */
        {0.0f, 0.0f, -5.0f, 1.0f},   /* in front of it */
        {0.0f, 0.0f, -10.5f, 1.0f},  /* across its plane */
        {8.0f, 0.0f, -20.0f, 1.0f},  /* inside the shadow, near its side */
        {9.0f, 0.0f, -20.0f, 1.0f},  /* across the side of the shadow */
        {30.0f, 0.0f, -20.0f, 1.0f}, /* beside it */
        {0.0f, -8.0f, -20.0f, 1.0f},  {0.0f, 9.5f, -20.0f, 1.0f},
        {3.0f, 3.0f, -200.0f, 20.0f}, {3.0f, 3.0f, -200.0f, 90.0f},
    };
    static const int expected[] = {1, 0, 0, 1, 0, 0, 1, 0, 1, 0};

    set_view_volume();
    x1_xglCullingMapInit();
    CHECK(x1_xglCullingCheck(&test_camera, &spheres[0]) == 0);

    for (int winding = 0; winding < 2; winding++) {
        s_inCulling.count = 1;
        for (int i = 0; i < 4; i++)
            s_inCulling.volumes[0].cullingCorners[i] = corners[winding ? 3 - i : i];
        for (size_t i = 0; i < sizeof(spheres) / sizeof(spheres[0]); i++) {
            const Vec *sphere = &spheres[i];
            CHECK(ref_occluded(sphere->x, sphere->y, sphere->z, sphere->w) == expected[i]);
            CHECK(x1_xglCullingCheck(&test_camera, sphere) == expected[i]);
            CHECK(x1_check_occlusion(&s_inCulling.volumes[0], &test_camera, sphere) == expected[i]);
            CHECK(x1_xglCullingCheckSeparate(&test_camera, sphere) == expected[i]);
        }
        CHECK(close_to(s_inCulling.volumes[0].occlusionDepth, 10.0, EPS));
    }

    /* A hidden sphere inside the view volume is clipped by the full test and not by the
     * test without culling. Culling can be switched off. */
    CHECK(x1_nmlModelCalcClipNoCulling(&spheres[0]) == 0);
    CHECK(x1_nmlModelCalcClip(&spheres[0]) == 1);
    CHECK(x1_nmlModelCalcClip(&spheres[1]) == 0);
    x1_xglCullingIgnore();
    CHECK(x1_nmlModelCalcClip(&spheres[0]) == 0);
    x1_xglCullingIgnoreOff();
    CHECK(x1_nmlModelCalcClip(&spheres[0]) == 1);
    s_inCulling.count = 0;
    CHECK(x1_nmlModelCalcClip(&spheres[0]) == 0);
}

int main(void) {
    /* Game threads run with rounding toward zero and without denormals. */
    zrt_float_mode_enter();

    CHECK(x1_vu0_vf[0][0] == 0.0f && x1_vu0_vf[0][3] == 1.0f);

    test_scalars();
    test_hermite();
    test_vectors();
    test_angles();
    test_matrices();
    test_projection();
    test_face_point();
    test_clip();
    test_culling();

    CHECK(x1_vu0_vf[0][0] == 0.0f && x1_vu0_vf[0][1] == 0.0f && x1_vu0_vf[0][2] == 0.0f && x1_vu0_vf[0][3] == 1.0f);

    printf("test_x1_mmath: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
