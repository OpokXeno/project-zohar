#include "common.h"
#include "shared.h"
#include <math.h>
#include "main/rg_dispmodel.h"
#include "main/undulate.h"
#include "main/xgl_pad.h"
#include "main/xgl_light.h"
#include "main/xgl_matrix_stack.h"
#include "main/m_math.h"
#include "engine/zgs_vec.h"

#include "main/xgl_2.h"
/* Returns 1 when the XZ segments start..end and otherStart..otherEnd cross, with the crossing inside both. */
s32 x3_segmentsCrossXZ(Vector4 *start, Vector4 *end, Vector4 *otherStart, Vector4 *otherEnd);

/* Returns 1 when the XZ segments of segmentsCrossXZ cross (the wrapper the locator trigger kinds 1 and 2 call). The
 * wrapper passes its four arguments on, the decomp had left them out. */
s32 x3_locatorLineCrossed(Vector4 *start, Vector4 *end, Vector4 *otherStart, Vector4 *otherEnd) {
    return x3_segmentsCrossXZ(start, end, otherStart, otherEnd) != 0;
}

/* The XZ part of the squared length of the vector from origin to point, as the coprocessor summed it: the products of
 * x, y and z, then x + z.
 *   vsub.xyz vfD, vfPoint, vfOrigin / vmul.xyz vfD, vfD, vfD / vaddz.x vfD, vfD, vfDz */
static inline float squaredDistanceXZ(Vector4 origin, Vector4 point) {
    Vector4 difference = zgs_vec_sub_xyz(point, origin);
    Vector4 squared = zgs_vec_mul_xyz(difference, difference);
    return squared.x + squared.z;
}

/* Returns 1 when the XZ distance from origin to pointB is below the one to pointA, and pointA is below the one to
 * pointC. */
s32 x3_isSquaredDistanceOrdered(Vector4 *origin, Vector4 *pointA, Vector4 *pointB, Vector4 *pointC) {
    f32 squaredDistances[4];

    /* lqc2 vf1, origin / vf2, pointA / vf3, pointB / vf4, pointC, then the three differences, products and sums of
     * squaredDistanceXZ, and vaddx.z / vaddx.y moving the second and third sum into the lanes z and y of the first (the
     * stored vector) */
    squaredDistances[0] = squaredDistanceXZ(zgs_vec_load(origin), zgs_vec_load(pointA));
    squaredDistances[2] = squaredDistanceXZ(zgs_vec_load(origin), zgs_vec_load(pointC));
    squaredDistances[1] = squaredDistanceXZ(zgs_vec_load(origin), zgs_vec_load(pointB));
    if (!(!(squaredDistances[0] < squaredDistances[2]) || !(squaredDistances[1] < squaredDistances[0]))) {
        return 1;
    }
    return 0;
}

/* Returns 1 when the XZ distance from origin to pointA is at least the one to pointB. */
s32 x3_isSquaredDistanceAtLeast(Vector4 *origin, Vector4 *pointA, Vector4 *pointB) {
    f32 squaredDistances[4];

    /* the same steps as isSquaredDistanceOrdered for two points (vf12 and vf13, sums moved with vaddx.z) */
    squaredDistances[0] = squaredDistanceXZ(zgs_vec_load(origin), zgs_vec_load(pointA));
    squaredDistances[2] = squaredDistanceXZ(zgs_vec_load(origin), zgs_vec_load(pointB));
    if (squaredDistances[0] >= squaredDistances[2]) {
        return 1;
    }
    return 0;
}

/* The point origin + (origin - target), the mirror of target about origin.
 *   lqc2 vf1, origin / lqc2 vf2, target / vsub.xyz vf12, vf1, vf2 / vadd.xyz vf12, vf1, vf12 / sqc2 vf12, mirror */
static inline Vector4 mirrorAbout(Vector4 *origin, Vector4 *target) {
    Vector4 originValue = zgs_vec_load(origin);
    Vector4 difference = zgs_vec_sub_xyz(originValue, zgs_vec_load(target));
    return zgs_vec_add_xyz(originValue, difference);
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

    mirrorTarget = mirrorAbout(origin, target);

    segX = target->x - mirrorTarget.x;
    segZ = target->z - mirrorTarget.z;
    negSegZ = -segZ;
    segmentT = zgs_console_div(
        (negSegZ * ((mirrorTarget.z - point->z) - segX) - segX * ((mirrorTarget.x - point->x) - negSegZ)),
        (segX * segX - segZ * negSegZ));
    if (0.0f <= segmentT) {
        if (segmentT <= 1.0f) {
            segX = point->x - (mirrorTarget.x + segX * segmentT);
            segZ = point->z - (mirrorTarget.z + segZ * segmentT);
            offsetSquared = segX * segX + segZ * segZ;
            /* the mirror slot holds the origin-to-target vector too */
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

    mirrorTarget = mirrorAbout(origin, target);

    segX = target->x - mirrorTarget.x;
    segZ = target->z - mirrorTarget.z;
    negSegZ = -segZ;
    invDenom = zgs_console_div(1.0f, (segX * segX - segZ * negSegZ));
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

/* Returns 1 when the button mask of the locator shares a bit with the repeated buttons of pad 0 (the pad word of
 * buttons pressed or repeated). */
s32 x3_locatorButtonPressed(LocatorRecord *locator) {
    return (x3_padGetPortData(0)->repeated & locator->buttonMask) != 0;
}

/* Returns 1 when point->y lies inside the height range of the locator, the y of point A +/- halfHeight (both ends
 * included). */
s32 x3_locatorHeightInRange(LocatorRecord *locator, Vector4 *point) {
    f32 center;
    f32 radius;
    f32 coord;
    center = locator->pointA.y;
    radius = locator->halfHeight;
    coord = point->y;
    if ((center + radius) < coord) {
        return 0;
    }
    if (!(coord < (center - radius))) {
        return 1;
    }
    return 0;
}

/* Sets the two points A and B of a locator trigger record (the spawn callers pass the points of the script). */
void x3_locatorRecordSetPoints(LocatorRecord *locator, const Vector4 *sourcePointA, const Vector4 *sourcePointB) {
    zgs_vec_store(&locator->pointA, zgs_vec_load(sourcePointA));
    zgs_vec_store(&locator->pointB, zgs_vec_load(sourcePointB));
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

/* Stores the fan angle and its limit cos(angle / 2) + 1 in the locator. */
void x3_locatorRecordSetFanAngle(LocatorRecord *locator, f32 angle) {
    locator->angle = angle;
    locator->halfAngleWeight = x3_xglCos(angle * 0.5f) + 1.0f;
}

/* Stores the sine and cosine of the facing angle. The original called xglSin without its argument and so stored the
 * sine of whatever the caller's register held, the angle is passed here. */
void x3_locatorRecordSetFacing(LocatorRecord *locator, f32 angle) {
    locator->sinValue = x3_xglSin(angle);
    locator->cosValue = x3_xglCos(angle);
}

/* Sets the half height of the locator. */
void x3_locatorRecordSetHalfHeight(LocatorRecord *locator, f32 extent) {
    locator->halfHeight = extent;
}

s32 x3_fieldAiTalkRunning(void);
void x3_xglVectorScale(Vector4 *destination, const Vector4 *source, float scale);

/* The locator being tested and the talk flag of the frame. */
static struct {
    LocatorRecord *locator;
    s32 talkRunning;
} gLocatorFrame;

/* Stores the locator being tested and the talk bit (fieldAiTalkRunning()) for locatorTriggerTest. */
void x3_locatorFrameSet(LocatorRecord *locator) {
    s32 storedSceneBit;

    gLocatorFrame.locator = locator;
    storedSceneBit = x3_fieldAiTalkRunning();
    gLocatorFrame.talkRunning = storedSceneBit;
}

s32 x3_isPointNearSegmentXZ(Vector4 *segmentStart, Vector4 *segmentEnd, Vector4 *point, f32 radius);
s32 x3_xzDotWithinLimit(Vector4 *firstDirection, Vector4 *secondDirection, f32 threshold);

/* destination.xyz = left.xyz - right.xyz (vsub.xyz), destination.w is left.w.
 *   lqc2 vf1, left / lqc2 vf2, right / vsub.xyz vf1, vf1, vf2 / sqc2 vf1, destination */
static inline void vectorSubtractXYZ(Vector4 *destination, Vector4 *left, Vector4 *right) {
    zgs_vec_store(destination, zgs_vec_sub_xyz(zgs_vec_load(left), zgs_vec_load(right)));
}

// Locator trigger test: returns 1 when the model fires the trigger of kind locator->triggerKind (0..12), 0 otherwise;
// scale is how far ahead of the model, along its facing, the button kinds 2 and 12 look.
s32 x3_locatorTriggerTest(XenoActor *model, Vector4 *previousPosition, f32 scale) {
    LocatorRecord *locator;
    Vector4 direction;
    Vector4 facing;
    Vector4 probe;
    Vector4 heading;

    locator = gLocatorFrame.locator;
    if (gLocatorFrame.talkRunning != 0) {
        return 0;
    }
    switch (locator->triggerKind) {
    case 0: return 0;
    case 1:
        direction.x = model->position.x - previousPosition->x;
        direction.z = model->position.z - previousPosition->z;
        direction.y = direction.w = 0.0f;
        if (!x3_locatorHeightInRange(locator, (Vector4 *)&model->position)) {
            break;
        }
        if (!x3_locatorLineCrossed(&locator->pointA, &locator->pointB, (Vector4 *)&model->position, previousPosition)) {
            break;
        }
        probe.x = locator->sinValue;
        probe.y = 0.0f;
        probe.z = locator->cosValue;
        probe.w = 1.0f;
        facing = probe;
        x3_MMathNormalizeVector2(&direction, &direction);
        if (x3_xzDotWithinLimit(&facing, &direction, locator->halfAngleWeight)) {
            return 1;
        }
        break;
    case 2:
        if (!x3_locatorButtonPressed(locator)) {
            break;
        }
        direction.x = x3_xglSin(model->rotation.y);
        direction.z = x3_xglCos(model->rotation.y);
        direction.y = direction.w = 0.0f;
        probe = zgs_vec_load(&model->position);
        probe.x += direction.x * scale;
        probe.z += direction.z * scale;
        if (!x3_locatorHeightInRange(locator, (Vector4 *)&model->position)) {
            return 0;
        }
        if (!x3_locatorLineCrossed(&locator->pointA, &locator->pointB, (Vector4 *)&model->position, &probe)) {
            break;
        }
        heading.x = locator->sinValue;
        heading.y = 0.0f;
        heading.z = locator->cosValue;
        heading.w = 1.0f;
        facing = heading;
        if (x3_xzDotWithinLimit(&facing, &direction, locator->halfAngleWeight)) {
            return 1;
        }
        break;
    case 12:
        if (!x3_locatorHeightInRange(locator, (Vector4 *)&model->position)) {
            return 0;
        }
        if (!x3_isPointNearSegmentXZ(&locator->pointA, &locator->pointB, (Vector4 *)&model->position,
                                     model->extents.x)) {
            break;
        }
        if (x3_isPointNearSegmentXZ(&locator->pointA, &locator->pointB, previousPosition, model->extents.x)) {
            return 0;
        }
        probe.x = locator->sinValue;
        probe.y = 0.0f;
        probe.z = locator->cosValue;
        probe.w = 1.0f;
        heading = probe;
        direction.x = x3_xglSin(model->rotation.y);
        direction.z = x3_xglCos(model->rotation.y);
        direction.y = direction.w = 0.0f;
        probe = zgs_vec_load(&model->position);
        probe.x += direction.x * scale;
        probe.z += direction.z * scale;
        if (x3_xzDotWithinLimit(&heading, &direction, locator->halfAngleWeight)) {
            return 1;
        }
        break;
    case 3:
        if (!x3_locatorHeightInRange(locator, (Vector4 *)&model->position)) {
            return 0;
        }
        if (x3_isSquaredDistanceOrdered(&locator->pointA, &locator->pointB, (Vector4 *)&model->position,
                                        previousPosition)) {
            return 1;
        }
        break;
    case 4:
        if (!x3_locatorHeightInRange(locator, (Vector4 *)&model->position)) {
            return 0;
        }
        if (!x3_locatorButtonPressed(locator)) {
            break;
        }
        if (x3_isSquaredDistanceAtLeast(&locator->pointA, &locator->pointB, (Vector4 *)&model->position)) {
            return 1;
        }
        break;
    case 5:
        if (!x3_locatorButtonPressed(locator)) {
            break;
        }
        if (!x3_locatorHeightInRange(locator, (Vector4 *)&model->position)) {
            return 0;
        }
        if (!x3_isSquaredDistanceAtLeast(&locator->pointA, &locator->pointB, (Vector4 *)&model->position)) {
            break;
        }
        vectorSubtractXYZ(&heading, &locator->pointA, (Vector4 *)&model->position);
        x3_MMathNormalizeVector2(&heading, &heading);
        direction.x = x3_xglSin(model->rotation.y);
        direction.z = x3_xglCos(model->rotation.y);
        direction.y = direction.w = 0.0f;
        if (x3_xzDotWithinLimit(&heading, &direction, locator->halfAngleWeight)) {
            return 1;
        }
        break;
    case 6:
        if (!x3_locatorHeightInRange(locator, (Vector4 *)&model->position)) {
            return 0;
        }
        if (x3_isSquaredDistanceAtLeast(&locator->pointA, &locator->pointB, (Vector4 *)&model->position)) {
            return 1;
        }
        break;
    case 7:
        if (!x3_locatorHeightInRange(locator, (Vector4 *)&model->position)) {
            return 0;
        }
        if (x3_isPointNearMirroredSegmentOnly(&locator->pointA, &locator->pointB, (Vector4 *)&model->position,
                                              previousPosition)) {
            return 1;
        }
        break;
    case 9:
        if (!x3_locatorHeightInRange(locator, (Vector4 *)&model->position)) {
            return 0;
        }
        if (x3_isPointNearMirroredSegment(&locator->pointA, &locator->pointB, (Vector4 *)&model->position)) {
            return 1;
        }
        break;
    case 8:
        if (!x3_locatorButtonPressed(locator)) {
            break;
        }
        if (!x3_locatorHeightInRange(locator, (Vector4 *)&model->position)) {
            return 0;
        }
        if (!x3_isPointNearMirroredSegment(&locator->pointA, &locator->pointB, (Vector4 *)&model->position)) {
            break;
        }
        probe.x = locator->sinValue;
        probe.y = 0.0f;
        probe.z = locator->cosValue;
        probe.w = 1.0f;
        heading = probe;
        direction.x = x3_xglSin(model->rotation.y);
        direction.z = x3_xglCos(model->rotation.y);
        direction.y = direction.w = 0.0f;
        if (x3_xzDotWithinLimit(&heading, &direction, locator->halfAngleWeight)) {
            return 1;
        }
        break;
    case 10:
        if (!x3_locatorHeightInRange(locator, (Vector4 *)&model->position)) {
            return 0;
        }
        if (x3_isSquaredDistanceOrdered(&locator->pointA, &locator->pointB, previousPosition,
                                        (Vector4 *)&model->position)) {
            return 1;
        }
        break;
    case 11:
        if (!x3_locatorHeightInRange(locator, (Vector4 *)&model->position)) {
            return 0;
        }
        if (x3_isPointNearMirroredSegmentOnly(&locator->pointA, &locator->pointB, previousPosition,
                                              (Vector4 *)&model->position)) {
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
        absX = ZGS_DOUBLE(0.0 - absX);
    }
    absZ = dir1.z;
    if (absZ < 0.0) {
        absZ = ZGS_DOUBLE(0.0 - absZ);
    }
    if (absX > absZ) {
        t = zgs_console_div(((crossOtherSegStart->x + (dir2.x * t)) - crossSegStart->x), dir1.x);
    } else {
        t = zgs_console_div(((crossOtherSegStart->z + (dir2.z * t)) - crossSegStart->z), dir1.z);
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
    segmentRatio = zgs_console_div(((segmentDx * offsetX) + (segmentDz * offsetZ)),
                                   ((segmentDx * segmentDx) + (segmentDz * segmentDz)));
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
void x3_projectPointOntoSegment(Vector4 *projected, Vector4 *segmentEndpointA, Vector4 *segmentEndpointB,
                                Vector4 *point) {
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
    t = zgs_console_div(
        ((projectSegmentDx * (point->x - projectStartX)) + (projectSegmentDz * (point->z - projectStartZ))),
        ((projectSegmentDx * projectSegmentDx) + (projectSegmentDz * projectSegmentDz)));
    projectPointX = (projectSegmentDx * t) + projectStartX;
    projected->x = projectPointX;
    projectPointZ = (projectSegmentDz * t) + segmentEndpointA->z;
    projected->z = projectPointZ;
    projectPointY = point->y;
    projected->w = 1.0f;
    projected->y = projectPointY;
}

/* Writes the centroid of a random triangle of the mesh to destination (the sum of its three vertices scaled by 1/3). */
void x3_walkMeshRandomTriangleCentroid(Vector4 *destination, MapRecordGroup *mesh) {
    Vector4 vertexSum;
    MapRecord *triangle;
    Vector4 *vertices;
    Vector4 *vertexB;
    Vector4 *vertexC;

    if (mesh == 0) {
        return;
    }
    triangle = &mesh->records[x3_xglSRand() % mesh->recordCount];
    vertices = mesh->vertices;
    vertexB = &vertices[triangle->vertexIndex[1]];
    vertexSum = vertices[triangle->vertexIndex[0]];
    /* lqc2 vf1, vertexSum / lqc2 vf2, vertexB / vadd.xyz vf1, vf1, vf2 / sqc2 vf1, vertexSum */
    vertexSum = zgs_vec_add_xyz(vertexSum, zgs_vec_load(vertexB));
    vertexC = &vertices[triangle->vertexIndex[2]];
    /* the same four steps with vertexC */
    vertexSum = zgs_vec_add_xyz(vertexSum, zgs_vec_load(vertexC));
    x3_xglVectorScale(destination, &vertexSum, 0.33333334f);
}

/* Returns 1 when the squared XZ distance between the two vectors exceeds radius squared (radius > 0). */
s32 x3_isOutsideRadiusXZ(const Vector4 *targetPosition, const Vector4 *objectPosition, f32 radius) {
    Vector4 difference;
    f32 distanceSquared;

    if (radius <= 0.0f) {
        return 0;
    }
    /* lqc2 vf1, target / lqc2 vf2, object / vsub.xyzw vf11, vf1, vf2 / vmul.xyz vf11, vf11, vf11 /
     * vaddz.x vf11, vf11, vf11z / qmfc2.ni $8, vf11 (x) */
    difference = zgs_vec_sub(zgs_vec_load(targetPosition), zgs_vec_load(objectPosition));
    difference = zgs_vec_mul_xyz(difference, difference);
    distanceSquared = difference.x + difference.z;
    if ((radius * radius) < distanceSquared) {
        return 1;
    }
    return 0;
}

/* Returns 1 when the squared 3D distance between the two vectors exceeds radius squared (radius > 0). */
s32 x3_isOutsideRadius3D(const Vector4 *targetPosition, const Vector4 *objectPosition, f32 radius) {
    Vector4 difference;
    Vector4 squared;
    f32 distanceSquared;

    if (radius <= 0.0f) {
        return 0;
    }
    /* lqc2 vf1, target / lqc2 vf2, object / vsub.xyzw vf11, vf1, vf2 / vmul.xyz vf11, vf11, vf11 /
     * vaddz.x vf11, vf11, vf11z / vaddy.x vf11, vf11, vf11y / qmfc2.ni $8, vf11 (x) */
    difference = zgs_vec_sub(zgs_vec_load(targetPosition), zgs_vec_load(objectPosition));
    squared = zgs_vec_mul_xyz(difference, difference);
    distanceSquared = (squared.x + squared.z) + squared.y;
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

/* Returns 1 when point lies inside the ellipse centred at factors->x/z, turned by angle, with radii scale and
   aspect * scale. */
s32 x3_isPointInsideRotatedEllipse(Vector4 *point, PlanarFactors *factors, f32 angle) {
    Vector4 pointOffset = {0.0f, 0.0f, 0.0f, 0.0f};
    Vector4 rotatedOffset;
    f32 heading;
    f32 offsetSquared;
    f32 rotatedSquared;

    pointOffset.x = factors->x;
    pointOffset.z = factors->z;
    /* lqc2 vf1, point / lqc2 vf2, pointOffset / vsub.xyz vf1, vf1, vf2 / sqc2 vf1, pointOffset */
    pointOffset = zgs_vec_sub_xyz(zgs_vec_load(point), zgs_vec_load(&pointOffset));

    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotY(-angle);
    x3_xglMatrixStackMulVector(&rotatedOffset, &pointOffset);
    rotatedOffset.x = rotatedOffset.x * factors->aspect;
    heading = atan2f(rotatedOffset.z, rotatedOffset.x);
    rotatedOffset.x = factors->scale * x3_xglCos(heading);
    rotatedOffset.z = factors->aspect * factors->scale * x3_xglSin(heading);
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
    Vector4 boxSquared;
    Vector4 difference;
    Vector4 differenceSquared;

    /* lqc2 vf20, box / lqc2 vf1, selfCenter / lqc2 vf2, otherCenter / vmul.xyzw vf21, vf20, vf20 /
     * vsub.xyz vf11, vf1, vf2 / vmul.xyz vf12, vf11, vf11 / vaddz.x vf12, vf12, vf12z / vaddx.x vf21, vf0, vf12x /
     * sqc2 vf21, localOffset (x is the squared distance, w the squared w of the box) */
    boxSquared = zgs_vec_mul(zgs_vec_load(box), zgs_vec_load(box));
    difference = zgs_vec_sub_xyz(zgs_vec_load(selfCenter), zgs_vec_load(otherCenter));
    differenceSquared = zgs_vec_mul_xyz(difference, difference);
    localOffset = boxSquared;
    localOffset.x = 0.0f + (differenceSquared.x + differenceSquared.z);
    if (localOffset.w < localOffset.x) {
        return 0;
    }
    /* sqc2 vf11, localOffset */
    localOffset = difference;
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
   and turned by angle, in the direction of base, out->y is base->y. */
void x3_positionOnRotatedEllipse(Vector4 *outPosition, Vector4 *basePosition, Vector4 *ellipseParam, f32 angle) {
    Vector4 paramOffset = {0.0f, 0.0f, 0.0f, 0.0f};
    Vector4 rotatedOffset;
    f32 heading;
    f32 sinHeading;

    paramOffset.x = ellipseParam->x;
    paramOffset.z = ellipseParam->y;
    /* lqc2 vf1, base / lqc2 vf2, paramOffset / vsub.xyz vf1, vf1, vf2 / sqc2 vf1, paramOffset */
    paramOffset = zgs_vec_sub_xyz(zgs_vec_load(basePosition), zgs_vec_load(&paramOffset));
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotY(-angle);
    x3_xglMatrixStackMulVector(&rotatedOffset, &paramOffset);
    rotatedOffset.x = rotatedOffset.x * ellipseParam->w;
    heading = atan2f(rotatedOffset.z, rotatedOffset.x);
    rotatedOffset.x = ellipseParam->z * x3_xglCos(heading);
    sinHeading = x3_xglSin(heading);
    rotatedOffset.y = 0.0f;
    rotatedOffset.z = ellipseParam->w * ellipseParam->z * sinHeading;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotY(angle);
    x3_xglMatrixStackMulVector(outPosition, &rotatedOffset);
    outPosition->x = outPosition->x + ellipseParam->x;
    outPosition->z = outPosition->z + ellipseParam->y;
    outPosition->y = basePosition->y;
}

/* Computes the XZ angle of vecA - vecB with atan2f, the result is discarded. */
void x3_vecDiffAngleXZ(void *vecA, void *vecB) {
    Vector4 deltaVec;

    /* lqc2 vf1, vecA / lqc2 vf2, vecB / vsub.xyz vf1, vf1, vf2 / sqc2 vf1, deltaVec */
    deltaVec = zgs_vec_sub_xyz(zgs_vec_load(vecA), zgs_vec_load(vecB));
    atan2f(deltaVec.z, deltaVec.x);
}
