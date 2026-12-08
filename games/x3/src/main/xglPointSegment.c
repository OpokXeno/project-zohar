#include "common.h"

#include "shared.h"
typedef float f32;

#include "engine/zgs_vec.h"

void x3_xglMatrixUnit(Matrix4 destination);
void x3_xglMatrixRotX(Matrix4 destination, const Matrix4 source, float angle);
void x3_xglMatrixRotY(Matrix4 destination, const Matrix4 source, float angle);
void x3_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, const Vector4 *vector);

/*
 * Writes into resultPoint basePoint plus the offset (0, 0, offsetZ) turned by angles[1] about Y and then by angles[0]
 * about X.
 */
void x3_xglPointAddRotatedOffset(void *resultPoint, void *basePoint, f32 *angles, f32 offsetZ) {
    Vector4 unrotatedOffset;
    Vector4 rotatedOffset;
    Matrix4 rotation;
    Matrix4 rotationY;

    memset(&unrotatedOffset, 0, 0x10);
    unrotatedOffset.z = offsetZ;
    x3_xglMatrixUnit(rotation);
    x3_xglMatrixRotY(rotationY, rotation, angles[1]);
    x3_xglMatrixRotX(rotation, rotationY, angles[0]);
    x3_xglVectorMulMat(&rotatedOffset, rotation, &unrotatedOffset);
    zgs_vec_store(resultPoint, zgs_vec_add(zgs_vec_load(basePoint), rotatedOffset));
}

f32 x3_xglPointLength(Vector4 *startPoint, Vector4 *endPoint);
void x3_xglVectorNormal(Vector4 *destination, const Vector4 *source);
void x3_xglPointProjectOnLine(f32 *resultPoint, f32 *linePoint, f32 *unitDirection, f32 *point);

/*
 * Writes into resultPoint the projection of referencePoint on the line through startPoint and endPoint
 * (xglPointProjectOnLine). When the projection lies strictly between the end points on none of the three axes,
 * the end point nearer to referencePoint is written instead.
 */
void x3_xglPointClampToSegment(f32 *resultPoint, f32 *startPoint, f32 *endPoint, f32 *referencePoint) {
    Vector4 toPoint;
    f32 startDistance;

    toPoint = zgs_vec_sub(zgs_vec_load(endPoint), zgs_vec_load(startPoint));
    x3_xglVectorNormal(&toPoint, &toPoint);
    x3_xglPointProjectOnLine(resultPoint, startPoint, &toPoint.x, referencePoint);
    if (startPoint[0] < resultPoint[0] && resultPoint[0] < endPoint[0]) {
        return;
    }
    if (endPoint[0] < resultPoint[0] && resultPoint[0] < startPoint[0]) {
        return;
    }
    if (startPoint[1] < resultPoint[1] && resultPoint[1] < endPoint[1]) {
        return;
    }
    if (endPoint[1] < resultPoint[1] && resultPoint[1] < startPoint[1]) {
        return;
    }
    if (startPoint[2] < resultPoint[2] && resultPoint[2] < endPoint[2]) {
        return;
    }
    if (endPoint[2] < resultPoint[2] && resultPoint[2] < startPoint[2]) {
        return;
    }
    startDistance = x3_xglPointLength((Vector4 *)startPoint, (Vector4 *)referencePoint);
    if (startDistance < x3_xglPointLength((Vector4 *)endPoint, (Vector4 *)referencePoint)) {
        *(Vector4 *)resultPoint = *(Vector4 *)startPoint;
    } else {
        *(Vector4 *)resultPoint = *(Vector4 *)endPoint;
    }
}

void x3_xglVectorInner(float *dotProduct, const Vector4 *left, const Vector4 *right);
void x3_xglVectorScaleAddXYZ(Vector4 *scaledSum, const Vector4 *vector, const Vector4 *addend, float scale);

/*
 * Projects point on the line through linePoint with the unit direction unitDirection and writes the foot to
 * resultPoint: linePoint + unitDirection * (|point - linePoint| * dot(unitDirection, normalize(point - linePoint))).
 */
void x3_xglPointProjectOnLine(f32 *resultPoint, f32 *linePoint, f32 *unitDirection, f32 *point) {
    Vector4 toPoint;
    f32 projectionDot;
    f32 distanceToPoint;

    toPoint = zgs_vec_sub(zgs_vec_load(point), zgs_vec_load(linePoint));
    x3_xglVectorNormal(&toPoint, &toPoint);
    distanceToPoint = x3_xglPointLength((Vector4 *)linePoint, (Vector4 *)point);
    x3_xglVectorInner(&projectionDot, (const Vector4 *)unitDirection, &toPoint);
    x3_xglVectorScaleAddXYZ((Vector4 *)resultPoint, (const Vector4 *)unitDirection, (const Vector4 *)linePoint,
                            distanceToPoint * projectionDot);
}