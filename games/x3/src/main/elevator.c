#include "common.h"
#include "shared.h"
#include "vu0_macro.h"

typedef unsigned char u8;

typedef int s32;

/* The elevator table (gElevatorTableBytes): one flag byte per elevator, then two word arrays of eight entries (the
 * model of the map object and the elevator id). */
/* kept apart: modelWords and elevatorIdWords are words, where ElevatorRows.models (below) holds pointers at the same
 * offsets. */
typedef struct ElevatorTable {
    u8 flagBytes[0x30];     /* +0x00, bit 0 and bit 1 are set or cleared by the functions below */
    s32 modelWords[8];      /* +0x30, cleared by elevatorTableReset */
    s32 elevatorIdWords[8]; /* +0x50, set to -1 by elevatorTableReset */
} ElevatorTable;

extern unsigned char x3_gElevatorTableBytes[48];

#define gElevatorTable (*(ElevatorTable *)x3_gElevatorTableBytes)

/* Clears the eight elevator records: flag bytes to 0, model pointers to 0 and elevator ids to -1. */
void x3_elevatorTableReset(void) {
    s32 elevatorIndex;
    elevatorIndex = 0;
    do {
        gElevatorTable.flagBytes[elevatorIndex] = 0;
        gElevatorTable.modelWords[elevatorIndex] = 0;
        gElevatorTable.elevatorIdWords[elevatorIndex] = -1;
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

typedef struct OutVec3 {
    union {
        f32 f;
        u32 w;
    } x;
    union {
        f32 f;
        u32 w;
    } y;
    union {
        f32 f;
        u32 w;
    } z;
} OutVec3;

typedef struct ElevatorModel {
    u8 unmodeled_00[0x10];
    DoublewordAlignedVector4 size;
    union {
        f32 f;
        u32 w;
    } x;
    union {
        f32 f;
        u32 w;
    } y;
    union {
        f32 f;
        u32 w;
    } z;
    u8 unmodeled_2C[0x28];
    f32 rotationY;
} ElevatorModel;

typedef struct ElevatorRows {
    u8 flagBytes[0x10];
    OutVec3 *outs[8];
    ElevatorModel *models[16];
    f32 targetX[8];
    f32 targetY[8];
    f32 targetZ[8];
    f32 stepX[8];
    f32 stepY[8];
    f32 stepZ[8];
    unsigned short edgeMask[8];
    unsigned short frameCount[8];
    unsigned short frameCounter[8];
} ElevatorRows;

#define gElevatorRows (*(ElevatorRows *)x3_gElevatorTableBytes)

/* kept apart: the bind step stores a word address at +0x10, where ElevatorRows.outs is a pointer array; the field types
 * decide the emitted order. */
typedef struct ElevatorBind {
    u8 unmodeled_00[0x10];
    s32 quadAddress[8];
} ElevatorBind;

#define gElevatorBind (*(ElevatorBind *)x3_gElevatorTableBytes)

typedef struct ElevatorMoveRequest {
    s32 hasX;
    s32 x;
    s32 hasY;
    s32 y;
    s32 hasZ;
    s32 z;
    unsigned short count;
} ElevatorMoveRequest;

float x3_gElevatorTargetsX[48];

/* Native elvMove: starts the move of elevator elevatorIndex. The target x/y/z comes from the request (hundredths) or
 * stays at the present position; the step per frame is (target - position) / frames. With 0 frames the model and the
 * output vector jump to the target at once. */
void x3_elevatorStartMove(s32 elevatorIndex, ElevatorMoveRequest *initEntry) {
    f32 stepScale;

    if (initEntry->hasX != 0) {
        x3_gElevatorTargetsX[elevatorIndex] = (f32)initEntry->x * 0.01f;
    } else {
        gElevatorRows.targetX[elevatorIndex] = gElevatorRows.models[elevatorIndex]->x.f;
    }
    if (initEntry->hasY != 0) {
        gElevatorRows.targetY[elevatorIndex] = (f32)initEntry->y * 0.01f;
    } else {
        gElevatorRows.targetY[elevatorIndex] = gElevatorRows.models[elevatorIndex]->y.f;
    }
    if (initEntry->hasZ != 0) {
        gElevatorRows.targetZ[elevatorIndex] = (f32)initEntry->z * 0.01f;
    } else {
        gElevatorRows.targetZ[elevatorIndex] = gElevatorRows.models[elevatorIndex]->z.f;
    }
    gElevatorRows.frameCount[elevatorIndex] = initEntry->count;
    gElevatorRows.frameCounter[elevatorIndex] = 0;
    if (gElevatorRows.frameCount[elevatorIndex] == 0) {
        gElevatorRows.models[elevatorIndex]->x.f = gElevatorRows.targetX[elevatorIndex];
        gElevatorRows.models[elevatorIndex]->y.f = gElevatorRows.targetY[elevatorIndex];
        gElevatorRows.models[elevatorIndex]->z.f = gElevatorRows.targetZ[elevatorIndex];
        gElevatorRows.outs[elevatorIndex]->x.f = gElevatorRows.models[elevatorIndex]->x.f;
        gElevatorRows.outs[elevatorIndex]->y.f = gElevatorRows.models[elevatorIndex]->y.f;
        gElevatorRows.outs[elevatorIndex]->z.f = gElevatorRows.models[elevatorIndex]->z.f;
        gElevatorRows.stepX[elevatorIndex] = 0.0f;
        gElevatorRows.stepY[elevatorIndex] = 0.0f;
        gElevatorRows.stepZ[elevatorIndex] = 0.0f;
        return;
    } else {
        stepScale = 1.0f / (f32)gElevatorRows.frameCount[elevatorIndex];
        gElevatorRows.stepX[elevatorIndex] =
            (gElevatorRows.targetX[elevatorIndex] - gElevatorRows.models[elevatorIndex]->x.f) * stepScale;
        gElevatorRows.stepY[elevatorIndex] =
            (gElevatorRows.targetY[elevatorIndex] - gElevatorRows.models[elevatorIndex]->y.f) * stepScale;
        gElevatorRows.stepZ[elevatorIndex] =
            (gElevatorRows.targetZ[elevatorIndex] - gElevatorRows.models[elevatorIndex]->z.f) * stepScale;
        gElevatorRows.flagBytes[elevatorIndex] |= 4;
    }
}

typedef struct ElevatorBoxBits {
    s32 firstBit;
    s32 secondBit;
} ElevatorBoxBits;

short x3_gElevatorEdgeMask[24];

/* Native elvSetBox: sets the box edges of elevator elevatorIndex: firstBit selects the edge mask in gElevatorEdgeMask,
 * secondBit sets a bit in the high nibble of the edge mask. A zero firstBit clears the box and returns. */
void x3_elevatorSetBox(s32 elevatorIndex, ElevatorBoxBits *flagBits) {
    ElevatorRows *rows;

    if (flagBits->firstBit != 0) {
        x3_gElevatorEdgeMask[elevatorIndex] = 1 << (flagBits->firstBit - 1);
        rows = &gElevatorRows;
    } else {
        rows = &gElevatorRows;
        rows->edgeMask[elevatorIndex] = 0;
        gElevatorTable.flagBytes[elevatorIndex] &= 0xF7;
        return;
    }
    if (flagBits->secondBit != 0) {
        /* kept: a second pointer for the store of the second bit; one shared pointer changes the emitted order. */
        ElevatorRows *secondRows = &gElevatorRows;

        secondRows->edgeMask[elevatorIndex] |= 1 << (flagBits->secondBit + 3);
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

void *x3_gElevatorModelPtrs[16];

typedef union MapFloat {
    float f;
    s32 i;
} MapFloat;

/* Copies the x, y and z of the model of elevator elevatorIndex into outFloatWords[0..2] as words; zero when it has no
 * model. */
void x3_elevatorModelPositionWords(s32 elevatorIndex, MapFloat *outFloatWords) {
    /* kept: a typed local for the slot (no cast) changes the emitted order; the models are void *. */
    void **entrySlot = &x3_gElevatorModelPtrs[elevatorIndex];

    if (*entrySlot == 0) {
        outFloatWords[0].i = 0;
        outFloatWords[1].i = 0;
        outFloatWords[2].i = 0;
        return;
    }
    outFloatWords[0].f = ((ElevatorModel *)*entrySlot)->x.f;
    outFloatWords[1].f = ((ElevatorModel *)*entrySlot)->y.f;
    outFloatWords[2].f = ((ElevatorModel *)*entrySlot)->z.f;
}

/* Copies the step per frame (x, y, z) of elevator elevatorIndex into outFloatWords[0..2]; zero when it has no model. */
void x3_elevatorStepWords(s32 elevatorIndex, MapFloat *outFloatWords) {
    if (gElevatorRows.models[elevatorIndex] == 0) {
        outFloatWords[0].i = 0;
        outFloatWords[1].i = 0;
        outFloatWords[2].i = 0;
        return;
    }
    outFloatWords[0].f = gElevatorRows.stepX[elevatorIndex];
    outFloatWords[1].f = gElevatorRows.stepY[elevatorIndex];
    outFloatWords[2].f = gElevatorRows.stepZ[elevatorIndex];
}

/* One frame of elevator elevatorIndex (only while it moves): when the frame counter reaches the frame count the model
 * snaps to the target and the step is cleared; otherwise the step is added; then the position goes to the output vector
 * and the counter advances. */
static inline void elevatorUpdateOne(s32 elevatorIndex) {
    if (x3_elevatorTestMoving(elevatorIndex) == 0) {
        return;
    }
    if (gElevatorRows.frameCounter[elevatorIndex] >= gElevatorRows.frameCount[elevatorIndex]) {
        gElevatorTable.flagBytes[elevatorIndex] &= 0xFB;
        gElevatorRows.models[elevatorIndex]->x.f = gElevatorRows.targetX[elevatorIndex];
        gElevatorRows.models[elevatorIndex]->y.f = gElevatorRows.targetY[elevatorIndex];
        gElevatorRows.models[elevatorIndex]->z.f = gElevatorRows.targetZ[elevatorIndex];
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
        gElevatorRows.models[elevatorIndex]->x.f += gElevatorRows.stepX[elevatorIndex];
        gElevatorRows.models[elevatorIndex]->y.f += gElevatorRows.stepY[elevatorIndex];
        gElevatorRows.models[elevatorIndex]->z.f += gElevatorRows.stepZ[elevatorIndex];
    }
    gElevatorRows.frameCounter[elevatorIndex] += 1;
    gElevatorRows.outs[elevatorIndex]->x.f = gElevatorRows.models[elevatorIndex]->x.f;
    gElevatorRows.outs[elevatorIndex]->y.f = gElevatorRows.models[elevatorIndex]->y.f;
    gElevatorRows.outs[elevatorIndex]->z.f = gElevatorRows.models[elevatorIndex]->z.f;
}

/* Steps the eight elevators once per field frame. */
void x3_elevatorStepAll(void) {
    s32 elevatorIndex;

    for (elevatorIndex = 0; elevatorIndex < 8; elevatorIndex += 1) {
        elevatorUpdateOne(elevatorIndex);
    }
}

/* The same body as elevatorUpdateOne, as a separate non-inline function. */
void x3_elevatorStep(s32 elevatorIndex) {
    if (x3_elevatorTestMoving(elevatorIndex) == 0) {
        return;
    }
    if (gElevatorRows.frameCounter[elevatorIndex] >= gElevatorRows.frameCount[elevatorIndex]) {
        gElevatorTable.flagBytes[elevatorIndex] &= 0xFB;
        gElevatorRows.models[elevatorIndex]->x.f = gElevatorRows.targetX[elevatorIndex];
        gElevatorRows.models[elevatorIndex]->y.f = gElevatorRows.targetY[elevatorIndex];
        gElevatorRows.models[elevatorIndex]->z.f = gElevatorRows.targetZ[elevatorIndex];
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
        gElevatorRows.models[elevatorIndex]->x.f += gElevatorRows.stepX[elevatorIndex];
        gElevatorRows.models[elevatorIndex]->y.f += gElevatorRows.stepY[elevatorIndex];
        gElevatorRows.models[elevatorIndex]->z.f += gElevatorRows.stepZ[elevatorIndex];
    }
    gElevatorRows.frameCounter[elevatorIndex] += 1;
    gElevatorRows.outs[elevatorIndex]->x.f = gElevatorRows.models[elevatorIndex]->x.f;
    gElevatorRows.outs[elevatorIndex]->y.f = gElevatorRows.models[elevatorIndex]->y.f;
    gElevatorRows.outs[elevatorIndex]->z.f = gElevatorRows.models[elevatorIndex]->z.f;
}

typedef struct ElevatorQuad {
    s32 word[4];
} ElevatorQuad;

typedef struct ElevatorSource {
    u8 unmodeled_00[0x30];
    ElevatorQuad quad;
} ElevatorSource;

typedef struct ElevatorOwner {
    u8 unmodeled_00[36];
    ElevatorModel *entry;
    u8 unmodeled_28[344 - 40];
    ElevatorSource *source;
} ElevatorOwner;

typedef struct ElevatorModelQuad {
    u8 unmodeled_00[0x20];
    ElevatorQuad quad;
} ElevatorModelQuad;

void x3_mapMovingFloorSetOrigin(s32 elevatorIndex, void *source);

/* Binds elevator elevatorIndex (variant 1..8) to a map object: copies the source quad into the model position, stores
 * the model, the id (slotValue) and the output vector, tells the moving floor mesh with that keep id where it stands,
 * then sets the target to the present position and clears the step. */
void x3_elevatorBind(s32 slotValue, s32 elevatorIndex, ElevatorOwner *owner) {
    ElevatorSource *ownerSource = owner->source;
    ElevatorModel *slotEntry;
    s32 slotIndex = elevatorIndex - 1;
    /* kept: the 16-byte source quad is copied to +0x20 of the entry as one block, not through its x, y, z fields. */
    ((ElevatorModelQuad *)owner->entry)->quad = ownerSource->quad;
    gElevatorRows.models[slotIndex] = owner->entry;
    gElevatorTable.elevatorIdWords[slotIndex] = slotValue;
    gElevatorBind.quadAddress[slotIndex] = (s32)&ownerSource->quad;
    x3_mapMovingFloorSetOrigin(elevatorIndex, &ownerSource->quad);
    slotEntry = gElevatorRows.models[slotIndex];
    gElevatorRows.stepX[slotIndex] = 0.0f;
    gElevatorRows.stepY[slotIndex] = 0.0f;
    gElevatorRows.stepZ[slotIndex] = 0.0f;
    gElevatorRows.targetX[slotIndex] = slotEntry->x.f;
    gElevatorRows.targetY[slotIndex] = slotEntry->y.f;
    gElevatorRows.targetZ[slotIndex] = slotEntry->z.f;
}

/* Returns the first elevator whose id equals wantedValue, or -1. */
s32 x3_elevatorFindById(s32 wantedValue) {
    s32 matchIndex;
    for (matchIndex = 0; matchIndex < 8; matchIndex++) {
        if (gElevatorTable.elevatorIdWords[matchIndex] == wantedValue) {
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
    float segmentT = numerator / denominator;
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

    distance = __builtin_sqrtf(distance);
    inverse = 1.0f / distance;
    direction->x = direction->x * inverse;
    direction->z = direction->z * inverse;
    distance = targetDistance - distance + 0.0001f;
    position->x += direction->x * distance;
    position->z += direction->z * distance;
}

typedef struct MapPose {
    u8 unmodeled_00[0x10];
    f32 radius;
    u8 unmodeled_14[0xC];
    Vector4 center;
} MapPose;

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

/* out = first + second on x, y, z, w, one VU0 add (vf1 + vf2) stored through out. */
static __inline__ void AddToOut(Vector4 *out, Vector4 *first, Vector4 *second) {
    __asm__ __volatile__("lqc2 vf1, 0(%5)\n"
                         "lqc2 vf2, 0(%6)\n"
                         "vadd.xyz vf1, vf1, vf2\n"
                         "sqc2 vf1, 0(%4)\n"
                         : "=m"(out->x), "=m"(out->y), "=m"(out->z), "=m"(out->w)
                         : "r"(out), "r"(first), "r"(second)
                         : "memory");
}

/* Keeps an actor (pose: centre and radius) inside the platform box of elevator elevatorIndex: for each edge whose mask
 * bit is clear (every edge while the elevator moves), an edge nearer than the radius adds a displacement; outVec =
 * displacement + addend. */
void x3_elevatorBoxPush(s32 elevatorIndex, Vector4 *outVec, Vector4 *addend, MapPose *pose) {
    ElevatorModel *flagSlot;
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
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackTrans((Vector4 *)&flagSlot->x);
    x3_xglMatrixStackRotY(flagSlot->rotationY);
    nearestOffset = flagSlot->size;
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
        edgeDistSq = x3_mapSegmentDistanceSq(&cornerA, &cornerB, &pose->center, &nearestOffset);
        if (edgeDistSq < radiusSq) {
            x3_mapPointStepOut(&nearestOffset, &displacement, edgeDistSq, pose->radius);
        }
    }
    if ((edgeMask & 2) == 0 || checkAllEdges != 0) {
        edgeDistSq = x3_mapSegmentDistanceSq(&cornerB, &cornerD, &pose->center, &nearestOffset);
        if (edgeDistSq < radiusSq) {
            x3_mapPointStepOut(&nearestOffset, &displacement, edgeDistSq, pose->radius);
        }
    }
    if ((edgeMask & 4) == 0 || checkAllEdges != 0) {
        edgeDistSq = x3_mapSegmentDistanceSq(&cornerC, &cornerD, &pose->center, &nearestOffset);
        if (edgeDistSq < radiusSq) {
            x3_mapPointStepOut(&nearestOffset, &displacement, edgeDistSq, pose->radius);
        }
    }
    if ((edgeMask & 8) == 0 || checkAllEdges != 0) {
        edgeDistSq = x3_mapSegmentDistanceSq(&cornerA, &cornerC, &pose->center, &nearestOffset);
        if (edgeDistSq < radiusSq) {
            x3_mapPointStepOut(&nearestOffset, &displacement, edgeDistSq, pose->radius);
        }
    }
    AddToOut(outVec, &displacement, addend);
}

/* .bss, autobss: the uninitialized data of this file, in address order. */
unsigned char x3_gElevatorTableBytes[48];
