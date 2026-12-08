#include "common.h"

/*
 * Q15 progress curve A: maps a Q15 progress value n (0..32767) to a float in
 * [0, 1]. Values outside the range clamp to 0 or 1. Three control points are
 * computed from n, then blended twice with Q15 lerps.
 */
float x3_progressCurveQ15A(int n) {
    int controlPoints[3];
    int lerpPoints[2];
    int curveValue;

    if (n <= 0) {
        return 0.0f;
    }
    if (n > 32767) {
        return 1.0f;
    }
    controlPoints[0] = (n * 0x8280) >> 15;
    controlPoints[1] = 0x8280 + ((n * -1312) >> 15);
    controlPoints[2] = 0x7D60 + ((n * 672) >> 15);
    lerpPoints[0] = controlPoints[1] - controlPoints[0];
    lerpPoints[0] *= n;
    lerpPoints[0] >>= 15;
    lerpPoints[0] += controlPoints[0];
    lerpPoints[1] = controlPoints[2] - controlPoints[1];
    lerpPoints[1] *= n;
    lerpPoints[1] >>= 15;
    lerpPoints[1] += controlPoints[1];
    curveValue = lerpPoints[1] - lerpPoints[0];
    curveValue *= n;
    curveValue >>= 15;
    curveValue += lerpPoints[0];
    return (float)curveValue * 0.000030517578f;
}

/*
 * Q15 progress curve B: same two-stage Q15 blend as progress curve A, with
 * its own control point table. Clamps like curve A.
 */
float x3_progressCurveQ15B(int n) {
    int controlPoints[3];
    int lerpPoints[2];
    int curveValue;

    if (n <= 0) {
        return 0.0f;
    }
    if (n > 32767) {
        return 1.0f;
    }
    controlPoints[0] = (n * 1312) >> 15;
    controlPoints[1] = 1312;
    controlPoints[2] = 1312 + ((n * 31456) >> 15);
    lerpPoints[0] = controlPoints[1] - controlPoints[0];
    lerpPoints[0] *= n;
    lerpPoints[0] >>= 15;
    lerpPoints[0] += controlPoints[0];
    lerpPoints[1] = controlPoints[2] - controlPoints[1];
    lerpPoints[1] *= n;
    lerpPoints[1] >>= 15;
    lerpPoints[1] += controlPoints[1];
    curveValue = lerpPoints[1] - lerpPoints[0];
    curveValue *= n;
    curveValue >>= 15;
    curveValue += lerpPoints[0];
    return (float)curveValue * 0.000030517578f;
}

typedef float f32;

/* Q15 sample to float: scales the fixed-point value by 1/32768 (0.000030517578). */
f32 x3_fixedQ15ToFloat(f32 fixedSample) {
    return fixedSample * 0.000030517578f;
}
