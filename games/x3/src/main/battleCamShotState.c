#include "common.h"

#include "shared.h"
#include "vu0_macro.h"

/* One value of the scratchpad block at 0x70000000 (the effect work area). */
#define SEF_SCRATCHPAD(type, offset) (*(type *)(0x70000000 + (offset)))
typedef signed char s8;

typedef unsigned char u8;

typedef int s32;

typedef float f32;

/* The 0xF0-byte camera shot state at gCamShotStateStorage (fields by the offsets the functions use): the flags, the two
 * actors, the points between them, the mirror and the roll. */
typedef struct CamShotState {
    u8 commandFlags; /* 0x00: bit 0x2 set by camShotSetMove */
    u8 unk_01;
    u8 mirrorFlag;     /* 0x02: nonzero negates the first value (with shotFlags bit 0x100 clear) */
    u8 firstActorSlot; /* 0x03: >= 3 negates the second value */
    u8 unk_04[0x7C];
    s32 shotFlags; /* 0x80: bit 0x100 */
    u8 unk_84[0x10];
    f32 keptRoll; /* 0x94: written by camShotSetRoll unless commandFlags bit 0x2 is set */
    f32 lastRoll; /* 0x98: written by camShotSetRoll */
    u8 unk_9C[0x44];
    f32 scale;     /* 0xE0 */
    s8 moveKind;   /* 0xE4: set by camShotSetMove */
    s8 moveFrames; /* 0xE5: set by camShotSetMove */
    u8 unk_E6[2];
    void *commandCallback; /* 0xE8: cameraPositionSet */
    u8 unk_EC[4];
} CamShotState;

extern unsigned char x3_gCamShotStateStorage[];
extern unsigned char x3_cameraPositionSet[];

/* The shot state at gCamShotStateStorage, read through one typed view. */
#define gCamShotState (*(CamShotState *)x3_gCamShotStateStorage)

/* Clears the 0xF0-byte shot state and sets its per-frame callback to cameraPositionSet. */
void x3_camShotStateReset(void) {
    memset(x3_gCamShotStateStorage, 0, 0xF0);
    gCamShotState.commandCallback = x3_cameraPositionSet;
}

typedef struct CamShotStateView {
    u8 commandFlags; /* 0x00: bit 0x2 set by camShotSetMove */
    u8 unk_01;
    u8 mirrorFlag;     /* 0x02: nonzero negates the first value (with shotFlags bit 0x100 clear) */
    u8 firstActorSlot; /* 0x03: >= 3 negates the second value */
    u8 unk_04[0x7C];
    s32 shotFlags; /* 0x80: bit 0x100 */
    u8 unk_84[0x10];
    f32 keptRoll; /* 0x94: written by camShotSetRoll unless commandFlags bit 0x2 is set */
    f32 lastRoll; /* 0x98: written by camShotSetRoll */
    u8 unk_9C[0x44];
    f32 scale;     /* 0xE0 */
    s8 moveKind;   /* 0xE4: set by camShotSetMove */
    s8 moveFrames; /* 0xE5: set by camShotSetMove */
    u8 unk_E6[2];
    void *commandCallback; /* 0xE8: cameraPositionSet */
    s32 unk_EC;
} CamShotStateView;

#define gCamShotStateView (*(CamShotStateView *)x3_gCamShotStateStorage)

void x3_camShotUpdateEndpoints(void);
void x3_battleSlotRadiusPoint(Vector4 *outPoint, s32 pointIndex);
void x3_battleSlotBlendPoint(Vector4 *outPoint, s32 pointIndex);
void x3_battleCameraAnglesEmit(void *outPosition, Vector4 *fromPoint, s32 ringFlags, f32 scale);
void x3_battleSegmentHeightPoint(Vector4 *outPoint, Vector4 *sourcePoint, Vector4 *point, f32 blendFactor);
void x3_cameraLookAtSet(Vector4 *angles, u8 a, u8 b);
void x3_cameraRollSet(f32 value, u8 a, u8 b);
void x3_cameraLookAtRetarget(Vector4 *angles);
extern DoublewordAlignedVector4 x3_gBattleScratchPoint;
extern u8 x3_gBattleModeActors[];
/* The battle mode block at gBattleModeActors: the mode, the two actor slots and the battle phase byte at +3. */
typedef struct BattleModeState {
    s8 battleMode;      /* +0x00 */
    u8 firstActorSlot;  /* +0x01 */
    u8 secondActorSlot; /* +0x02 */
    s8 battlePhase;     /* +0x03: the gBattlePhase phase written by battleCameraSetPhase */
    u8 unk_04[2];
} BattleModeState;

#define gBattleModeView (*(BattleModeState *)x3_gBattleModeActors)

/* Per-frame update of the running camera shot while the camera phase (gBattleModeActors+3) is 2. It refreshes the
 * look-at and eye points from commandFlags, then calls the stored commandCallback (gCamShotState.commandCallback).
 * Called by battleCameraUpdate. */
void x3_camShotUpdate(void) {
    Vector4 basePos;
    DoublewordAlignedVector4 blendedPos;

    if (gBattleModeView.battlePhase == 2 && gCamShotStateView.commandFlags != 0) {
        x3_camShotUpdateEndpoints();
        if (gCamShotStateView.commandFlags & 5) {
            x3_battleSlotRadiusPoint(&blendedPos, 0);
            /* kept: battleSlotBlendPoint is declared with two parameters; the call passes the blend buffer too */
            ((void (*)(Vector4 *dest, s32 index, DoublewordAlignedVector4 *unusedBlend))x3_battleSlotBlendPoint)(
                &basePos, 0, &blendedPos);
            if (gCamShotStateView.unk_EC != 0) {
                x3_battleCameraAnglesEmit(&blendedPos, &basePos, gCamShotStateView.unk_EC, 0.6981312037f);
            }
            if (gCamShotStateView.shotFlags & 0x40) {
                if (gCamShotStateView.unk_01 != 0) {
                    x3_gBattleScratchPoint = blendedPos;
                }
                x3_battleSegmentHeightPoint(&blendedPos, &x3_gBattleScratchPoint, &basePos, 0.6981312037f);
                x3_gBattleScratchPoint = blendedPos;
                x3_battleSegmentHeightPoint(&blendedPos, &x3_gBattleScratchPoint, &basePos, 0.6981312037f);
            }
        }
        if (gCamShotStateView.commandFlags & 1) {
            x3_cameraLookAtSet(&basePos, 0, 0);
            ((void (*)(Vector4 *, s32, s32))gCamShotStateView.commandCallback)(&blendedPos, 0, 0);
            {
                x3_cameraRollSet(gCamShotStateView.keptRoll, 0, 0);
            }
        }
        if (gCamShotStateView.commandFlags & 6) {
            x3_battleSlotRadiusPoint(&blendedPos, 1);
            ((void (*)(Vector4 *dest, s32 index, DoublewordAlignedVector4 *unusedBlend))x3_battleSlotBlendPoint)(
                &basePos, 1, &blendedPos);
            if (gCamShotStateView.unk_EC != 0) {
                x3_battleCameraAnglesEmit(&blendedPos, &basePos, gCamShotStateView.unk_EC, 0.6981312037f);
            }
        }
        if (gCamShotStateView.commandFlags & 2) {
            x3_cameraLookAtSet(&basePos, gCamShotStateView.moveFrames, gCamShotStateView.moveKind);
            ((void (*)(Vector4 *, u8, u8))gCamShotStateView.commandCallback)(&blendedPos, gCamShotStateView.moveFrames,
                                                                             gCamShotStateView.moveKind);
            {
                x3_cameraRollSet(gCamShotStateView.lastRoll, gCamShotStateView.moveFrames, gCamShotStateView.moveKind);
            }
        }
        if (gCamShotStateView.commandFlags & 4) {
            x3_cameraLookAtRetarget(&basePos);
        }
        gCamShotStateView.unk_01 = 0;
        if (!(gCamShotStateView.shotFlags & 1)) {
            gCamShotStateView.commandFlags &= 0xFC;
        }
    }
}

typedef struct CamShotStateBlend {
    u8 commandFlags; /* 0x00: bit 0x2 set by camShotSetMove */
    u8 unk_01;
    u8 mirrorFlag;     /* 0x02: nonzero negates the first value (with shotFlags bit 0x100 clear) */
    u8 firstActorSlot; /* 0x03: >= 3 negates the second value */
    u8 unk_04[0x0C];
    Vector4 startPoint; /* 0x10: first end of the blend of battleSlotBlendPoint (x, y, z) */
    Vector4 endPoint;   /* 0x20: second end of the blend */
    u8 useMatrixFlag;   /* 0x30: nonzero transforms the blend by matrix in battleSlotBlendPoint */
    u8 unk_31[0x0F];
    Matrix4 matrix;     /* 0x40 */
    s32 shotFlags;      /* 0x80: bit 0x100 */
    f32 blendFactor[4]; /* 0x84: indexed by the caller's index in battleSlotBlendPoint */
    f32 keptRoll;       /* 0x94: written by camShotSetRoll unless commandFlags bit 0x2 is set */
    f32 lastRoll;       /* 0x98: written by camShotSetRoll */
    u8 unk_9C[4];
    Vector4 vectors[4]; /* 0xA0: indexed by the caller's index in battleSlotBlendPoint */
    f32 scale;          /* 0xE0 */
    s8 moveKind;        /* 0xE4: set by camShotSetMove */
    s8 moveFrames;      /* 0xE5: set by camShotSetMove */
    u8 unk_E6[2];
    void *commandCallback; /* 0xE8: cameraPositionSet */
    u8 unk_EC[4];
} CamShotStateBlend;

#define gCamShotStateBlend (*(CamShotStateBlend *)x3_gCamShotStateStorage)

void x3_vector3fLerp(Vector4 *outVector, Vector4 *startVector, Vector4 *endVector, f32 t);
void x3_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, const Vector4 *vector);
void x3_xglVectorNormal(Vector4 *destination, const Vector4 *source);
void x3_xglVectorScale(Vector4 *destination, const Vector4 *source, f32 scale);
f32 x3_actorSlotGetRadius(s32 slot);

/* Lerps the point of slot index+2 between the two endpoints, offsets it by the matrix or by the slot vector,
 * and keeps the result above y 0.5. Called from camShotUpdate. */
void x3_battleSlotRadiusPoint(Vector4 *outPoint, s32 pointIndex) {
    Vector4 transformedVector;
    Vector4 scaledOffset;
    CamShotStateBlend *blendState;
    f32 firstSlotRadius;
    f32 blendedRadius;

    x3_vector3fLerp(outPoint, &gCamShotStateBlend.startPoint, &gCamShotStateBlend.endPoint,
                 gCamShotStateBlend.blendFactor[pointIndex + 2]);
    if (gCamShotStateBlend.useMatrixFlag != 0) {
        x3_xglVectorMulMat(&transformedVector, gCamShotStateBlend.matrix, &gCamShotStateBlend.vectors[pointIndex + 2]);
        Vu0AddVector(outPoint, outPoint, &transformedVector);
    } else {
        Vu0AddVector(outPoint, outPoint, &gCamShotStateBlend.vectors[pointIndex + 2]);
    }
    blendState = &gCamShotStateBlend;
    if (!(blendState->shotFlags & 0x400)) {
        firstSlotRadius = x3_actorSlotGetRadius(blendState->firstActorSlot);
        blendedRadius = x3_actorSlotGetRadius(blendState->unk_04[0]);
        blendedRadius = firstSlotRadius + (blendedRadius - firstSlotRadius) * blendState->blendFactor[pointIndex + 2];
        if (blendState->shotFlags & 2) {
            if (0.0f < blendState->vectors[pointIndex + 2].x) {
                outPoint->x = outPoint->x + blendedRadius;
            } else {
                outPoint->x = outPoint->x - blendedRadius;
            }
        } else {
            {
                Vector4 *slotVectors = blendState->vectors + 2;
                x3_xglVectorNormal(&scaledOffset, slotVectors + pointIndex);
            }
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
    CamShotStateBlend *blendState;

    x3_vector3fLerp(outPoint, &gCamShotStateBlend.startPoint, &gCamShotStateBlend.endPoint,
                 gCamShotStateBlend.blendFactor[pointIndex]);
    blendState = &gCamShotStateBlend;
    if (blendState->useMatrixFlag != 0) {
        x3_xglVectorMulMat(&transformedVector, gCamShotStateBlend.matrix, &gCamShotStateBlend.vectors[pointIndex]);
        Vu0AddVector(outPoint, outPoint, &transformedVector);
    } else {
        Vu0AddVector(outPoint, outPoint, &gCamShotStateBlend.vectors[pointIndex]);
    }
}

void x3_cameraAnglesBetween(Vector4 *angles, s32 a1, void *a0, f32 scale);
void x3_battleCameraRingEmitOffsetB(void *ring, s32 *count, s32 mode);
s32 x3_actorSlotGetVector(void *ring, s32 mode, s32 kind);
void x3_cameraViewFitMoveBack(void *target, Vector4 *angles, void *ring, s32 count, s32 zero, f32 scale);
extern unsigned char gBattleSideSplit[];

/* Gathers the scratchpad ring entries selected by flags (their count goes to cameraViewFitMoveBack) and writes the
 * camera angles from fromPoint to target. Called by camShotUpdate and battleSegmentHeightPoint. */
void x3_battleCameraAnglesEmit(void *outPosition, Vector4 *fromPoint, s32 ringFlags, f32 scale) {
    Vector4 angles;
    s32 ringCount;
    s32 i;
    s32 k;
    s32 sideFirstSlot;
    s32 sideEndSlot;

    ringCount = 0;
    x3_cameraAnglesBetween(&angles, fromPoint, outPosition, scale);
    if (ringFlags & 4) {
        CamShotStateBlend *blendState = &gCamShotStateBlend;
        x3_battleCameraRingEmitOffsetB(&SEF_SCRATCHPAD(void, 0x0), &ringCount, blendState->firstActorSlot);
        x3_battleCameraRingEmitOffsetB(&SEF_SCRATCHPAD(void, 0x0), &ringCount, blendState->unk_04[0]);
    }
    if (ringFlags & 8) {
        CamShotStateBlend *blendState;
        if (x3_actorSlotGetVector(&SEF_SCRATCHPAD(u8, 0x0) + ringCount * 16, gCamShotStateBlend.firstActorSlot, 0)) {
            ringCount++;
        }
        blendState = &gCamShotStateBlend;
        if (x3_actorSlotGetVector(&SEF_SCRATCHPAD(u8, 0x0) + ringCount * 16, blendState->firstActorSlot, 2)) {
            ringCount++;
        }
        if (x3_actorSlotGetVector(&SEF_SCRATCHPAD(u8, 0x0) + ringCount * 16, blendState->unk_04[0], 0)) {
            ringCount++;
        }
        if (x3_actorSlotGetVector(&SEF_SCRATCHPAD(u8, 0x0) + ringCount * 16, blendState->unk_04[0], 2)) {
            ringCount++;
        }
    }
    if (ringFlags & 0x10) {
        for (i = 0; i < 8; i++) {
            x3_battleCameraRingEmitOffsetB(&SEF_SCRATCHPAD(void, 0x0), &ringCount, i);
        }
    }
    if (ringFlags & 0x20) {
        i = 0;
        do {
            if (x3_actorSlotGetVector(&SEF_SCRATCHPAD(u8, 0x0) + ringCount * 16, i, 0)) {
                ringCount++;
            }
            k = i;
            i++;
            if (x3_actorSlotGetVector(&SEF_SCRATCHPAD(u8, 0x0) + ringCount * 16, k, 2)) {
                ringCount++;
            }
        } while (i < 8);
    }
    if (ringFlags & 0x6000) {
        if (gBattleSideSplit[0] < 3) {
            sideFirstSlot = 0;
            sideEndSlot = 3;
        } else {
            sideFirstSlot = 3;
            sideEndSlot = 8;
        }
        if (ringFlags & 0x2000) {
            for (i = sideFirstSlot; i < sideEndSlot; i++) {
                x3_battleCameraRingEmitOffsetB(&SEF_SCRATCHPAD(void, 0x0), &ringCount, i);
            }
        }
        if (ringFlags & 0x4000) {
            i = sideFirstSlot;
            if (sideFirstSlot < sideEndSlot) {
                do {
                    if (x3_actorSlotGetVector(&SEF_SCRATCHPAD(u8, 0x0) + ringCount * 16, i, 0)) {
                        ringCount++;
                    }
                    k = i;
                    i++;
                    if (x3_actorSlotGetVector(&SEF_SCRATCHPAD(u8, 0x0) + ringCount * 16, k, 2)) {
                        ringCount++;
                    }
                } while (i < sideEndSlot);
            }
        }
    }
    x3_cameraViewFitMoveBack(outPosition, &angles, &SEF_SCRATCHPAD(void, 0x0), ringCount, 0, scale);
}

f32 x3_xglPointLength(Vector4 *a, Vector4 *b);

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
    heightOffset = __builtin_sqrtf(pointDistance * pointDistance - planarDistance * planarDistance);
    *outPoint = *sourcePoint;
    outPoint->y = point->y + heightOffset;
}

typedef struct CamShotStateInit {
    u8 commandFlags; /* 0x00: bit 0x2 set by camShotSetMove */
    u8 unk_01;
    u8 mirrorFlag;      /* 0x02: nonzero negates the first value (with shotFlags bit 0x100 clear) */
    u8 firstActorSlot;  /* 0x03: >= 3 negates the second value */
    u8 secondActorSlot; /* 0x04: battle block +2 (swapped with firstActorSlot by flags 0x8000) */
    u8 unk_05[0x7B];
    s32 shotFlags; /* 0x80: bit 0x100 */
    u8 unk_84[0x10];
    f32 keptRoll; /* 0x94: written by camShotSetRoll unless commandFlags bit 0x2 is set */
    f32 lastRoll; /* 0x98: written by camShotSetRoll */
    u8 unk_9C[0x44];
    f32 scale;     /* 0xE0 */
    s8 moveKind;   /* 0xE4: set by camShotSetMove */
    s8 moveFrames; /* 0xE5: set by camShotSetMove */
    u8 unk_E6[2];
    void *commandCallback; /* 0xE8: cameraPositionSet */
    s32 fitFlags;          /* 0xEC: shotFlags & 0x603C, written by camShotBegin */
} CamShotStateInit;

extern unsigned char x3_cameraOrbitSet[];
extern Vector4 *x3_gCameraSlotPointers[];
extern Vector4 *x3_gCameraAnglePointers[];
void x3_actorSlotGetPlacement(Vector4 *dst, s32 slot);
void x3_cameraAnglesWrapPi(Vector4 *angles);
void x3_cameraTablesClear(void);
void x3_cameraFovSet(s32 a, s32 b, f32 c);
unsigned short x3_xglSRand(void);

#define gCamShotStateInit (*(CamShotStateInit *)x3_gCamShotStateStorage)

/* Starts a camera shot (shot command 2): clears the shot state, stores the shot flags and the two actor slots from
 * gBattleModeActors, decides the mirror and the scale sign and resets the camera tables. Called by the shot command
 * stream. */
void x3_camShotBegin(s32 shotFlags) {
    Vector4 firstActorPosition;
    Vector4 secondActorPosition;
    Vector4 actorAngles;
    Vector4 cameraAngles;
    s32 suppressFlags;

    memset(x3_gCamShotStateStorage, 0, 0xF0);
    gCamShotStateInit.unk_01 = 1;
    gCamShotStateInit.commandFlags = 1;
    gCamShotStateInit.scale = 1.0f;
    gCamShotStateInit.shotFlags = shotFlags;
    gCamShotStateInit.firstActorSlot = gBattleModeView.firstActorSlot;
    gCamShotStateInit.secondActorSlot = gBattleModeView.secondActorSlot;
    if ((shotFlags & 0x8000) && gBattleModeView.firstActorSlot >= 3) {
        gCamShotStateInit.firstActorSlot = gBattleModeView.secondActorSlot;
        gCamShotStateInit.secondActorSlot = gBattleModeView.firstActorSlot;
    }

    if (gBattleModeView.battleMode == 0 && (gCamShotStateInit.shotFlags & 0x20000)) {
        if (gCamShotStateInit.firstActorSlot < 3) {
            x3_actorSlotGetPlacement(&firstActorPosition, gCamShotStateInit.firstActorSlot);
            x3_actorSlotGetPlacement(&secondActorPosition, gCamShotStateInit.secondActorSlot);
        } else {
            x3_actorSlotGetPlacement(&firstActorPosition, gCamShotStateInit.secondActorSlot);
            x3_actorSlotGetPlacement(&secondActorPosition, gCamShotStateInit.firstActorSlot);
        }
        ((void (*)(Vector4 *out, Vector4 *from, Vector4 *to))x3_cameraAnglesBetween)(&actorAngles, &firstActorPosition,
                                                                                  &secondActorPosition);
        ((void (*)(Vector4 *out, Vector4 *from, Vector4 *to))x3_cameraAnglesBetween)(&cameraAngles, x3_gCameraSlotPointers[0],
                                                                                  &secondActorPosition);
        cameraAngles.y = cameraAngles.y - actorAngles.y;
        x3_cameraAnglesWrapPi(&cameraAngles);
        if (cameraAngles.y < 0.0f) {
            gCamShotStateInit.mirrorFlag = 1;
        }
    } else {
        if (sinf(x3_gCameraAnglePointers[0]->y) < 0.0f) {
            gCamShotStateInit.mirrorFlag = 1;
        }
    }
    if ((gCamShotStateInit.shotFlags & 0x10000) && (x3_xglSRand() & 1)) {
        gCamShotStateInit.scale = -1.0f;
    }
    suppressFlags = gCamShotStateInit.shotFlags;
    if (suppressFlags & 0x800) {
        gCamShotStateInit.commandFlags |= 4;
    }
    if (suppressFlags & 0x200) {
        gCamShotStateInit.commandCallback = x3_cameraOrbitSet;
    } else {
        gCamShotStateInit.commandCallback = x3_cameraPositionSet;
    }
    gCamShotStateInit.fitFlags = gCamShotStateInit.shotFlags & 0x603C;
    x3_cameraTablesClear();
    x3_cameraFovSet(0, 0, 0.6981312f);
}

void x3_camShotMirrorPoint(f32 *xPosition, f32 *yPosition);

/* Shot command 3 (look-at point): stores a point and its blend factor in slot 1 of the shot state, mirrored by
 * camShotMirrorPoint; slot 0 gets the same values unless commandFlags bit 0x2 is set. Called by the shot command
 * stream. */
void x3_camShotSetLookAt(f32 blendFactor, f32 pointX, f32 pointY, f32 pointZ) {
    x3_camShotMirrorPoint(&pointX, &pointZ);
    gCamShotStateBlend.vectors[1].x = pointX;
    gCamShotStateBlend.vectors[1].y = pointY;
    gCamShotStateBlend.vectors[1].z = pointZ;
    gCamShotStateBlend.blendFactor[1] = blendFactor;
    if (!(gCamShotStateBlend.commandFlags & 2)) {
        gCamShotStateBlend.blendFactor[0] = blendFactor;
        gCamShotStateBlend.vectors[0] = gCamShotStateBlend.vectors[1];
    }
}

/* Shot command 4 (eye point): same as camShotSetLookAt for slot 3, with slot 2 as the fallback copy. */
void x3_camShotSetEye(f32 blendFactor, f32 pointX, f32 pointY, f32 pointZ) {
    x3_camShotMirrorPoint(&pointX, &pointZ);
    gCamShotStateBlend.vectors[3].x = pointX;
    gCamShotStateBlend.vectors[3].y = pointY;
    gCamShotStateBlend.vectors[3].z = pointZ;
    gCamShotStateBlend.blendFactor[3] = blendFactor;
    if (!(gCamShotStateBlend.commandFlags & 2)) {
        gCamShotStateBlend.blendFactor[2] = blendFactor;
        gCamShotStateBlend.vectors[2] = gCamShotStateBlend.vectors[3];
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

void x3_battleActorGroupCentre(Vector4 *center);
void x3_xglMatrixUnit(Matrix4 destination);
void x3_xglMatrixRotX(Matrix4 destination, Matrix4 source, f32 angle);
void x3_xglMatrixRotY(Matrix4 destination, Matrix4 source, f32 angle);

/* Recomputes the look-at and eye end points of the shot state from the two actor slots and, when shotFlags
 * bit 0x1000 is set and the slots differ, the rotation matrix (useMatrixFlag). Called by camShotUpdate. */
void x3_camShotUpdateEndpoints(void) {
    Vector4 angles;

    x3_actorSlotGetVector(&gCamShotStateBlend.startPoint, gCamShotStateBlend.firstActorSlot, 0);
    if (!(gCamShotStateBlend.shotFlags & 0x400)) {
        x3_actorSlotGetVector(&gCamShotStateBlend.endPoint, gCamShotStateBlend.unk_04[0], 0);
    } else {
        x3_battleActorGroupCentre(&gCamShotStateBlend.endPoint);
        if (gCamShotStateBlend.firstActorSlot < 3 ? gCamShotStateBlend.unk_04[0] < 3
                                                  : gCamShotStateBlend.unk_04[0] >= 3) {
            gCamShotStateBlend.startPoint = gCamShotStateBlend.endPoint;
        }
    }
    if (gCamShotStateBlend.shotFlags & 0x80) {
        gCamShotStateBlend.endPoint.y = gCamShotStateBlend.startPoint.y;
    }
    x3_xglMatrixUnit(gCamShotStateBlend.matrix);
    if ((gCamShotStateBlend.shotFlags & 0x1000) && gCamShotStateBlend.firstActorSlot != gCamShotStateBlend.unk_04[0]) {
        gCamShotStateBlend.useMatrixFlag = 1;
        ((void (*)(Vector4 *, s32, void *))x3_cameraAnglesBetween)(&angles, &gCamShotStateBlend.endPoint,
                                                                &gCamShotStateBlend.startPoint);
        angles.z = 0;
        angles.w = 1.0f;
        x3_xglMatrixRotX(gCamShotStateBlend.matrix, gCamShotStateBlend.matrix, angles.x);
        x3_xglMatrixRotY(gCamShotStateBlend.matrix, gCamShotStateBlend.matrix, angles.y);
    } else {
        gCamShotStateBlend.useMatrixFlag = 0;
    }
}

/* Averages the positions of the battle slots of one side (slots 0..2 or 3..7, by gBattleSideSplit) into center. */
void x3_battleActorGroupCentre(Vector4 *center) {
    AlignedVector4 slotPosition;
    s32 actorSlot;
    s32 actorSlotEnd;
    s32 foundCount = 0;

    memset(center, 0, sizeof(Vector4));
    if (gBattleSideSplit[0] < 3) {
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

DoublewordAlignedVector4 x3_gBattleScratchPoint = {0};
Vector4 *x3_gCameraSlotPointers[] = {0};
Vector4 *x3_gCameraAnglePointers[] = {0};
Vector4 *x3_gCameraLerpTargets[] = {0, 0};
unsigned char x3_gCamShotStateStorage[240];
