#include "common.h"
#include "shared.h"
#include "engine/zgs_vec.h"

typedef int s32;

typedef float f32;

void x3_xglMatrixUnit(Matrix4 destination);
f32 x3_floatClamp(f32 valueToClamp, f32 lowerBound, f32 upperBound);
f32 x3_xglAtan2(f32 y, f32 x);
void x3_xglMatrixRotY(Matrix4 destination, const Matrix4 source, float angle);
void x3_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, const Vector4 *vector);
void x3_xglVectorNormal(Vector4 *destination, const Vector4 *source);

/* Address of component axis of a float vector (0 is x, 1 y, 2 z). */
static inline f32 *axisElement(f32 *vector, s32 axis) {
    return vector + axis;
}

/* Returns 1 when testPoint lies between startPoint and endPoint on the wider of the x and z axes, else 0. */
s32 x3_xglIsBetweenOnWideAxis(f32 *startPoint, f32 *endPoint, f32 *testPoint) {
    f32 absDelta[2];
    s32 axis;
    f32 startCoord;
    f32 testCoord;

    absDelta[0] = __builtin_fabsf(startPoint[0] - endPoint[0]);
    absDelta[1] = __builtin_fabsf(startPoint[2] - endPoint[2]);
    axis = 0;
    if (!(absDelta[1] < absDelta[0])) {
        axis = 2;
    }
    startCoord = *axisElement(startPoint, axis);
    testCoord = *axisElement(testPoint, axis);
    if ((startCoord <= testCoord && testCoord <= *axisElement(endPoint, axis)) ||
        (*axisElement(endPoint, axis) <= testCoord && testCoord <= startCoord)) {
        return 1;
    }
    return 0;
}

/* Angles out: [0] pitch, [1] yaw, [3] set to 1. The direction is targetPoint - basePoint. */
void x3_xglVectorToAngles(f32 *angles, void *targetPoint, void *basePoint, f32 *pitchLimits, f32 *yawLimits) {
    Vector4 worldDirection;
    Vector4 yawLocalDirection;
    Matrix4 baseMatrix;
    Matrix4 yawMatrix;
    f32 yaw;
    f32 clampedYaw;
    f32 pitch;
    f32 clampedPitch;

    worldDirection = zgs_vec_sub(zgs_vec_load(targetPoint), zgs_vec_load(basePoint));
    x3_xglVectorNormal(&worldDirection, &worldDirection);
    yaw = x3_xglAtan2(-worldDirection.x, -worldDirection.z);
    angles[1] = yaw;
    clampedYaw = x3_floatClamp(yaw, yawLimits[0], yawLimits[1]);
    angles[1] = clampedYaw;
    x3_xglMatrixUnit(baseMatrix);
    x3_xglMatrixRotY(yawMatrix, baseMatrix, -angles[1]);
    x3_xglVectorMulMat(&yawLocalDirection, yawMatrix, &worldDirection);
    pitch = x3_xglAtan2(yawLocalDirection.y, -yawLocalDirection.z);
    angles[0] = pitch;
    clampedPitch = x3_floatClamp(pitch, pitchLimits[0], pitchLimits[1]);
    angles[0] = clampedPitch;
    angles[3] = 1.0f;
}

/* Orders the two values so that *lowerBound <= *upperBound. */
void x3_intPairOrder(s32 *lowerBound, s32 *upperBound) {
    s32 originalHigh;
    s32 originalLow;

    originalLow = *lowerBound;
    originalHigh = *upperBound;
    if (originalHigh < originalLow) {
        *lowerBound = originalHigh;
        *upperBound = originalLow;
    }
}
