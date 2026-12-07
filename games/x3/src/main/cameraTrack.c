#include "common.h"
#include "x3_original_defect.h"
#include "main/cameraShared.h"
#include "main/cameraTrack.h"
#include "main/xgl_2.h"
#include "vu0_macro.h"

_Static_assert(sizeof(SlotSetup) == 60, "slot setup record size");

float x3_xglPointLength(Vector4 *a, Vector4 *b);
void x3_xglVectorScaleAdd(Vector4 *scaledSum, const Vector4 *vector, const Vector4 *addend, float scale);
s32 x3__CurRotTransPersClipScreen(ScreenVector4 *screenOut, const Vector4 *point);
void x3_xglStudioSetActiveCameraMatrices(void);
void x3_xglVectorToAngles(f32 *angles, void *targetPoint, void *basePoint, f32 *pitchLimits, f32 *yawLimits);
s32 x3_mapProbeSpanHit(void *centre, s32 recordId, void *origin, void *probeSpan, f32 radius);
void x3_mapProbeObjectReset(void);
void x3_objectUpdateAngles(ObjectTransform *transform);
void x3_objectApplyAxisFlags(ObjectTransform *transform);
void x3_xglFontDebugPrintAt(s32 x, s32 y, const char *format, ...);

/* The state of the five timed channels and the point the look-at channel aims at. */
CameraTrack x3_cameraTable;
Vector4 x3_cameraStagingVector;

/* Per-frame camera track update: advances the active timers in CameraTrack and applies their lerps. */
void x3_cameraTracksUpdate(void) {
    Vector4 orbitVector;
    SlotSetup setup;
    f32 frameDelta;
    f32 value;
    f32 blend;
    f32 savedZ;
    s32 orbitFlags;

    blend = 0.0f;
    frameDelta = x3_xglStudioGetCamera2(0)->defaultScale;

    if (x3_cameraTable.limit0 != 0.0f) {
        if (x3_cameraTable.timer0 < x3_cameraTable.limit0) {
            x3_cameraTable.timer0 += frameDelta;
        }
        value = x3_cameraCurveProgress(x3_cameraTable.kind0, x3_cameraTable.timer0, x3_cameraTable.limit0);
        x3_floatLerp(x3_gCameraSlotPointers.fovSlot, x3_cameraTable.lerp0Start, x3_cameraTable.lerp0End, value);
        if (x3_cameraTable.limit0 <= x3_cameraTable.timer0) {
            x3_cameraTable.limit0 = 0.0f;
        }
    }
    if (x3_cameraTable.limit1 != 0.0f) {
        if (x3_cameraTable.timer1 < x3_cameraTable.limit1) {
            x3_cameraTable.timer1 += frameDelta;
        }
        value = x3_cameraCurveProgress(x3_cameraTable.kind1, x3_cameraTable.timer1, x3_cameraTable.limit1);
        x3_floatLerp(&x3_gCameraSlotPointers.angles->z, x3_cameraTable.lerp1Start, x3_cameraTable.lerp1End, value);
        if (x3_cameraTable.limit1 <= x3_cameraTable.timer1) {
            x3_cameraTable.limit1 = 0.0f;
        }
    }
    if (x3_cameraTable.limit2 != 0.0f) {
        if (x3_cameraTable.timer2 < x3_cameraTable.limit2) {
            x3_cameraTable.timer2 += frameDelta;
        }
        value = x3_cameraCurveProgress(x3_cameraTable.kind2, x3_cameraTable.timer2, x3_cameraTable.limit2);
        if (x3_cameraTable.flags & 2) {
            x3_vector3fLerp(&x3_cameraStagingVector, &x3_cameraTable.vectorA, &x3_cameraTable.vectorB, value);
        } else {
            savedZ = x3_gCameraSlotPointers.angles->z;
            x3_cameraAnglesLerp(x3_gCameraSlotPointers.angles, &x3_cameraTable.vectorA, &x3_cameraTable.vectorB, value);
            x3_gCameraSlotPointers.angles->z = savedZ;
        }
        if (x3_cameraTable.limit2 <= x3_cameraTable.timer2) {
            x3_cameraTable.limit2 = 0.0f;
        }
        if (x3_cameraTable.kind2 == 8) {
            blend = value;
        }
    }
    if (x3_cameraTable.limit3 != 0.0f) {
        if (x3_cameraTable.timer3 < x3_cameraTable.limit3) {
            x3_cameraTable.timer3 += frameDelta;
        }
        value = x3_cameraCurveProgress(x3_cameraTable.kind3, x3_cameraTable.timer3, x3_cameraTable.limit3);
        orbitFlags = x3_cameraTable.flags;
        if (orbitFlags & 1) {
            x3_cameraAnglesLerp(&orbitVector, &x3_cameraTable.lerpStart, &x3_cameraTable.lerpEnd, value);
            x3_floatLerp(&orbitVector.w, x3_cameraTable.lerpStart.w, x3_cameraTable.lerpEnd.w, value);
            x3_cameraOrbitPosition(x3_gCameraSlotPointers.position, &x3_cameraTable.orbitPosition, &orbitVector);
        } else {
            x3_vector3fLerp(x3_gCameraSlotPointers.position, &x3_cameraTable.orbitSource, &x3_cameraTable.orbitTarget,
                            value);
        }
        if (x3_cameraTable.limit3 <= x3_cameraTable.timer3) {
            x3_cameraTable.limit3 = 0.0f;
        }
        if (x3_cameraTable.kind3 == 8) {
            blend = value;
        }
    }
    if (x3_cameraTable.flags & 2) {
        x3_cameraAnglesBetween(x3_gCameraSlotPointers.angles, &x3_cameraStagingVector, x3_gCameraSlotPointers.position);
    }
    if (blend != 0.0f) {
        memset(&setup, 0, sizeof(setup));
        setup.value = (s32)(sinf(blend * 3.14f) * 75.0f);
        x3_slotSetupMode1(0x20, 4, &setup);
    }
}

/* Zeroes the camera track table and the staging vector. */
void x3_cameraTablesClear(void) {
    memset(&x3_cameraTable, 0, sizeof(x3_cameraTable));
    memset(&x3_cameraStagingVector, 0, sizeof(x3_cameraStagingVector));
}

/* Look-at channel (channel 2, point form): starts a move of the aim point to angles over frames with the given curve
 * kind, and sets flags bit 1. With frames 0 the point is written to the staging vector at once. */
void x3_cameraLookAtSet(const Vector4 *angles, s32 frames, s32 curve) {
    if (frames == 0) {
        x3_cameraStagingVector = *angles;
        frames = 1;
    }
    x3_cameraTable.vectorA = x3_cameraStagingVector;
    x3_cameraTable.vectorB = *angles;
    x3_cameraTable.limit2 = frames;
    x3_cameraTable.timer2 = 0.0f;
    x3_cameraTable.kind2 = curve;
    x3_cameraTable.flags |= 2;
}

/* Rotation channel (channel 2, angle form): restores the pending save, then starts a move of the camera angles to
 * angles over frames with the given curve kind, and clears flags bit 1. */
void x3_cameraRotationSet(const Vector4 *angles, s32 frames, s32 curve) {
    x3_cameraPendingRestore();
    if (frames == 0) {
        *x3_gCameraSlotPointers.angles = *angles;
        frames = 1;
    }
    x3_cameraTable.vectorA = *x3_gCameraSlotPointers.angles;
    x3_cameraTable.vectorB = *angles;
    x3_cameraTable.kind2 = curve;
    x3_cameraTable.limit2 = frames;
    x3_cameraTable.timer2 = 0.0f;
    x3_cameraTable.flags &= 0xFD;
}

/* Position channel (channel 3, straight form): starts a straight move of the camera position to angles (a point) over
 * frames with the given curve kind, and clears flags bit 0. */
void x3_cameraPositionSet(const Vector4 *angles, s32 frames, s32 curve) {
    x3_cameraPendingRestore();
    if (frames == 0) {
        *x3_gCameraSlotPointers.position = *angles;
        frames = 1;
    }
    x3_cameraTable.orbitSource = *x3_gCameraSlotPointers.position;
    x3_cameraTable.orbitTarget = *angles;
    x3_cameraTable.kind3 = curve;
    x3_cameraTable.flags &= 0xFE;
    x3_cameraTable.limit3 = frames;
    x3_cameraTable.timer3 = 0.0f;
}

/* Orbit channel (channel 3, arc form): does cameraPositionSet, sets flags bit 0 and stores the angles and distance of
 * the start and end position around the staging point. */
void x3_cameraOrbitSet(const Vector4 *angles, s32 frames, s32 curve) {
    x3_cameraPositionSet(angles, frames, curve);
    x3_cameraTable.flags |= 1;
    x3_cameraTable.orbitPosition = x3_cameraStagingVector;
    x3_cameraAnglesBetween(&x3_cameraTable.lerpStart, &x3_cameraStagingVector, &x3_cameraTable.orbitSource);
    x3_cameraAnglesBetween(&x3_cameraTable.lerpEnd, &x3_cameraStagingVector, &x3_cameraTable.orbitTarget);
    x3_cameraTable.lerpStart.w = x3_xglPointLength(&x3_cameraTable.orbitSource, &x3_cameraStagingVector);
    x3_cameraTable.lerpEnd.w = x3_xglPointLength(&x3_cameraTable.orbitTarget, &x3_cameraStagingVector);
}

/* Field of view channel (channel 0): starts a move of the field of view to value over frames with the given curve kind.
 * It does not blend cameras. */
void x3_cameraFovSet(s32 frames, s32 curve, f32 value) {
    x3_cameraPendingRestore();
    if (frames == 0) {
        *x3_gCameraSlotPointers.fovSlot = value;
        frames = 1;
    }
    x3_cameraTable.lerp0Start = *x3_gCameraSlotPointers.fovSlot;
    x3_cameraTable.kind0 = curve;
    x3_cameraTable.lerp0End = value;
    x3_cameraTable.limit0 = frames;
    x3_cameraTable.timer0 = 0.0f;
}

/* Roll channel (channel 1): starts a move of the camera roll to value over frames with the given curve kind. It does
 * not fade the screen. */
void x3_cameraRollSet(s32 frames, s32 curve, f32 value) {
    x3_cameraPendingRestore();
    if (frames == 0) {
        x3_gCameraSlotPointers.angles->z = value;
        frames = 1;
    }
    x3_cameraTable.lerp1Start = x3_gCameraSlotPointers.angles->z;
    x3_cameraTable.kind1 = curve;
    x3_cameraTable.lerp1End = value;
    x3_cameraTable.limit1 = frames;
    x3_cameraTable.timer1 = 0.0f;
}

/* Replaces the end point of the look-at channel without restarting it, while the channel is idle (limit 0) it also
 * moves the staging vector at once. */
void x3_cameraLookAtRetarget(const Vector4 *angles) {
    if (x3_cameraTable.limit2 == 0.0f) {
        x3_cameraStagingVector = *angles;
    }
    x3_cameraTable.vectorB = *angles;
}

/* Resets the camera tables, same effect as cameraTablesClear. */
void x3_cameraTablesReset(void) {
    x3_cameraTablesClear();
}

/* Curve kinds of the effect sequence keys, indexed by the key's curve number. */
static const s32 sCameraCurveKinds[6] = {1, 3, 5, 4, 0, 0};

/* The curve kind of a key's curve number. A number outside the table is a defect of the original, which read the data
 * that follows the table. */
static s32 cameraCurveKindOf(s32 curveIndex) {
    if (curveIndex < 0 || curveIndex >= 6) {
        /* B12: the original indexes the six curve kinds with a number taken from the effect data unchecked */
        X3_ORIGINAL_DEFECT(B12, "camera curve number outside the table of curve kinds");
        return 0;
    }
    return sCameraCurveKinds[curveIndex];
}

/* Table-indexed form of cameraLookAtSet: the curve number is looked up in the table of curve kinds first. */
void x3_cameraIndexedLookAt(const Vector4 *point, s32 frames, s32 curveIndex) {
    x3_cameraLookAtSet(point, frames, cameraCurveKindOf(curveIndex));
}

/* Table-indexed form of cameraRotationSet. */
void x3_cameraIndexedRotation(const Vector4 *angles, s32 frames, s32 curveIndex) {
    x3_cameraRotationSet(angles, frames, cameraCurveKindOf(curveIndex));
}

/* Table-indexed form of cameraPositionSet. */
void x3_cameraIndexedPosition(const Vector4 *position, s32 frames, s32 curveIndex) {
    x3_cameraPositionSet(position, frames, cameraCurveKindOf(curveIndex));
}

/* Table-indexed form of cameraOrbitSet. */
void x3_cameraIndexedOrbit(const Vector4 *position, s32 frames, s32 curveIndex) {
    x3_cameraOrbitSet(position, frames, cameraCurveKindOf(curveIndex));
}

/* Table-indexed form of cameraFovSet: weight is the field of view. */
void x3_cameraIndexedFov(s32 frames, s32 curveIndex, f32 weight) {
    x3_cameraFovSet(frames, cameraCurveKindOf(curveIndex), weight);
}

/* Table-indexed form of cameraRollSet: amount is the roll. */
void x3_cameraIndexedRoll(s32 frames, s32 curveIndex, f32 amount) {
    x3_cameraRollSet(frames, cameraCurveKindOf(curveIndex), amount);
}

/* The payload of the GLOBAL FADE command: the first word is the fade length in frames. */
static s32 sGlobalFadeCmd[6] = {0, 0, 0, 0, 128, 0};

/* Sends the GLOBAL FADE command (0x23, mode 0) whose first word is the fade length in frames. No camera index is
 * involved. */
void x3_globalFadeStart(s32 fadeFrames) {
    sGlobalFadeCmd[0] = fadeFrames;
    x3_filterGlobalFadeAwayStart(sGlobalFadeCmd);
}

/* Copies each enabled axis value (axisX, axisY, axisZ) into position, then updates the angles with objectUpdateAngles.
 */
void x3_objectApplyAxisFlags(ObjectTransform *transform) {
    f32 x;
    f32 y;
    f32 z;

    if (transform->axisXEnabled != 0) {
        x = transform->axisX;
        transform->position[0] = x;
    }
    if (transform->axisYEnabled != 0) {
        y = transform->axisY;
        transform->position[1] = y;
    }
    if (transform->axisZEnabled != 0) {
        z = transform->axisZ;
        transform->position[2] = z;
    }
    x3_objectUpdateAngles(transform);
}

/* Computes pitch and yaw from targetPosition relative to position within the limits, wraps the angles, and copies the
 * source block to the camera. */
void x3_objectUpdateAngles(ObjectTransform *transform) {
    f32 *angles;

    angles = &transform->pitch;
    x3_xglVectorToAngles(angles, transform->targetPosition, transform->position, transform->pitchLimits,
                         transform->yawLimits);
    x3_cameraAnglesWrapPi(angles);
    x3_cameraSourcesCopyFromObject((const CameraSourceBlock *)transform);
}

_Static_assert(offsetof(ObjectTransform, pitch) == offsetof(CameraSourceBlock, second), "source block rotation");
_Static_assert(offsetof(ObjectTransform, scalar) == offsetof(CameraSourceBlock, scalar), "source block scalar");

/* Copies the object source block (two vectors and a scalar) into the camera source pointers. */
void x3_cameraSourcesCopyFromObject(const CameraSourceBlock *source) {
    *x3_gCameraSlotPointers.position = source->first;
    *x3_gCameraSlotPointers.angles = source->second;
    *x3_gCameraSlotPointers.fovSlot = source->scalar;
}

/* The pivot (0, 0, 0, 1) of the orbit that builds the view direction. */
static const Vector4 sCameraOrbitPivot = {0.0f, 0.0f, 0.0f, 1.0f};

/* Places the two camera sources on screen when their offsets exceed 0.05 and records each in cameraSourceSlotsEmit. */
void x3_cameraSourcesRecordDepth(Vector4 *origin, CameraSource *leftSource, CameraSource *rightSource) {
    Vector4 dir;
    Vector4 orbit;
    Vector4 pointA;
    Vector4 pointB;
    ScreenVector4 screenA;
    ScreenVector4 screenB;

    dir = *x3_gCameraSlotPointers.angles;
    dir.w = -1.0f;
    x3_cameraOrbitPosition(&orbit, &sCameraOrbitPivot, &dir);
    x3_xglStudioSetActiveCameraMatrices();
    if (0.05f < __builtin_fabsf(leftSource->x)) {
        x3_xglVectorScaleAdd(&pointA, &orbit, origin, leftSource->x - leftSource->z);
        x3_xglVectorScaleAdd(&pointB, &orbit, origin, leftSource->x);
        if (x3__CurRotTransPersClipScreen(&screenA, &pointA) == 0 &&
            x3__CurRotTransPersClipScreen(&screenB, &pointB) == 0) {
            x3_cameraSourceSlotsEmit(screenB.z, screenA.z, leftSource, 1);
        }
    }
    if (0.05f < __builtin_fabsf(rightSource->x)) {
        x3_xglVectorScaleAdd(&pointA, &orbit, origin, rightSource->x);
        x3_xglVectorScaleAdd(&pointB, &orbit, origin, rightSource->x + rightSource->z);
        if (x3__CurRotTransPersClipScreen(&screenA, &pointA) == 0 &&
            x3__CurRotTransPersClipScreen(&screenB, &pointB) == 0) {
            x3_cameraSourceSlotsEmit(screenA.z, screenB.z, rightSource, 0);
        }
    }
}

/* Emits the camera slot setups for one source, interpolating from the screen depth "from" to "to" over count steps. */
void x3_cameraSourceSlotsEmit(s32 from, s32 to, CameraSource *source, s32 flag) {
    SlotSetup setup;
    SlotSetup setupTemplate;
    s32 firstSetupIndex;
    s32 i;
    s32 stepCount;
    f32 depthDelta;
    f32 depthTo;
    CameraSource *sourceRecord;
    f32 stepFraction;

    sourceRecord = source;
    memset(&setupTemplate, 0, sizeof(setupTemplate));
    setupTemplate.byte5 = sourceRecord->byte5;
    depthDelta = (f32)(from - to);
    if (flag != 0) {
        firstSetupIndex = 33;
    } else {
        firstSetupIndex = 43;
    }
    setupTemplate.byte4 = sourceRecord->byte4;
    setupTemplate.flag = flag;
    stepCount = sourceRecord->count;
    setup = setupTemplate;
    i = 0;
    if (stepCount != 0) {
        depthTo = (f32)to;
        do {
            if (sourceRecord->count < 2) {
                stepFraction = 1.0f;
            } else {
                stepFraction = zgs_console_div((f32)i, (f32)(stepCount - 1));
            }
            setup.value = (s32)(depthDelta * stepFraction + depthTo);
            x3_slotSetupMode1(firstSetupIndex + i, 21, &setup);
            i++;
        } while (i < (stepCount = sourceRecord->count));
    }
}

/* Adds lookAtOffset to targetPosition, probes the map span for it with mapProbeSpanHit and prints an ID-lost
 * message on a miss, then copies sourceValue and applies the axis flags. */
void x3_objectAdvanceToTarget(ObjectTransform *transform) {
    f32 copiedValue;

    Vu0AddVector(transform->targetPosition, transform->targetPosition, transform->lookAtOffset);
    if (x3_mapProbeSpanHit(transform, transform->recordId, transform->targetPosition, transform->rotation,
                           transform->offsetLength) == 0) {
        /* JP: ID見失った
         * EN: Lost track of the ID (the guide mesh record). */
        x3_xglFontDebugPrintAt(0x28, 0x32, "ID\270\253\274\272\244\303\244\277");
    }
    copiedValue = transform->sourceValue;
    transform->copiedValue = copiedValue;
    x3_objectApplyAxisFlags(transform);
}

/* Resets the map probe object that the camera aux state uses (mapProbeObjectReset). */
void x3_cameraAuxReset(void) {
    x3_mapProbeObjectReset();
}
