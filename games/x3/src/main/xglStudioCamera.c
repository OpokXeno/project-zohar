#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"

extern Vector4 x3_xglStudioCameraAxisX;
extern Vector4 x3_xglStudioCameraAxisY;
extern Vector4 x3_xglStudioCameraAxisZ;
extern Vector4 x3_xglStudioUnitAxisX;
extern Vector4 x3_xglStudioUnitAxisY;
extern Vector4 x3_xglStudioUnitAxisZ;
void x3_xglMatrixStackMulVector(Vector4 *destination, const Vector4 *source);
void x3_xglMatrixStackRotX(f32 angle);
void x3_xglMatrixStackRotY(f32 angle);
void x3_xglMatrixStackRotZ(f32 angle);
void x3_xglMatrixStackUnit(void);

/* Rebuilds the cached camera axes: the unit axes are rotated by the camera rotation (Y, then X, then Z)
 * through the matrix stack into the camera X, Y and Z axis vectors. */
void x3_xglStudioTransformCameraVectors(void) {
    Vector4 *cameraRotation;

    cameraRotation = &x3_xglStudioGetCamera2(0)->travel.rotation;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotY(cameraRotation->y);
    x3_xglMatrixStackRotX(cameraRotation->x);
    x3_xglMatrixStackRotZ(cameraRotation->z);
    x3_xglMatrixStackMulVector(&x3_xglStudioCameraAxisX, &x3_xglStudioUnitAxisX);
    x3_xglMatrixStackMulVector(&x3_xglStudioCameraAxisY, &x3_xglStudioUnitAxisY);
    x3_xglMatrixStackMulVector(&x3_xglStudioCameraAxisZ, &x3_xglStudioUnitAxisZ);
}

extern Vector4 x3_xglStudioCachedCameraRotation;

void x3_xglVectorScaleAdd(Vector4 *scaledSum, const Vector4 *vector, const Vector4 *addend, float scale);

/* Writes planeX * camera X axis + planeY * camera Y axis to planeOffset. */
void x3_xglStudioCameraPlaneOffset(Vector4 *planeOffset, float planeX, float planeY) {
    Vector4 *cameraRotation;

    cameraRotation = &x3_xglStudioGetCamera2(0)->travel.rotation;
    if (x3_xglStudioCachedCameraRotation.x != cameraRotation->x || x3_xglStudioCachedCameraRotation.y != cameraRotation->y ||
        x3_xglStudioCachedCameraRotation.z != cameraRotation->z) {
        x3_xglStudioTransformCameraVectors();
        x3_xglStudioCachedCameraRotation = *cameraRotation;
    }
    memset(planeOffset, 0, 16);
    x3_xglVectorScaleAdd(planeOffset, &x3_xglStudioCameraAxisX, planeOffset, planeX);
    x3_xglVectorScaleAdd(planeOffset, &x3_xglStudioCameraAxisY, planeOffset, planeY);
}

/* Writes scale.x * camera X axis + scale.y * Y axis + scale.z * Z axis to cameraVector. */
void x3_xglStudioCameraVectorFromScale(Vector4 *cameraVector, const Vector4 *scale) {
    Vector4 *cameraRotation;

    cameraRotation = &x3_xglStudioGetCamera2(0)->travel.rotation;
    if (x3_xglStudioCachedCameraRotation.x != cameraRotation->x || x3_xglStudioCachedCameraRotation.y != cameraRotation->y ||
        x3_xglStudioCachedCameraRotation.z != cameraRotation->z) {
        x3_xglStudioTransformCameraVectors();
        x3_xglStudioCachedCameraRotation = *cameraRotation;
    }
    memset(cameraVector, 0, 16);
    x3_xglVectorScaleAdd(cameraVector, &x3_xglStudioCameraAxisX, cameraVector, scale->x);
    x3_xglVectorScaleAdd(cameraVector, &x3_xglStudioCameraAxisY, cameraVector, scale->y);
    x3_xglVectorScaleAdd(cameraVector, &x3_xglStudioCameraAxisZ, cameraVector, scale->z);
}

/* Cached camera rotation, the camera axes and the unit axes, in address order. */
Vector4 x3_xglStudioCachedCameraRotation = {0.0f, 0.0f, 0.0f, 0.0f};

Vector4 x3_xglStudioCameraAxisX = {1.0f, 0.0f, 0.0f, 0.0f};

Vector4 x3_xglStudioCameraAxisY = {0.0f, 1.0f, 0.0f, 0.0f};

Vector4 x3_xglStudioCameraAxisZ = {0.0f, 0.0f, 1.0f, 0.0f};

Vector4 x3_xglStudioUnitAxisX = {1.0f, 0.0f, 0.0f, 0.0f};

Vector4 x3_xglStudioUnitAxisY = {0.0f, 1.0f, 0.0f, 0.0f};

Vector4 x3_xglStudioUnitAxisZ = {0.0f, 0.0f, 1.0f, 0.0f};