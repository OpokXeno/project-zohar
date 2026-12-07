#include "common.h"
#include "main/balloonTail.h"
#include "shared.h"

/* Port: the state holds Corner values where the original held 16-byte blocks, the balloon rectangle is the four floats
 * (left, top, right, bottom) and the speaker point is a Corner. The tail geometry is plain 2D float math. */

s32 x3_balloonBoxContains(const Corner *point);
s32 x3_balloonBoxEdgeHit(Corner *edgePoint, s32 *edgeIndex, const Corner *startPoint, s32 scanSide);
void x3_balloonTailPairInset(Corner *cornerPair, const Corner *sourceCorner, s32 edgeSide);
void x3_balloonTailEndpointInset(Corner *edgeSegment, s32 edgeSide, s32 shortPush);
void x3_balloonBoxSet(const f32 *bounds);
s32 x3_balloonTailEdgeIsRightOrBottom(s32 mode);

/* Builds the balloon tail state for a speaker point outside the balloon box (the balloon rectangle is balloonRect):
 * when the gate edge (balloonBoxEdgeHit, scanSide 1) is hit, it sets the primary, gate and secondary destinations and
 * their results, copies the source and sets valid to 1, otherwise valid is 0. Returns valid. */
s32 x3_balloonTailStateBuild(BalloonTailState *tailState, const f32 *balloonRect, const Corner *speakerPoint,
                             s32 tailKind) {
    s32 primaryValue;
    s32 gateValue;
    s32 secondaryValue;

    memset(tailState, 0, sizeof(*tailState));
    tailState->tailKind = tailKind;
    if (speakerPoint != 0) {
        x3_balloonBoxSet(balloonRect);
        if (x3_balloonBoxContains(speakerPoint) == 0) {
            if (x3_balloonBoxEdgeHit(&tailState->gateSource, &gateValue, speakerPoint, 1) != 0) {
                x3_balloonBoxEdgeHit(&tailState->primarySource, &primaryValue, speakerPoint, 0);
                x3_balloonBoxEdgeHit(&tailState->secondarySource, &secondaryValue, speakerPoint, 2);
                x3_balloonTailPairInset(tailState->primaryDest, &tailState->primarySource, primaryValue);
                x3_balloonTailEndpointInset(tailState->primaryDest, primaryValue, 0);
                x3_balloonTailPairInset(tailState->gateDest, &tailState->gateSource, gateValue);
                x3_balloonTailEndpointInset(tailState->gateDest, gateValue, 1);
                x3_balloonTailPairInset(tailState->secondaryDest, &tailState->secondarySource, secondaryValue);
                x3_balloonTailEndpointInset(tailState->secondaryDest, secondaryValue, 0);
                tailState->primaryResult = x3_balloonTailEdgeIsRightOrBottom(primaryValue);
                tailState->secondaryResult = x3_balloonTailEdgeIsRightOrBottom(secondaryValue);
                tailState->sourceSnapshot = *speakerPoint;
                tailState->valid = 1;
                return 1;
            }
        }
    }
    tailState->valid = 0;
    return 0;
}

Corner x3_gBalloonBoxCorners[6];

/* 1 when the point lies inside the box spanned by gBalloonBoxCorners[0] and [2]. */
s32 x3_balloonBoxContains(const Corner *point) {
    if (point->x < x3_gBalloonBoxCorners[0].x) {
        return 0;
    }
    if (x3_gBalloonBoxCorners[2].x < point->x) {
        return 0;
    }
    if (point->y < x3_gBalloonBoxCorners[0].y) {
        return 0;
    }
    if (x3_gBalloonBoxCorners[2].y < point->y) {
        return 0;
    }
    return 1;
}

double dpmul(double value, double factor);
float dptofp(double value);
f32 x3_CheckDist2DXY(const Vector4 *fromPos, const Vector4 *toPos);
void x3_xglVectorNormal(Vector4 *dst, Vector4 *src);
void x3_xglVectorScale(Vector4 *dst, Vector4 *src, f32 scale);

/* Edge hit of the line from src through the box centre (gBalloonBoxCorners[0] and [2]); scanSide
 * 0 or 2 first moves the centre 15 units along its normal. The nearest hit inside the box is
 * written to edgePoint with its edge index: 0 on y = corner 0 y, 1 on x = corner 2 x, 2 on
 * y = corner 2 y, 3 on x = corner 0 x. Returns 1 when a hit was found.
 */
s32 x3_balloonBoxEdgeHit(Corner *edgePoint, s32 *edgeIndex, const Corner *startPoint, s32 scanSide) {
    f32 bestDistance;
    Corner scanPoint;
    Corner edgeHit;
    f32 scanDir[4];
    f32 scanOffset[4];
    f32 deltaX;
    f32 slope;
    f32 lineOffset;
    f32 distance;
    Vector4 hitVector;
    Vector4 startVector;

    bestDistance = 9999.0f;
    scanPoint.x = dptofp(dpmul(x3_gBalloonBoxCorners[2].x + x3_gBalloonBoxCorners[0].x, 0.5));
    scanPoint.y = dptofp(dpmul(x3_gBalloonBoxCorners[2].y + x3_gBalloonBoxCorners[0].y, 0.5));
    if (scanSide == 0 || scanSide == 2) {
        scanOffset[2] = 0.0f;
        scanOffset[3] = 1.0f;
        scanOffset[0] = scanPoint.x - startPoint->x;
        scanOffset[1] = scanPoint.y - startPoint->y;
        memcpy(scanDir, scanOffset, sizeof(scanDir));
        x3_xglVectorNormal((Vector4 *)scanDir, (Vector4 *)scanDir);
        if (scanSide != 0) {
            x3_xglVectorScale((Vector4 *)scanDir, (Vector4 *)scanDir, 15.0f);
        } else {
            x3_xglVectorScale((Vector4 *)scanDir, (Vector4 *)scanDir, -15.0f);
        }
        scanPoint.x -= scanDir[1];
        scanPoint.y += scanDir[0];
    }
    startVector.x = startPoint->x;
    startVector.y = startPoint->y;
    startVector.z = 0.0f;
    startVector.w = 0.0f;
    deltaX = scanPoint.x - startPoint->x;
    if (deltaX != 0.0f) {
        slope = (scanPoint.y - startPoint->y) / deltaX;
    } else {
        slope = 100.0f;
    }
    lineOffset = startPoint->y - slope * startPoint->x;

    edgeHit.x = zgs_console_div((x3_gBalloonBoxCorners[0].y - lineOffset), slope);
    edgeHit.y = x3_gBalloonBoxCorners[0].y;
    hitVector.x = edgeHit.x;
    hitVector.y = edgeHit.y;
    hitVector.z = 0.0f;
    hitVector.w = 0.0f;
    distance = x3_CheckDist2DXY(&hitVector, &startVector);
    if (x3_balloonBoxContains(&edgeHit) != 0) {
        if (distance < bestDistance) {
            *edgeIndex = 0;
            bestDistance = distance;
            *edgePoint = edgeHit;
        }
    }

    edgeHit.x = x3_gBalloonBoxCorners[2].x;
    edgeHit.y = slope * x3_gBalloonBoxCorners[2].x + lineOffset;
    hitVector.x = edgeHit.x;
    hitVector.y = edgeHit.y;
    hitVector.z = 0.0f;
    hitVector.w = 0.0f;
    distance = x3_CheckDist2DXY(&hitVector, &startVector);
    if (x3_balloonBoxContains(&edgeHit) != 0) {
        if (distance < bestDistance) {
            *edgeIndex = 1;
            bestDistance = distance;
            *edgePoint = edgeHit;
        }
    }

    edgeHit.x = zgs_console_div((x3_gBalloonBoxCorners[2].y - lineOffset), slope);
    edgeHit.y = x3_gBalloonBoxCorners[2].y;
    hitVector.x = edgeHit.x;
    hitVector.y = edgeHit.y;
    hitVector.z = 0.0f;
    hitVector.w = 0.0f;
    distance = x3_CheckDist2DXY(&hitVector, &startVector);
    if (x3_balloonBoxContains(&edgeHit) != 0) {
        if (distance < bestDistance) {
            *edgeIndex = 2;
            bestDistance = distance;
            *edgePoint = edgeHit;
        }
    }

    edgeHit.x = x3_gBalloonBoxCorners[0].x;
    edgeHit.y = slope * x3_gBalloonBoxCorners[0].x + lineOffset;
    hitVector.x = edgeHit.x;
    hitVector.y = edgeHit.y;
    hitVector.z = 0.0f;
    hitVector.w = 0.0f;
    distance = x3_CheckDist2DXY(&hitVector, &startVector);
    if (x3_balloonBoxContains(&edgeHit) != 0) {
        if (distance < bestDistance) {
            *edgeIndex = 3;
            bestDistance = distance;
            *edgePoint = edgeHit;
        }
    }
    if (bestDistance == 9999.0f) {
        return 0;
    }
    return 1;
}

/* Copies src into dst[0] and dst[1], then moves them across the edge edgeSide names: 0 and 3
 * move dst[0] by -1 and dst[1] by +2, 1 and 2 move dst[0] by +1 and dst[1] by -2 (y for 0 and
 * 2, x for 1 and 3). */
void x3_balloonTailPairInset(Corner *cornerPair, const Corner *sourceCorner, s32 edgeSide) {
    cornerPair[0] = *sourceCorner;
    cornerPair[1] = *sourceCorner;
    switch (edgeSide) {
    case 3:
        cornerPair[0].x = cornerPair[0].x - 1.0f;
        cornerPair[1].x = cornerPair[1].x + 2.0f;
        break;
    case 0:
        cornerPair[0].y = cornerPair[0].y - 1.0f;
        cornerPair[1].y = cornerPair[1].y + 2.0f;
        break;
    case 1:
        cornerPair[0].x = cornerPair[0].x + 1.0f;
        cornerPair[1].x = cornerPair[1].x - 2.0f;
        break;
    case 2:
        cornerPair[0].y = cornerPair[0].y + 1.0f;
        cornerPair[1].y = cornerPair[1].y - 2.0f;
        break;
    }
}

void x3_vec2Sub(f32 *targetPoint, f32 *a, f32 *b);
void x3_vec2Normalize(f32 *targetPoint, f32 *source);
void x3_vec2ScaleAdd(f32 *targetPoint, f32 *scaled, f32 *addend, f32 scale);
f32 x3_gBalloonBoxSize[2];

/* Normalizes a 2D vector in place. */
static inline void vec2NormalizeInPlace(f32 *vector) {
    x3_vec2Normalize(vector, vector);
}

/* targetPoint = left - right (2D), the vec2Sub call. */
static inline void vec2SubInto(f32 *targetPoint, f32 *left, f32 *right) {
    x3_vec2Sub(targetPoint, left, right);
}

/* targetPoint = addend + scaled * scale (2D), the vec2ScaleAdd call. */
static inline void vec2ScaleAddInto(f32 *targetPoint, f32 *scaled, f32 *addend, f32 scale) {
    x3_vec2ScaleAdd(targetPoint, scaled, addend, scale);
}

/* The edge segment end (edgeSegment[2], edgeSegment[3]) becomes clampedEnd + direction * push,
 * where clampedEnd is the 8-unit inset of gBalloonBoxSize on the edgeSide axis and direction is
 * the normalized vector from the edgeSegment start to clampedEnd. The push is 3 units when
 * useThreeUnitPush is nonzero, else 4. Returns without change when clampedEnd has a zero
 * component. */
void x3_balloonTailEndpointInset(Corner *edgeSegment, s32 edgeSide, s32 useThreeUnitPush) {
    f32 clampedEnd[2];
    f32 direction[2];
    f32 pushScale;
    f32 segmentStart[2];

    clampedEnd[0] = 0.0f;
    clampedEnd[1] = 0.0f;
    switch (edgeSide) {
    case 3: clampedEnd[0] = 8.0f; break;
    case 1: clampedEnd[0] = x3_gBalloonBoxSize[0] - 8.0f; break;
    case 0: clampedEnd[1] = 8.0f; break;
    case 2: clampedEnd[1] = x3_gBalloonBoxSize[1] - 8.0f; break;
    }
    switch (edgeSide) {
    case 1:
    case 3:
        if (edgeSegment[1].y < 8.0f) {
            clampedEnd[1] = 8.0f;
        } else if (x3_gBalloonBoxSize[1] - 8.0f < edgeSegment[1].y) {
            clampedEnd[1] = x3_gBalloonBoxSize[1] - 8.0f;
        }
        break;
    case 0:
    case 2:
        if (edgeSegment[1].x < 8.0f) {
            clampedEnd[0] = 8.0f;
        } else if (x3_gBalloonBoxSize[0] - 8.0f < edgeSegment[1].x) {
            clampedEnd[0] = x3_gBalloonBoxSize[0] - 8.0f;
        }
        break;
    }
    if (clampedEnd[0] == 0.0f || clampedEnd[1] == 0.0f) {
        return;
    }
    segmentStart[0] = edgeSegment[0].x;
    segmentStart[1] = edgeSegment[0].y;
    vec2SubInto(direction, segmentStart, clampedEnd);
    vec2NormalizeInPlace(direction);
    pushScale = 3.0f;
    if (useThreeUnitPush == 0) {
        pushScale = 4.0f;
    }
    vec2ScaleAddInto(&edgeSegment[1].x, direction, clampedEnd, pushScale);
}

/* Sets the box from bounds: corner 0 is (bounds[0], bounds[1]), corner 2 is (maxX, maxY) with
 * maxX = bounds[2] and maxY = bounds[3]; corner 1 is (maxX, corner 0 y), corner 3 is
 * (corner 0 x, maxY) and corner 4 repeats corner 0. gBalloonBoxSize gets the width and height
 * from corner 0. */
void x3_balloonBoxSet(const f32 *bounds) {
    f32 maxX;
    f32 maxY;

    x3_gBalloonBoxCorners[0].x = bounds[0];
    x3_gBalloonBoxCorners[0].y = bounds[1];
    x3_gBalloonBoxCorners[4] = x3_gBalloonBoxCorners[0];
    maxX = bounds[2];
    x3_gBalloonBoxCorners[2].x = maxX;
    maxY = bounds[3];
    x3_gBalloonBoxCorners[3].y = maxY;
    x3_gBalloonBoxCorners[2].y = maxY;
    x3_gBalloonBoxCorners[1].y = x3_gBalloonBoxCorners[0].y;
    x3_gBalloonBoxSize[0] = maxX - x3_gBalloonBoxCorners[0].x;
    x3_gBalloonBoxCorners[1].x = maxX;
    x3_gBalloonBoxSize[1] = maxY - x3_gBalloonBoxCorners[0].y;
    x3_gBalloonBoxCorners[3].x = x3_gBalloonBoxCorners[0].x;
}
