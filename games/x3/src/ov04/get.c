/*
 * OV04 geometry and random helpers (HaKox). One file mixing functions that X1 keeps in get.c and outer_product.c:
 * distances and angles, approach steps, random numbers, parabolic paths, sector and line-crossing tests.
 */
#include "common.h"
#include "shared.h"
#include "ov04/board.h"
#include "ov04/main_calls.h"
#include "ov04/libc.h"
#include "vu0_macro.h"
#include "ov04/get.h"

unsigned short x3_xglSRand(void);
float x3_xglFRand(void);
void x3_xglVectorInner(float *destination, const Vector4 *left, const Vector4 *right);
void x3_xglVectorOuter(Vector4 *destination, const Vector4 *first, const Vector4 *second);
void x3_xglVectorLength(float *destination, const Vector4 *vector);
void x3_xglVectorNormal(Vector4 *destination, const Vector4 *source);

/* Half and full turn of the angle values used by the angle helpers of this file. */
#define GET_PI 3.1415927f

#define GET_TWO_PI 6.2831855f

/* Distance between two points in the XZ plane (height ignored). */
float x3_Get_Distance(const Vector4 *fromPoint, const Vector4 *toPoint) {
    float fromX = fromPoint->x;
    float fromZ = fromPoint->z;

    return __builtin_sqrtf((toPoint->x - fromX) * (toPoint->x - fromX) + (toPoint->z - fromZ) * (toPoint->z - fromZ));
}

/* Distance between two points in 3D. */
float x3_Get_Distance3D(const Vector4 *fromPoint, const Vector4 *toPoint) {
    float fromX = fromPoint->x;
    float fromY = fromPoint->y;
    float fromZ = fromPoint->z;

    return __builtin_sqrtf((toPoint->x - fromX) * (toPoint->x - fromX) + (toPoint->y - fromY) * (toPoint->y - fromY) +
                           (toPoint->z - fromZ) * (toPoint->z - fromZ));
}

/* Heading of the vector from fromPoint to toPoint in the XZ plane (atan2 of x and z). */
float x3_Get_Angle(const Vector4 *fromPoint, const Vector4 *toPoint) {
    return atan2f(toPoint->x - fromPoint->x, toPoint->z - fromPoint->z);
}

/* Heading from fromPoint to toPoint minus baseAngle, wrapped once into [-pi, pi]. */
f32 x3_Get_Angle_Difference(const Vector4 *fromPoint, const Vector4 *toPoint, f32 baseAngle) {
    f32 difference;

    difference = x3_Get_Angle(fromPoint, toPoint) - baseAngle;
    if (difference < -GET_PI) {
        difference += GET_TWO_PI;
    }
    if (difference > GET_PI) {
        difference -= GET_TWO_PI;
    }
    return difference;
}

/* Wraps angle into [-pi, pi) by adding or subtracting full turns. */
float x3_Get_Decimal_Surplus_for_Radius(float angle) {
    if (angle <= 0.0f) {
        float negativePi = -GET_PI;

        if (angle < negativePi) {
            do {
                angle += GET_TWO_PI;
            } while (angle < negativePi);
        }
    } else {
        while (GET_PI <= angle) {
            angle -= GET_TWO_PI;
        }
    }
    return angle;
}

/* Writes basePosition plus offsetZ along Z, rotated by rotationX then rotationY, to rotatedPoint (GS matrix stack). */
void x3_Get_Point_By_Rotation(const Vector4 *basePosition, Vector4 *rotatedPoint, f32 rotationX, f32 rotationY,
                              f32 offsetZ) {
    Matrix4 matrix;
    Vector4 zOffsetVector;
    /* kept: the x, y, z temporaries decide the order of the matrix loads and stores. */
    f32 x;
    f32 y;
    f32 z;

    zOffsetVector.w = 1.0f;
    zOffsetVector.z = offsetZ;
    zOffsetVector.x = 0;
    zOffsetVector.y = 0;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackTrans(basePosition);
    x3_xglMatrixStackRotY(rotationY);
    x3_xglMatrixStackRotX(rotationX);
    x3_xglMatrixStackTrans(&zOffsetVector);
    x3_xglMatrixStackSave(matrix);
    x = matrix[3][0];
    y = matrix[3][1];
    z = matrix[3][2];
    rotatedPoint->z = z;
    rotatedPoint->y = y;
    rotatedPoint->x = x;
}

/* Writes the point length units from startPoint along angle in the XZ plane; y and w are copied from startPoint. */
void x3_Get_Point_By_AngleLength(const Vector4 *startPoint, Vector4 *endPoint, float angle, float length) {
    endPoint->x = startPoint->x + sinf(angle) * length;
    endPoint->y = startPoint->y;
    endPoint->z = startPoint->z + cosf(angle) * length;
    endPoint->w = startPoint->w;
}

/* Writes the point at arc length arcLength from orbitPoint along the circle around orbitCenter through orbitPoint.
   The angle step is arcLength / radius; y and w are copied from orbitPoint. */
void x3_Get_Point_On_Orbit(Vector4 *orbitCenter, Vector4 *orbitPoint, Vector4 *pointOnOrbit, f32 arcLength) {
    f32 radius;
    f32 circumference;
    f32 angle;

    radius = x3_Get_Distance(orbitCenter, orbitPoint);
    circumference = 2.0f * radius * GET_PI;
    angle = x3_Get_Angle(orbitCenter, orbitPoint) + (zgs_console_div((arcLength * GET_TWO_PI), circumference));
    pointOnOrbit->x = orbitCenter->x + (sinf(angle) * radius);
    pointOnOrbit->y = orbitPoint->y;
    pointOnOrbit->z = orbitCenter->z + (cosf(angle) * radius);
    pointOnOrbit->w = orbitPoint->w;
}

/* Moves approachFrom toward approachTo by one stepDivisor-th of the remaining distance (returns approachFrom when
 * equal). */
f32 x3_floatApproach(f32 approachFrom, f32 approachTo, f32 stepDivisor) {
    if (approachFrom == approachTo) {
        return approachFrom;
    }
    return approachFrom + (zgs_console_div((approachTo - approachFrom), stepDivisor));
}

/* Moves the angle currentAngle toward targetAngle by one divisor-th of the shorter turn, wrapping the new angle into
 * [-pi, pi). */
f32 x3_angleApproach(f32 currentAngle, f32 targetAngle, f32 divisor) {
    if (currentAngle == targetAngle) {
        return currentAngle;
    }
    targetAngle -= currentAngle;
    if (__builtin_fabsf(targetAngle) < GET_PI) {
        currentAngle += zgs_console_div(targetAngle, divisor);
    } else if (targetAngle < -GET_PI) {
        currentAngle += zgs_console_div((targetAngle + GET_TWO_PI), divisor);
    } else {
        currentAngle -= zgs_console_div((GET_TWO_PI - targetAngle), divisor);
    }
    if (currentAngle <= -GET_PI) {
        currentAngle += GET_TWO_PI;
    }
    if (currentAngle >= GET_PI) {
        currentAngle -= GET_TWO_PI;
    }
    return currentAngle;
}

/* angleApproach that also gives the direction of the turn (1, -1 or 0 when there is none). */
f32 x3_angleApproachTurn(s16 *direction, f32 currentAngle, f32 targetAngle, f32 divisor) {
    f32 difference;
    f32 approachedAngle;
    s16 turnSign;

    *direction = 0;
    if (currentAngle == targetAngle) {
        return currentAngle;
    }
    difference = targetAngle - currentAngle;
    if (__builtin_fabsf(difference) < GET_PI) {
        approachedAngle = currentAngle + zgs_console_div(difference, divisor);
        turnSign = -1;
        if (currentAngle < targetAngle) {
            turnSign = 1;
        }
    } else if (difference < -GET_PI) {
        turnSign = -1;
        approachedAngle = currentAngle + zgs_console_div((difference + GET_TWO_PI), divisor);
    } else {
        turnSign = 1;
        approachedAngle = currentAngle - zgs_console_div((GET_TWO_PI - difference), divisor);
    }
    if (approachedAngle <= -GET_PI) {
        approachedAngle += GET_TWO_PI;
    }
    *direction = turnSign;
    if (approachedAngle >= GET_PI) {
        approachedAngle -= GET_TWO_PI;
    }
    return approachedAngle;
}

/* The larger of leftValue and rightValue, but never above limit. */
int x3_intMaxCapped(int leftValue, int rightValue, int limit) {
    s32 larger;

    larger = leftValue;
    if (leftValue < rightValue) {
        larger = rightValue;
    }
    return (limit < larger) ? limit : larger;
}

/* Cross product a x b written to crossProduct. The temporary's w is never set, so crossProduct->w gets whatever it
 * held. */
void x3_OuterProduct(const Vector4 *a, const Vector4 *b, Vector4 *crossProduct) {
    DoublewordAlignedVector4 cross;

    cross.x = a->y * b->z - a->z * b->y;
    cross.y = a->z * b->x - a->x * b->z;
    cross.z = a->x * b->y - a->y * b->x;
    *crossProduct = cross;
}

/* Random integer from minimum to maximum inclusive, drawn with xglSRand. */
int x3_Get_Rnd(int minimum, int maximum) {
    return minimum + x3_xglSRand() % (maximum - minimum + 1);
}

/* Random value between minimum and maximum (xglFRand), converted to int by the return type. */
int x3_Get_RndFloatRange(float minimum, float maximum) {
    return minimum + (x3_xglFRand() * (maximum - minimum));
}

/* Value from lowBound to highBound, taken from the fractional part of the position sum of actor slot 0. */
s32 x3_actorPositionSeededRange(f32 lowBound, f32 highBound) {
    f32 seedPositionSum;

    seedPositionSum = x3_gMovingActorSlots.slots[0].position.vector.x + x3_gMovingActorSlots.slots[0].position.vector.z;
    return lowBound + ((seedPositionSum - (int)seedPositionSum) * (highBound - lowBound));
}

/* Point pointIndex steps of pointCount from fromPoint toward toPoint; the last step is toPoint itself. w is 1. */
void x3_Get_MiddlePoint(const Vector4 *fromPoint, const Vector4 *toPoint, short pointIndex, short pointCount,
                        Vector4 *interpolated) {
    if (pointIndex == pointCount) {
        interpolated->x = toPoint->x;
        interpolated->y = toPoint->y;
        interpolated->z = toPoint->z;
        interpolated->w = 1.0f;
    } else {
        interpolated->x = fromPoint->x + zgs_console_div((toPoint->x - fromPoint->x) * pointIndex, pointCount);
        interpolated->y = fromPoint->y + zgs_console_div((toPoint->y - fromPoint->y) * pointIndex, pointCount);
        interpolated->z = fromPoint->z + zgs_console_div((toPoint->z - fromPoint->z) * pointIndex, pointCount);
        interpolated->w = 1.0f;
    }
}

/* Get_MiddlePoint with an arc: only y gets height * (1 - ((midpoint - index) / midpoint)^2) added (midpoint = count /
 * 2). */
void x3_Get_MiddlePoint_Parabora(const Vector4 *startPoint, const Vector4 *endPoint, short arcStepIndex,
                                 short arcStepCount, float height, Vector4 *arcPoint) {
    int midpoint = arcStepCount / 2;
    int delta = midpoint - arcStepIndex;
    float heightReduction = zgs_console_div(height * (delta * delta), (midpoint * midpoint));
    height -= heightReduction;

    if (arcStepIndex == arcStepCount) {
        arcPoint->x = endPoint->x;
        arcPoint->y = endPoint->y;
        arcPoint->z = endPoint->z;
        arcPoint->w = endPoint->w;
    } else {
        arcPoint->x = startPoint->x + zgs_console_div((endPoint->x - startPoint->x) * arcStepIndex, arcStepCount);
        arcPoint->y =
            startPoint->y + zgs_console_div((endPoint->y - startPoint->y) * arcStepIndex, arcStepCount) + height;
        arcPoint->z = startPoint->z + zgs_console_div((endPoint->z - startPoint->z) * arcStepIndex, arcStepCount);
        arcPoint->w = startPoint->w + zgs_console_div((endPoint->w - startPoint->w) * arcStepIndex, arcStepCount);
    }
}

/* Value from arcStartValue toward arcEndValue over arcStepCount steps, plus the parabolic lift at arcStepIndex; the
 * last step gives arcEndValue. */
float x3_Get_ParaboraValue(float arcStartValue, float arcEndValue, short arcStepIndex, short arcStepCount,
                           float height) {
    int midpoint = arcStepCount / 2;
    int delta = midpoint - arcStepIndex;
    float heightReduction = zgs_console_div(height * (delta * delta), (midpoint * midpoint));
    height -= heightReduction;

    if (arcStepIndex == arcStepCount) {
        return arcEndValue;
    }
    return arcStartValue + zgs_console_div((arcEndValue - arcStartValue) * arcStepIndex, arcStepCount) + height;
}

/* Sets stepVector to length units along the XZ direction from fromPoint to toPoint (y is 0, w is 1). */
void x3_Get_One_Step(float length, const Vector4 *fromPoint, const Vector4 *toPoint, Vector4 *stepVector) {
    float stepX = toPoint->x - fromPoint->x;
    float stepZ = toPoint->z - fromPoint->z;
    float inverseDistance = zgs_console_div(1.0f, x3_Get_Distance(fromPoint, toPoint));

    stepVector->x = stepX * inverseDistance * length;
    stepVector->y = 0.0f;
    stepVector->z = stepZ * inverseDistance * length;
    stepVector->w = 1.0f;
}

/* Whether angle lies in the sector from..to, after normalising the three angles with
   Get_Decimal_Surplus_for_Radius; a sector spanning a full turn or more contains every angle. */
int x3_Check_Angle(float angle, float fromAngle, float toAngle) {
    double sectorSpan = toAngle - fromAngle;
    int inside;

    if (sectorSpan < 0.0) {
        sectorSpan = -sectorSpan;
    }
    if (sectorSpan >= GET_TWO_PI) {
        return 1;
    }

    fromAngle = x3_Get_Decimal_Surplus_for_Radius(fromAngle);
    toAngle = x3_Get_Decimal_Surplus_for_Radius(toAngle);
    angle = x3_Get_Decimal_Surplus_for_Radius(angle);
    if (fromAngle <= toAngle) {
        if (fromAngle <= angle) {
            return angle <= toAngle;
        }
        return 0;
    }
    if (fromAngle <= angle) {
        return 1;
    }
    inside = 0;
    if (angle <= toAngle) {
        inside = 1;
    }
    return inside;
}

/* A holder whose point sits at offset 0x30; bytes before it are not modeled. */
typedef struct PointHolder {
    unsigned char unmodeled_00[0x30];
    Vector4 point;
} PointHolder;

/* Copies the point of pointHolder into copiedPoint with w set to 1. */
void x3_vectorCopyPoint(const PointHolder *pointHolder, Vector4 *copiedPoint) {
    float pointZ;

    copiedPoint->x = pointHolder->point.x;
    copiedPoint->y = pointHolder->point.y;
    pointZ = pointHolder->point.z;
    copiedPoint->w = 1.0f;
    copiedPoint->z = pointZ;
}

typedef struct PoseMatrix {
    float matrix[4][4];
} PoseMatrix;

/* Euler angles of a 4x4 pose matrix: x = asin(m[2][1]), y = atan2(m[2][0], m[2][2]), z = roll; w is 1. */
void x3_poseMatrixEulerAngles(const PoseMatrix *pose, Vector4 *angles) {
    float roll;
    float cosineSquared = 1.0f - pose->matrix[2][1] * pose->matrix[2][1];

    if (pose->matrix[1][1] >= 0.0f) {
        double sine = pose->matrix[0][1];

        roll = zgs_console_asin(ZGS_DOUBLE_TO_FLOAT(sine / sqrt(cosineSquared)));
    } else {
        double sine = pose->matrix[0][1];

        roll = GET_PI - zgs_console_asin(ZGS_DOUBLE_TO_FLOAT(sine / sqrt(cosineSquared)));
    }
    angles->x = zgs_console_asin(pose->matrix[2][1]);
    angles->y = atan2f(pose->matrix[2][0], pose->matrix[2][2]);
    angles->w = 1.0f;
    angles->z = roll;
}

/* 1 when the heights of two actors overlap, else 0. */
f32 x3_actorsOverlapVertically(s32 firstActor, s32 secondActor) {
    f32 firstPosition = x3_gMovingActorSlots.slots[firstActor].position.vector.y;
    f32 secondPosition = x3_gMovingActorSlots.slots[secondActor].position.vector.y;
    f32 firstMaximum = firstPosition + x3_gMovingActorSlots.slots[firstActor].extent.vector.y;
    f32 secondMaximum = secondPosition + x3_gMovingActorSlots.slots[secondActor].extent.vector.y;

    if (firstMaximum < secondPosition) {
        return 0.0f;
    }
    if (secondMaximum < firstPosition) {
        return 0.0f;
    }
    return 1.0f;
}

/* 1 when the closed ranges [leftMin, leftMax] and [rightMin, rightMax] overlap, else 0. */
s32 x3_Check_RangeOverlap(f32 leftMin, f32 leftMax, f32 rightMin, f32 rightMax) {
    s32 overlaps;

    overlaps = 0;
    if (!(leftMax < rightMin)) {
        if (!(rightMax < leftMin)) {
            overlaps = 1;
        }
    }
    return overlaps;
}

/* The quad has four edges; each edge midpoint is step 1 of 2 along the edge (Get_MiddlePoint). */
#define QUAD_EDGE_COUNT 4
#define QUAD_EDGE_MIDPOINT_STEP 1
#define QUAD_EDGE_STEP_COUNT 2

/* True when the origin sees the midpoint of each edge of the quad (cornerA..cornerD) without that
   ray crossing another edge: the four midpoints are tested against the three other edges. */
int x3_quadEdgesVisible(const Vector4 *origin, const Vector4 *cornerA, const Vector4 *cornerB, const Vector4 *cornerC,
                        const Vector4 *cornerD) {
    Vector4 edgeMidpoints[QUAD_EDGE_COUNT];

    x3_Get_MiddlePoint(cornerA, cornerB, QUAD_EDGE_MIDPOINT_STEP, QUAD_EDGE_STEP_COUNT, &edgeMidpoints[0]);
    x3_Get_MiddlePoint(cornerB, cornerC, QUAD_EDGE_MIDPOINT_STEP, QUAD_EDGE_STEP_COUNT, &edgeMidpoints[1]);
    x3_Get_MiddlePoint(cornerC, cornerD, QUAD_EDGE_MIDPOINT_STEP, QUAD_EDGE_STEP_COUNT, &edgeMidpoints[2]);
    x3_Get_MiddlePoint(cornerD, cornerA, QUAD_EDGE_MIDPOINT_STEP, QUAD_EDGE_STEP_COUNT, &edgeMidpoints[3]);

    if (x3_Check_CrossingOver(origin, &edgeMidpoints[0], cornerB, cornerC) == 1) {
        return 0;
    }
    if (x3_Check_CrossingOver(origin, &edgeMidpoints[0], cornerC, cornerD) == 1) {
        return 0;
    }
    if (x3_Check_CrossingOver(origin, &edgeMidpoints[0], cornerD, cornerA) == 1) {
        return 0;
    }
    if (x3_Check_CrossingOver(origin, &edgeMidpoints[1], cornerC, cornerD) == 1) {
        return 0;
    }
    if (x3_Check_CrossingOver(origin, &edgeMidpoints[1], cornerD, cornerA) == 1) {
        return 0;
    }
    if (x3_Check_CrossingOver(origin, &edgeMidpoints[1], cornerA, cornerB) == 1) {
        return 0;
    }
    if (x3_Check_CrossingOver(origin, &edgeMidpoints[2], cornerD, cornerA) == 1) {
        return 0;
    }
    if (x3_Check_CrossingOver(origin, &edgeMidpoints[2], cornerA, cornerB) == 1) {
        return 0;
    }
    if (x3_Check_CrossingOver(origin, &edgeMidpoints[2], cornerB, cornerC) == 1) {
        return 0;
    }
    if (x3_Check_CrossingOver(origin, &edgeMidpoints[3], cornerA, cornerB) == 1) {
        return 0;
    }
    if (x3_Check_CrossingOver(origin, &edgeMidpoints[3], cornerB, cornerC) == 1) {
        return 0;
    }
    return x3_Check_CrossingOver(origin, &edgeMidpoints[3], cornerC, cornerD) != 1;
}

/* Vector in the plane of triangle ABC, perpendicular to edge AB: (B - A) x ((B - A) x (C - A)). */
void x3_CalcVerticalVector(const Vector4 *vertexA, const Vector4 *vertexB, const Vector4 *vertexC, Vector4 *vertical) {
    Vector4 firstEdge;
    Vector4 secondEdge;
    Vector4 normal;

    Vu0SubVectorXYZ(&firstEdge, vertexB, vertexA);
    Vu0SubVectorXYZ(&secondEdge, vertexC, vertexA);
    x3_xglVectorOuter(&normal, &firstEdge, &secondEdge);
    x3_xglVectorOuter(vertical, &firstEdge, &normal);
}

/* Signed distance from vertexC to line AB, measured along the normalised vertical vector of triangle ABC. */
float x3_CalcLength(const Vector4 *vertexA, const Vector4 *vertexB, const Vector4 *vertexC) {
    Vector4 vertical;
    Vector4 vertexAFromC;
    float length;

    x3_CalcVerticalVector(vertexA, vertexB, vertexC, &vertical);
    x3_xglVectorNormal(&vertical, &vertical);
    Vu0SubVectorXYZ(&vertexAFromC, vertexA, vertexC);
    x3_xglVectorInner(&length, &vertical, &vertexAFromC);
    return length;
}

/* Sides of a point against a directed line (CheckPointLine). */
#define SIDE_ON_LINE 0
#define SIDE_LEFT 1
#define SIDE_RIGHT 2

/* Side of the XZ directed line first->second that point lies on: 1 left (cross > 0), 2 right (cross < 0), 0 on the
 * line. */
int x3_CheckPointLine(const Vector4 *lineStart, const Vector4 *lineEnd, const Vector4 *point) {
    Vector4 lineDelta;
    Vector4 pointDelta;
    float cross;
    float lineStartX = lineStart->x;
    int side = SIDE_LEFT;

    lineDelta.x = lineEnd->x - lineStartX;
    pointDelta.x = point->x - lineStartX;
    lineDelta.z = lineEnd->z - lineStart->z;
    pointDelta.z = point->z - lineStart->z;
    cross = lineDelta.x * pointDelta.z - lineDelta.z * pointDelta.x;

    if (!(0.0f < cross)) {
        if (cross < 0.0f) {
            side = SIDE_RIGHT;
        } else {
            side = SIDE_ON_LINE;
        }
    }
    return side;
}

/* 1 when segment firstLineStart-firstLineEnd and segment secondLineStart-secondLineEnd cross, else 0. */
int x3_Check_CrossingOver(const Vector4 *firstLineStart, const Vector4 *firstLineEnd, const Vector4 *secondLineStart,
                          const Vector4 *secondLineEnd) {
    int firstStartSide = x3_CheckPointLine(firstLineStart, firstLineEnd, secondLineStart);
    int firstEndSide = x3_CheckPointLine(firstLineStart, firstLineEnd, secondLineEnd);

    if (firstStartSide != firstEndSide) {
        int secondStartSide = x3_CheckPointLine(secondLineStart, secondLineEnd, firstLineStart);
        int secondEndSide = x3_CheckPointLine(secondLineStart, secondLineEnd, firstLineEnd);

        if (secondStartSide != secondEndSide) {
            return 1;
        }
    }
    return 0;
}

/* Moves from vertexC along the direction to lineEnd, scaled by CalcLength(A, B, C) over the projection of that
   direction on the triangle normal, and writes the result to crossPoint. */
void x3_CalcCrossPoint(const Vector4 *vertexA, const Vector4 *vertexB, const Vector4 *vertexC, const Vector4 *lineEnd,
                       Vector4 *crossPoint) {
    Vector4 normal;
    /* kept: one reused pair, [1] = plane length, then the length of crossPoint; [0] = dot product, then the scale
     * ratio. */
    float intersectionScale[2];

    intersectionScale[1] = x3_CalcLength(vertexA, vertexB, vertexC);
    x3_CalcVerticalVector(vertexA, vertexB, vertexC, &normal);
    x3_xglVectorNormal(&normal, &normal);
    Vu0SubVectorXYZ(crossPoint, lineEnd, vertexC);
    x3_xglVectorInner(&intersectionScale[0], crossPoint, &normal);
    intersectionScale[0] = zgs_console_div(intersectionScale[1], intersectionScale[0]);
    x3_xglVectorLength(&intersectionScale[1], crossPoint);
    x3_xglVectorNormal(crossPoint, crossPoint);
    crossPoint->x *= intersectionScale[0] * intersectionScale[1];
    crossPoint->y *= intersectionScale[0] * intersectionScale[1];
    crossPoint->z *= intersectionScale[0] * intersectionScale[1];
    Vu0AddVector(crossPoint, crossPoint, vertexC);
}

/* 1 when the circle (center, radius) reaches the segment lineStart-lineEnd; the test uses the closest point of the
 * segment's line. */
int x3_CheckCrossCircle(const Vector4 *lineStart, const Vector4 *lineEnd, const Vector4 *center, float radius) {
    Vector4 middle;
    Vector4 direction;
    float projectionX;
    float halfLength;
    float centerAlong;
    float x;
    float z;
    int crossesCircle;

    direction.x = lineEnd->x - lineStart->x;
    direction.y = 0.0f;
    direction.z = lineEnd->z - lineStart->z;
    direction.w = 1.0f;
    /* kept: the __builtin_ calls emit the original scalar FPU operations; library calls differ. */
    halfLength = __builtin_sqrtf(direction.x * direction.x + direction.z * direction.z) * 0.5f;
    x3_xglVectorNormal(&direction, &direction);
    halfLength += radius;
    crossesCircle = 0;
    middle.x = lineStart->x + (lineEnd->x - lineStart->x) * 0.5f;
    middle.z = lineStart->z + (lineEnd->z - lineStart->z) * 0.5f;
    x = center->x - middle.x;
    z = center->z - middle.z;
    centerAlong = x * direction.x + z * direction.z;
    if (!(halfLength < __builtin_fabsf(centerAlong))) {
        projectionX = centerAlong * direction.x;
        x = center->x - (projectionX + middle.x);
        z = center->z - (centerAlong * direction.z + middle.z);
        crossesCircle = x * x + z * z < radius * radius;
    }
    return crossesCircle;
}
