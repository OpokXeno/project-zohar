#include "common.h"
#include "main/TiDrawCollision.h"
#include "main/assert_fail.h"
#include "main/xgl_2.h"
#include "shared.h"
#include "main/xgl_camera.h"
#include "main/xgl_cur_mul.h"
#include "main/xgl_cur_matrix.h"
#include "main/TiDrawJoint.h"
#include "main/xgl_studio.h"

/* Points of the collision ring, and the angle between two neighbouring vertices (the 24-sided ring: 2*pi/24, as the
 * original constant). */
#define TI_COLLISION_RING_POINTS 48
#define TI_COLLISION_RING_STEP 0.26179933547973633f
/* 48 Vector4 points: the ring that tiDrawCollisionBuildRing builds at the given scale. */
extern Vector4 x2_tiDrawCollisionRing[TI_COLLISION_RING_POINTS];
/* First transform pass of the ring (matrix applied). */
extern Vector4 x2_tiDrawCollisionTransformed[];
/* Second pass of the ring, the input of the collision fill. */
extern ScreenVector4 x2_tiDrawCollisionScreenPoints[];

/* Builds the 48-point ring at scale: cos/sin pairs in the camera's rotated frame, two points per pass. */
void x2_tiDrawCollisionBuildRing(float scale) {
    XglCamera *pCamera;
    float angleStep;
    float unitW;
    float angle;
    unsigned int angleIndex;
    unsigned int nextAngleIndex;
    unsigned int firstPoint;
    Vector4 *pPoint;
    Vector4 *pNext;
    float *pSecondX, *pFirstX;
    float *pFirstY;
    float *pSecondY;

    angleIndex = 0;
    firstPoint = 0;
    pCamera = x2_xglStudioGetActiveCamera();
    angleStep = TI_COLLISION_RING_STEP;
    unitW = 1.0f;
    x2_xglCurSetRotateY(pCamera->travel.rotation.y);
    x2_xglCurMulRotateX(pCamera->travel.rotation.x);
    x2_xglCurMulRotateZ(pCamera->travel.rotation.z);
    for (; firstPoint < TI_COLLISION_RING_POINTS; firstPoint += 2) {
        angle = (float)angleIndex * angleStep;
        pFirstX = &x2_tiDrawCollisionRing[firstPoint].x;
        pFirstY = &x2_tiDrawCollisionRing[firstPoint + 1].x;
        pFirstY -= 3;
        *pFirstX = cosf(angle) * scale;
        angle = (float)angleIndex * angleStep;
        nextAngleIndex = angleIndex + 1;
        pSecondX = &x2_tiDrawCollisionRing[firstPoint].x;
        pSecondX += 4;
        *pFirstY = sinf(angle) * scale;
        x2_tiDrawCollisionRing[firstPoint].z = 0.0f;
        x2_tiDrawCollisionRing[firstPoint].w = unitW;
        angle = (float)nextAngleIndex * angleStep;
        pSecondY = &x2_tiDrawCollisionRing[firstPoint + 1].x;
        pSecondY++;
        *pSecondX = cosf(angle) * scale;
        angle = (float)nextAngleIndex * angleStep;
        *pSecondY = sinf(angle) * scale;
        x2_tiDrawCollisionRing[firstPoint + 1].z = 0.0f;
        x2_tiDrawCollisionRing[firstPoint + 1].w = unitW;
        x2_xglCurApplyVector(&x2_tiDrawCollisionRing[firstPoint], &x2_tiDrawCollisionRing[firstPoint]);
        x2_xglCurApplyVector(&x2_tiDrawCollisionRing[firstPoint + 1], &x2_tiDrawCollisionRing[firstPoint + 1]);
        angleIndex = nextAngleIndex;
    }
}

/* Transforms the 48-point ring by pTransMat in two passes and fills the collision object pCol from the result. */
void x2_tiDrawCollisionDrawRing(Matrix4 pTransMat, const unsigned int *pCol) {
    if (pCol == 0) {
        x2_assertFailed("pCol", "../TiDrawCollision.euc.c", 51);
    }
    if (pTransMat == 0) {
        x2_assertFailed("pTransMat", "../TiDrawCollision.euc.c", 52);
    }
    x2_tiDrawJointTransformPoints(TI_COLLISION_RING_POINTS, pTransMat, x2_tiDrawCollisionRing, x2_tiDrawCollisionTransformed);
    x2_tiDrawJointScreenPoints(TI_COLLISION_RING_POINTS, x2_tiDrawCollisionTransformed, x2_tiDrawCollisionScreenPoints);
    x2_tiDrawJointPackPoints(TI_COLLISION_RING_POINTS, x2_tiDrawCollisionScreenPoints, pCol, 0);
}

/* Per-frame collision draw of one object: builds the ring at scale, takes the object transform and fills pCol. */
void x2_tiDrawCollisionDrawObjectRing(const Vector4 *position, const unsigned int *pCol, float scale) {
    Matrix4 trans_mat;

    x2_xglMatrixStackUnit();
    x2_tiDrawCollisionBuildRing(scale);
    x2_xglCurSetTranslate(position);
    x2_xglCurMatrixGet(trans_mat);
    x2_tiDrawCollisionDrawRing(trans_mat, pCol);
}

void x2_tiDrawCollisionDummy(void) {}

/* Collision ring data: zero until tiDrawCollisionBuildRing writes it. */
Vector4 x2_tiDrawCollisionRing[TI_COLLISION_RING_POINTS] = {0};
Vector4 x2_tiDrawCollisionTransformed[48] = {0};
ScreenVector4 x2_tiDrawCollisionScreenPoints[48] = {0};
