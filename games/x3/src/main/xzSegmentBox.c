#include "common.h"

#include "main/xenoActor.h"
#include "main/xzSegmentBox.h"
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

/* Circle push test on the ground plane (VU0). circleRange.z is the sum of the two radii. Returns 0 when the squared xz
   distance between sweepFrom and sweepTo exceeds the squared sum; otherwise writes the unit direction (sweepFrom -
   sweepTo) to unitDirection, the push vector (direction times the overlap) back into circleRange, and returns 1. */
s32 x3_xzSegmentRangeTest(f32 *circleRange, f32 *unitDirection, f32 *sweepFrom, f32 *sweepTo) {
    __asm__ __volatile__("lqc2 vf20, 0(%0)" : : "r"(circleRange) : "memory");
    __asm__ __volatile__("lqc2 vf1, 0(%0)" : : "r"(sweepFrom) : "memory");
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(sweepTo) : "memory");
    __asm__ __volatile__("vmul.xyzw vf21, vf20, vf20" : : : "memory");
    __asm__ __volatile__("vsub.xyz vf11, vf1, vf2" : : : "memory");
    __asm__ __volatile__("vmul.xyz vf12, vf11, vf11" : : : "memory");
    __asm__ __volatile__("vaddz.x vf12, vf12, vf12z" : : : "memory");
    __asm__ __volatile__("vaddx.x vf20, vf0, vf12x" : : : "memory");
    __asm__ __volatile__("vaddz.y vf20, vf0, vf21z" : : : "memory");
    __asm__ __volatile__("sqc2 vf20, 0(%0)" : : "r"(circleRange) : "memory");
    if (!(circleRange[1] >= circleRange[0])) {
        return 0;
    }
    __asm__ __volatile__("vsqrt Q, vf12x" : : : "memory");
    __asm__ __volatile__("vwaitq" : : : "memory");
    __asm__ __volatile__("vaddq.z vf13, vf0, Q" : : : "memory");
    __asm__ __volatile__("vdiv Q, vf0w, vf13z" : : : "memory");
    __asm__ __volatile__("vwaitq" : : : "memory");
    __asm__ __volatile__("vmulq.xyz vf3, vf11, Q" : : : "memory");
    __asm__ __volatile__("vsub.xyz vf14, vf20, vf13" : : : "memory");
    __asm__ __volatile__("vmulz.xyz vf4, vf3, vf14z" : : : "memory");
    __asm__ __volatile__("sqc2 vf4, 0(%0)" : : "r"(circleRange) : "memory");
    __asm__ __volatile__("sqc2 vf3, 0(%0)" : : "r"(unitDirection) : "memory");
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

    __asm__ __volatile__("lqc2 vf20, 0(%0)" : : "r"(box) : "memory");
    __asm__ __volatile__("lqc2 vf1, 0(%0)" : : "r"(lineFrom) : "memory");
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(lineTo) : "memory");
    __asm__ __volatile__("vmul.xyzw vf21, vf20, vf20" : : : "memory");
    __asm__ __volatile__("vsub.xyz vf11, vf1, vf2" : : : "memory");
    __asm__ __volatile__("vmul.xyz vf12, vf11, vf11" : : : "memory");
    __asm__ __volatile__("vaddz.x vf12, vf12, vf12z" : : : "memory");
    __asm__ __volatile__("vaddx.x vf21, vf0, vf12x" : : : "memory");
    __asm__ __volatile__("sqc2 vf21, 0(%0)" : : "r"(pushOut) : "memory");
    if (pushOut->w < pushOut->x) {
        return 0;
    }
    isInsideBox = 1;
    __asm__ __volatile__("vrsqrt Q, vf0w, vf21x" : : : "memory");
    __asm__ __volatile__("vwaitq" : : : "memory");
    __asm__ __volatile__("vmulq.xyz vf3, vf11, Q" : : : "memory");
    __asm__ __volatile__("sqc2 vf11, 0(%0)" : : "r"(&localDelta) : "memory");
    __asm__ __volatile__("sqc2 vf3, 0(%0)" : : "r"(unitDirection) : "memory");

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
            absDeltaX = 0.0 - deltaX;
        }
        penetrationX = boxWidth - absDeltaX;
        boxDepth = box->z;
        deltaZ = localDelta.z;
        absDeltaZ = deltaZ;
        if (deltaZ < 0.0) {
            absDeltaZ = 0.0 - deltaZ;
        }
        penetrationZ = boxDepth - absDeltaZ;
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
