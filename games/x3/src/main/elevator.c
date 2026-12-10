#include "common.h"
#include <math.h>
#include <string.h>
#include "shared.h"
#include "vu0_macro.h"
#include "main/rg_dispmodel.h"
#include "main/xenoActor.h"
#include "main/undulate.h"
#include "main/elevator.h"
#include "main/xgl_thread.h"
#include "x3_step_audit.h"

/*
 * The eight elevator records ("map flags"). The original kept them as one block of parallel arrays with three labels
 * into it (gElevatorTableBytes at +0x00, gElevatorModelPtrs at +0x30, gElevatorTargetsX at +0x70 and gElevatorEdgeMask
 * at +0x130). The port keeps the same arrays in one object with real pointers.
 */
typedef struct ElevatorTable {
    u8 flagBytes[8]; /* +0x00: bit 0 active, 1 exit open, 2 moving, 3 box */
    u8 unmodeled_08[8];
    float *outs[8];       /* +0x10: the translation row of the bound map part, which follows the model */
    XenoActor *models[8]; /* +0x30: the actor of the bound map part */
    s32 elevatorIds[8];   /* +0x50: -1 for none */
    f32 targetX[8];       /* +0x70 */
    f32 targetY[8];       /* +0x90 */
    f32 targetZ[8];       /* +0xB0 */
    f32 stepX[8];         /* +0xD0 */
    f32 stepY[8];         /* +0xF0 */
    f32 stepZ[8];         /* +0x110 */
    u16 edgeMask[8];      /* +0x130: bits 0..3 the edges that push, the high nibble the edges after the move */
    u16 frameCount[8];    /* +0x140 */
    u16 frameCounter[8];  /* +0x150 */
} ElevatorTable;

static ElevatorTable gElevatorTable;
#define gElevatorRows gElevatorTable

/*
 * PORT: the elevators' positions between two logic frames. Each logic frame's x3_elevatorStepAll
 * records each bound elevator's position before and after its step (marking zero-frame snaps as
 * cuts). For a picture at r < 1, x3_elevatorStepShow places the interpolated position into the
 * stage part output row and registers the elevator actor's per-picture place via
 * x3_XenoActorStepPlace without mutating model->position (so XenoActorDisp snapshots the true
 * logic-frame state, and snapped elevators hold at their target); x3_elevatorStepRestore puts the
 * logic frame's output row back after the render step (xgl_thread.c).
 */
typedef struct ElevatorStepRecord {
    unsigned long long logic;
    Vector4 before;
    Vector4 now;
    unsigned char paired;
    unsigned char snapped;
    unsigned char shown;
} ElevatorStepRecord;

static ElevatorStepRecord elevatorStep[8];
static unsigned char elevatorStepSnapped[8];
static int elevatorStepShowing;
static unsigned int elevatorStepChecks;

void x3_elevatorStepRestore(void) {
    int i;

    if (!elevatorStepShowing) {
        return;
    }
    elevatorStepShowing = 0;
    for (i = 0; i < 8; i++) {
        if (!elevatorStep[i].shown) {
            continue;
        }
        elevatorStep[i].shown = 0;
        if (gElevatorRows.outs[i] != 0) {
            gElevatorRows.outs[i][0] = elevatorStep[i].now.x;
            gElevatorRows.outs[i][1] = elevatorStep[i].now.y;
            gElevatorRows.outs[i][2] = elevatorStep[i].now.z;
        }
    }
}

void x3_elevatorStepShow(float r) {
    unsigned long long logic;
    int i;

    if (!zstep_active() || !(r < 1.0f)) {
        return;
    }
    logic = x3_xglStepLogicFrame();
    for (i = 0; i < 8; i++) {
        ElevatorStepRecord *step = &elevatorStep[i];
        XenoActor *model = gElevatorRows.models[i];

        if (step->logic != logic || model == 0) {
            continue;
        }
        if (step->snapped) {
            x3_XenoActorStepPlace(model, &step->now, &model->rotation);
            if (gElevatorRows.outs[i] != 0) {
                gElevatorRows.outs[i][0] = step->now.x;
                gElevatorRows.outs[i][1] = step->now.y;
                gElevatorRows.outs[i][2] = step->now.z;
            }
            continue;
        }
        if (!step->paired) {
            continue;
        }
        {
            Vector4 pos = model->position;
            const float px = step->before.x + (step->now.x - step->before.x) * r;
            const float py = step->before.y + (step->now.y - step->before.y) * r;
            const float pz = step->before.z + (step->now.z - step->before.z) * r;

            pos.x = px;
            pos.y = py;
            pos.z = pz;
            x3_XenoActorStepPlace(model, &pos, &model->rotation);
            if (gElevatorRows.outs[i] != 0) {
                gElevatorRows.outs[i][0] = px;
                gElevatorRows.outs[i][1] = py;
                gElevatorRows.outs[i][2] = pz;
                step->shown = 1;
                elevatorStepShowing = 1;
            }
        }
    }
}

void x3_elevatorStepAudit(unsigned long long logic, float reached) {
    int i;

    for (i = 0; i < 8; i++) {
        const ElevatorStepRecord *step = &elevatorStep[i];
        float at, sx, sy, sz, dx, dy, dz, place;

        if (!step->paired || step->logic + 1 != logic) {
            continue;
        }
        at = reached >= 1.0f ? 1.0f : reached;
        if (at >= 1.0f) {
            sx = step->now.x;
            sy = step->now.y;
            sz = step->now.z;
        } else {
            sx = step->before.x + (step->now.x - step->before.x) * at;
            sy = step->before.y + (step->now.y - step->before.y) * at;
            sz = step->before.z + (step->now.z - step->before.z) * at;
        }
        dx = sx - step->now.x;
        dy = sy - step->now.y;
        dz = sz - step->now.z;
        place = zgs_console_sqrt(dx * dx + dy * dy + dz * dz);
        x3_step_pose_count(X3_STEP_POSE_MAP_OBJECT, ++elevatorStepChecks);
        if (fabsf(reached - 1.0f) > 1.0e-4f || place > 1.0e-3f) {
            x3_step_pose_mismatch(X3_STEP_POSE_MAP_OBJECT, 0x1000 + i, step->logic, reached, place, 0.0f);
        }
    }
}

/* Clears the eight elevator records: flag bytes to 0, model pointers to 0 and elevator ids to -1. */
void x3_elevatorTableReset(void) {
    s32 elevatorIndex;

    x3_elevatorStepRestore();
    memset(elevatorStep, 0, sizeof(elevatorStep));
    memset(elevatorStepSnapped, 0, sizeof(elevatorStepSnapped));
    elevatorIndex = 0;
    do {
        gElevatorTable.flagBytes[elevatorIndex] = 0;
        gElevatorTable.models[elevatorIndex] = 0;
        gElevatorTable.elevatorIds[elevatorIndex] = -1;
        elevatorIndex += 1;
    } while (elevatorIndex < 8);
}

/* Sets (bitIsSet nonzero) or clears bit 0 of the flag byte of elevator elevatorIndex: elvActive, actors may step onto
 * the elevator floor. */
void x3_elevatorSetActive(s32 elevatorIndex, s32 bitIsSet) {
    if (bitIsSet == 0) {
        gElevatorTable.flagBytes[elevatorIndex] &= 0xFE;
        return;
    }
    gElevatorTable.flagBytes[elevatorIndex] |= 1;
}

/* Sets (bitIsSet nonzero) or clears bit 1 of the flag byte of elevator elevatorIndex: elvNoOut, actors may step off the
 * elevator floor while it is set. */
void x3_elevatorSetExitOpen(s32 elevatorIndex, s32 bitIsSet) {
    if (bitIsSet == 0) {
        gElevatorTable.flagBytes[elevatorIndex] &= 0xFD;
        return;
    }
    gElevatorTable.flagBytes[elevatorIndex] |= 2;
}

/* Copies the present position of the model into the output row. */
static inline void elevatorOutputSet(s32 elevatorIndex) {
    gElevatorRows.outs[elevatorIndex][0] = gElevatorRows.models[elevatorIndex]->position.x;
    gElevatorRows.outs[elevatorIndex][1] = gElevatorRows.models[elevatorIndex]->position.y;
    gElevatorRows.outs[elevatorIndex][2] = gElevatorRows.models[elevatorIndex]->position.z;
}

/* Native elvMove: starts the move of elevator elevatorIndex. The target x/y/z comes from the request (hundredths) or
 * stays at the present position; the step per frame is (target - position) / frames. With 0 frames the model and the
 * output vector jump to the target at once. */
void x3_elevatorStartMove(s32 elevatorIndex, ElevatorMoveRequest *initEntry) {
    f32 stepScale;

    if (initEntry->hasX != 0) {
        gElevatorRows.targetX[elevatorIndex] = (f32)initEntry->x * 0.01f;
    } else {
        gElevatorRows.targetX[elevatorIndex] = gElevatorRows.models[elevatorIndex]->position.x;
    }
    if (initEntry->hasY != 0) {
        gElevatorRows.targetY[elevatorIndex] = (f32)initEntry->y * 0.01f;
    } else {
        gElevatorRows.targetY[elevatorIndex] = gElevatorRows.models[elevatorIndex]->position.y;
    }
    if (initEntry->hasZ != 0) {
        gElevatorRows.targetZ[elevatorIndex] = (f32)initEntry->z * 0.01f;
    } else {
        gElevatorRows.targetZ[elevatorIndex] = gElevatorRows.models[elevatorIndex]->position.z;
    }
    gElevatorRows.frameCount[elevatorIndex] = initEntry->count;
    gElevatorRows.frameCounter[elevatorIndex] = 0;
    if (gElevatorRows.frameCount[elevatorIndex] == 0) {
        gElevatorRows.models[elevatorIndex]->position.x = gElevatorRows.targetX[elevatorIndex];
        gElevatorRows.models[elevatorIndex]->position.y = gElevatorRows.targetY[elevatorIndex];
        gElevatorRows.models[elevatorIndex]->position.z = gElevatorRows.targetZ[elevatorIndex];
        elevatorOutputSet(elevatorIndex);
        gElevatorRows.stepX[elevatorIndex] = 0.0f;
        gElevatorRows.stepY[elevatorIndex] = 0.0f;
        gElevatorRows.stepZ[elevatorIndex] = 0.0f;
        elevatorStepSnapped[elevatorIndex] = 1;
        return;
    } else {
        stepScale = zgs_console_div(1.0f, (f32)gElevatorRows.frameCount[elevatorIndex]);
        gElevatorRows.stepX[elevatorIndex] =
            (gElevatorRows.targetX[elevatorIndex] - gElevatorRows.models[elevatorIndex]->position.x) * stepScale;
        gElevatorRows.stepY[elevatorIndex] =
            (gElevatorRows.targetY[elevatorIndex] - gElevatorRows.models[elevatorIndex]->position.y) * stepScale;
        gElevatorRows.stepZ[elevatorIndex] =
            (gElevatorRows.targetZ[elevatorIndex] - gElevatorRows.models[elevatorIndex]->position.z) * stepScale;
        gElevatorRows.flagBytes[elevatorIndex] |= 4;
        elevatorStepSnapped[elevatorIndex] = 0;
    }
}

/* Native elvSetBox: sets the box edges of elevator elevatorIndex: firstBit selects the edge mask, secondBit sets a bit
 * in the high nibble of the edge mask. A zero firstBit clears the box and returns. */
void x3_elevatorSetBox(s32 elevatorIndex, ElevatorBoxBits *flagBits) {
    if (flagBits->firstBit == 0) {
        gElevatorRows.edgeMask[elevatorIndex] = 0;
        gElevatorTable.flagBytes[elevatorIndex] &= 0xF7;
        return;
    }
    gElevatorRows.edgeMask[elevatorIndex] = 1 << (flagBits->firstBit - 1);
    if (flagBits->secondBit != 0) {
        gElevatorRows.edgeMask[elevatorIndex] |= 1 << (flagBits->secondBit + 3);
    }
    gElevatorTable.flagBytes[elevatorIndex] |= 8;
}

/* Returns bit 0 of the flag byte of elevator elevatorIndex (elvActive). */
s32 x3_elevatorTestActive(s32 elevatorIndex) {
    return gElevatorTable.flagBytes[elevatorIndex] & 1;
}

/* Returns bit 1 of the flag byte of elevator elevatorIndex (elvNoOut). */
s32 x3_elevatorTestExitOpen(s32 elevatorIndex) {
    return gElevatorTable.flagBytes[elevatorIndex] & 2;
}

/* Returns bit 2 of the flag byte, set by elevatorStartMove (elvMove): the elevator is moving. */
s32 x3_elevatorTestMoving(s32 elevatorIndex) {
    return gElevatorTable.flagBytes[elevatorIndex] & 4;
}

/* Returns bit 3 of the flag byte, set and cleared by elevatorSetBox (elvSetBox): the box edges keep actors on the
 * platform. */
s32 x3_elevatorTestBox(s32 elevatorIndex) {
    return gElevatorTable.flagBytes[elevatorIndex] & 8;
}

/* Copies the x, y and z of the model of elevator elevatorIndex into out; zero when it has no model. */
void x3_elevatorModelPositionWords(s32 elevatorIndex, Vector4 *out) {
    XenoActor *model = gElevatorTable.models[elevatorIndex];

    if (model == 0) {
        out->x = 0.0f;
        out->y = 0.0f;
        out->z = 0.0f;
        return;
    }
    out->x = model->position.x;
    out->y = model->position.y;
    out->z = model->position.z;
}

/* Copies the step per frame (x, y, z) of elevator elevatorIndex into out; zero when it has no model. */
void x3_elevatorStepWords(s32 elevatorIndex, Vector4 *out) {
    if (gElevatorRows.models[elevatorIndex] == 0) {
        out->x = 0.0f;
        out->y = 0.0f;
        out->z = 0.0f;
        return;
    }
    out->x = gElevatorRows.stepX[elevatorIndex];
    out->y = gElevatorRows.stepY[elevatorIndex];
    out->z = gElevatorRows.stepZ[elevatorIndex];
}

/* One frame of elevator elevatorIndex (only while it moves): when the frame counter reaches the frame count the model
 * snaps to the target and the step is cleared; otherwise the step is added; then the position goes to the output vector
 * and the counter advances. */
void x3_elevatorStep(s32 elevatorIndex) {
    if (x3_elevatorTestMoving(elevatorIndex) == 0) {
        return;
    }
    if (gElevatorRows.frameCounter[elevatorIndex] >= gElevatorRows.frameCount[elevatorIndex]) {
        gElevatorTable.flagBytes[elevatorIndex] &= 0xFB;
        gElevatorRows.models[elevatorIndex]->position.x = gElevatorRows.targetX[elevatorIndex];
        gElevatorRows.models[elevatorIndex]->position.y = gElevatorRows.targetY[elevatorIndex];
        gElevatorRows.models[elevatorIndex]->position.z = gElevatorRows.targetZ[elevatorIndex];
        gElevatorRows.stepX[elevatorIndex] = 0.0f;
        gElevatorRows.stepY[elevatorIndex] = 0.0f;
        gElevatorRows.stepZ[elevatorIndex] = 0.0f;
        if (x3_elevatorTestBox(elevatorIndex) != 0) {
            if ((gElevatorRows.edgeMask[elevatorIndex] & 0xF0) != 0) {
                u8 nibble;

                nibble = gElevatorRows.edgeMask[elevatorIndex] >> 4;
                gElevatorRows.edgeMask[elevatorIndex] = nibble & 0xF;
            }
        }
    } else {
        gElevatorRows.models[elevatorIndex]->position.x += gElevatorRows.stepX[elevatorIndex];
        gElevatorRows.models[elevatorIndex]->position.y += gElevatorRows.stepY[elevatorIndex];
        gElevatorRows.models[elevatorIndex]->position.z += gElevatorRows.stepZ[elevatorIndex];
    }
    gElevatorRows.frameCounter[elevatorIndex] += 1;
    elevatorOutputSet(elevatorIndex);
}

/* Steps the eight elevators once per field frame. */
void x3_elevatorStepAll(void) {
    s32 elevatorIndex;

    if (elevatorStepShowing) {
        x3_elevatorStepRestore();
    }
    if (!zstep_active()) {
        for (elevatorIndex = 0; elevatorIndex < 8; elevatorIndex += 1) {
            x3_elevatorStep(elevatorIndex);
        }
        return;
    }
    {
        const unsigned long long logic = x3_xglStepLogicFrame();

        for (elevatorIndex = 0; elevatorIndex < 8; elevatorIndex += 1) {
            XenoActor *model = gElevatorRows.models[elevatorIndex];
            ElevatorStepRecord *step = &elevatorStep[elevatorIndex];
            Vector4 beforePos;

            if (model != 0) {
                beforePos = model->position;
            }
            x3_elevatorStep(elevatorIndex);
            if (model != 0) {
                const int moved = beforePos.x != model->position.x || beforePos.y != model->position.y ||
                                  beforePos.z != model->position.z;

                step->logic = logic;
                step->before = beforePos;
                step->now = model->position;
                step->snapped = elevatorStepSnapped[elevatorIndex];
                step->paired = (unsigned char)(moved && !step->snapped);
                step->shown = 0;
            } else {
                step->paired = 0;
                step->snapped = 0;
                step->shown = 0;
            }
            elevatorStepSnapped[elevatorIndex] = 0;
        }
    }
}

/* Binds elevator elevatorIndex (variant 1..8) to a map part unit: the actor of the unit takes the translation row of
 * the part's matrix as its position, the record keeps the actor, the id (slotValue) and that row as its output, the
 * moving floor mesh with that keep id learns where it stands, then the target becomes the present position and the
 * step is cleared. */
void x3_elevatorBind(s32 slotValue, s32 elevatorIndex, RgDispModel *owner) {
    float *translation = (*owner->block.mapPart.matrix)[3];
    XenoActor *slotEntry;
    s32 slotIndex = elevatorIndex - 1;

    memset(&elevatorStep[slotIndex], 0, sizeof(elevatorStep[slotIndex]));
    elevatorStepSnapped[slotIndex] = 0;

    owner->actor->position.x = translation[0];
    owner->actor->position.y = translation[1];
    owner->actor->position.z = translation[2];
    owner->actor->position.w = translation[3];
    gElevatorRows.models[slotIndex] = owner->actor;
    gElevatorTable.elevatorIds[slotIndex] = slotValue;
    gElevatorRows.outs[slotIndex] = translation;
    x3_mapMovingFloorSetOrigin(elevatorIndex, (Vector4 *)translation);
    slotEntry = gElevatorRows.models[slotIndex];
    gElevatorRows.stepX[slotIndex] = 0.0f;
    gElevatorRows.stepY[slotIndex] = 0.0f;
    gElevatorRows.stepZ[slotIndex] = 0.0f;
    gElevatorRows.targetX[slotIndex] = slotEntry->position.x;
    gElevatorRows.targetY[slotIndex] = slotEntry->position.y;
    gElevatorRows.targetZ[slotIndex] = slotEntry->position.z;
}

/* Returns the first elevator whose id equals wantedValue, or -1. */
s32 x3_elevatorFindById(s32 wantedValue) {
    s32 matchIndex;
    for (matchIndex = 0; matchIndex < 8; matchIndex++) {
        if (gElevatorTable.elevatorIds[matchIndex] == wantedValue) {
            return matchIndex;
        }
    }
    return -1;
}

/* Squared distance from point to the segment segmentStartPoint-segmentEndPoint on the x/z plane; the nearest point
 * goes to nearestPoint (w = 0 on the segment, 1 past segmentEndPoint, 2 past segmentStartPoint). */
float x3_mapSegmentDistanceSq(Vector4 *segmentStartPoint, Vector4 *segmentEndPoint, Vector4 *point,
                              Vector4 *nearestPoint) {
    float segmentZ = segmentEndPoint->z - segmentStartPoint->z;
    float segmentX = segmentEndPoint->x - segmentStartPoint->x;
    float negSegmentZ = -segmentZ;
    float offsetZ = (segmentStartPoint->z - point->z) - segmentX;
    float offsetX = (segmentStartPoint->x - point->x) - negSegmentZ;
    float denominator = segmentX * segmentX - segmentZ * negSegmentZ;
    float numerator = negSegmentZ * offsetZ - segmentX * offsetX;
    float segmentT = zgs_console_div(numerator, denominator);
    /* kept: one temporary per branch; a shared temporary changes the emitted order. */
    float onSegmentSq;
    float beyondEndSq;
    float beyondStartSq;

    if (0.0f <= segmentT && segmentT <= 1.0f) {
        nearestPoint->x = point->x - (segmentStartPoint->x + segmentX * segmentT);
        onSegmentSq = nearestPoint->x * nearestPoint->x;
        nearestPoint->z = point->z - (segmentStartPoint->z + segmentZ * segmentT);
        nearestPoint->w = 0.0f;
        return onSegmentSq + nearestPoint->z * nearestPoint->z;
    }
    if (0.0f < segmentT) {
        nearestPoint->x = point->x - segmentEndPoint->x;
        beyondEndSq = nearestPoint->x * nearestPoint->x;
        nearestPoint->z = point->z - segmentEndPoint->z;
        nearestPoint->w = 1.0f;
        return beyondEndSq + nearestPoint->z * nearestPoint->z;
    }
    nearestPoint->x = point->x - segmentStartPoint->x;
    beyondStartSq = nearestPoint->x * nearestPoint->x;
    nearestPoint->z = point->z - segmentStartPoint->z;
    nearestPoint->w = 2.0f;
    return beyondStartSq + nearestPoint->z * nearestPoint->z;
}

/* Normalises the x/z of direction in place and moves out along it by targetDistance minus the length
 * (distanceSq is the squared length) plus 0.0001. */
void x3_mapPointStepOut(Vector4 *direction, Vector4 *position, f32 distanceSq, f32 targetDistance) {
    /* kept: the pre-set of distance keeps the mov.s before the sqrt. */
    float distance = distanceSq;
    float inverse;

    distance = zgs_console_sqrt(distance);
    inverse = zgs_console_div(1.0f, distance);
    direction->x = direction->x * inverse;
    direction->z = direction->z * inverse;
    distance = targetDistance - distance + 0.0001f;
    position->x += direction->x * distance;
    position->z += direction->z * distance;
}

void x3_xglMatrixStackUnit(void);
void x3_xglMatrixStackTrans(const Vector4 *vector);
void x3_xglMatrixStackRotY(f32 rotationY);
void x3_xglMatrixStackMulVector(Vector4 *result, Vector4 *vector);
void x3_mapPointStepOut(Vector4 *direction, Vector4 *position, f32 distanceSq, f32 targetDistance);

/* Sets the four components of vector. */
static __inline__ void SetMapVec4(Vector4 *vector, f32 x, f32 y, f32 z, f32 w) {
    vector->x = x;
    vector->y = y;
    vector->z = z;
    vector->w = w;
}

/* out = first + second on x, y and z, with the w of first (the original's vector add left w alone). */
static __inline__ void AddToOut(Vector4 *out, const Vector4 *first, const Vector4 *second) {
    Vector4 sum;

    sum.x = first->x + second->x;
    sum.y = first->y + second->y;
    sum.z = first->z + second->z;
    sum.w = first->w;
    *out = sum;
}

/* Keeps an actor (its position and the radius of its body) inside the platform box of elevator elevatorIndex: for each
 * edge whose mask bit is clear (every edge while the elevator moves), an edge nearer than the radius adds a
 * displacement; outVec = displacement + addend. The box is the body of the elevator's actor turned by its yaw. */
void x3_elevatorBoxPush(s32 elevatorIndex, Vector4 *outVec, Vector4 *addend, XenoActor *pose) {
    XenoActor *flagSlot;
    s16 edgeMask;
    s32 checkAllEdges;
    f32 radiusSq;
    f32 edgeDistSq;
    DoublewordAlignedVector4 nearestOffset;
    Vector4 cornerA;
    Vector4 cornerB;
    Vector4 cornerC;
    Vector4 cornerD;
    Vector4 displacement;
    f32 zeroValue = 0.0f;

    flagSlot = gElevatorRows.models[elevatorIndex];
    edgeMask = (s16)gElevatorRows.edgeMask[elevatorIndex];
    radiusSq = pose->radius * pose->radius;
    checkAllEdges = x3_elevatorTestMoving(elevatorIndex);
    displacement.z = zeroValue;
    displacement.x = zeroValue;
    /* B50: the original left the y and w of the displacement unset and added its y to the result. The port
     * starts them at zero and at the w of the addend. */
    displacement.y = zeroValue;
    displacement.w = addend->w;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackTrans(&flagSlot->position);
    x3_xglMatrixStackRotY(flagSlot->rotation.y);
    nearestOffset = flagSlot->extents;
    nearestOffset.x *= 0.5f;
    nearestOffset.z *= 0.5f;
    cornerA.x = nearestOffset.x;
    cornerA.y = zeroValue;
    cornerA.z = nearestOffset.z;
    cornerA.w = 1.0f;
    x3_xglMatrixStackMulVector(&cornerA, &cornerA);
    SetMapVec4(&cornerB, -nearestOffset.x, zeroValue, nearestOffset.z, 1.0f);
    x3_xglMatrixStackMulVector(&cornerB, &cornerB);
    SetMapVec4(&cornerC, nearestOffset.x, zeroValue, -nearestOffset.z, 1.0f);
    x3_xglMatrixStackMulVector(&cornerC, &cornerC);
    SetMapVec4(&cornerD, -nearestOffset.x, zeroValue, -nearestOffset.z, 1.0f);
    x3_xglMatrixStackMulVector(&cornerD, &cornerD);
    if ((edgeMask & 1) == 0 || checkAllEdges != 0) {
        edgeDistSq = x3_mapSegmentDistanceSq(&cornerA, &cornerB, &pose->position, &nearestOffset);
        if (edgeDistSq < radiusSq) {
            x3_mapPointStepOut(&nearestOffset, &displacement, edgeDistSq, pose->radius);
        }
    }
    if ((edgeMask & 2) == 0 || checkAllEdges != 0) {
        edgeDistSq = x3_mapSegmentDistanceSq(&cornerB, &cornerD, &pose->position, &nearestOffset);
        if (edgeDistSq < radiusSq) {
            x3_mapPointStepOut(&nearestOffset, &displacement, edgeDistSq, pose->radius);
        }
    }
    if ((edgeMask & 4) == 0 || checkAllEdges != 0) {
        edgeDistSq = x3_mapSegmentDistanceSq(&cornerC, &cornerD, &pose->position, &nearestOffset);
        if (edgeDistSq < radiusSq) {
            x3_mapPointStepOut(&nearestOffset, &displacement, edgeDistSq, pose->radius);
        }
    }
    if ((edgeMask & 8) == 0 || checkAllEdges != 0) {
        edgeDistSq = x3_mapSegmentDistanceSq(&cornerA, &cornerC, &pose->position, &nearestOffset);
        if (edgeDistSq < radiusSq) {
            x3_mapPointStepOut(&nearestOffset, &displacement, edgeDistSq, pose->radius);
        }
    }
    AddToOut(outVec, &displacement, addend);
}
