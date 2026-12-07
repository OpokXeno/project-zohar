#include "common.h"
#include "shared.h"

typedef int s32;

typedef float f32;

typedef unsigned short u16;

/* Returns 1 when the XZ segments start..end and otherStart..otherEnd cross, with the crossing inside both. */
s32 x3_segmentsCrossXZ();

/* Returns 1 when the XZ segments of segmentsCrossXZ cross (the wrapper the locator trigger kinds 1 and 2 call). */
s32 x3_locatorLineCrossed(void) {
    return x3_segmentsCrossXZ() != 0;
}

/* Returns 1 when the XZ distance from origin to pointB is below the one to pointA, and pointA is below the one to
 * pointC. */
s32 x3_isSquaredDistanceOrdered(Vector4 *origin, Vector4 *pointA, Vector4 *pointB, Vector4 *pointC) {
    f32 squaredDistances[4];

    __asm__ __volatile__("lqc2 vf1, 0(%0)" : : "r"(origin) : "memory");
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(pointA) : "memory");
    __asm__ __volatile__("lqc2 vf3, 0(%0)" : : "r"(pointB) : "memory");
    __asm__ __volatile__("lqc2 vf4, 0(%0)" : : "r"(pointC) : "memory");
    __asm__ __volatile__("vsub.xyz vf12, vf2, vf1" : : : "memory");
    __asm__ __volatile__("vsub.xyz vf13, vf4, vf1" : : : "memory");
    __asm__ __volatile__("vsub.xyz vf14, vf3, vf1" : : : "memory");
    __asm__ __volatile__("vmul.xyz vf18, vf12, vf12" : : : "memory");
    __asm__ __volatile__("vmul.xyz vf19, vf13, vf13" : : : "memory");
    __asm__ __volatile__("vmul.xyz vf20, vf14, vf14" : : : "memory");
    __asm__ __volatile__("vaddz.x vf18, vf18, vf18z" : : : "memory");
    __asm__ __volatile__("vaddz.x vf19, vf19, vf19z" : : : "memory");
    __asm__ __volatile__("vaddz.x vf20, vf20, vf20z" : : : "memory");
    __asm__ __volatile__("vaddx.z vf18, vf0, vf19x" : : : "memory");
    __asm__ __volatile__("vaddx.y vf18, vf0, vf20x" : : : "memory");
    __asm__ __volatile__("sqc2 vf18, 0(%0)" : : "r"(squaredDistances) : "memory");
    if (!(!(squaredDistances[0] < squaredDistances[2]) || !(squaredDistances[1] < squaredDistances[0]))) {
        return 1;
    }
    return 0;
}

/* Returns 1 when the XZ distance from origin to pointA is at least the one to pointB. */
s32 x3_isSquaredDistanceAtLeast(Vector4 *origin, Vector4 *pointA, Vector4 *pointB) {
    f32 squaredDistances[4];
    __asm__ __volatile__("lqc2 vf1, 0(%0)" : : "r"(origin) : "memory");
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(pointA) : "memory");
    __asm__ __volatile__("lqc2 vf3, 0(%0)" : : "r"(pointB) : "memory");
    __asm__ __volatile__("vsub.xyz vf12, vf2, vf1" : : : "memory");
    __asm__ __volatile__("vsub.xyz vf13, vf3, vf1" : : : "memory");
    __asm__ __volatile__("vmul.xyz vf18, vf12, vf12" : : : "memory");
    __asm__ __volatile__("vmul.xyz vf19, vf13, vf13" : : : "memory");
    __asm__ __volatile__("vaddz.x vf18, vf18, vf18z" : : : "memory");
    __asm__ __volatile__("vaddz.x vf19, vf19, vf19z" : : : "memory");
    __asm__ __volatile__("vaddx.z vf18, vf0, vf19x" : : : "memory");
    __asm__ __volatile__("sqc2 vf18, 0(%0)" : : "r"(squaredDistances) : "memory");
    if (squaredDistances[0] >= squaredDistances[2]) {
        return 1;
    }
    return 0;
}

/* Returns 1 when point projects inside the segment from the mirror of target (about origin) to target, and lies
   closer to that segment than the distance from origin to target. */
s32 x3_isPointNearMirroredSegment(Vector4 *origin, Vector4 *target, Vector4 *point) {
    Vector4 mirrorTarget;
    f32 segX;
    f32 segZ;
    f32 negSegZ;
    f32 segmentT;
    f32 offsetSquared;
    f32 radiusSquared;

    __asm__ __volatile__("lqc2 vf1, 0(%0)" : : "r"(origin) : "memory");
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(target) : "memory");
    __asm__ __volatile__("vsub.xyz vf12, vf1, vf2" : : : "memory");
    __asm__ __volatile__("vadd.xyz vf12, vf1, vf12" : : : "memory");
    __asm__ __volatile__("sqc2 vf12, 0(%0)" : : "r"(&mirrorTarget) : "memory");

    segX = target->x - mirrorTarget.x;
    segZ = target->z - mirrorTarget.z;
    negSegZ = -segZ;
    segmentT = (negSegZ * ((mirrorTarget.z - point->z) - segX) - segX * ((mirrorTarget.x - point->x) - negSegZ)) /
               (segX * segX - segZ * negSegZ);
    if (0.0f <= segmentT) {
        if (segmentT <= 1.0f) {
            segX = point->x - (mirrorTarget.x + segX * segmentT);
            segZ = point->z - (mirrorTarget.z + segZ * segmentT);
            offsetSquared = segX * segX + segZ * segZ;
            /* kept: the mirror slot holds the origin-to-target vector too; a separate local changes the register order
             */
            mirrorTarget.x = origin->x - target->x;
            mirrorTarget.z = origin->z - target->z;
            radiusSquared = mirrorTarget.x * mirrorTarget.x + mirrorTarget.z * mirrorTarget.z;
            if (offsetSquared < radiusSquared) {
                return 1;
            }
        }
    }
    return 0;
}

/* Returns 1 when point is within the reach of the mirrored segment of isPointNearMirroredSegment and otherPoint is not.
 */
s32 x3_isPointNearMirroredSegmentOnly(Vector4 *origin, Vector4 *target, Vector4 *point, Vector4 *otherPoint) {
    Vector4 mirrorTarget;
    Vector4 radiusVector;
    f32 segX;
    f32 segZ;
    f32 negSegZ;
    f32 segmentT;
    f32 offsetSquared;
    f32 radiusSquared;
    f32 invDenom;
    f32 nearestX;
    f32 distZ;

    __asm__ __volatile__("lqc2 vf1, 0(%0)" : : "r"(origin) : "memory");
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(target) : "memory");
    __asm__ __volatile__("vsub.xyz vf12, vf1, vf2" : : : "memory");
    __asm__ __volatile__("vadd.xyz vf12, vf1, vf12" : : : "memory");
    __asm__ __volatile__("sqc2 vf12, 0(%0)" : : "r"(&mirrorTarget) : "memory");

    segX = target->x - mirrorTarget.x;
    segZ = target->z - mirrorTarget.z;
    negSegZ = -segZ;
    invDenom = 1.0f / (segX * segX - segZ * negSegZ);
    segmentT =
        (negSegZ * ((mirrorTarget.z - point->z) - segX) - segX * ((mirrorTarget.x - point->x) - negSegZ)) * invDenom;
    if (0.0f <= segmentT) {
        if (segmentT <= 1.0f) {
            nearestX = mirrorTarget.x + segX * segmentT;
            distZ = point->z - (mirrorTarget.z + segZ * segmentT);
            offsetSquared = (point->x - nearestX) * (point->x - nearestX) + distZ * distZ;
            radiusVector.x = origin->x - target->x;
            radiusVector.z = origin->z - target->z;
            radiusSquared = radiusVector.x * radiusVector.x + radiusVector.z * radiusVector.z;
            if (offsetSquared < radiusSquared) {
                segmentT = (negSegZ * ((mirrorTarget.z - otherPoint->z) - segX) -
                            segX * ((mirrorTarget.x - otherPoint->x) - negSegZ)) *
                           invDenom;
                if (0.0f <= segmentT) {
                    if (segmentT <= 1.0f) {
                        nearestX = mirrorTarget.x + segX * segmentT;
                        distZ = otherPoint->z - (mirrorTarget.z + segZ * segmentT);
                        offsetSquared = (otherPoint->x - nearestX) * (otherPoint->x - nearestX) + distZ * distZ;
                        if (offsetSquared < radiusSquared) {
                            return 0;
                        }
                    }
                }
                return 1;
            }
        }
    }
    return 0;
}

extern u16 gPad0RepeatedButtons[];

/* The record of a locator trigger: points A and B, the fan limit and facing direction, half height, button mask and
 * kind. */
typedef struct LocatorRecord {
    unsigned char unk_00[0x4];
    f32 center_y; /* 0x04: y of point A, the height of the trigger */
    unsigned char unk_08[0x18];
    f32 half_angle_weight; /* 0x20: cos(angle / 2) + 1 */
    f32 angle;             /* 0x24: fan angle */
    f32 sin_value;         /* 0x28: facing direction (sin) */
    f32 cos_value;         /* 0x2C: facing direction (cos) */
    f32 extent;            /* 0x30: half height */
    s32 buttonMask;        /* 0x34: button mask (0x20) tested against the pad word */
    s32 triggerKind;       /* 0x38: kind of trigger (0..12) */
    s32 cleared;           /* 0x3C */
} LocatorRecord;

/* Returns 1 when the button mask of the locator shares a bit with gPad0RepeatedButtons[0] (the pad word of buttons
 * pressed or repeated). */
s32 x3_locatorButtonPressed(LocatorRecord *locator) {
    return (gPad0RepeatedButtons[0] & locator->buttonMask) != 0;
}

/* Returns 1 when point->y lies inside the height range of the locator, center_y +/- extent (both ends included). */
s32 x3_locatorHeightInRange(LocatorRecord *locator, Vector4 *point) {
    f32 center;
    f32 radius;
    f32 coord;
    center = locator->center_y;
    radius = locator->extent;
    coord = point->y;
    if ((center + radius) < coord) {
        return 0;
    }
    if (!(coord < (center - radius))) {
        return 1;
    }
    return 0;
}

typedef struct LocatorPoints {
    Vector4 pointA;
    Vector4 pointB;
} LocatorPoints;

/* Sets the two points A and B of a locator trigger record (the spawn callers pass the points of the script). */
void x3_locatorRecordSetPoints(LocatorPoints *points, Vector4 *sourcePointA, Vector4 *sourcePointB) {
    points->pointA = *sourcePointA;
    points->pointB = *sourcePointB;
}

/* Sets the trigger kind and clears the cleared field. */
void x3_locatorRecordSetKind(LocatorRecord *locator, s32 triggerKind) {
    locator->cleared = 0;
    locator->triggerKind = triggerKind;
}

/* Sets the button mask. */
void x3_locatorRecordSetButtonMask(LocatorRecord *locator, s32 buttonMask) {
    locator->buttonMask = buttonMask;
}

f32 x3_xglCos(f32);

/* Stores the fan angle and its limit cos(angle / 2) + 1 in the locator. */
void x3_locatorRecordSetFanAngle(LocatorRecord *locator, f32 angle) {
    locator->angle = angle;
    locator->half_angle_weight = x3_xglCos(angle * 0.5f) + 1.0f;
}

f32 x3_xglSin();

/* Stores the sine and cosine of the facing angle (xglSin is called without its argument, as the original does). */
void x3_locatorRecordSetFacing(LocatorRecord *locator, f32 angle) {
    locator->sin_value = x3_xglSin();
    locator->cos_value = x3_xglCos(angle);
}

/* Sets the half height of the locator. */
void x3_locatorRecordSetHalfHeight(LocatorRecord *locator, f32 extent) {
    locator->extent = extent;
}

extern s32 x3_gLocatorFrame[];
s32 x3_fieldAiTalkRunning();

/* Stores the locator being tested in gLocatorFrame[0] and the talk bit (fieldAiTalkRunning()) in gLocatorFrame[1]. */
void x3_locatorFrameSet(s32 sceneValue) {
    s32 storedSceneBit;
    s32 storedSceneValue;

    storedSceneValue = sceneValue;
    x3_gLocatorFrame[0] = storedSceneValue;
    storedSceneBit = x3_fieldAiTalkRunning();
    x3_gLocatorFrame[1] = storedSceneBit;
}

typedef struct LocatorTarget {
    unsigned char unmodeled_00[0x10];
    f32 radius; /* +0x10 */
    unsigned char unmodeled_14[0x0C];
    DoublewordAlignedVector4 position; /* +0x20 */
    unsigned char unmodeled_30[0x24];
    f32 angle; /* +0x54 */
} LocatorTarget;

s32 x3_isPointNearSegmentXZ(Vector4 *segmentStart, Vector4 *segmentEnd, Vector4 *point, f32 radius);
s32 x3_xzDotWithinLimit(Vector4 *firstDirection, Vector4 *secondDirection, f32 threshold);
Vector4 *x3_MMathNormalizeVector2(Vector4 *destination, const Vector4 *source);

// destination.xyz = left.xyz - right.xyz (VU0 vsub.xyz); destination.w is left.w.
static inline void vectorSubtractXYZ(Vector4 *destination, Vector4 *left, Vector4 *right) {
    __asm__ __volatile__("lqc2 $vf1,0(%5)\n"
                         "lqc2 $vf2,0(%6)\n"
                         "vsub.xyz $vf1,$vf1,$vf2\n"
                         "sqc2 $vf1,0(%4)\n"
                         : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
                         : "r"(destination), "r"(left), "r"(right));
}

// Locator trigger test: returns 1 when the model fires the trigger of kind locator->triggerKind (0..12), 0 otherwise;
// scale is how far ahead of the model, along its facing, the button kinds 2 and 12 look.
s32 x3_locatorTriggerTest(LocatorTarget *model, Vector4 *previousPosition, f32 scale) {
    LocatorRecord *locator;
    DoublewordAlignedVector4 direction;
    DoublewordAlignedVector4 facing;
    DoublewordAlignedVector4 probe;
    DoublewordAlignedVector4 heading;

    locator = (LocatorRecord *)x3_gLocatorFrame[0];
    if (x3_gLocatorFrame[1] != 0) {
        return 0;
    }
    switch (locator->triggerKind) {
    case 0: return 0;
    case 1:
        direction.x = model->position.x - previousPosition->x;
        direction.z = model->position.z - previousPosition->z;
        direction.y = direction.w = 0.0f;
        if (!x3_locatorHeightInRange(locator, &model->position)) {
            break;
        }
        if (!((s32 (*)(LocatorRecord *, Vector4 *, Vector4 *, Vector4 *))x3_locatorLineCrossed)(
                locator, (Vector4 *)locator + 1, &model->position, previousPosition)) {
            break;
        }
        probe.x = locator->sin_value;
        probe.y = 0.0f;
        probe.z = locator->cos_value;
        probe.w = 1.0f;
        facing = probe;
        x3_MMathNormalizeVector2(&direction, &direction);
        if (x3_xzDotWithinLimit(&facing, &direction, locator->half_angle_weight)) {
            return 1;
        }
        break;
    case 2:
        if (!x3_locatorButtonPressed(locator)) {
            break;
        }
        direction.x = ((f32 (*)(f32))x3_xglSin)(model->angle);
        direction.z = x3_xglCos(model->angle);
        direction.y = direction.w = 0.0f;
        probe = model->position;
        probe.x += direction.x * scale;
        probe.z += direction.z * scale;
        if (!x3_locatorHeightInRange(locator, &model->position)) {
            return 0;
        }
        if (!((s32 (*)(LocatorRecord *, Vector4 *, Vector4 *, Vector4 *))x3_locatorLineCrossed)(
                locator, (Vector4 *)locator + 1, &model->position, &probe)) {
            break;
        }
        heading.x = locator->sin_value;
        heading.y = 0.0f;
        heading.z = locator->cos_value;
        heading.w = 1.0f;
        facing = heading;
        if (x3_xzDotWithinLimit(&facing, &direction, locator->half_angle_weight)) {
            return 1;
        }
        break;
    case 12:
        if (!x3_locatorHeightInRange(locator, &model->position)) {
            return 0;
        }
        if (!x3_isPointNearSegmentXZ((Vector4 *)locator, (Vector4 *)locator + 1, &model->position, model->radius)) {
            break;
        }
        if (x3_isPointNearSegmentXZ((Vector4 *)locator, (Vector4 *)locator + 1, previousPosition, model->radius)) {
            return 0;
        }
        probe.x = locator->sin_value;
        probe.y = 0.0f;
        probe.z = locator->cos_value;
        probe.w = 1.0f;
        heading = probe;
        direction.x = ((f32 (*)(f32))x3_xglSin)(model->angle);
        direction.z = x3_xglCos(model->angle);
        direction.y = direction.w = 0.0f;
        probe = model->position;
        probe.x += direction.x * scale;
        probe.z += direction.z * scale;
        if (x3_xzDotWithinLimit(&heading, &direction, locator->half_angle_weight)) {
            return 1;
        }
        break;
    case 3:
        if (!x3_locatorHeightInRange(locator, &model->position)) {
            return 0;
        }
        if (x3_isSquaredDistanceOrdered((Vector4 *)locator, (Vector4 *)locator + 1, &model->position, previousPosition)) {
            return 1;
        }
        break;
    case 4:
        if (!x3_locatorHeightInRange(locator, &model->position)) {
            return 0;
        }
        if (!x3_locatorButtonPressed(locator)) {
            break;
        }
        if (x3_isSquaredDistanceAtLeast((Vector4 *)locator, (Vector4 *)locator + 1, &model->position)) {
            return 1;
        }
        break;
    case 5:
        if (!x3_locatorButtonPressed(locator)) {
            break;
        }
        if (!x3_locatorHeightInRange(locator, &model->position)) {
            return 0;
        }
        if (!x3_isSquaredDistanceAtLeast((Vector4 *)locator, (Vector4 *)locator + 1, &model->position)) {
            break;
        }
        vectorSubtractXYZ(&heading, (Vector4 *)locator, &model->position);
        x3_MMathNormalizeVector2(&heading, &heading);
        direction.x = ((f32 (*)(f32))x3_xglSin)(model->angle);
        direction.z = x3_xglCos(model->angle);
        direction.y = direction.w = 0.0f;
        if (x3_xzDotWithinLimit(&heading, &direction, locator->half_angle_weight)) {
            return 1;
        }
        break;
    case 6:
        if (!x3_locatorHeightInRange(locator, &model->position)) {
            return 0;
        }
        if (x3_isSquaredDistanceAtLeast((Vector4 *)locator, (Vector4 *)locator + 1, &model->position)) {
            return 1;
        }
        break;
    case 7:
        if (!x3_locatorHeightInRange(locator, &model->position)) {
            return 0;
        }
        if (x3_isPointNearMirroredSegmentOnly((Vector4 *)locator, (Vector4 *)locator + 1, &model->position,
                                           previousPosition)) {
            return 1;
        }
        break;
    case 9:
        if (!x3_locatorHeightInRange(locator, &model->position)) {
            return 0;
        }
        if (x3_isPointNearMirroredSegment((Vector4 *)locator, (Vector4 *)locator + 1, &model->position)) {
            return 1;
        }
        break;
    case 8:
        if (!x3_locatorButtonPressed(locator)) {
            break;
        }
        if (!x3_locatorHeightInRange(locator, &model->position)) {
            return 0;
        }
        if (!x3_isPointNearMirroredSegment((Vector4 *)locator, (Vector4 *)locator + 1, &model->position)) {
            break;
        }
        probe.x = locator->sin_value;
        probe.y = 0.0f;
        probe.z = locator->cos_value;
        probe.w = 1.0f;
        heading = probe;
        direction.x = ((f32 (*)(f32))x3_xglSin)(model->angle);
        direction.z = x3_xglCos(model->angle);
        direction.y = direction.w = 0.0f;
        if (x3_xzDotWithinLimit(&heading, &direction, locator->half_angle_weight)) {
            return 1;
        }
        break;
    case 10:
        if (!x3_locatorHeightInRange(locator, &model->position)) {
            return 0;
        }
        if (x3_isSquaredDistanceOrdered((Vector4 *)locator, (Vector4 *)locator + 1, previousPosition, &model->position)) {
            return 1;
        }
        break;
    case 11:
        if (!x3_locatorHeightInRange(locator, &model->position)) {
            return 0;
        }
        if (x3_isPointNearMirroredSegmentOnly((Vector4 *)locator, (Vector4 *)locator + 1, previousPosition,
                                           &model->position)) {
            return 1;
        }
        break;
    default: return 0;
    }
    return 0;
}

/* Returns 1 when the XZ segments start..end and otherStart..otherEnd cross (both parameters in [0, 1]). */
s32 x3_segmentsCrossXZ(Vector4 *crossSegStart, Vector4 *crossSegEnd, Vector4 *crossOtherSegStart,
                    Vector4 *crossOtherSegEnd) {
    Vector4 dir1;
    Vector4 dir2;
    f32 denominator;
    f32 t;
    double absX;
    double absZ;

    dir1.x = crossSegEnd->x - crossSegStart->x;
    dir1.z = crossSegEnd->z - crossSegStart->z;
    dir2.x = crossOtherSegEnd->x - crossOtherSegStart->x;
    dir2.z = crossOtherSegEnd->z - crossOtherSegStart->z;
    denominator = (dir2.x * dir1.z) - (dir2.z * dir1.x);
    if (denominator == 0.0f) {
        return 0;
    }
    t = ((dir1.x * (crossOtherSegStart->z - crossSegStart->z)) -
         (dir1.z * (crossOtherSegStart->x - crossSegStart->x))) /
        denominator;
    if (!(0.0f <= t)) {
        return 0;
    }
    if (!(t <= 1.0f)) {
        return 0;
    }
    absX = dir1.x;
    if (absX < 0.0) {
        absX = 0.0 - absX;
    }
    absZ = dir1.z;
    if (absZ < 0.0) {
        absZ = 0.0 - absZ;
    }
    if (absX > absZ) {
        t = ((crossOtherSegStart->x + (dir2.x * t)) - crossSegStart->x) / dir1.x;
    } else {
        t = ((crossOtherSegStart->z + (dir2.z * t)) - crossSegStart->z) / dir1.z;
    }
    if (!(0.0f <= t)) {
        return 0;
    }
    if (t <= 1.0f) {
        return 1;
    }
    return 0;
}

/* Returns 1 when point is closer than radius to the XZ segment segmentStart..segmentEnd (the sight test of the slot
 * handlers). */
s32 x3_isPointNearSegmentXZ(Vector4 *segmentStart, Vector4 *segmentEnd, Vector4 *point, f32 radius) {
    f32 startX;
    f32 startZ;
    f32 segmentDx;
    f32 segmentDz;
    f32 offsetX;
    f32 offsetZ;
    f32 segmentRatio;

    startX = segmentStart->x;
    startZ = segmentStart->z;
    segmentDx = segmentEnd->x - startX;
    segmentDz = segmentEnd->z - startZ;
    offsetX = point->x - startX;
    offsetZ = point->z - startZ;
    segmentRatio =
        ((segmentDx * offsetX) + (segmentDz * offsetZ)) / ((segmentDx * segmentDx) + (segmentDz * segmentDz));
    if (segmentRatio < 0.0f) {
        segmentRatio = 0.0f;
    }
    if (segmentRatio > 1.0f) {
        segmentRatio = 1.0f;
    }
    offsetX = point->x - ((segmentDx * segmentRatio) + startX);
    offsetZ = point->z - ((segmentDz * segmentRatio) + startZ);
    if (((offsetX * offsetX) + (offsetZ * offsetZ)) < (radius * radius)) {
        return 1;
    }
    return 0;
}

/* Writes into projected the point of the XZ segment endpointA..endpointB nearest to point (y is point's y, w is 1). */
void x3_projectPointOntoSegment(Vector4 *projected, Vector4 *segmentEndpointA, Vector4 *segmentEndpointB, Vector4 *point) {
    f32 t;
    f32 projectPointY;
    f32 projectSegmentDx;
    f32 projectPointX;
    f32 projectSegmentDz;
    f32 projectPointZ;
    f32 projectStartZ;
    f32 projectStartX;
    projectStartX = segmentEndpointA->x;
    projectSegmentDx = segmentEndpointB->x - projectStartX;
    projectStartZ = segmentEndpointA->z;
    projectSegmentDz = segmentEndpointB->z - projectStartZ;
    t = ((projectSegmentDx * (point->x - projectStartX)) + (projectSegmentDz * (point->z - projectStartZ))) /
        ((projectSegmentDx * projectSegmentDx) + (projectSegmentDz * projectSegmentDz));
    projectPointX = (projectSegmentDx * t) + projectStartX;
    projected->x = projectPointX;
    projectPointZ = (projectSegmentDz * t) + segmentEndpointA->z;
    projected->z = projectPointZ;
    projectPointY = point->y;
    projected->w = 1.0f;
    projected->y = projectPointY;
}

typedef unsigned char u8;

typedef unsigned int u32;

typedef struct MeshTriangleRow {
    u8 unmodeled_00[8];
    u16 vertexA;
    u16 vertexB;
    u16 vertexC;
    u8 unmodeled_0E[2];
} MeshTriangleRow;

typedef struct MeshTriangleTable {
    u16 count;
    u8 unmodeled_02[2];
    Vector4 *vertices;
    u8 unmodeled_08[8];
    MeshTriangleRow rows[0];
} MeshTriangleTable;

u32 x3_xglSRand(void);
void x3_xglVectorScale(Vector4 *destination, const Vector4 *source, float scale);

/* Writes the centroid of a random triangle of the mesh to destination (the sum of its three vertices scaled by 1/3). */
void x3_walkMeshRandomTriangleCentroid(Vector4 *destination, MeshTriangleTable *mesh) {
    Vector4 vertexSum;
    MeshTriangleRow *triangle;
    Vector4 *vertices;
    Vector4 *vertexB;
    Vector4 *vertexC;

    if (mesh == 0) {
        return;
    }
    triangle = &mesh->rows[x3_xglSRand() % mesh->count];
    vertices = mesh->vertices;
    /* kept: the 16-byte stride is written as a shift and u32 vertexSum; the pointer form changes the code */
    vertexB = (Vector4 *)(((u32)triangle->vertexB << 4) + (u32)vertices);
    vertexSum = vertices[triangle->vertexA];
    __asm__ __volatile__("lqc2 vf1, 0(%0)" : : "r"(&vertexSum) : "memory");
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(vertexB) : "memory");
    __asm__ __volatile__("vadd.xyz vf1, vf1, vf2" : : : "memory");
    __asm__ __volatile__("sqc2 vf1, 0(%0)" : : "r"(&vertexSum) : "memory");
    vertexC = (Vector4 *)(((u32)triangle->vertexC << 4) + (u32)vertices);
    __asm__ __volatile__("lqc2 vf1, 0(%0)" : : "r"(&vertexSum) : "memory");
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(vertexC) : "memory");
    __asm__ __volatile__("vadd.xyz vf1, vf1, vf2" : : : "memory");
    __asm__ __volatile__("sqc2 vf1, 0(%0)" : : "r"(&vertexSum) : "memory");
    x3_xglVectorScale(destination, &vertexSum, 0.33333334f);
}

/* Returns 1 when the squared XZ distance between the two vectors exceeds radius squared (radius > 0). */
s32 x3_isOutsideRadiusXZ(void *targetPosition, void *objectPosition, f32 radius) {
    f32 distanceSquared;

    if (radius <= 0.0f) {
        return 0;
    }
    __asm__ __volatile__("lqc2 vf1, 0(%0)" : : "r"(targetPosition) : "memory");
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(objectPosition) : "memory");
    __asm__ __volatile__("vsub.xyzw vf11, vf1, vf2" : : : "memory");
    __asm__ __volatile__("vmul.xyz vf11, vf11, vf11" : : : "memory");
    __asm__ __volatile__("vaddz.x vf11, vf11, vf11z" : : : "memory");
    __asm__ __volatile__("qmfc2.ni $8, vf11\n\tmtc1 $8, %0" : "=f"(distanceSquared) : : "$8", "memory");
    if ((radius * radius) < distanceSquared) {
        return 1;
    }
    return 0;
}

/* Returns 1 when the squared 3D distance between the two vectors exceeds radius squared (radius > 0). */
s32 x3_isOutsideRadius3D(void *targetPosition, void *objectPosition, f32 radius) {
    f32 distanceSquared;

    if (radius <= 0.0f) {
        return 0;
    }
    __asm__ __volatile__("lqc2 vf1, 0(%0)" : : "r"(targetPosition) : "memory");
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(objectPosition) : "memory");
    __asm__ __volatile__("vsub.xyzw vf11, vf1, vf2" : : : "memory");
    __asm__ __volatile__("vmul.xyz vf11, vf11, vf11" : : : "memory");
    __asm__ __volatile__("vaddz.x vf11, vf11, vf11z" : : : "memory");
    __asm__ __volatile__("vaddy.x vf11, vf11, vf11y" : : : "memory");
    __asm__ __volatile__("qmfc2.ni $8, vf11\n\tmtc1 $8, %0" : "=f"(distanceSquared) : : "$8", "memory");
    if ((radius * radius) < distanceSquared) {
        return 1;
    }
    return 0;
}

typedef struct PlanarFactors {
    f32 x;
    f32 z;
    f32 scale;
    f32 aspect;
} PlanarFactors;

void x3_xglMatrixStackUnit(void);
void x3_xglMatrixStackRotY(float angle);
void x3_xglMatrixStackMulVector(Vector4 *transformedVector, const Vector4 *vector);

/* Returns 1 when point lies inside the ellipse centred at factors->x/z, turned by angle, with radii scale and
   aspect * scale. */
s32 x3_isPointInsideRotatedEllipse(Vector4 *point, PlanarFactors *factors, f32 angle) {
    Vector4 pointOffset;
    Vector4 rotatedOffset;
    f32 heading;
    f32 offsetSquared;
    f32 rotatedSquared;

    pointOffset.x = factors->x;
    pointOffset.z = factors->z;
    __asm__ __volatile__("lqc2 vf1, 0(%0)" : : "r"(point) : "memory");
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(&pointOffset) : "memory");
    __asm__ __volatile__("vsub.xyz vf1, vf1, vf2" : : : "memory");
    __asm__ __volatile__("sqc2 vf1, 0(%0)" : : "r"(&pointOffset) : "memory");

    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotY(-angle);
    x3_xglMatrixStackMulVector(&rotatedOffset, &pointOffset);
    rotatedOffset.x = rotatedOffset.x * factors->aspect;
    heading = atan2f(rotatedOffset.z, rotatedOffset.x);
    rotatedOffset.x = factors->scale * x3_xglCos(heading);
    rotatedOffset.z = factors->aspect * factors->scale * ((f32 (*)(f32 angle))x3_xglSin)(heading);
    rotatedOffset.y = 0.0f;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotY(angle);
    x3_xglMatrixStackMulVector(&rotatedOffset, &rotatedOffset);

    rotatedSquared = (rotatedOffset.x * rotatedOffset.x) + (rotatedOffset.z * rotatedOffset.z);
    offsetSquared = (pointOffset.x * pointOffset.x) + (pointOffset.z * pointOffset.z);
    if (offsetSquared < rotatedSquared) {
        return 1;
    }
    return 0;
}

/* Returns 1 when the XZ distance between selfCenter and otherCenter is at most box->w, and otherCenter lies in the
   box (box->x by box->z, turned by box->y). */
s32 x3_isOtherCenterInRotatedBox(Vector4 *selfCenter, Vector4 *otherCenter, Vector4 *box) {
    Vector4 localOffset;
    Vector4 halfExtents;

    __asm__ __volatile__("lqc2 vf20, 0(%0)" : : "r"(box) : "memory");
    __asm__ __volatile__("lqc2 vf1, 0(%0)" : : "r"(selfCenter) : "memory");
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(otherCenter) : "memory");
    __asm__ __volatile__("vmul.xyzw vf21, vf20, vf20" : : : "memory");
    __asm__ __volatile__("vsub.xyz vf11, vf1, vf2" : : : "memory");
    __asm__ __volatile__("vmul.xyz vf12, vf11, vf11" : : : "memory");
    __asm__ __volatile__("vaddz.x vf12, vf12, vf12z" : : : "memory");
    __asm__ __volatile__("vaddx.x vf21, vf0, vf12x" : : : "memory");
    __asm__ __volatile__("sqc2 vf21, 0(%0)" : : "r"(&localOffset) : "memory");
    if (localOffset.w < localOffset.x) {
        return 0;
    }
    __asm__ __volatile__("sqc2 vf11, 0(%0)" : : "r"(&localOffset) : "memory");
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotY(-box->y);
    x3_xglMatrixStackMulVector(&localOffset, &localOffset);
    halfExtents.x = box->x * 0.5f;
    halfExtents.z = box->z * 0.5f;
    if (localOffset.x < -halfExtents.x) {
        return 0;
    }
    if (halfExtents.x < localOffset.x) {
        return 0;
    }
    if (localOffset.z < -halfExtents.z) {
        return 0;
    }
    if (halfExtents.z < localOffset.z) {
        return 0;
    }
    return 1;
}

/* Writes into out the point on the ellipse with radii param->z and param->z * param->w, centred at (param->x, param->y)
   and turned by angle, in the direction of base; out->y is base->y. */
void x3_positionOnRotatedEllipse(Vector4 *outPosition, Vector4 *basePosition, Vector4 *ellipseParam, f32 angle) {
    Vector4 paramOffset;
    Vector4 rotatedOffset;
    f32 heading;
    f32 sinHeading;

    paramOffset.x = ellipseParam->x;
    paramOffset.z = ellipseParam->y;
    __asm__ __volatile__("lqc2 vf1, 0(%0)"
                         :
                         : "r"(basePosition), "m"(basePosition->x), "m"(basePosition->y), "m"(basePosition->z),
                           "m"(basePosition->w)
                         : "memory");
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(&paramOffset) : "memory");
    __asm__ __volatile__("vsub.xyz vf1, vf1, vf2" : : : "memory");
    __asm__ __volatile__("sqc2 vf1, 0(%0)" : : "r"(&paramOffset) : "memory");
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotY(-angle);
    x3_xglMatrixStackMulVector(&rotatedOffset, &paramOffset);
    rotatedOffset.x = rotatedOffset.x * ellipseParam->w;
    heading = atan2f(rotatedOffset.z, rotatedOffset.x);
    rotatedOffset.x = ellipseParam->z * x3_xglCos(heading);
    sinHeading = ((f32 (*)(f32))x3_xglSin)(heading);
    rotatedOffset.y = 0.0f;
    rotatedOffset.z = ellipseParam->w * ellipseParam->z * sinHeading;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotY(angle);
    x3_xglMatrixStackMulVector(outPosition, &rotatedOffset);
    outPosition->x = outPosition->x + ellipseParam->x;
    outPosition->z = outPosition->z + ellipseParam->y;
    outPosition->y = basePosition->y;
}

/* Computes the XZ angle of vecA - vecB with atan2f; the result is discarded (the call is matched as it is). */
void x3_vecDiffAngleXZ(void *vecA, void *vecB) {
    f32 deltaVec[4];

    __asm__ __volatile__("lqc2 vf1, 0(%0)" : : "r"(vecA) : "memory");
    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(vecB) : "memory");
    __asm__ __volatile__("vsub.xyz vf1, vf1, vf2" : : : "memory");
    __asm__ __volatile__("sqc2 vf1, 0(%0)" : : "r"(deltaVec) : "memory");
    atan2f(deltaVec[2], deltaVec[0]);
}

s32 x3_gLocatorFrame[2] = {0};
