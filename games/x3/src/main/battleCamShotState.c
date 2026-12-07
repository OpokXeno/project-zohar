#include "common.h"

#include "main/battleCamShotShared.h"
#include "main/cameraShared.h"
#include "main/sefGeometry.h"
#include "shared.h"
#include "vu0_macro.h"
#include "x3_memory.h"

/* The ring vertices of the battle camera: a list at the start of the scratchpad, as in the original. */
#define BATTLE_CAMERA_RING ((Vector4 *)x3_memScratchpadAt(0))

/* The battle side split (0x557974 of the original, not part of the battle mode block): its value is the first slot of
 * the second side, below 3 means the first side holds slots 0 to 2. The battle code writes it. */
unsigned char x3_gBattleSideSplit;

void x3_camShotUpdateEndpoints(void);
void x3_battleSlotRadiusPoint(Vector4 *outPoint, s32 pointIndex);
void x3_battleSlotBlendPoint(Vector4 *outPoint, s32 pointIndex);
void x3_battleCameraAnglesEmit(Vector4 *outPosition, Vector4 *fromPoint, s32 ringFlags, f32 scale);
void x3_battleSegmentHeightPoint(Vector4 *outPoint, Vector4 *sourcePoint, Vector4 *point, f32 blendFactor);
void x3_battleCameraRingEmitOffsetB(Vector4 *ring, s32 *count, s32 mode);
void x3_cameraViewFitMoveBack(Vector4 *position, const Vector4 *angles, const Vector4 *points, s32 pointCount,
                              s32 firstPass, f32 scale);
s32 x3_actorSlotGetVector(Vector4 *vectorOut, s32 actorSlotIndex, s32 k);
f32 x3_actorSlotGetRadius(s32 actorSlotIndex);
s32 x3_actorSlotGetPlacement(Vector4 *placementOut, s32 actorSlotIndex);
f32 x3_xglPointLength(Vector4 *a, Vector4 *b);
void x3_vector3fLerp(Vector4 *outVector, const Vector4 *startVector, const Vector4 *endVector, f32 t);
void x3_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, const Vector4 *vector);
void x3_xglVectorNormal(Vector4 *destination, const Vector4 *source);
void x3_xglVectorScale(Vector4 *destination, const Vector4 *source, f32 scale);
void x3_battleActorGroupCentre(Vector4 *center);
void x3_xglMatrixUnit(Matrix4 destination);
void x3_camShotMirrorPoint(f32 *xPosition, f32 *yPosition);
unsigned short x3_xglSRand(void);

#define gCamShotState x3_gCamShotState
#define gBattleModeView x3_gBattleModeActors

/* The point of the shot that the actors' last frame left behind, the start of the height blend. */
Vector4 x3_gBattleScratchPoint;

/* Clears the shot state and sets its per-frame callback to cameraPositionSet. */
void x3_camShotStateReset(void) {
    memset(&gCamShotState, 0, sizeof(gCamShotState));
    gCamShotState.commandCallback = x3_cameraPositionSet;
}

/* Per-frame update of the running camera shot while the camera phase (gBattleModeActors.nextSyncMode) is 2. It
 * refreshes the look-at and eye points from commandFlags, then calls the stored commandCallback. Called by
 * battleCameraUpdate. */
void x3_camShotUpdate(void) {
    Vector4 basePos;
    Vector4 blendedPos;

    if (gBattleModeView.nextSyncMode == 2 && gCamShotState.commandFlags != 0) {
        x3_camShotUpdateEndpoints();
        if (gCamShotState.commandFlags & 5) {
            x3_battleSlotRadiusPoint(&blendedPos, 0);
            x3_battleSlotBlendPoint(&basePos, 0);
            if (gCamShotState.fitFlags != 0) {
                x3_battleCameraAnglesEmit(&blendedPos, &basePos, gCamShotState.fitFlags, 0.6981312037f);
            }
            if (gCamShotState.shotFlags & 0x40) {
                if (gCamShotState.firstFrame != 0) {
                    x3_gBattleScratchPoint = blendedPos;
                }
                x3_battleSegmentHeightPoint(&blendedPos, &x3_gBattleScratchPoint, &basePos, 0.6981312037f);
                x3_gBattleScratchPoint = blendedPos;
                x3_battleSegmentHeightPoint(&blendedPos, &x3_gBattleScratchPoint, &basePos, 0.6981312037f);
            }
        }
        if (gCamShotState.commandFlags & 1) {
            x3_cameraLookAtSet(&basePos, 0, 0);
            gCamShotState.commandCallback(&blendedPos, 0, 0);
            x3_cameraRollSet(0, 0, gCamShotState.keptRoll);
        }
        if (gCamShotState.commandFlags & 6) {
            x3_battleSlotRadiusPoint(&blendedPos, 1);
            x3_battleSlotBlendPoint(&basePos, 1);
            if (gCamShotState.fitFlags != 0) {
                x3_battleCameraAnglesEmit(&blendedPos, &basePos, gCamShotState.fitFlags, 0.6981312037f);
            }
        }
        if (gCamShotState.commandFlags & 2) {
            x3_cameraLookAtSet(&basePos, gCamShotState.moveFrames, gCamShotState.moveKind);
            gCamShotState.commandCallback(&blendedPos, gCamShotState.moveFrames, gCamShotState.moveKind);
            x3_cameraRollSet(gCamShotState.moveFrames, gCamShotState.moveKind, gCamShotState.lastRoll);
        }
        if (gCamShotState.commandFlags & 4) {
            x3_cameraLookAtRetarget(&basePos);
        }
        gCamShotState.firstFrame = 0;
        if (!(gCamShotState.shotFlags & 1)) {
            gCamShotState.commandFlags &= 0xFC;
        }
    }
}

/* Lerps the point of slot index+2 between the two endpoints, offsets it by the matrix or by the slot vector,
 * and keeps the result above y 0.5. Called from camShotUpdate. */
void x3_battleSlotRadiusPoint(Vector4 *outPoint, s32 pointIndex) {
    Vector4 transformedVector;
    Vector4 scaledOffset;
    CamShotState *blendState;
    f32 firstSlotRadius;
    f32 blendedRadius;

    x3_vector3fLerp(outPoint, &gCamShotState.startPoint, &gCamShotState.endPoint,
                    gCamShotState.blendFactor[pointIndex + 2]);
    if (gCamShotState.useMatrixFlag != 0) {
        x3_xglVectorMulMat(&transformedVector, gCamShotState.matrix, &gCamShotState.vectors[pointIndex + 2]);
        Vu0AddVector(outPoint, outPoint, &transformedVector);
    } else {
        Vu0AddVector(outPoint, outPoint, &gCamShotState.vectors[pointIndex + 2]);
    }
    blendState = &gCamShotState;
    if (!(blendState->shotFlags & 0x400)) {
        firstSlotRadius = x3_actorSlotGetRadius(blendState->firstActorSlot);
        blendedRadius = x3_actorSlotGetRadius(blendState->secondActorSlot);
        blendedRadius = firstSlotRadius + (blendedRadius - firstSlotRadius) * blendState->blendFactor[pointIndex + 2];
        if (blendState->shotFlags & 2) {
            if (0.0f < blendState->vectors[pointIndex + 2].x) {
                outPoint->x = outPoint->x + blendedRadius;
            } else {
                outPoint->x = outPoint->x - blendedRadius;
            }
        } else {
            x3_xglVectorNormal(&scaledOffset, &blendState->vectors[2 + pointIndex]);
            x3_xglVectorScale(&scaledOffset, &scaledOffset, blendedRadius);
            Vu0AddVector(outPoint, outPoint, &scaledOffset);
        }
    }
    if (outPoint->y < 0.5f) {
        outPoint->y = 0.5f;
    }
}

/* Lerps the point of slot index between the two endpoints and offsets it by the matrix or by the slot vector. */
void x3_battleSlotBlendPoint(Vector4 *outPoint, s32 pointIndex) {
    Vector4 transformedVector;

    x3_vector3fLerp(outPoint, &gCamShotState.startPoint, &gCamShotState.endPoint,
                    gCamShotState.blendFactor[pointIndex]);
    if (gCamShotState.useMatrixFlag != 0) {
        x3_xglVectorMulMat(&transformedVector, gCamShotState.matrix, &gCamShotState.vectors[pointIndex]);
        Vu0AddVector(outPoint, outPoint, &transformedVector);
    } else {
        Vu0AddVector(outPoint, outPoint, &gCamShotState.vectors[pointIndex]);
    }
}

/* Gathers the scratchpad ring entries selected by flags (their count goes to cameraViewFitMoveBack) and writes the
 * camera angles from fromPoint to target. Called by camShotUpdate and battleSegmentHeightPoint. */
void x3_battleCameraAnglesEmit(Vector4 *outPosition, Vector4 *fromPoint, s32 ringFlags, f32 scale) {
    Vector4 angles;
    Vector4 *ring;
    s32 ringCount;
    s32 i;
    s32 k;
    s32 sideFirstSlot;
    s32 sideEndSlot;

    ring = BATTLE_CAMERA_RING;
    ringCount = 0;
    x3_cameraAnglesBetween(&angles, fromPoint, outPosition);
    if (ringFlags & 4) {
        x3_battleCameraRingEmitOffsetB(ring, &ringCount, gCamShotState.firstActorSlot);
        x3_battleCameraRingEmitOffsetB(ring, &ringCount, gCamShotState.secondActorSlot);
    }
    if (ringFlags & 8) {
        if (x3_actorSlotGetVector(ring + ringCount, gCamShotState.firstActorSlot, 0)) {
            ringCount++;
        }
        if (x3_actorSlotGetVector(ring + ringCount, gCamShotState.firstActorSlot, 2)) {
            ringCount++;
        }
        if (x3_actorSlotGetVector(ring + ringCount, gCamShotState.secondActorSlot, 0)) {
            ringCount++;
        }
        if (x3_actorSlotGetVector(ring + ringCount, gCamShotState.secondActorSlot, 2)) {
            ringCount++;
        }
    }
    if (ringFlags & 0x10) {
        for (i = 0; i < 8; i++) {
            x3_battleCameraRingEmitOffsetB(ring, &ringCount, i);
        }
    }
    if (ringFlags & 0x20) {
        i = 0;
        do {
            if (x3_actorSlotGetVector(ring + ringCount, i, 0)) {
                ringCount++;
            }
            k = i;
            i++;
            if (x3_actorSlotGetVector(ring + ringCount, k, 2)) {
                ringCount++;
            }
        } while (i < 8);
    }
    if (ringFlags & 0x6000) {
        if (x3_gBattleSideSplit < 3) {
            sideFirstSlot = 0;
            sideEndSlot = 3;
        } else {
            sideFirstSlot = 3;
            sideEndSlot = 8;
        }
        if (ringFlags & 0x2000) {
            for (i = sideFirstSlot; i < sideEndSlot; i++) {
                x3_battleCameraRingEmitOffsetB(ring, &ringCount, i);
            }
        }
        if (ringFlags & 0x4000) {
            i = sideFirstSlot;
            if (sideFirstSlot < sideEndSlot) {
                do {
                    if (x3_actorSlotGetVector(ring + ringCount, i, 0)) {
                        ringCount++;
                    }
                    k = i;
                    i++;
                    if (x3_actorSlotGetVector(ring + ringCount, k, 2)) {
                        ringCount++;
                    }
                } while (i < sideEndSlot);
            }
        }
    }
    x3_cameraViewFitMoveBack(outPosition, &angles, ring, ringCount, 0, scale);
}

/* dest is source with y = point.y + sqrt(pointDistance^2 - planarDistance^2): the 3D distance from point to
 * source moved by battleCameraAnglesEmit (blendFactor), and the planar distance from point to source. */
void x3_battleSegmentHeightPoint(Vector4 *outPoint, Vector4 *sourcePoint, Vector4 *point, f32 blendFactor) {
    Vector4 movedSource;
    f32 deltaZ;
    f32 planarDistance;
    f32 pointDistance;
    f32 heightOffset;

    /* planarDistance first holds the x delta, then the planar distance */
    planarDistance = point->x - sourcePoint->x;
    deltaZ = point->z - sourcePoint->z;
    planarDistance = __builtin_sqrtf(planarDistance * planarDistance + deltaZ * deltaZ);
    movedSource = *sourcePoint;
    x3_battleCameraAnglesEmit(&movedSource, point, 4, blendFactor);
    pointDistance = x3_xglPointLength(point, &movedSource);
    heightOffset = zgs_console_sqrt(pointDistance * pointDistance - planarDistance * planarDistance);
    *outPoint = *sourcePoint;
    outPoint->y = point->y + heightOffset;
}

/* Starts a camera shot (shot command 2): clears the shot state, stores the shot flags and the two actor slots from
 * gBattleModeActors, decides the mirror and the scale sign and resets the camera tables. Called by the shot command
 * stream. */
void x3_camShotBegin(s32 shotFlags) {
    Vector4 firstActorPosition;
    Vector4 secondActorPosition;
    Vector4 actorAngles;
    Vector4 cameraAngles;
    s32 suppressFlags;

    memset(&gCamShotState, 0, sizeof(gCamShotState));
    gCamShotState.firstFrame = 1;
    gCamShotState.commandFlags = 1;
    gCamShotState.scale = 1.0f;
    gCamShotState.shotFlags = shotFlags;
    gCamShotState.firstActorSlot = gBattleModeView.firstActorSlot;
    gCamShotState.secondActorSlot = gBattleModeView.secondActorSlot;
    if ((shotFlags & 0x8000) && gBattleModeView.firstActorSlot >= 3) {
        gCamShotState.firstActorSlot = gBattleModeView.secondActorSlot;
        gCamShotState.secondActorSlot = gBattleModeView.firstActorSlot;
    }

    if (gBattleModeView.battleMode == 0 && (gCamShotState.shotFlags & 0x20000)) {
        if (gCamShotState.firstActorSlot < 3) {
            x3_actorSlotGetPlacement(&firstActorPosition, gCamShotState.firstActorSlot);
            x3_actorSlotGetPlacement(&secondActorPosition, gCamShotState.secondActorSlot);
        } else {
            x3_actorSlotGetPlacement(&firstActorPosition, gCamShotState.secondActorSlot);
            x3_actorSlotGetPlacement(&secondActorPosition, gCamShotState.firstActorSlot);
        }
        x3_cameraAnglesBetween(&actorAngles, &firstActorPosition, &secondActorPosition);
        x3_cameraAnglesBetween(&cameraAngles, x3_gCameraSlotPointers.position, &secondActorPosition);
        cameraAngles.y = cameraAngles.y - actorAngles.y;
        x3_cameraAnglesWrapPi(&cameraAngles.x);
        if (cameraAngles.y < 0.0f) {
            gCamShotState.mirrorFlag = 1;
        }
    } else {
        if (sinf(x3_gCameraSlotPointers.angles->y) < 0.0f) {
            gCamShotState.mirrorFlag = 1;
        }
    }
    if ((gCamShotState.shotFlags & 0x10000) && (x3_xglSRand() & 1)) {
        gCamShotState.scale = -1.0f;
    }
    suppressFlags = gCamShotState.shotFlags;
    if (suppressFlags & 0x800) {
        gCamShotState.commandFlags |= 4;
    }
    if (suppressFlags & 0x200) {
        gCamShotState.commandCallback = x3_cameraOrbitSet;
    } else {
        gCamShotState.commandCallback = x3_cameraPositionSet;
    }
    gCamShotState.fitFlags = gCamShotState.shotFlags & 0x603C;
    x3_cameraTablesClear();
    x3_cameraFovSet(0, 0, 0.6981312f);
}

/* Shot command 3 (look-at point): stores a point and its blend factor in slot 1 of the shot state, mirrored by
 * camShotMirrorPoint, slot 0 gets the same values unless commandFlags bit 0x2 is set. Called by the shot command
 * stream. */
void x3_camShotSetLookAt(f32 blendFactor, f32 pointX, f32 pointY, f32 pointZ) {
    x3_camShotMirrorPoint(&pointX, &pointZ);
    gCamShotState.vectors[1].x = pointX;
    gCamShotState.vectors[1].y = pointY;
    gCamShotState.vectors[1].z = pointZ;
    gCamShotState.blendFactor[1] = blendFactor;
    if (!(gCamShotState.commandFlags & 2)) {
        gCamShotState.blendFactor[0] = blendFactor;
        gCamShotState.vectors[0] = gCamShotState.vectors[1];
    }
}

/* Shot command 4 (eye point): same as camShotSetLookAt for slot 3, with slot 2 as the fallback copy. */
void x3_camShotSetEye(f32 blendFactor, f32 pointX, f32 pointY, f32 pointZ) {
    x3_camShotMirrorPoint(&pointX, &pointZ);
    gCamShotState.vectors[3].x = pointX;
    gCamShotState.vectors[3].y = pointY;
    gCamShotState.vectors[3].z = pointZ;
    gCamShotState.blendFactor[3] = blendFactor;
    if (!(gCamShotState.commandFlags & 2)) {
        gCamShotState.blendFactor[2] = blendFactor;
        gCamShotState.vectors[2] = gCamShotState.vectors[3];
    }
}

/* Mirrors a point (x, z) of the shot: negates *yPosition when the first actor slot is 3 or more, negates *xPosition
 * when the mirror applies (suppress bit 0x100 clear, mirrorFlag set), then scales *xPosition by the state scale. */
void x3_camShotMirrorPoint(f32 *xPosition, f32 *yPosition) {
    f32 negatedSecond;
    f32 negatedFirst;
    f32 scaledFirst;

    if (gCamShotState.firstActorSlot >= 3U) {
        negatedSecond = -(*yPosition);
        *yPosition = negatedSecond;
    }
    if ((!(gCamShotState.shotFlags & 0x100)) && (gCamShotState.mirrorFlag != 0)) {
        negatedFirst = -(*xPosition);
        *xPosition = negatedFirst;
    }
    scaledFirst = (*xPosition) * gCamShotState.scale;
    *xPosition = scaledFirst;
}

/* Shot command 6 (roll): mirrors the angle when the mirror applies, scales it, stores it in lastRoll and, unless
 * commandFlags bit 0x2 is set (a move is running), in keptRoll. */
void x3_camShotSetRoll(f32 rollAngle) {
    f32 scaledRoll;
    f32 mirroredRoll;

    mirroredRoll = rollAngle;
    if ((!(gCamShotState.shotFlags & 0x100)) && (gCamShotState.mirrorFlag != 0)) {
        mirroredRoll = -mirroredRoll;
    }
    scaledRoll = mirroredRoll * gCamShotState.scale;
    gCamShotState.lastRoll = scaledRoll;
    if (!(gCamShotState.commandFlags & 2)) {
        gCamShotState.keptRoll = scaledRoll;
    }
}

/* Shot command 5 (move): stores the curve kind and the frame count of the move and sets commandFlags bit 0x2. */
void x3_camShotSetMove(s32 moveKind, s32 moveFrames) {
    gCamShotState.moveFrames = moveFrames;
    gCamShotState.moveKind = moveKind;
    gCamShotState.commandFlags |= 2;
}

/* Recomputes the look-at and eye end points of the shot state from the two actor slots and, when shotFlags
 * bit 0x1000 is set and the slots differ, the rotation matrix (useMatrixFlag). Called by camShotUpdate. */
void x3_camShotUpdateEndpoints(void) {
    Vector4 angles;

    x3_actorSlotGetVector(&gCamShotState.startPoint, gCamShotState.firstActorSlot, 0);
    if (!(gCamShotState.shotFlags & 0x400)) {
        x3_actorSlotGetVector(&gCamShotState.endPoint, gCamShotState.secondActorSlot, 0);
    } else {
        x3_battleActorGroupCentre(&gCamShotState.endPoint);
        if (gCamShotState.firstActorSlot < 3 ? gCamShotState.secondActorSlot < 3 : gCamShotState.secondActorSlot >= 3) {
            gCamShotState.startPoint = gCamShotState.endPoint;
        }
    }
    if (gCamShotState.shotFlags & 0x80) {
        gCamShotState.endPoint.y = gCamShotState.startPoint.y;
    }
    x3_xglMatrixUnit(gCamShotState.matrix);
    if ((gCamShotState.shotFlags & 0x1000) && gCamShotState.firstActorSlot != gCamShotState.secondActorSlot) {
        gCamShotState.useMatrixFlag = 1;
        x3_cameraAnglesBetween(&angles, &gCamShotState.endPoint, &gCamShotState.startPoint);
        angles.z = 0;
        angles.w = 1.0f;
        x3_xglMatrixRotX(gCamShotState.matrix, gCamShotState.matrix, angles.x);
        x3_xglMatrixRotY(gCamShotState.matrix, gCamShotState.matrix, angles.y);
    } else {
        gCamShotState.useMatrixFlag = 0;
    }
}

/* Averages the positions of the battle slots of one side (slots 0..2 or 3..7, by x3_gBattleSideSplit) into center. */
void x3_battleActorGroupCentre(Vector4 *center) {
    Vector4 slotPosition;
    s32 actorSlot;
    s32 actorSlotEnd;
    s32 foundCount = 0;

    memset(center, 0, sizeof(Vector4));
    if (x3_gBattleSideSplit < 3) {
        actorSlot = 0;
        actorSlotEnd = 3;
    } else {
        actorSlot = 3;
        actorSlotEnd = 8;
    }
    if (actorSlotEnd - actorSlot > 0) {
        for (; actorSlot < actorSlotEnd; actorSlot++) {
            if (x3_actorSlotGetVector(&slotPosition, actorSlot, 0) != 0) {
                Vu0AddVector(center, center, &slotPosition);
                foundCount++;
            }
        }
        if (foundCount != 0) {
            x3_xglVectorScale(center, center, 1.0f / foundCount);
        }
    }
}
