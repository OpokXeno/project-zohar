#include "common.h"
#include "shared.h"
#include "vu0_macro.h"
#include "main/battleCamShotShared.h"
#include "main/cameraShared.h"
#include "main/xgl_2.h"

typedef struct Vector2 {
    float x;
    float y;
} Vector2;

/* The scratch window viewport rectangle (origin xy, far corner zw) and the size of its source. The far corner is also
 * the screen edge that a point on the source extent maps to. */
static Vector4 sScratchWindowViewport;
static Vector2 sScratchWindowSourceSize;

/* Scratch window screen mapping state set by scratchWindowMapSet (it belongs to the window code, not to the camera
   waves). sWaveScaleX scale x, sWaveScaleY scale y, sWaveInvScaleX inverse scale x,
   sWaveInvScaleY inverse scale y, sWaveOriginX origin x, sWaveOriginY origin y. */
static float sWaveScaleX;
static float sWaveScaleY;
static float sWaveInvScaleX;
static float sWaveInvScaleY;
static float sWaveOriginX;
static float sWaveOriginY;

/* Stores the viewport rectangle (dest: origin xy, far corner zw), its
   scale from the source size, and the source size itself. */
void x3_scratchWindowMapSet(const Vector4 *viewportRect, const Vector2 *sourceExtent) {
    float scaleX;
    float scaleY;

    /* The int subtraction, then the float conversion, is the order of the original. */
    scaleX = zgs_console_div(sourceExtent->x, __builtin_fabsf((float)((int)viewportRect->z - (int)viewportRect->x)));
    scaleY = zgs_console_div(sourceExtent->y, __builtin_fabsf((float)((int)viewportRect->w - (int)viewportRect->y)));
    sWaveOriginX = viewportRect->x;
    sWaveOriginY = viewportRect->y;
    sScratchWindowViewport = *viewportRect;
    sWaveScaleX = scaleX;
    sWaveScaleY = scaleY;
    sWaveInvScaleX = zgs_console_div(1.0f, scaleX);
    sWaveInvScaleY = zgs_console_div(1.0f, scaleY);
    sScratchWindowSourceSize = *sourceExtent;
}

/* Maps a screen point into the space of the scratch window: origin-relative, scaled by sWaveScaleX/sWaveScaleY. */
void x3_scratchWindowScreenToLocal(Vector2 *wavePoint, const Vector2 *screenPoint) {
    wavePoint->x = (screenPoint->x - sWaveOriginX) * sWaveScaleX;
    wavePoint->y = (screenPoint->y - sWaveOriginY) * sWaveScaleY;
}

/* Maps a point of the window space back to the screen; the source-extent and zero
   coordinates are the two edge cases that use saved values. */
void x3_scratchWindowLocalToScreen(Vector2 *screenPoint, const Vector2 *wavePoint) {
    if (wavePoint->x == sScratchWindowSourceSize.x) {
        screenPoint->x = sScratchWindowViewport.z;
    } else if (wavePoint->x == 0.0f) {
        screenPoint->x = sScratchWindowViewport.x;
    } else {
        screenPoint->x = wavePoint->x * sWaveInvScaleX + sWaveOriginX;
    }
    if (wavePoint->y == sScratchWindowSourceSize.y) {
        screenPoint->y = sScratchWindowViewport.w;
    } else if (wavePoint->y == 0.0f) {
        screenPoint->y = sScratchWindowViewport.y;
    } else {
        screenPoint->y = wavePoint->y * sWaveInvScaleY + sWaveOriginY;
    }
}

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

static CameraWaveSlot x3_gCameraWaveSlotArray[6];

/* Stops and zeroes all six camera wave slots. */
void x3_cameraWaveSlotsClear(void) {
    memset(x3_gCameraWaveSlotArray, 0, sizeof(x3_gCameraWaveSlotArray));
}

s32 x3_cameraWaveSlotStep(CameraWaveSlot *waveSlot);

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

void x3_cameraWaveSlotsClear(void);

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
        waveSlot->phaseDelay = x3_floatWrapToPeriod(
            waveSlot->phaseDelay + x3_gCameraWaveSlotArray[waveSlotIndex].elapsed, waveSlot->cycleLength);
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

void x3_cameraWaveAddToSourceSlotOne(const Vector4 *wavePosition, const Vector4 *waveOffset);
void x3_cameraWaveAddToSourceSlotZero(const Vector4 *wavePosition, const Vector4 *waveOffset);
void x3_cameraWaveAddWorldOffset(const Vector4 *wavePosition, const Vector4 *waveOffset);
void x3_vector3fLerp(Vector4 *out, const Vector4 *a, const Vector4 *b, f32 t);
unsigned short x3_xglSRand(void);

/* Advances wave slot `waveSlot` by one frame: lerps the wave position, adds the
   per-kind wave offset, then applies it with
   cameraWaveAddToSourceSlotOne/cameraWaveAddToSourceSlotZero/cameraWaveAddWorldOffset. Returns nonzero when the slot
   has run its duration. */
s32 x3_cameraWaveSlotStep(CameraWaveSlot *waveSlot) {
    Vector4 wavePosition;
    Vector4 waveOffset;
    f32 timeStep;
    f32 cyclePhase;
    f32 blendWeight;
    f32 previousTime;
    f32 waveSample;

    timeStep = x3_xglStudioGetCamera2(0)->defaultScale;
    waveSlot->elapsed += timeStep;
    x3_vector3fLerp(&wavePosition, &waveSlot->startVector, &waveSlot->endVector,
                    zgs_console_div(waveSlot->elapsed, waveSlot->duration));
    if (waveSlot->waveMode < 4) {
        cyclePhase =
            zgs_console_div(x3_floatWrapToPeriod(waveSlot->elapsed + waveSlot->phaseDelay, waveSlot->cycleLength),
                            waveSlot->cycleLength);
        waveOffset.x = cyclePhase;
        waveSample = sinf(cyclePhase * 6.283184f);
        waveOffset.x = waveSample;
        waveOffset.z = waveSample;
        waveOffset.y = waveSample;
    } else if (waveSlot->waveMode < 7) {
        cyclePhase =
            zgs_console_div(x3_floatWrapToPeriod(waveSlot->elapsed + waveSlot->phaseDelay, waveSlot->cycleLength),
                            waveSlot->cycleLength);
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
        blendWeight = zgs_console_div(x3_floatWrapToPeriod(previousTime + waveSlot->phaseDelay, waveSlot->cycleLength),
                                      waveSlot->cycleLength);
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
    case 11: x3_cameraWaveAddToSourceSlotOne(&wavePosition, &waveOffset); break;
    case 2:
    case 5:
    case 12: x3_cameraWaveAddToSourceSlotZero(&wavePosition, &waveOffset); break;
    case 3:
    case 6:
    case 13: x3_cameraWaveAddWorldOffset(&wavePosition, &waveOffset); break;
    default: return 1;
    }
    return waveSlot->duration <= waveSlot->elapsed;
}

/* Adds the componentwise product of the wave position and offset to the camera angles. */
void x3_cameraWaveAddToSourceSlotOne(const Vector4 *wavePosition, const Vector4 *waveOffset) {
    x3_gCameraSlotPointers.angles->x += wavePosition->x * waveOffset->x;
    x3_gCameraSlotPointers.angles->y += wavePosition->y * waveOffset->y;
    x3_gCameraSlotPointers.angles->z += wavePosition->z * waveOffset->z;
}

/* Same as cameraWaveAddToSourceSlotOne, into the camera position. */
void x3_cameraWaveAddToSourceSlotZero(const Vector4 *wavePosition, const Vector4 *waveOffset) {
    x3_gCameraSlotPointers.position->x += wavePosition->x * waveOffset->x;
    x3_gCameraSlotPointers.position->y += wavePosition->y * waveOffset->y;
    x3_gCameraSlotPointers.position->z += wavePosition->z * waveOffset->z;
}

void x3_xglStudioCameraVectorFromScale(Vector4 *dst, const Vector4 *src);

/* Scales the wave position by the wave offset, transforms the product with
   xglStudioCameraVectorFromScale, and adds it to source slot 0 with a VU0 vector add. */
void x3_cameraWaveAddWorldOffset(const Vector4 *wavePosition, const Vector4 *waveOffset) {
    AlignedVector4 worldOffset;
    AlignedVector4 scaledOffset;

    scaledOffset.x = wavePosition->x * waveOffset->x;
    scaledOffset.y = wavePosition->y * waveOffset->y;
    scaledOffset.z = wavePosition->z * waveOffset->z;
    scaledOffset.w = 1.0f;
    x3_xglStudioCameraVectorFromScale(&worldOffset, &scaledOffset);
    Vu0AddVector(x3_gCameraSlotPointers.position, x3_gCameraSlotPointers.position, &worldOffset);
}

/* The look-at actor of the last pair view. */
static s32 sCameraLastLookAtActorSlot;

/* Forgets the look-at actor of the last pair view (cameraAnimUpdate), so the next look-at phase cuts in. */
void x3_cameraForgetLookAtActor(void) {
    sCameraLastLookAtActorSlot = 0;
}

f32 x3_progressCurveQ15A(s32 index);
f32 x3_actorSlotGetRadius(s32 actorSlotIndex);
s32 x3_actorSlotGetVector(Vector4 *vectorOut, s32 actorSlotIndex, s32 k);

/* Pair view of the battle: aims from the camera actor (lowered 10 units) at the look-at
   actor (raised 2 units), blends the angles from startAngles to endAngles over
   15 steps and places the camera behind the camera actor (pointPlaceAtAngles), then records the look-at actor. */
void x3_cameraAnimUpdate(BattleCameraRecord *anim) {
    Vector4 lookAtTarget;
    Vector4 cameraSubject;
    s32 lerpWeight;
    f32 actorRadius;

    x3_actorSlotGetVector(&lookAtTarget, anim->lookAtActorSlot, 0);
    lookAtTarget.y = lookAtTarget.y + 2.0f;
    if (anim->started == 0) {
        x3_actorSlotGetVector(&cameraSubject, anim->cameraActorSlot, 1);
        cameraSubject.y = cameraSubject.y + -10.0f;
        x3_cameraAnglesBetween(&anim->endAngles, &cameraSubject, &lookAtTarget);
        x3_cameraAnglesWrapPi(&anim->endAngles.x);
        anim->startAngles = *x3_gCameraSlotPointers.angles;
        x3_cameraAnglesWrapPi(&anim->startAngles.x);
        if (!(x3_gBattleModeActors.syncMode == 3 && sCameraLastLookAtActorSlot == anim->lookAtActorSlot)) {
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
        x3_cameraAnglesLerp(&anim->angles, &anim->startAngles, &anim->endAngles, x3_progressCurveQ15A(lerpWeight));
        actorRadius = x3_actorSlotGetRadius(anim->lookAtActorSlot);
        x3_pointPlaceAtAngles(&anim->position, &lookAtTarget, &anim->angles, anim->radiusBase + actorRadius);
    }
    if (anim->transitionStep == 15) {
        anim->transitionStep = 9999;
    }
    x3_cameraSourcesCopyFromObject((const CameraSourceBlock *)anim);
    sCameraLastLookAtActorSlot = anim->lookAtActorSlot;
}

/* The measured rectangle of a text line (textStep.c). */
f32 x3_gTextLineBuffer[4];
