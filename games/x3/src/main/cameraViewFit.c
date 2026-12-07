#include "common.h"

#include "shared.h"
#include "main/cameraShared.h"
#include "main/sefGeometry.h"

/* The screen margins of the fit. A margin below 1 keeps the points inside a smaller part of the picture. */
f32 x3_gCameraViewFitMarginX = 1.0f;
f32 x3_gCameraViewFitMarginY = 1.0f;

/* The point (0, 0, 0, 1) and the point (0, 0, -1, 1) that the depth probe measures from. */
static const Vector4 sCameraViewFitOrigin = {0.0f, 0.0f, 0.0f, 1.0f};
static const Vector4 sCameraViewFitBackPoint = {0.0f, 0.0f, -1.0f, 1.0f};

/* The seed vector (0, 0, 1, 1) of the matrix stack, rotated into the backward direction of the view. */
static const Vector4 sXglMatrixStackSeedVector = {0.0f, 0.0f, 1.0f, 1.0f};
static Vector4 sXglTransformedVector;

void x3_xglMatrixStackMulVector(Vector4 *transformedVector, const Vector4 *vector);
void x3_xglMatrixStackRotX(f32 angle);
void x3_xglMatrixStackRotY(f32 angle);
void x3_xglMatrixStackUnit(void);
void x3_xglVectorScale(Vector4 *destination, const Vector4 *source, f32 scale);
void x3_xglVectorScaleAdd(Vector4 *scaledSum, const Vector4 *vector, const Vector4 *addend, f32 scale);
void x3_xglMatrixStackSetCameraView(const Vector4 *position, const Vector4 *angles);
void x3_cameraViewFitProjectPoint(Vector4 *outProjected, const Vector4 *point);
void x3_cameraViewportDirection(Vector4 *viewDir, f32 scale);
s32 x3_xglPointOffsetAlongDirection(Vector4 *resultPoint, const Vector4 *originPoint, const Vector4 *firstDirection,
                                    const Vector4 *basePoint, const DoublewordAlignedVector4 *secondDirection);
void x3_cameraViewFitSetMargins(f32 scaleX, f32 scaleY);
void x3_cameraViewFitMoveBack(Vector4 *position, const Vector4 *angles, const Vector4 *points, s32 pointCount,
                              s32 firstPass, f32 scale);

/* Stores the screen margins of the fit. */
void x3_cameraViewFitSetMargins(f32 scaleX, f32 scaleY) {
    x3_gCameraViewFitMarginX = scaleX;
    x3_gCameraViewFitMarginY = scaleY;
}

/* Resets the matrix stack, rotates it by angles->y and then angles->x, and transforms the seed vector into
 * sXglTransformedVector. */
static void cameraViewFitRotateVector(const Vector4 *angles) {
    Vector4 vector;

    vector = sXglMatrixStackSeedVector;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotY(angles->y);
    x3_xglMatrixStackRotX(angles->x);
    x3_xglMatrixStackMulVector(&sXglTransformedVector, &vector);
}

/* Measures how far the camera must move back so that one point lies on the edge of the picture on one axis (0 = x, 1 =
 * y), and raises *bestDepth to it when it is deeper. */
static void cameraViewFitPointDepth(f32 *bestDepth, const Vector4 *position, const Vector4 *angles, const Vector4 *point,
                                    s32 axis, f32 scale) {
    Vector4 pointVector;
    DoublewordAlignedVector4 scaledOffset;
    Vector4 probeResult;

    /* The vectors are four floats wide here. The original declared the first two as two floats and left the rest of
     * what the callees read undefined. */
    memset(&pointVector, 0, sizeof(pointVector));
    memset(&scaledOffset, 0, sizeof(scaledOffset));
    x3_xglMatrixStackSetCameraView(position, angles);
    x3_cameraViewFitProjectPoint(&pointVector, point);
    if (axis == 0) {
        pointVector.y = 0.0f;
        pointVector.x = __builtin_fabsf(pointVector.x);
    } else {
        pointVector.x = 0.0f;
        pointVector.y = __builtin_fabsf(pointVector.y);
    }
    x3_cameraViewportDirection((Vector4 *)&scaledOffset, scale);
    if (axis == 0) {
        scaledOffset.y = 0.0f;
        scaledOffset.x = scaledOffset.x * x3_gCameraViewFitMarginX;
    } else {
        scaledOffset.x = 0.0f;
        scaledOffset.y = scaledOffset.y * x3_gCameraViewFitMarginY;
    }
    if (x3_xglPointOffsetAlongDirection(&probeResult, &sCameraViewFitOrigin, &sCameraViewFitBackPoint, &pointVector,
                                        &scaledOffset) != 0) {
        if (*bestDepth < probeResult.z) {
            *bestDepth = probeResult.z;
        }
    }
}

/* Transforms each of the pointCount points by the current view matrix (cameraViewFitProjectPoint), divides by the
 * depth and finds the points with the lowest and highest x (xExtremes) and y (yExtremes) on the screen. */
static void cameraViewFitExtremes(const Vector4 **xExtremes, const Vector4 **yExtremes, const Vector4 *points,
                                  s32 pointCount) {
    Vector4 tag;
    f32 minX;
    f32 maxX;
    f32 minY;
    f32 maxY;
    s32 i;

    if (pointCount > 0) {
        xExtremes[1] = &points[0];
        xExtremes[0] = &points[0];
        yExtremes[1] = &points[0];
        yExtremes[0] = &points[0];
        x3_cameraViewFitProjectPoint(&tag, &points[0]);
        if (tag.z != 0.0f) {
            x3_xglVectorScale(&tag, &tag, 1.0f / tag.z);
        }
        maxX = tag.x;
        minX = tag.x;
        maxY = tag.y;
        minY = tag.y;
        for (i = 1; i < pointCount; i++) {
            x3_cameraViewFitProjectPoint(&tag, &points[i]);
            if (tag.z != 0.0f) {
                x3_xglVectorScale(&tag, &tag, 1.0f / tag.z);
            }
            if (tag.x < minX) {
                xExtremes[0] = &points[i];
                minX = tag.x;
            }
            if (maxX < tag.x) {
                xExtremes[1] = &points[i];
                maxX = tag.x;
            }
            if (tag.y < minY) {
                yExtremes[0] = &points[i];
                minY = tag.y;
            }
            if (maxY < tag.y) {
                yExtremes[1] = &points[i];
                maxY = tag.y;
            }
        }
    }
}

/* Fits points into the view: in up to 50 passes finds the points with the smallest and largest x and y on the screen,
 * measures how far the camera must move back for each, moves position back along the view direction by the deepest one
 * and keeps position->y at least 0.1. */
void x3_cameraViewFitMoveBack(Vector4 *position, const Vector4 *angles, const Vector4 *points, s32 pointCount,
                              s32 firstPass, f32 scale) {
    const Vector4 *xExtremes[2];
    const Vector4 *yExtremes[2];
    f32 bestDepth;
    f32 scaleDepth;
    s32 i;

    cameraViewFitRotateVector(angles);
    for (i = 0; i < 50; i++) {
        x3_xglMatrixStackSetCameraView(position, angles);
        cameraViewFitExtremes(xExtremes, yExtremes, points, pointCount);
        scaleDepth = -9999.0f;
        bestDepth = scaleDepth;
        cameraViewFitPointDepth(&bestDepth, position, angles, xExtremes[0], 0, scale);
        cameraViewFitPointDepth(&bestDepth, position, angles, xExtremes[1], 0, scale);
        cameraViewFitPointDepth(&bestDepth, position, angles, yExtremes[0], 1, scale);
        cameraViewFitPointDepth(&bestDepth, position, angles, yExtremes[1], 1, scale);
        if (firstPass == 0) {
            if (bestDepth < 0.1f) {
                break;
            }
            scaleDepth = bestDepth;
        } else {
            scaleDepth = bestDepth;
        }
        /* Moves the camera position back along the backward direction by scaleDepth. */
        x3_xglVectorScaleAdd(position, &sXglTransformedVector, position, scaleDepth);
        firstPass = 0;
    }
    if (position->y < 0.1f) {
        position->y = 0.1f;
    }
}

/* Grows the min/max box of pitch and yaw with the angles of a camera at toVector that looks at fromVector, wrapped into
 * -pi..pi. The first call (boxMax->w == 0) seeds both boxes. */
void x3_cameraAngleBoxGrow(Vector4 *boxMin, Vector4 *boxMax, const Vector4 *fromVector, const Vector4 *toVector) {
    Vector4 angles;

    x3_cameraAnglesBetween(&angles, fromVector, toVector);
    x3_cameraAnglesWrapPi(&angles.x);
    if (boxMax->w == 0.0f) {
        angles.z = 0.0f;
        angles.w = 1.0f;
        *boxMax = angles;
        *boxMin = *boxMax;
        return;
    }
    if (angles.x < boxMin->x) {
        boxMin->x = angles.x;
    }
    if (angles.y < boxMin->y) {
        boxMin->y = angles.y;
    }
    if (boxMax->x < angles.x) {
        boxMax->x = angles.x;
    }
    if (boxMax->y < angles.y) {
        boxMax->y = angles.y;
    }
}
