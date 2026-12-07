#include "common.h"
#include "shared.h"
#include "vu0_macro.h"
#include "main/xgl_2.h"

typedef struct Vector2 {
    float x;
    float y;
} Vector2;

typedef unsigned char u8;

extern u8 x3_gScratchWindowViewport[16];
extern u8 x3_gScratchWindowSourceSize[16];

typedef int s32;

/* Scratch window screen mapping state set by scratchWindowMapSet (it belongs to the window code, not to the camera
   waves). The symbol names stay: static data names reach the object file, so a rename breaks the byte-identical gate.
   sWaveScaleX scale x, sWaveScaleY scale y, sWaveInvScaleX inverse scale x,
   sWaveInvScaleY inverse scale y, sWaveOriginX origin x, sWaveOriginY origin y. */
static float sWaveScaleX;
static float sWaveScaleY;
static float sWaveInvScaleX;
static float sWaveInvScaleY;
static float sWaveOriginX;
static float sWaveOriginY;

/* Stores the viewport rectangle (dest: origin xy, far corner zw), its
   scale from the source size, and the source size itself. */
void x3_scratchWindowMapSet(DoublewordVector4 *viewportRect, const Vector2 *sourceExtent) {
    float scaleX;
    float scaleY;

    /* kept: the int subtraction, then the float conversion, is the emitted order */
    scaleX = sourceExtent->x / __builtin_fabsf((float)((int)viewportRect->vector.z - (int)viewportRect->vector.x));
    scaleY = sourceExtent->y / __builtin_fabsf((float)((int)viewportRect->vector.w - (int)viewportRect->vector.y));
    sWaveOriginX = viewportRect->vector.x;
    sWaveOriginY = viewportRect->vector.y;
    ((u64 *)x3_gScratchWindowViewport)[0] = viewportRect->words[0];
    ((u64 *)x3_gScratchWindowViewport)[1] = viewportRect->words[1];
    sWaveScaleX = scaleX;
    sWaveScaleY = scaleY;
    sWaveInvScaleX = 1.0f / scaleX;
    sWaveInvScaleY = 1.0f / scaleY;
    *(Vector2 *)x3_gScratchWindowSourceSize = *sourceExtent;
}

/* Maps a screen point into the space of the scratch window: origin-relative, scaled by sWaveScaleX/sWaveScaleY. */
void x3_scratchWindowScreenToLocal(Vector2 *wavePoint, const Vector2 *screenPoint) {
    wavePoint->x = (screenPoint->x - sWaveOriginX) * sWaveScaleX;
    wavePoint->y = (screenPoint->y - sWaveOriginY) * sWaveScaleY;
}

extern float gCameraWaveSavedEdgeX[2];
extern float gCameraWaveSavedEdgeY[2];

/* Maps a point of the window space back to the screen; the source-extent and zero
   coordinates are the two edge cases that use saved values. */
void x3_scratchWindowLocalToScreen(Vector2 *screenPoint, const Vector2 *wavePoint) {
    if (wavePoint->x == ((Vector2 *)x3_gScratchWindowSourceSize)->x) {
        screenPoint->x = gCameraWaveSavedEdgeX[0];
    } else if (wavePoint->x == 0.0f) {
        screenPoint->x = ((Vector4 *)x3_gScratchWindowViewport)->x;
    } else {
        screenPoint->x = wavePoint->x * sWaveInvScaleX + sWaveOriginX;
    }
    if (wavePoint->y == ((Vector2 *)x3_gScratchWindowSourceSize)->y) {
        screenPoint->y = gCameraWaveSavedEdgeY[0];
    } else if (wavePoint->y == 0.0f) {
        screenPoint->y = ((Vector4 *)x3_gScratchWindowViewport)->y;
    } else {
        screenPoint->y = wavePoint->y * sWaveInvScaleY + sWaveOriginY;
    }
}

typedef signed char s8;

typedef float f32;

typedef struct CameraWaveSlot {
    s8 waveMode;
    u8 unmodeled_01[3];
    f32 cycleLength;
    f32 duration;
    f32 phaseDelay;
    f32 elapsed;
    f32 blend;
    u8 unmodeled_18[8];
    AlignedVector4 startVector;
    AlignedVector4 endVector;
    Vector4 blendCurrent;
    Vector4 jitterOffset;
} CameraWaveSlot;

extern CameraWaveSlot x3_gCameraWaveSlotArray[6];

/* Stops and zeroes all six camera wave slots (0x240 bytes). */
void x3_cameraWaveSlotsClear(void) {
    memset(x3_gCameraWaveSlotArray, 0, 0x240);
}

s32 x3_cameraPendingSave();
s32 x3_cameraWaveSlotStep();

/* Steps every running camera wave slot (waveMode != 0) once: cameraPendingSave runs first, and the slot is switched off
 * when cameraWaveSlotStep returns nonzero. */
void x3_cameraWaveSlotsUpdate(void) {
    s32 cameraSlotIndex;
    CameraWaveSlot *cameraSlot;
    cameraSlot = x3_gCameraWaveSlotArray;
    for (cameraSlotIndex = 0; cameraSlotIndex < 6; cameraSlotIndex++) {
        if (cameraSlot->waveMode != 0) {
            x3_cameraPendingSave();
            if (x3_cameraWaveSlotStep(cameraSlot) != 0) {
                cameraSlot->waveMode = 0;
            }
        }
        cameraSlot++;
    }
}

void x3_cameraWaveSlotsClear();

/* Resets every camera wave slot (same as cameraWaveSlotsClear). */
void x3_cameraWaveSlotsReset(void) {
    x3_cameraWaveSlotsClear();
}

/* Starts wave slot `waveSlotIndex` with a mode (0..13), its start and end amplitudes, the cycle and the
   duration in frames, and a zeroed phase and elapsed time; ignored when the slot, the mode, the cycle or the
   duration is out of range. */
void x3_cameraWaveSlotStart(s32 waveSlotIndex, s32 waveKind, Vector4 *waveStart, Vector4 *waveEnd, s32 cycle,
                         s32 duration) {
    if ((u32)waveSlotIndex >= 6) {
        return;
    }
    if (waveKind >= 14) {
        return;
    }
    if (waveKind < 0) {
        return;
    }
    if ((f32)cycle <= 0.0f) {
        return;
    }
    if ((f32)duration <= 0.0f) {
        return;
    }
    x3_gCameraWaveSlotArray[waveSlotIndex].waveMode = waveKind;
    x3_gCameraWaveSlotArray[waveSlotIndex].startVector = *waveStart;
    x3_gCameraWaveSlotArray[waveSlotIndex].endVector = *waveEnd;
    x3_gCameraWaveSlotArray[waveSlotIndex].cycleLength = (f32)cycle;
    x3_gCameraWaveSlotArray[waveSlotIndex].duration = (f32)duration;
    x3_gCameraWaveSlotArray[waveSlotIndex].phaseDelay = 0.0f;
    x3_gCameraWaveSlotArray[waveSlotIndex].elapsed = 0.0f;
    x3_gCameraWaveSlotArray[waveSlotIndex].blend = 9999.0f;
    memset(&x3_gCameraWaveSlotArray[waveSlotIndex].blendCurrent, 0, 16);
}

f32 x3_floatWrapToPeriod(f32 value, f32 period);

/* Changes wave slot `waveSlotIndex` while it runs: carries the elapsed time over into the phase offset
   (wrapped into one cycle, or cleared), then stores the new mode, amplitudes, cycle and duration and restarts
   the elapsed time. */
void x3_cameraWaveSlotUpdate(s32 waveSlotIndex, s32 waveKind, Vector4 *waveStart, Vector4 *waveEnd, s32 cycle,
                          s32 duration) {
    CameraWaveSlot *waveSlot;
    CameraWaveSlot *slotArray;
    CameraWaveSlot *waveSlotRef;

    if ((u32)waveSlotIndex >= 6) {
        return;
    }
    if (waveKind >= 14) {
        return;
    }
    if (waveKind < 0) {
        return;
    }
    if ((f32)cycle <= 0.0f) {
        return;
    }
    if ((f32)duration <= 0.0f) {
        return;
    }
    slotArray = x3_gCameraWaveSlotArray;
    waveSlot = slotArray + waveSlotIndex;
    if (waveSlot->cycleLength != 0.0f) {
        waveSlot->phaseDelay = x3_floatWrapToPeriod(waveSlot->phaseDelay + x3_gCameraWaveSlotArray[waveSlotIndex].elapsed,
                                                 waveSlot->cycleLength);
    } else {
        waveSlot->phaseDelay = 0.0f;
    }
    waveSlotRef = x3_gCameraWaveSlotArray + waveSlotIndex;
    x3_gCameraWaveSlotArray[waveSlotIndex].waveMode = waveKind;
    x3_gCameraWaveSlotArray[waveSlotIndex].startVector = *waveStart;
    x3_gCameraWaveSlotArray[waveSlotIndex].endVector = *waveEnd;
    waveSlotRef->cycleLength = (f32)cycle;
    waveSlotRef->duration = (f32)duration;
    x3_gCameraWaveSlotArray[waveSlotIndex].elapsed = 0.0f;
}

/* Subtracts period from unwrapped while it is not below period, so the result lies in [0, period). */
f32 x3_floatWrapToPeriod(f32 unwrapped, f32 period) {
    f32 remainder;

    remainder = unwrapped;
    if (period <= remainder) {
        do {
            remainder -= period;
        } while (period <= remainder);
    }
    return remainder;
}

typedef struct Vector3 {
    float x;
    float y;
    float z;
} Vector3;

void x3_cameraWaveAddToSourceSlotOne(int unused, const Vector3 *a, const Vector3 *b);
void x3_cameraWaveAddToSourceSlotZero(int unused, const Vector3 *a, const Vector3 *b);
void x3_cameraWaveAddWorldOffset(int unused, const Vector3 *a, const Vector3 *b);
void x3_vector3fLerp(Vector4 *out, const Vector4 *a, const Vector4 *b, f32 t);
u32 x3_xglSRand(void);

/* Advances wave slot `waveSlot` by one frame: lerps the wave position, adds the
   per-kind wave offset, then applies it with
   cameraWaveAddToSourceSlotOne/cameraWaveAddToSourceSlotZero/cameraWaveAddWorldOffset. Returns nonzero when the slot
   has run its duration. */
s32 x3_cameraWaveSlotStep(CameraWaveSlot *waveSlot) {
    f32 x3_floatWrapToPeriod(f32 value, f32 period);
    Vector4 wavePosition;
    Vector4 waveOffset;
    f32 timeStep;
    f32 cyclePhase;
    f32 blendWeight;
    f32 previousTime;
    f32 waveSample;

    timeStep = x3_xglStudioGetCamera2(0)->defaultScale;
    waveSlot->elapsed += timeStep;
    x3_vector3fLerp(&wavePosition, &waveSlot->startVector, &waveSlot->endVector, waveSlot->elapsed / waveSlot->duration);
    if (waveSlot->waveMode < 4) {
        cyclePhase =
            x3_floatWrapToPeriod(waveSlot->elapsed + waveSlot->phaseDelay, waveSlot->cycleLength) / waveSlot->cycleLength;
        waveOffset.x = cyclePhase;
        waveSample = sinf(cyclePhase * 6.283184f);
        waveOffset.x = waveSample;
        waveOffset.z = waveSample;
        waveOffset.y = waveSample;
    } else if (waveSlot->waveMode < 7) {
        cyclePhase =
            x3_floatWrapToPeriod(waveSlot->elapsed + waveSlot->phaseDelay, waveSlot->cycleLength) / waveSlot->cycleLength;
        waveOffset.x = cyclePhase;
        waveSample = sinf(cyclePhase * 3.141592f);
        waveOffset.x = waveSample;
        waveOffset.z = waveSample;
        waveOffset.y = waveSample;
    } else {
        previousTime = waveSlot->elapsed - timeStep;
        if (previousTime + waveSlot->phaseDelay == 0.0f) {
            memset(&waveSlot->blendCurrent, 0, 32);
        }
        blendWeight =
            x3_floatWrapToPeriod(previousTime + waveSlot->phaseDelay, waveSlot->cycleLength) / waveSlot->cycleLength;
        blendWeight = (1.0f - cosf(blendWeight * 3.14f)) * 0.5f;
        if (blendWeight <= waveSlot->blend) {
            waveSlot->blendCurrent = waveSlot->jitterOffset;
            if (waveSlot->duration <= previousTime + waveSlot->cycleLength) {
                memset(&waveSlot->jitterOffset, 0, 16);
            } else {
                waveSlot->jitterOffset.x = ((s32)(x3_xglSRand() % 200) - 100) * 0.01f;
                waveSlot->jitterOffset.y = ((s32)(x3_xglSRand() % 200) - 100) * 0.01f;
                waveSlot->jitterOffset.z = ((s32)(x3_xglSRand() % 200) - 100) * 0.01f;
            }
        }
        x3_vector3fLerp(&waveOffset, &waveSlot->blendCurrent, &waveSlot->jitterOffset, blendWeight);
        waveSlot->blend = blendWeight;
    }
    switch (waveSlot->waveMode) {
    case 1:
    case 4:
    case 11: x3_cameraWaveAddToSourceSlotOne(waveSlot, &wavePosition, &waveOffset); break;
    case 2:
    case 5:
    case 12: x3_cameraWaveAddToSourceSlotZero(waveSlot, &wavePosition, &waveOffset); break;
    case 3:
    case 6:
    case 13: x3_cameraWaveAddWorldOffset(waveSlot, &wavePosition, &waveOffset); break;
    default: return 1;
    }
    return waveSlot->duration <= waveSlot->elapsed;
}

/* One-member union: the view of a source vector slot that the wave adds into. */
typedef union WaveSourceVector {
    Vector3 v;
} WaveSourceVector;

extern WaveSourceVector *x3_gCameraSlotPointers[];

/* Adds the componentwise product of the wave position and offset to source slot 1. */
void x3_cameraWaveAddToSourceSlotOne(int unused, const Vector3 *wavePosition, const Vector3 *waveOffset) {
    x3_gCameraSlotPointers[1]->v.x += wavePosition->x * waveOffset->x;
    x3_gCameraSlotPointers[1]->v.y += wavePosition->y * waveOffset->y;
    x3_gCameraSlotPointers[1]->v.z += wavePosition->z * waveOffset->z;
}

/* Same as cameraWaveAddToSourceSlotOne, into source slot 0. */
void x3_cameraWaveAddToSourceSlotZero(int unused, const Vector3 *wavePosition, const Vector3 *waveOffset) {
    x3_gCameraSlotPointers[0]->v.x += wavePosition->x * waveOffset->x;
    x3_gCameraSlotPointers[0]->v.y += wavePosition->y * waveOffset->y;
    x3_gCameraSlotPointers[0]->v.z += wavePosition->z * waveOffset->z;
}

void x3_xglStudioCameraVectorFromScale(Vector4 *dst, const Vector4 *src);

/* Scales the wave position by the wave offset, transforms the product with
   xglStudioCameraVectorFromScale, and adds it to source slot 0 with a VU0 vector add. */
void x3_cameraWaveAddWorldOffset(int unused, const Vector3 *wavePosition, const Vector3 *waveOffset) {
    AlignedVector4 worldOffset;
    AlignedVector4 scaledOffset;

    scaledOffset.x = wavePosition->x * waveOffset->x;
    scaledOffset.y = wavePosition->y * waveOffset->y;
    scaledOffset.z = wavePosition->z * waveOffset->z;
    scaledOffset.w = 1.0f;
    x3_xglStudioCameraVectorFromScale(&worldOffset, &scaledOffset);
    Vu0AddVector(x3_gCameraSlotPointers[0], x3_gCameraSlotPointers[0], &worldOffset);
}

extern s32 x3_gCameraLastLookAtActorSlot[1];

/* Forgets the look-at actor of the last pair view (cameraAnimUpdate), so the next look-at phase cuts in. */
void x3_cameraForgetLookAtActor(void) {
    x3_gCameraLastLookAtActorSlot[0] = 0;
}

typedef struct CameraAnim {
    u8 unmodeled_00[16];
    Vector4 blendedAngles;
    u8 unmodeled_20[4];
    s32 lookAtActorSlot;
    s32 cameraActorSlot;
    f32 radiusBase;
    Vector4 endAngles;
    Vector4 startAngles;
    s32 transitionStep;
    s32 started;
} CameraAnim;

extern s8 gBattleSyncMode[];
extern Vector4 *x3_gCameraAnglePointers[];
void x3_actorSlotGetVector();
void x3_cameraAnglesBetween();
void x3_cameraAnglesWrapPi();
void x3_cameraSourcesCopyFromObject();
f32 x3_progressCurveQ15A(s32 index);
void x3_cameraAnglesLerp(f32 *outAngles, f32 *a, f32 *b, f32 t);
f32 x3_actorSlotGetRadius();
void x3_pointPlaceAtAngles(CameraAnim *anim, Vector4 *a, Vector4 *b, f32 r);

/* Pair view of the battle: aims from the camera actor (lowered 10 units) at the look-at
   actor (raised 2 units), blends the angles from startAngles to endAngles over
   15 steps and places the camera behind the camera actor (pointPlaceAtAngles), then records the look-at actor. */
void x3_cameraAnimUpdate(CameraAnim *anim) {
    Vector4 lookAtTarget;
    Vector4 cameraSubject;
    s32 lerpWeight;
    f32 actorRadius;
    s32 *lastActorSlot = x3_gCameraLastLookAtActorSlot;

    x3_actorSlotGetVector(&lookAtTarget, anim->lookAtActorSlot, 0);
    lookAtTarget.y = lookAtTarget.y + 2.0f;
    if (anim->started == 0) {
        x3_actorSlotGetVector(&cameraSubject, anim->cameraActorSlot, 1);
        cameraSubject.y = cameraSubject.y + -10.0f;
        x3_cameraAnglesBetween(&anim->endAngles, &cameraSubject, &lookAtTarget);
        x3_cameraAnglesWrapPi(&anim->endAngles);
        anim->startAngles = *x3_gCameraAnglePointers[0];
        x3_cameraAnglesWrapPi(&anim->startAngles);
        if (!(gBattleSyncMode[0] == 3 && *lastActorSlot == anim->lookAtActorSlot)) {
            anim->transitionStep = 15;
        } else {
            anim->transitionStep = 0;
        }
        anim->started = 1;
    }
    if (anim->transitionStep < 15) {
        anim->transitionStep = anim->transitionStep + 1;
    }
    if (anim->transitionStep < 16) {
        lerpWeight = (s32)((f32)anim->transitionStep / 15.0f * 32768.0f);
        /* the anim fields are Vector4 and the lerp takes float arrays: the casts only change the pointer type */
        x3_cameraAnglesLerp((f32 *)&anim->blendedAngles, (f32 *)&anim->startAngles, (f32 *)&anim->endAngles,
                         x3_progressCurveQ15A(lerpWeight));
        actorRadius = x3_actorSlotGetRadius(anim->lookAtActorSlot);
        x3_pointPlaceAtAngles(anim, &lookAtTarget, &anim->blendedAngles, anim->radiusBase + actorRadius);
    }
    if (anim->transitionStep == 15) {
        anim->transitionStep = 9999;
    }
    x3_cameraSourcesCopyFromObject(anim);
    *lastActorSlot = anim->lookAtActorSlot;
}

CameraWaveSlot x3_gCameraWaveSlotArray[6];
u8 x3_gTextLineBuffer[16];

s32 x3_gCameraLastLookAtActorSlot[1] = {0};
