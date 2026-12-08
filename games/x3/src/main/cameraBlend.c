#include "common.h"
#include "shared.h"
#include "main/cameraShared.h"

/* Clamps valueToClamp to the closed range [lowerBound, upperBound]. */
f32 x3_floatClamp(f32 valueToClamp, f32 lowerBound, f32 upperBound) {
    f32 clampedValue = valueToClamp;

    if (valueToClamp < lowerBound) {
        clampedValue = lowerBound;
    } else if (upperBound < valueToClamp) {
        clampedValue = upperBound;
    }
    return clampedValue;
}

/* The state of the running blend between cameras. The original kept it in a table of two words (the pair record
 * address and the frame count) and three more objects. Each is a named member here, and the pair record is a pointer. */
static struct CameraBlendRun {
    const CameraBlendPair *pair; /* the pair record of the running blend, 0 when no blend runs */
    s32 elapsedFrames;           /* frames of the blend that have run */
    Vector4 startPosition;       /* camera position when the blend started */
    Vector4 startAngles;         /* camera rotation when the blend started */
    f32 startFov;                /* field of view when the blend started */
} gCameraBlend;

/* Ends the blend between cameras: clears the pair record and the frame count. */
void x3_cameraBlendClear(void) {
    gCameraBlend.pair = 0;
    gCameraBlend.elapsedFrames = 0;
}

/* Starts a blend between cameras: keeps the pair record (curve, frames), zeroes the frame count and saves the current
 * camera position, angles and field of view as the start of the blend. */
void x3_cameraBlendStart(const CameraBlendPair *pair) {
    gCameraBlend.elapsedFrames = 0;
    gCameraBlend.startPosition = *x3_gCameraSlotPointers.position;
    gCameraBlend.startAngles = *x3_gCameraSlotPointers.angles;
    gCameraBlend.pair = pair;
    gCameraBlend.startFov = *x3_gCameraSlotPointers.fovSlot;
}

f32 x3_fixedQ15ToFloat(f32 value);
f32 x3_progressCurveQ15A(s32 n);
f32 x3_progressCurveQ15B(s32 n);
f32 x3_cameraCurveQuickSlowQuick(s32 n);
f32 x3_cameraCurveSmoothStep(s32 n);

/* Advances the blend between cameras by one frame: lerps the camera position, angles and field of view from
 * the saved start toward the current values, ends the blend when its curve reaches 1, and for curve kind 8 sends a sine
 * bump to slot setup 0x20. */
void x3_cameraBlendUpdate(void) {
    s32 elapsedFrames;
    f32 curveT;
    SlotSetup setup;

    if (gCameraBlend.pair == 0) {
        return;
    }
    elapsedFrames = gCameraBlend.elapsedFrames + 1;
    gCameraBlend.elapsedFrames = elapsedFrames;
    if (elapsedFrames >= gCameraBlend.pair->limit) {
        gCameraBlend.pair = 0;
        return;
    }
    curveT = x3_cameraCurveProgress(gCameraBlend.pair->curveKind, elapsedFrames, gCameraBlend.pair->limit);
    if (curveT >= 1.0f) {
        gCameraBlend.pair = 0;
        return;
    }
    x3_vector3fLerp(x3_gCameraSlotPointers.position, &gCameraBlend.startPosition, x3_gCameraSlotPointers.position, curveT);
    x3_cameraAnglesLerp(x3_gCameraSlotPointers.angles, &gCameraBlend.startAngles, x3_gCameraSlotPointers.angles, curveT);
    x3_floatLerp(x3_gCameraSlotPointers.fovSlot, gCameraBlend.startFov, *x3_gCameraSlotPointers.fovSlot, curveT);
    if (gCameraBlend.pair->curveKind != 8) {
        return;
    }
    memset(&setup, 0, sizeof(setup));
    setup.value = (s32)(sinf(curveT * 3.14f) * 75.0f);
    x3_slotSetupMode1(32, 4, &setup);
}

/* Progress 0..1 of a curve of the given kind after elapsedFrames of durationFrames. Kind 1 (and
 * the default) is linear, 2 is the quick-slow-quick curve of cameraCurveQuickSlowQuick, 3 and 8 are the smooth start
 * and stop of cameraCurveSmoothStep, 4 and 5 use progressCurveQ15A and progressCurveQ15B, 6 is already done, 7 starts a
 * cross fade while elapsedFrames <= 1. */
f32 x3_cameraCurveProgress(s32 curveKind, f32 elapsedFrames, f32 durationFrames) {
    s32 progressQ15;

    if (durationFrames == 0.0f) {
        return 1.0f;
    }
    progressQ15 = (elapsedFrames * 32768.0f) / durationFrames;
    switch (curveKind) {
    default:
    case 1: return x3_fixedQ15ToFloat(progressQ15);
    case 2: return x3_cameraCurveQuickSlowQuick(progressQ15);
    case 3:
    case 8: return x3_cameraCurveSmoothStep(progressQ15);
    case 4: return x3_progressCurveQ15A(progressQ15);
    case 5: return x3_progressCurveQ15B(progressQ15);
    case 6: return 1.0f;
    case 7:
        if (elapsedFrames <= 1.0f) {
            s32 cmd[2] = {durationFrames, 2};

            x3_filterCrossFadeStart(cmd);
            return 0.0f;
        }
        return 1.0f;
    }
}

/* Lerps startVector toward endVector by t, component by component, into outVector. */
void x3_vector3fLerp(Vector4 *outVector, const Vector4 *startVector, const Vector4 *endVector, f32 t) {
    f32 startX;
    f32 startY;
    f32 startZ;

    startX = startVector->x;
    outVector->x = ((endVector->x - startX) * t) + startX;
    startY = startVector->y;
    outVector->y = ((endVector->y - startY) * t) + startY;
    startZ = startVector->z;
    outVector->z = ((endVector->z - startZ) * t) + startZ;
}

/* Lerps the three angles a -> b by t. A difference above pi goes the other way round. */
void x3_cameraAnglesLerp(Vector4 *outAngles, const Vector4 *a, const Vector4 *b, f32 t) {
    s32 i;
    f32 startAngle;
    f32 endAngle;
    f32 angleDelta;
    f32 angleDistance;
    f32 wrappedDelta;
    f32 *out = &outAngles->x;
    const f32 *start = &a->x;
    const f32 *end = &b->x;

    for (i = 0; i < 3; i++) {
        endAngle = end[i];
        startAngle = start[i];
        angleDelta = endAngle - startAngle;
        angleDistance = __builtin_fabsf(angleDelta);
        if (angleDistance < 3.1415903568267822f) {
            out[i] = angleDelta * t + startAngle;
        } else {
            wrappedDelta = (6.2831807136535645f - angleDistance) * t;
            if (angleDelta > 0.0f) {
                out[i] = startAngle - wrappedDelta;
            } else {
                out[i] = startAngle + wrappedDelta;
            }
        }
    }
}

/* Writes startScalar + (endScalar - startScalar) * t into outScalar. */
void x3_floatLerp(f32 *outScalar, f32 startScalar, f32 endScalar, f32 t) {
    *outScalar = ((endScalar - startScalar) * t) + startScalar;
}

/* Returns the pair record of the running blend (0 when no blend runs). */
const CameraBlendPair *x3_cameraBlendPairRecord(void) {
    return gCameraBlend.pair;
}

/* Quick-slow-quick progress (not an ease-out) for the Q15 time n: a quadratic Bezier with control points a = 0.65 n,
 * b = 0.65 - 0.30 n and c = a + 0.35, evaluated at n and returned as a float in 0..1. */
f32 x3_cameraCurveQuickSlowQuick(s32 n) {
    /* kept: the curve[] stores are never read but decide the emitted order */
    s32 curve[6];
    s32 bezierStartPoint;
    s32 bezierMiddlePoint;
    s32 bezierEndPoint;
    s32 firstLerp;
    s32 secondLerp;
    s32 curvePoint;
    f32 curveProgress;

    curveProgress = 0.0f;
    if (n > 0) {
        curveProgress = 1.0f;
        if (n <= 32767) {
            bezierStartPoint = (21312 * n) >> 15;
            bezierMiddlePoint = 21312 + ((-9856 * n) >> 15);
            bezierEndPoint = bezierStartPoint + 11456;
            curve[0] = bezierStartPoint;
            curve[1] = bezierMiddlePoint;
            curve[2] = bezierEndPoint;
            firstLerp = (((bezierMiddlePoint - bezierStartPoint) * n) >> 15) + bezierStartPoint;
            secondLerp = (((bezierEndPoint - bezierMiddlePoint) * n) >> 15) + bezierMiddlePoint;
            curve[4] = firstLerp;
            curve[5] = secondLerp;
            curvePoint = (((secondLerp - firstLerp) * n) >> 15) + firstLerp;
            curveProgress = curvePoint * 3.0517578125e-05f;
        }
    }
    return curveProgress;
}

/* Smooth start and stop progress for the Q15 time n: the time is shifted by half a period, a similar
 * quadratic Bezier is evaluated on it, and the result is recentred on 16384. */
f32 x3_cameraCurveSmoothStep(s32 n) {
    /* kept: the curve[] stores are never read but decide the emitted order */
    s32 curve[6];
    s32 shiftedTime;
    s32 bezierStartPoint;
    s32 bezierMiddlePoint;
    s32 bezierEndPoint;
    s32 firstLerp;
    s32 secondLerp;
    s32 curvePoint;
    f32 curveProgress;

    shiftedTime = n;
    if (shiftedTime <= 0) {
        return 0.0f;
    }
    if (shiftedTime > 32767) {
        return 1.0f;
    }
    shiftedTime = n < 16384 ? n + 16384 : n - 16384;
    bezierStartPoint = ((shiftedTime * 3) << 13) >> 15;
    bezierMiddlePoint = 24576 + ((-(shiftedTime << 14)) >> 15);
    bezierEndPoint = bezierStartPoint + 8192;
    curve[1] = bezierMiddlePoint;
    curve[0] = bezierStartPoint;
    curve[2] = bezierEndPoint;
    firstLerp = (((bezierMiddlePoint - bezierStartPoint) * shiftedTime) >> 15) + bezierStartPoint;
    secondLerp = (((bezierEndPoint - bezierMiddlePoint) * shiftedTime) >> 15) + bezierMiddlePoint;
    curve[4] = firstLerp;
    curve[5] = secondLerp;
    curvePoint = (((secondLerp - firstLerp) * shiftedTime) >> 15) + firstLerp;
    curveProgress = curvePoint;
    if (shiftedTime > 16384) {
        curveProgress = curveProgress - 16384.0f;
    } else {
        curveProgress = curveProgress + 16384.0f;
    }
    return curveProgress * 3.0517578125e-05f;
}
