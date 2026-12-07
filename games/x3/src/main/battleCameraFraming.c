#include "common.h"

#include "shared.h"
#include "vu0_macro.h"

/* One value of the scratchpad block at 0x70000000 (the effect work area). */
#define SEF_SCRATCHPAD(type, offset) (*(type *)(0x70000000 + (offset)))
typedef float f32;

typedef struct TiRingSource {
    unsigned char unk_00[0x04];
    f32 minY;
    unsigned char unk_08[0x08];
    Vector4 ringCentre;
    f32 radius;
    unsigned char unk_24[0x0c];
    Vector4 vec30;
    DoublewordAlignedVector4 vec40;
    short ringSlotCount;
    short ringSlotIndex;
    short ringStage;
    short ringMode;
} TiRingSource;

void x3_cameraOrbitPosition(Vector4 *destination, TiRingSource *source, Vector4 *offset);
void x3_vector3fLerp(Vector4 *destination, Vector4 *a, Vector4 *b, f32 t);

typedef int s32;

f32 x3_progressCurveQ15A(s32 value);
void x3_cameraSourcesCopyFromObject(TiRingSource *source);

void x3_battleCameraFramingDraw(TiRingSource *ringSource, s32 drawMode);
void x3_battleCameraFramingMeanCentre(Vector4 *meanCentre, void *ringSourceRef);

/* Per-frame update of a ring source. On the first frame (ringStage 0) it
 * sets ringCentre from the ring mean (battleCameraFramingMeanCentre), draws the ring and keeps
 * the source above the floor 0.4f on the camera orbit. Every frame it
 * advances ringSlotIndex, blends the header with vec30 by the slot fraction
 * and copies the result to vec40. The first quadword is saved and restored
 * around cameraSourcesCopyFromObject. */
void x3_battleCameraFramingUpdate(TiRingSource *ringSource) {
    u64 savedFirstQuad[2];
    f32 weight;

    if (ringSource->ringStage == 0) {
        if (ringSource->ringMode == 0) {
            x3_battleCameraFramingMeanCentre(&ringSource->ringCentre, ringSource);
            x3_battleCameraFramingDraw(ringSource, 0);
            x3_battleCameraFramingMeanCentre(&ringSource->ringCentre, ringSource);
            x3_battleCameraFramingDraw(ringSource, 1);
        }
        ringSource->ringCentre.w = 5.0f;
        x3_cameraOrbitPosition(&ringSource->vec30, ringSource, &ringSource->ringCentre);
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
    weight = x3_progressCurveQ15A((s32)((f32)ringSource->ringSlotIndex / (f32)ringSource->ringSlotCount * 32768.0f));
    savedFirstQuad[0] = ((u64 *)ringSource)[0];
    savedFirstQuad[1] = ((u64 *)ringSource)[1];
    x3_vector3fLerp((Vector4 *)ringSource, &ringSource->vec30, (Vector4 *)ringSource, weight);
    if (ringSource->ringStage == 0) {
        ringSource->ringStage = 1;
    } else {
        x3_vector3fLerp((Vector4 *)ringSource, (Vector4 *)&ringSource->vec40, (Vector4 *)ringSource, 0.25f);
    }
    ((u64 *)&ringSource->vec40)[0] = ((u64 *)ringSource)[0];
    ((u64 *)&ringSource->vec40)[1] = ((u64 *)ringSource)[1];
    x3_cameraSourcesCopyFromObject(ringSource);
    ((u64 *)ringSource)[0] = savedFirstQuad[0];
    ((u64 *)ringSource)[1] = savedFirstQuad[1];
}

void x3_battleCameraRingEmitOffsetA(Vector4 *vertices, s32 *emittedVertexCount, s32 actorSlot);
void x3_cameraViewFitSetMargins(f32 scaleX, f32 scaleY);
void x3_cameraViewFitMoveBack(void *source, void *offset, void *vertices, f32 radius, s32 emittedVertexCount, s32 mode);

/* Draws a ring source: emits its eight ring vertices into the scratchpad,
 * draws them at the source offset with radius, and keeps minY at 0.4 or more. */
void x3_battleCameraFramingDraw(TiRingSource *ringSource, s32 drawMode) {
    s32 emittedVertexCount;
    s32 ringSlot;

    emittedVertexCount = 0;
    for (ringSlot = 0; ringSlot < 8; ringSlot++) {
        x3_battleCameraRingEmitOffsetA(&SEF_SCRATCHPAD(Vector4, 0x0), &emittedVertexCount, ringSlot);
    }
    x3_cameraViewFitSetMargins(0.85f, 0.625f);
    x3_cameraViewFitMoveBack(ringSource, &ringSource->ringCentre, &SEF_SCRATCHPAD(Vector4, 0x0), ringSource->radius,
                          emittedVertexCount, drawMode);
    if (ringSource->minY < 0.4f) {
        ringSource->minY = 0.4f;
    }
}

void x3_cameraAngleBoxGrow(Vector4 *accum, Vector4 *sum, Vector4 *vertex, void *src);
void x3_xglVectorScale(Vector4 *destination, Vector4 *source, f32 scale);

/* Writes into dest the mean of the eight ring vertices of the scratchpad:
 * cameraAngleBoxGrow folds each vertex into accum and sum (with src), then
 * dest = (accum + sum) * 0.5. */
void x3_battleCameraFramingMeanCentre(Vector4 *meanCentre, void *ringSourceRef) {
    Vector4 accum;
    Vector4 vertexSum;
    s32 emittedVertexCount;
    s32 ringSlot;
    Vector4 *vertex;

    memset(&accum, 0, 16);
    memset(&vertexSum, 0, 16);
    emittedVertexCount = 0;
    for (ringSlot = 0; ringSlot < 8; ringSlot++) {
        x3_battleCameraRingEmitOffsetA(&SEF_SCRATCHPAD(Vector4, 0x0), &emittedVertexCount, ringSlot);
    }
    ringSlot = 0;
    if (emittedVertexCount > 0) {
        vertex = &SEF_SCRATCHPAD(Vector4, 0x0);
        do {
            x3_cameraAngleBoxGrow(&accum, &vertexSum, vertex, ringSourceRef);
            vertex++;
            ringSlot++;
        } while (ringSlot < emittedVertexCount);
    }
    Vu0AddVector(meanCentre, &accum, &vertexSum);
    x3_xglVectorScale(meanCentre, meanCentre, 0.5f);
}

f32 x3_actorSlotGetRadius();
s32 x3_actorSlotGetVector();
void x3_battleCameraRingEmitCircle(Vector4 *vertices, s32 *counter, void *offset, f32 radius);

/* Same as battleCameraRingEmitOffsetA with the first offset vector of kind 2 instead of kind 1. */
void x3_battleCameraRingEmitOffsetB(Vector4 *vertices, s32 *emittedVertexCount, s32 actorSlot) {
    s32 offsetVector[4];
    f32 radius;

    radius = x3_actorSlotGetRadius(actorSlot);
    if (x3_actorSlotGetVector(&offsetVector[0], actorSlot, 2) != 0) {
        x3_battleCameraRingEmitCircle(vertices, emittedVertexCount, &offsetVector[0], radius);
        if (x3_actorSlotGetVector(&offsetVector[0], actorSlot, 0) != 0) {
            x3_battleCameraRingEmitCircle(vertices, emittedVertexCount, &offsetVector[0], radius);
        }
    }
}

void x3_xglMatrixStackMulVector();
void x3_xglMatrixStackRotY(f32);
void x3_xglMatrixStackUnit();

/* Emits eight vertices on a circle of the given radius, each rotated 45 degrees further, and adds offsetVector to every
 * one with VU0. */
void x3_battleCameraRingEmitCircle(Vector4 *vertices, s32 *emittedVertexCount, void *offsetVector, f32 radius) {
    f32 ringPoint[4];
    s32 nextVertexCount;
    s32 angleStep;
    Vector4 *emittedVertex;

    angleStep = 0;
    memset(&ringPoint[0], 0, 0x10);
    ringPoint[2] = radius;
    do {
        x3_xglMatrixStackUnit();
        x3_xglMatrixStackRotY(angleStep * 45.0f * 0.0174532793f);
        x3_xglMatrixStackMulVector(&vertices[*emittedVertexCount], &ringPoint[0]);
        /* kept: the element address is built as an integer; pointer arithmetic puts the base first and changes the
         * order. */
        emittedVertex = (Vector4 *)((*emittedVertexCount << 4) + (s32)vertices);
        __asm__ __volatile__("lqc2 vf20, 0(%0)" : : "r"(emittedVertex) : "memory");
        __asm__ __volatile__("lqc2 vf21, 0(%0)" : : "r"(offsetVector) : "memory");
        __asm__ __volatile__("vadd.xyzw vf20, vf20, vf21" : : : "memory");
        __asm__ __volatile__("sqc2 vf20, 0(%0)" : : "r"(emittedVertex) : "memory");
        angleStep += 1;
        nextVertexCount = *emittedVertexCount + 1;
        *emittedVertexCount = nextVertexCount;
    } while (angleStep < 8);
}

/* Emits the ring vertices of the actor slot's offset vector of kind 1, then of kind 0 when that one is present. */
void x3_battleCameraRingEmitOffsetA(Vector4 *vertices, s32 *emittedVertexCount, s32 actorSlot) {
    s32 offsetVector[4];
    f32 radius;

    radius = x3_actorSlotGetRadius(actorSlot);
    if (x3_actorSlotGetVector(&offsetVector[0], actorSlot, 1) != 0) {
        x3_battleCameraRingEmitCircle(vertices, emittedVertexCount, &offsetVector[0], radius);
        if (x3_actorSlotGetVector(&offsetVector[0], actorSlot, 0) != 0) {
            x3_battleCameraRingEmitCircle(vertices, emittedVertexCount, &offsetVector[0], radius);
        }
    }
}
