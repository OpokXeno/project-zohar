#include "common.h"
#include "shared.h"
#include "main/pxy_profile.h"
#include "main/xgl_cur_matrix.h"

/*
 * The value of a curve between two keys at a time. A key holds its time in x, its value in y
 * and the slopes of the curve before and behind it in z and w. With t the place between the
 * two key times:
 *   A.y + (t - 1) * (time - A.x) * (B.z * t + A.w * (t - 1)) + (2t - 3) * t * t * (A.y - B.y)
 * The original had a second, straight form after a test that never took it.
 */
float x2_pxyKeyInterpolate(Vector4Elements *keyA, Vector4Elements *keyB, float time, float blend) {
    const float *a = keyA->component, *b = keyB->component;
    float span = b[0] - a[0];
    float into = time - a[0];
    float t = zgs_console_div(into, span);
    float rise = a[1] - b[1];
    float back = t - 1.0f;
    float slope = b[2] * t;
    float bend, curve;

    (void)blend;
    slope = slope + a[3] * back;
    bend = back * into;
    curve = (back + back) - 1.0f;
    curve = curve * (t * t);
    curve = curve * rise;
    bend = bend * slope;
    bend = bend + a[1];
    bend = bend + curve;
    return 0.0f + bend;
}

/* Takes the four vectors at src through the first three rows of the current matrix, scales each
 * result to length 1 and stores them turned: the four x values at dst, then the y and the z. */
void x2__CurMatrixMul33normXYZW(float *dst, const float *src) {
    int i, lane;

    for (i = 0; i < 4; i++) {
        const float *v = src + i * 4;
        float out[3], square, scale;

        for (lane = 0; lane < 3; lane++) {
            float sum = x2_xglCurMatrix[0][lane] * v[0];

            sum = sum + x2_xglCurMatrix[1][lane] * v[1];
            out[lane] = sum + x2_xglCurMatrix[2][lane] * v[2];
        }
        square = out[0] * out[0];
        square = square + out[1] * out[1];
        square = square + out[2] * out[2];
        scale = zgs_console_div(1.0f, zgs_console_library_sqrt(square));
        dst[i] = out[0] * scale;
        dst[4 + i] = out[1] * scale;
        dst[8 + i] = out[2] * scale;
    }
}

/* The frame profiler measured named stretches of the frame with a timer of the console and
 * could draw the list. The port's own tools measure the frame, so these keep nothing. */
void x2_pxyProfileClearEntries(void) {
}

void x2_pxyProfileBegin(const char *name) {
    (void)name;
}

float x2_pxyProfileEnd(const char *name) {
    (void)name;
    return 0.0f;
}

float x2_pxyProfileEndMs(const char *name) {
    (void)name;
    return 0.0f;
}

float x2_pxyProfileGetMs(const char *name) {
    (void)name;
    return 0.0f;
}

float x2_pxyProfileGetMsUnchecked(const char *name) {
    (void)name;
    return 0.0f;
}

void x2_pxyProfileDrawEntries(void) {
}
