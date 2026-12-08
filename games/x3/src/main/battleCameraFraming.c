#include "common.h"

#include "main/cameraShared.h"
#include "main/sefGeometry.h"
#include "shared.h"
#include "vu0_macro.h"
#include "x3_memory.h"

/* The ring vertices of the battle camera: a list at the start of the scratchpad, as in the original. */
#define BATTLE_CAMERA_RING ((Vector4 *)x3_memScratchpadAt(0))

/* The record of the closing view (phase 4 of the battle camera), which the battle code keeps in its 0xA0-byte record.
 * It holds no pointers. The first 0x30 bytes are the camera source block that cameraSourcesCopyFromObject reads: the
 * position, the angles (ringCentre, its w the distance) and the field of view (radius). */
typedef struct TiRingSource {
    Vector4 position;   /* +0x00: y is the floor limit */
    Vector4 ringCentre; /* +0x10 */
    f32 radius;         /* +0x20 */
    unsigned char unk_24[0x0c];
    Vector4 vec30;
    Vector4 vec40;
    short ringSlotCount;
    short ringSlotIndex;
    short ringStage;
    short ringMode;
} TiRingSource;

_Static_assert(offsetof(TiRingSource, ringCentre) == offsetof(CameraSourceBlock, second), "source block angles");
_Static_assert(offsetof(TiRingSource, radius) == offsetof(CameraSourceBlock, scalar), "source block scalar");

void x3_vector3fLerp(Vector4 *destination, const Vector4 *a, const Vector4 *b, f32 t);
f32 x3_progressCurveQ15A(s32 value);
void x3_battleCameraFramingDraw(TiRingSource *ringSource, s32 drawMode);
void x3_battleCameraFramingMeanCentre(Vector4 *meanCentre, const Vector4 *ringSourcePosition);
void x3_battleCameraRingEmitOffsetA(Vector4 *vertices, s32 *emittedVertexCount, s32 actorSlot);
void x3_cameraViewFitSetMargins(f32 scaleX, f32 scaleY);
void x3_cameraViewFitMoveBack(Vector4 *position, const Vector4 *angles, const Vector4 *points, s32 pointCount,
                              s32 firstPass, f32 scale);
void x3_cameraAngleBoxGrow(Vector4 *boxMin, Vector4 *boxMax, const Vector4 *fromVector, const Vector4 *toVector);
void x3_xglVectorScale(Vector4 *destination, const Vector4 *source, f32 scale);
f32 x3_actorSlotGetRadius(s32 actorSlotIndex);
s32 x3_actorSlotGetVector(Vector4 *vectorOut, s32 actorSlotIndex, s32 k);
void x3_battleCameraRingEmitCircle(Vector4 *vertices, s32 *counter, const Vector4 *offset, f32 radius);
void x3_xglMatrixStackMulVector(Vector4 *transformedVector, const Vector4 *vector);
void x3_xglMatrixStackRotY(f32 angle);
void x3_xglMatrixStackUnit(void);

/* Per-frame update of a ring source. On the first frame (ringStage 0) it
 * sets ringCentre from the ring mean (battleCameraFramingMeanCentre), draws the ring and keeps
 * the source above the floor 0.4f on the camera orbit. Every frame it
 * advances ringSlotIndex, blends the header with vec30 by the slot fraction
 * and copies the result to vec40. The first quadword is saved and restored
 * around cameraSourcesCopyFromObject. */
void x3_battleCameraFramingUpdate(TiRingSource *ringSource) {
    Vector4 savedFirstQuad;
    f32 weight;

    if (ringSource->ringStage == 0) {
        if (ringSource->ringMode == 0) {
            x3_battleCameraFramingMeanCentre(&ringSource->ringCentre, &ringSource->position);
            x3_battleCameraFramingDraw(ringSource, 0);
            x3_battleCameraFramingMeanCentre(&ringSource->ringCentre, &ringSource->position);
            x3_battleCameraFramingDraw(ringSource, 1);
        }
        ringSource->ringCentre.w = 5.0f;
        x3_cameraOrbitPosition(&ringSource->vec30, &ringSource->position, &ringSource->ringCentre);
        if (ringSource->vec30.y < 0.4f) {
            ringSource->vec30.y = 0.4f;
        }
    }
    if (ringSource->ringMode == 0) {
        x3_battleCameraFramingDraw(ringSource, 0);
    }
    if (ringSource->ringSlotIndex < ringSource->ringSlotCount) {
        ringSource->ringSlotIndex = ringSource->ringSlotIndex + 1;
    }
    weight = x3_progressCurveQ15A(
        (s32)(zgs_console_div((f32)ringSource->ringSlotIndex, (f32)ringSource->ringSlotCount) * 32768.0f));
    savedFirstQuad = ringSource->position;
    x3_vector3fLerp(&ringSource->position, &ringSource->vec30, &ringSource->position, weight);
    if (ringSource->ringStage == 0) {
        ringSource->ringStage = 1;
    } else {
        x3_vector3fLerp(&ringSource->position, &ringSource->vec40, &ringSource->position, 0.25f);
    }
    ringSource->vec40 = ringSource->position;
    x3_cameraSourcesCopyFromObject((const CameraSourceBlock *)ringSource);
    ringSource->position = savedFirstQuad;
}

/* Draws a ring source: emits its eight ring vertices into the scratchpad,
 * draws them at the source offset with radius, and keeps minY at 0.4 or more. */
void x3_battleCameraFramingDraw(TiRingSource *ringSource, s32 drawMode) {
    s32 emittedVertexCount;
    s32 ringSlot;

    emittedVertexCount = 0;
    for (ringSlot = 0; ringSlot < 8; ringSlot++) {
        x3_battleCameraRingEmitOffsetA(BATTLE_CAMERA_RING, &emittedVertexCount, ringSlot);
    }
    x3_cameraViewFitSetMargins(0.85f, 0.625f);
    x3_cameraViewFitMoveBack(&ringSource->position, &ringSource->ringCentre, BATTLE_CAMERA_RING, emittedVertexCount,
                             drawMode, ringSource->radius);
    if (ringSource->position.y < 0.4f) {
        ringSource->position.y = 0.4f;
    }
}

/* Writes into meanCentre the mean of the eight ring vertices of the scratchpad:
 * cameraAngleBoxGrow folds each vertex into accum and sum (with the source position), then
 * dest = (accum + sum) * 0.5. */
void x3_battleCameraFramingMeanCentre(Vector4 *meanCentre, const Vector4 *ringSourcePosition) {
    Vector4 accum;
    Vector4 vertexSum;
    s32 emittedVertexCount;
    s32 ringSlot;
    Vector4 *vertex;

    memset(&accum, 0, 16);
    memset(&vertexSum, 0, 16);
    emittedVertexCount = 0;
    for (ringSlot = 0; ringSlot < 8; ringSlot++) {
        x3_battleCameraRingEmitOffsetA(BATTLE_CAMERA_RING, &emittedVertexCount, ringSlot);
    }
    ringSlot = 0;
    if (emittedVertexCount > 0) {
        vertex = BATTLE_CAMERA_RING;
        do {
            x3_cameraAngleBoxGrow(&accum, &vertexSum, vertex, ringSourcePosition);
            vertex++;
            ringSlot++;
        } while (ringSlot < emittedVertexCount);
    }
    Vu0AddVector(meanCentre, &accum, &vertexSum);
    x3_xglVectorScale(meanCentre, meanCentre, 0.5f);
}

/* Same as battleCameraRingEmitOffsetA with the first offset vector of kind 2 instead of kind 1. */
void x3_battleCameraRingEmitOffsetB(Vector4 *vertices, s32 *emittedVertexCount, s32 actorSlot) {
    Vector4 offsetVector;
    f32 radius;

    radius = x3_actorSlotGetRadius(actorSlot);
    if (x3_actorSlotGetVector(&offsetVector, actorSlot, 2) != 0) {
        x3_battleCameraRingEmitCircle(vertices, emittedVertexCount, &offsetVector, radius);
        if (x3_actorSlotGetVector(&offsetVector, actorSlot, 0) != 0) {
            x3_battleCameraRingEmitCircle(vertices, emittedVertexCount, &offsetVector, radius);
        }
    }
}

/* Emits eight vertices on a circle of the given radius, each rotated 45 degrees further, and adds offsetVector to every
 * one. */
void x3_battleCameraRingEmitCircle(Vector4 *vertices, s32 *emittedVertexCount, const Vector4 *offsetVector,
                                   f32 radius) {
    Vector4 ringPoint;
    s32 angleStep;
    Vector4 *emittedVertex;

    angleStep = 0;
    memset(&ringPoint, 0, sizeof(ringPoint));
    ringPoint.z = radius;
    do {
        x3_xglMatrixStackUnit();
        x3_xglMatrixStackRotY(angleStep * 45.0f * 0.0174532793f);
        x3_xglMatrixStackMulVector(&vertices[*emittedVertexCount], &ringPoint);
        emittedVertex = &vertices[*emittedVertexCount];
        Vu0AddVector(emittedVertex, emittedVertex, offsetVector);
        angleStep += 1;
        *emittedVertexCount = *emittedVertexCount + 1;
    } while (angleStep < 8);
}

/* Emits the ring vertices of the actor slot's offset vector of kind 1, then of kind 0 when that one is present. */
void x3_battleCameraRingEmitOffsetA(Vector4 *vertices, s32 *emittedVertexCount, s32 actorSlot) {
    Vector4 offsetVector;
    f32 radius;

    radius = x3_actorSlotGetRadius(actorSlot);
    if (x3_actorSlotGetVector(&offsetVector, actorSlot, 1) != 0) {
        x3_battleCameraRingEmitCircle(vertices, emittedVertexCount, &offsetVector, radius);
        if (x3_actorSlotGetVector(&offsetVector, actorSlot, 0) != 0) {
            x3_battleCameraRingEmitCircle(vertices, emittedVertexCount, &offsetVector, radius);
        }
    }
}
