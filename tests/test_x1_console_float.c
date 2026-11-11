/* Game sites that divide or take a square root where the console's float unit and IEEE differ:
 * the console has no infinity and no NaN (a division by zero gives the largest finite float with
 * the sign of the quotient, a square root takes the magnitude, and a conversion of an
 * out-of-range float to an integer saturates). Each case below gave infinity or NaN on the host
 * before the site followed the console, and still gives the plain result where nothing
 * overflows.
 *
 * The test needs no game data. */
#include "shared.h"
#include "ov01/calc.h"
#include "zohar/zlog.h"
#include "zohar/zrt.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#undef printf

void x1_Get_One_Step(float length, const Vector4 *source, const Vector4 *destination, Vector4 *output);
float x1_xglAsin(float value);

static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAILED line %d: %s\n", __LINE__, #condition);                                                      \
        }                                                                                                              \
    } while (0)

static int finite4(const Vector4 *v) {
    return isfinite(v->x) && isfinite(v->y) && isfinite(v->z) && isfinite(v->w);
}

/* main/get.c: an enemy that stands on its step limit takes a step of 0. */
static void test_one_step(void) {
    Vector4 source = {3.0f, 1.0f, -2.0f, 1.0f};
    Vector4 destination = source;
    Vector4 away = {6.0f, 1.0f, 2.0f, 1.0f};
    Vector4 output;

    x1_Get_One_Step(0.5f, &source, &destination, &output);
    CHECK(finite4(&output));
    CHECK(output.x == 0.0f && output.y == 0.0f && output.z == 0.0f && output.w == 1.0f);
    /* A distance of 5 along (3, 4): the plain step. */
    x1_Get_One_Step(0.5f, &source, &away, &output);
    CHECK(fabsf(output.x - 0.3f) < 1e-6f && fabsf(output.z - 0.4f) < 1e-6f);
}

/* main/look.c: the arc sine of a matrix element rounded just past 1. */
static void test_asin(void) {
    float above = nextafterf(1.0f, 2.0f);
    float at_one = x1_xglAsin(1.0f);
    float result = x1_xglAsin(above);

    CHECK(isfinite(result));
    CHECK(fabsf(result - at_one) < 1e-3f);
    CHECK(fabsf(x1_xglAsin(0.5f) - 0.5235988f) < 1e-3f);
}

/* ov01/calc.c: a battle path of one frame has a segment step of 0. */
static void test_spline_one_frame(void) {
    static Vector4 points[5] = {{0, 0, 0, 1}, {1, 0, 0, 1}, {2, 0, 0, 1}, {3, 0, 0, 1}, {4, 0, 0, 1}};
    CalcSpline spline;
    Vector4 out = {7.0f, 8.0f, 9.0f, 1.0f};
    uint64_t reports = zdbg_assert_count(ZDBG_KIND_ORIGINAL_BUG);
    int mode;

    for (mode = 0; mode <= 3; mode++) {
        if (mode == 2)
            continue;
        x1_calcSplineInit(&spline, points, 5, 1);
        out.x = 7.0f;
        CHECK(x1_calcSpline(&spline, &out, mode) == 0);
        CHECK(finite4(&out) && out.x == 7.0f);
        /* The next frame ends the curve on its last point. */
        CHECK(x1_calcSpline(&spline, &out, mode) == 1);
        CHECK(out.x == 4.0f);
    }
    CHECK(zdbg_assert_count(ZDBG_KIND_ORIGINAL_BUG) == reports + 1);
    /* A longer path: the plain evaluation. */
    x1_calcSplineInit(&spline, points, 5, 9);
    spline.frame = 4;
    CHECK(x1_calcSpline(&spline, &out, 0) == 0);
    CHECK(fabsf(out.x - 2.0f) < 1e-5f);
}

int main(void) {
    zrt_float_mode_enter();
    test_one_step();
    test_asin();
    test_spline_one_frame();
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
