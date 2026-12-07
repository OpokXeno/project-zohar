#include "common.h"

#include "main/xenoActor.h"
#include "main/xzSegmentBox.h"
#include "engine/zgs_vec.h"
void x3_XenoActorSetBlendFrames(XenoActor *actor, float value);
void x3_XenoActorRequestLocalBlend(XenoActor *actor);
void x3_XenoActorSetModeInSlot(XenoActor *actor, u32 index, int slot);

/* Motion ids from 50 up select table 1 (slot = id - 50); lower ids select table 0.
   A changed motion restarts the channel with the given scale. */
void x3_XenoActorSetMotion(XenoActor *actor, float scale, int motion) {
    int motionTable;
    int motionSlot;

    if ((u32)motion >= 50) {
        motionSlot = motion - 50;
        motionTable = 1;
    } else {
        motionSlot = motion;
        motionTable = 0;
    }
    if (actor->currentMotionSlot != motionSlot || actor->currentMotionTable != motionTable) {
        x3_XenoActorSetBlendFrames(actor, scale);
        x3_XenoActorRequestLocalBlend(actor);
        x3_XenoActorSetModeInSlot(actor, motionTable, motionSlot);
    }
}

/* Returns 1 when the actor already plays motion id, decoded like XenoActorSetMotion. */
int x3_XenoActorIsMotion(XenoActor *actor, int motion) {
    int motionTable;
    int motionSlot;

    if ((u32)motion >= 50) {
        motionSlot = motion - 50;
        motionTable = 1;
    } else {
        motionSlot = motion;
        motionTable = 0;
    }
    if (actor->currentMotionSlot == motionSlot) {
        if (actor->currentMotionTable == motionTable) {
            return 1;
        }
    }
    return 0;
}

typedef int s32;

typedef float f32;

/* Empty callback: does nothing. */
void x3_xzNoopCallback(void) {}

/* Circle push test on the ground plane. circleRange.z is the sum of the two radii. circleRange.x becomes the squared
   xz distance between sweepFrom and sweepTo and circleRange.y the squared sum. Returns 0 when the distance exceeds the
   sum. Otherwise writes the unit direction (sweepFrom - sweepTo) to unitDirection and the push vector (direction
   times the overlap) to the xyz of circleRange, and returns 1. The w lanes of these two outputs keep their values:
   the original stored there what its registers last held. */
s32 x3_xzSegmentRangeTest(f32 *circleRange, f32 *unitDirection, f32 *sweepFrom, f32 *sweepTo) {
    Vector4 range = zgs_vec_load(circleRange);
    Vector4 delta = zgs_vec_sub_xyz(zgs_vec_load(sweepFrom), zgs_vec_load(sweepTo));
    float squaredSum = range.z * range.z;
    float distanceSquared = delta.x * delta.x + delta.z * delta.z;
    float distance, reciprocal, overlap;

    circleRange[0] = 0.0f + distanceSquared;
    circleRange[1] = 0.0f + squaredSum;
    if (!(circleRange[1] >= circleRange[0])) {
        return 0;
    }
    distance = 0.0f + zgs_vec_root(distanceSquared);
    reciprocal = zgs_vec_quotient(1.0f, distance);
    unitDirection[0] = delta.x * reciprocal;
    unitDirection[1] = delta.y * reciprocal;
    unitDirection[2] = delta.z * reciprocal;
    overlap = range.z - distance;
    circleRange[0] = unitDirection[0] * overlap;
    circleRange[1] = unitDirection[1] * overlap;
    circleRange[2] = unitDirection[2] * overlap;
    return 1;
}

void x3_xglMatrixStackUnit(void);
void x3_xglMatrixStackRotY(float angle);
void x3_xglMatrixStackMulVector(Vector4 *destination, const Vector4 *source);

/* Box push test. Rotates the delta lineFrom - lineTo into the box frame and clamps it to the box
   half extents. Outside the box it writes the world-space push to pushOut and returns 1;
   a rejected box returns 0. pushOut->x holds the squared xz length of the delta and pushOut->w
   holds box->w squared, which the early reject compares. */
int x3_xzBoxSegmentPush(Vector4 *pushOut, Vector4 *unitDirection, const Vector4 *box, const Vector4 *lineFrom,
                        const Vector4 *lineTo, float radius) {
    AlignedVector4 localDelta;
    AlignedVector4 clampedDelta;
    AlignedVector4 pushVector;
    int isInsideBox;
    double penetrationX;
    double penetrationZ;
    double boxWidth;
    double boxDepth;
    double absDeltaX;
    double absDeltaZ;
    double deltaX;
    double deltaZ;

    {
        Vector4 boxSquared = zgs_vec_mul(zgs_vec_load(box), zgs_vec_load(box));
        Vector4 delta = zgs_vec_sub_xyz(zgs_vec_load(lineFrom), zgs_vec_load(lineTo));

        boxSquared.x = 0.0f + (delta.x * delta.x + delta.z * delta.z);
        zgs_vec_store(pushOut, boxSquared);
        /* The w of the delta is the zero of the rotation below: the original left in it what its register held. */
        localDelta.x = delta.x;
        localDelta.y = delta.y;
        localDelta.z = delta.z;
        localDelta.w = 0.0f;
    }
    if (pushOut->w < pushOut->x) {
        return 0;
    }
    isInsideBox = 1;
    {
        float reciprocal = zgs_vec_quotient_root(1.0f, pushOut->x);

        /* The w of unitDirection keeps its value, as above. */
        unitDirection->x = localDelta.x * reciprocal;
        unitDirection->y = localDelta.y * reciprocal;
        unitDirection->z = localDelta.z * reciprocal;
    }

    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotY(-box->y);
    x3_xglMatrixStackMulVector(&localDelta, &localDelta);

    pushVector.x = box->x * 0.5f;
    pushVector.z = box->z * 0.5f;
    if (localDelta.x < -pushVector.x) {
        clampedDelta.x = -pushVector.x;
        isInsideBox = 0;
    } else if (pushVector.x < localDelta.x) {
        clampedDelta.x = pushVector.x;
        isInsideBox = 0;
    } else {
        clampedDelta.x = localDelta.x;
    }
    if (localDelta.z < -pushVector.z) {
        clampedDelta.z = -pushVector.z;
        isInsideBox = 0;
    } else if (pushVector.z < localDelta.z) {
        clampedDelta.z = pushVector.z;
        isInsideBox = 0;
    } else {
        clampedDelta.z = localDelta.z;
    }

    if (isInsideBox != 0) {
        boxWidth = box->x;
        deltaX = localDelta.x;
        absDeltaX = deltaX;
        if (deltaX < 0.0) {
            absDeltaX = ZGS_DOUBLE(0.0 - deltaX);
        }
        penetrationX = ZGS_DOUBLE(boxWidth - absDeltaX);
        boxDepth = box->z;
        deltaZ = localDelta.z;
        absDeltaZ = deltaZ;
        if (deltaZ < 0.0) {
            absDeltaZ = ZGS_DOUBLE(0.0 - deltaZ);
        }
        penetrationZ = ZGS_DOUBLE(boxDepth - absDeltaZ);
        if (penetrationX < penetrationZ) {
            if (0.0f < localDelta.x) {
                pushVector.x = (pushVector.x - localDelta.x) + radius;
            } else {
                pushVector.x = (-pushVector.x - localDelta.x) - radius;
            }
            pushVector.z = 0.0f;
        } else {
            if (0.0f < localDelta.z) {
                pushVector.z = (pushVector.z - localDelta.z) + radius;
            } else {
                pushVector.z = (-pushVector.z - localDelta.z) - radius;
            }
            pushVector.x = 0.0f;
        }
    } else {
        f32 zeroComponent = 0.0f;
        pushVector.z = radius;
        clampedDelta.y = zeroComponent;
        localDelta.y = zeroComponent;
        if (x3_xzSegmentRangeTest(&pushVector.x, &clampedDelta.x, &localDelta.x, &clampedDelta.x) == 0) {
            return 0;
        }
    }

    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotY(box->y);
    x3_xglMatrixStackMulVector(pushOut, &pushVector);
    return 1;
}
