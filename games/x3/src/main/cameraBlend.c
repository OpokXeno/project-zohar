#include "common.h"
#include "shared.h"

typedef float f32;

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

typedef int s32;

s32 x3_gCameraBlendState[4];

/* Ends the blend between cameras: clears the 8-byte blend state at gCameraBlendState (the pair record pointer and the
 * frame count). */
void x3_cameraBlendClear(void) {
    memset(x3_gCameraBlendState, 0, 8);
}

extern void *x3_gCameraSlotPointers[];
extern s32 x3_gCameraBlendStartPosition[4];
extern s32 x3_gCameraBlendStartAngles[4];
static f32 gCameraTargetFloat;

typedef struct CameraBlendProgress {
    s32 pairRecord;
    f32 elapsedFrames;
} CameraBlendProgress;

/* The progress of the running blend at gCameraBlendState (a sized array in this file, so the view is a macro). */
#define gCameraBlendProgress (*(CameraBlendProgress *)x3_gCameraBlendState)

/* Starts a blend between cameras: keeps the pair record (curve, frames) in the blend state, zeroes the frame
 * count and saves the current camera position, angles and field of view as the start of the blend. */
void x3_cameraBlendStart(s32 pairRecord) {
    gCameraBlendProgress.elapsedFrames = 0.0f;
    *(Vector4 *)x3_gCameraBlendStartPosition = *(Vector4 *)x3_gCameraSlotPointers[0];
    *(Vector4 *)x3_gCameraBlendStartAngles = *(Vector4 *)x3_gCameraSlotPointers[1];
    gCameraBlendProgress.pairRecord = pairRecord;
    gCameraTargetFloat = *(f32 *)x3_gCameraSlotPointers[2];
}

typedef struct CameraBlendPair {
    unsigned char curveKind; /* +0x00: the curve passed to cameraCurveProgress */
    unsigned char limit;     /* +0x01: frame count of the blend */
} CameraBlendPair;

typedef struct Vector3f {
    f32 x;
    f32 y;
    f32 z;
} Vector3f;

typedef struct CameraSlotPointers {
    struct Vector3f *position;
    struct Vector3f *angles;
    f32 *fovSlot;
} CameraSlotPointers;

s32 x3_gCameraBlendStartPosition[4];
s32 x3_gCameraBlendStartAngles[4];

#define cameraSlots (*(CameraSlotPointers *)x3_gCameraSlotPointers)
#define cameraActivePair (*(CameraBlendPair **)x3_gCameraBlendState)

void x3_vector3fLerp(Vector3f *outVector, Vector3f *startVector, Vector3f *endVector, f32 t);
void x3_cameraAnglesLerp(f32 *outAngles, f32 *a, f32 *b, f32 t);
void x3_floatLerp(f32 *outScalar, f32 startScalar, f32 endScalar, f32 t);
f32 x3_cameraCurveProgress(s32 curveKind, f32 elapsedFrames, f32 durationFrames);
void x3_slotSetupMode1(s32 slotIndex, s32 setupValue, s32 *values);

/* Advances the blend between cameras by one frame: lerps the camera position, angles and field of view from
 * the saved start toward the current values, ends the blend when its curve reaches 1, and for curve kind 8 sends a sine
 * bump to slot setup 0x20. */
void x3_cameraBlendUpdate(void) {
    s32 elapsedFrames;
    f32 curveT;
    s32 setupValues[15];

    if (cameraActivePair == 0) {
        return;
    }
    elapsedFrames = x3_gCameraBlendState[1] + 1;
    x3_gCameraBlendState[1] = elapsedFrames;
    if (elapsedFrames >= cameraActivePair->limit) {
        cameraActivePair = 0;
        return;
    }
    curveT = x3_cameraCurveProgress(cameraActivePair->curveKind, elapsedFrames, cameraActivePair->limit);
    if (curveT >= 1.0f) {
        cameraActivePair = 0;
        return;
    }
    x3_vector3fLerp(cameraSlots.position, (struct Vector3f *)x3_gCameraBlendStartPosition, cameraSlots.position, curveT);
    x3_cameraAnglesLerp(cameraSlots.angles, (f32 *)x3_gCameraBlendStartAngles, cameraSlots.angles, curveT);
    x3_floatLerp(cameraSlots.fovSlot, gCameraTargetFloat, *cameraSlots.fovSlot, curveT);
    if (cameraActivePair->curveKind != 8) {
        return;
    }
    memset(setupValues, 0, 60);
    setupValues[0] = (s32)(sinf(curveT * 3.14f) * 75.0f);
    x3_slotSetupMode1(32, 4, setupValues);
}

f32 x3_cameraCurveQuickSlowQuick(s32 n);
f32 x3_cameraCurveSmoothStep(s32 n);
f32 x3_progressCurveQ15A(s32 n);
f32 x3_progressCurveQ15B(s32 n);
f32 x3_fixedQ15ToFloat(f32 value);
void x3_filterCrossFadeStart(s32 *cmd);

/* Progress 0..1 of a curve of the given kind after elapsedFrames of durationFrames. Kind 1 (and
 * the default) is linear; 2 is the quick-slow-quick curve of cameraCurveQuickSlowQuick; 3 and 8 are the smooth start
 * and stop of cameraCurveSmoothStep; 4 and 5 use progressCurveQ15A and progressCurveQ15B; 6 is already done; 7 sends a
 * scratchpad command while elapsedFrames <= 1. */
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
void x3_vector3fLerp(Vector3f *outVector, Vector3f *startVector, Vector3f *endVector, f32 t) {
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
void x3_cameraAnglesLerp(f32 *outAngles, f32 *a, f32 *b, f32 t) {
    s32 i;
    s32 componentOffset;
    f32 startAngle;
    f32 endAngle;
    f32 angleDelta;
    f32 angleDistance;
    f32 wrappedDelta;

    for (i = 0; i < 3; i++) {
        componentOffset = i * 4;
        /* kept: the shared byte offset decides the emitted addressing of both loads */
        endAngle = *(f32 *)((u8 *)b + componentOffset);
        startAngle = *(f32 *)((u8 *)a + componentOffset);
        angleDelta = endAngle - startAngle;
        angleDistance = __builtin_fabsf(angleDelta);
        if (angleDistance < 3.1415903568267822f) {
            outAngles[i] = angleDelta * t + startAngle;
        } else {
            wrappedDelta = (6.2831807136535645f - angleDistance) * t;
            if (angleDelta > 0.0f) {
                outAngles[i] = startAngle - wrappedDelta;
            } else {
                outAngles[i] = startAngle + wrappedDelta;
            }
        }
    }
}

/* Writes startScalar + (endScalar - startScalar) * t into outScalar. */
void x3_floatLerp(f32 *outScalar, f32 startScalar, f32 endScalar, f32 t) {
    *outScalar = ((endScalar - startScalar) * t) + startScalar;
}

/* Returns the first word of the blend state (the pair record pointer, 0 when no blend runs). */
s32 x3_cameraBlendPairRecord(void) {
    return x3_gCameraBlendState[0];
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

/* File-local uninitialized data, in address order (.sbss). */
static f32 gCameraTargetFloat;
