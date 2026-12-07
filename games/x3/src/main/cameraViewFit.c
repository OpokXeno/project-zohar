#include "common.h"

#include "shared.h"
typedef float f32;

typedef unsigned char u8;

typedef int s32;

typedef long long s64;

extern f32 x3_gCameraViewFitMarginX;
extern f32 x3_gCameraViewFitMarginY;

/* Stores the screen margins of the fit (gCameraViewFitMarginX and gCameraViewFitMarginY); a margin below 1 keeps the
 * points inside a smaller part of the picture. */
void x3_cameraViewFitSetMargins(f32 scaleX, f32 scaleY) {
    x3_gCameraViewFitMarginX = scaleX;
    x3_gCameraViewFitMarginY = scaleY;
}

/* The two angles at the start of the caller's record: X at +0, Y at +4. */
typedef struct AngleXY {
    f32 x;
    f32 y;
} AngleXY;

void x3_xglMatrixStackRotateVector(AngleXY *angles);
void x3_xglCommitDefaultState(void);
void x3_cameraViewFitMoveBackBy(s32 destinationVector, f32 scale);
void x3_cameraViewFitExtremes(const char **xExtremes, const char **yExtremes, const char (*points)[16], s32 pointCount);
void x3_cameraViewFitPointDepth(f32 *bestDepth, Vector4 *position, f32 *angles, const char *point, s32 axis, f32 scale);

/* Call type of cameraViewFitPointDepth as the caller spells it: scale before axis. */
typedef void (*CameraProbeFn)(f32 *bestDepth, Vector4 *position, f32 *angles, const char *point, f32 scale, s32 axis);

/* Fits 16-byte points into the view: in up to 50 passes finds the points with the smallest and largest x and y on the
 * screen, measures how far the camera must move back for each, moves position back along the view direction by the
 * deepest one and keeps position->y at least 0.1. No names or text are involved. */
void x3_cameraViewFitMoveBack(Vector4 *position, f32 *angles, const char (*points)[16], s32 pointCount, s32 firstPass,
                           f32 scale) {
    const char *xExtremes[2];
    const char *yExtremes[2];
    f32 bestDepth;
    f32 scaleDepth;
    s32 i;

    x3_xglMatrixStackRotateVector(angles);
    for (i = 0; i < 50; i++) {
        ((void (*)(Vector4 *position, f32 *angles, f32 scale))x3_xglCommitDefaultState)(position, angles, scale);
        x3_cameraViewFitExtremes(xExtremes, yExtremes, points, pointCount);
        scaleDepth = -9999.0f;
        bestDepth = scaleDepth;
        /* kept: the probe is called with scale before axis, so it goes through this type. */
        ((CameraProbeFn)x3_cameraViewFitPointDepth)(&bestDepth, position, angles, xExtremes[0], scale, 0);
        ((CameraProbeFn)x3_cameraViewFitPointDepth)(&bestDepth, position, angles, xExtremes[1], scale, 0);
        ((CameraProbeFn)x3_cameraViewFitPointDepth)(&bestDepth, position, angles, yExtremes[0], scale, 1);
        ((CameraProbeFn)x3_cameraViewFitPointDepth)(&bestDepth, position, angles, yExtremes[1], scale, 1);
        /* kept: the two arms stay separate blocks; the match needs this branch shape. */
        if (firstPass == 0) {
            if (bestDepth < 0.1f) {
                break;
            }
            scaleDepth = bestDepth;
        } else {
            scaleDepth = bestDepth;
        }
        x3_cameraViewFitMoveBackBy((s32)position, scaleDepth);
        firstPass = 0;
    }
    if (position->y < 0.1f) {
        position->y = 0.1f;
    }
}

void x3_xglMatrixStackSetCameraView(Vector4 *position, float *angles);
void x3_cameraViewFitProjectPoint(f32 *outProjected, const char *point);
void x3_cameraViewportDirection(f32 *offset, f32 scale);
s32 x3_xglPointOffsetAlongDirection(f32 *result, f32 *first, f32 *second, f32 *pointVector, f32 *offset);
extern f32 x3_gCameraViewFitOrigin[4];

extern f32 x3_gCameraViewFitBackPoint[4];

/* Measures how far the camera must move back so that one point lies on the edge of the picture on one axis (0 = x, 1 =
 * y), and raises *bestDepth to it when it is deeper. */
void x3_cameraViewFitPointDepth(f32 *bestDepth, Vector4 *position, f32 *angles, const char *point, s32 axis, f32 scale) {
    f32 pointVector[2];
    f32 scaledOffset[2];
    f32 probeResult[4];

    x3_xglMatrixStackSetCameraView(position, angles);
    x3_cameraViewFitProjectPoint(pointVector, point);
    if (axis == 0) {
        pointVector[1] = 0.0f;
        pointVector[0] = __builtin_fabsf(pointVector[0]);
    } else {
        pointVector[0] = 0.0f;
        pointVector[1] = __builtin_fabsf(pointVector[1]);
    }
    x3_cameraViewportDirection(scaledOffset, scale);
    if (axis == 0) {
        scaledOffset[1] = 0.0f;
        scaledOffset[0] = scaledOffset[0] * x3_gCameraViewFitMarginX;
    } else {
        scaledOffset[0] = 0.0f;
        scaledOffset[1] = scaledOffset[1] * x3_gCameraViewFitMarginY;
    }
    if (x3_xglPointOffsetAlongDirection(probeResult, x3_gCameraViewFitOrigin, x3_gCameraViewFitBackPoint, pointVector,
                                     scaledOffset) != 0) {
        if (*bestDepth < probeResult[2]) {
            *bestDepth = probeResult[2];
        }
    }
}

static unsigned char gXglTransformedVector[16];
void x3_xglVectorScaleAdd(s32 destination, u8 *first, s32 addend, f32 scale);

/* Moves the camera position destinationVector back along gXglTransformedVector (the backward direction) by scale
 * (xglVectorScaleAdd). */
void x3_cameraViewFitMoveBackBy(s32 destinationVector, f32 scale) {
    x3_xglVectorScaleAdd(destinationVector, gXglTransformedVector, destinationVector, scale);
}

void x3_cameraAnglesBetween(Vector4 *angles, const Vector4 *from, const Vector4 *to);
void x3_cameraAnglesWrapPi(Vector4 *angles);

/* Grows the min/max box of pitch and yaw with the angles of a camera at toVector that looks at fromVector, wrapped into
 * -pi..pi; the first call (max->w == 0) seeds both boxes. */
void x3_cameraAngleBoxGrow(Vector4 *boxMin, Vector4 *boxMax, const Vector4 *fromVector, const Vector4 *toVector) {
    DoublewordAlignedVector4 angles;

    x3_cameraAnglesBetween(&angles, fromVector, toVector);
    x3_cameraAnglesWrapPi(&angles);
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

void x3_xglCommitDefaultState(void) {
    /* kept: calls xglMatrixStackSetCameraView through a no-argument type. */
    ((void (*)(void))x3_xglMatrixStackSetCameraView)();
}

void x3_xglVectorScale(f32 *dst, f32 *src, f32 scale);

/* Transforms each of the pointCount 16-byte points by the current view matrix (cameraViewFitProjectPoint), divides x
 * and y by the depth and finds the points with the lowest and highest x (xExtremes) and y (yExtremes) on the screen. */
void x3_cameraViewFitExtremes(const char **xExtremes, const char **yExtremes, const char (*points)[16], s32 pointCount) {
    f32 tag[3];
    f32 minX;
    f32 maxX;
    f32 minY;
    f32 maxY;
    s32 i;

    if (pointCount > 0) {
        xExtremes[1] = points[0];
        xExtremes[0] = points[0];
        yExtremes[1] = points[0];
        yExtremes[0] = points[0];
        x3_cameraViewFitProjectPoint(tag, points[0]);
        if (tag[2] != 0.0f) {
            x3_xglVectorScale(tag, tag, 1.0f / tag[2]);
        }
        maxX = tag[0];
        minX = tag[0];
        maxY = tag[1];
        minY = tag[1];
        for (i = 1; i < pointCount; i++) {
            x3_cameraViewFitProjectPoint(tag, points[i]);
            if (tag[2] != 0.0f) {
                x3_xglVectorScale(tag, tag, 1.0f / tag[2]);
            }
            if (tag[0] < minX) {
                xExtremes[0] = points[i];
                minX = tag[0];
            }
            if (maxX < tag[0]) {
                xExtremes[1] = points[i];
                maxX = tag[0];
            }
            if (tag[1] < minY) {
                yExtremes[0] = points[i];
                minY = tag[1];
            }
            if (maxY < tag[1]) {
                yExtremes[1] = points[i];
                maxY = tag[1];
            }
        }
    }
}

/* The 16-byte seed vector (0, 0, 1, 1) of the matrix stack, read by the struct cast below. */
const float x3_gXglMatrixStackSeedVector[4] = {0.0f, 0.0f, 1.0f, 1.0f};

void x3_xglMatrixStackMulVector();
void x3_xglMatrixStackRotX(f32);
void x3_xglMatrixStackRotY(f32);
void x3_xglMatrixStackUnit();

/* A 16-byte vector, copied as two doublewords. */
typedef struct DoublewordPair {
    s64 xy;
    s64 zw;
} DoublewordPair;

/* gXglMatrixStackSeedVector is the 16-byte seed vector of the matrix stack, read as one DoublewordPair. */
#define gMatrixStackSeedVector (*(DoublewordPair *)x3_gXglMatrixStackSeedVector)

/* Resets the matrix stack, rotates it by angles->y and then angles->x, and transforms the seed vector into
 * gXglTransformedVector. */
void x3_xglMatrixStackRotateVector(AngleXY *angles) {
    DoublewordPair vector;

    vector.xy = gMatrixStackSeedVector.xy;
    vector.zw = gMatrixStackSeedVector.zw;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotY(angles->y);
    x3_xglMatrixStackRotX(angles->x);
    x3_xglMatrixStackMulVector(gXglTransformedVector, &vector.xy);
}

/* .data and .sdata: scaffold items of the asm function and of the scale setter, in address order. */
f32 x3_gCameraViewFitOrigin[4] = {0.0f, 0.0f, 0.0f, 1.0f};

f32 x3_gCameraViewFitBackPoint[4] = {0.0f, 0.0f, -1.0f, 1.0f};

f32 x3_gCameraViewFitMarginX = 1.0f;

f32 x3_gCameraViewFitMarginY = 1.0f;
