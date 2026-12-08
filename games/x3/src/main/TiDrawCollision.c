#include "common.h"
#include "shared.h"

#include "main/xgl_2.h"

/* Row-major 4x4 float matrix. */

void x3_tiDrawCollisionDrawObjectRing(const Vector4 *position, const unsigned int *pCol, float scale);
void x3_assertFailed(const char *message, const char *file, int line);

void x3_xglMatrixStackUnit(void);

void x3_xglCurMulRotateX(float angle);
void x3_xglCurMulRotateZ(float angle);
void x3_xglCurMatrixGet(Matrix4 matrix);
void x3_xglCurApplyVector(Vector4 *destination, const Vector4 *vector);
void x3_xglCurSetRotateY(float angle);
void x3_xglCurSetTranslate(const Vector4 *vector);
void x3_tiDrawJointScreenPoints(unsigned int count, const Vector4 *source, ScreenVector4 *destination);
void x3_tiDrawJointTransformPoints(unsigned int count, Matrix4 matrix, const Vector4 *source, Vector4 *destination);
void x3_tiDrawJointPackPoints(unsigned int count, const Vector4 *source, const unsigned int *colour, int flag);
struct XglCamera;
struct XglCamera *x3_xglStudioGetActiveCamera(void);

/* Points of the collision ring, and the angle between two neighbouring vertices (the 24-sided ring: 2*pi/24, as the
 * original constant). */
#define TI_COLLISION_RING_POINTS 48
#define TI_COLLISION_RING_STEP 0.26179933547973633f

/* 48 Vector4 points: the ring that tiDrawCollisionBuildRing builds at the given scale. */
extern Vector4 x3_tiDrawCollisionRing[TI_COLLISION_RING_POINTS];
/* First transform pass of the ring (matrix applied). */
extern Vector4 tiDrawCollisionTransformed[];
/* Second pass of the ring, the input of the collision fill. */
extern ScreenVector4 tiDrawCollisionScreenPoints[];
/* Draws the ring through the object transform: transforms the ring points, projects them to screen and packs the
 * transformed points into pCol. */
void x3_tiDrawCollisionDrawRing(Matrix4 pTransMat, const unsigned int *pCol);
extern Vector4 tiDrawCollisionTransformed[48];
extern ScreenVector4 tiDrawCollisionScreenPoints[48];

/* Builds the 48-point ring at scale: cos/sin pairs in the camera's rotated frame, two points per pass. */
void x3_tiDrawCollisionBuildRing(float scale) {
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
    pCamera = x3_xglStudioGetActiveCamera();
    angleStep = TI_COLLISION_RING_STEP;
    unitW = 1.0f;
    x3_xglCurSetRotateY(pCamera->travel.rotation.y);
    x3_xglCurMulRotateX(pCamera->travel.rotation.x);
    x3_xglCurMulRotateZ(pCamera->travel.rotation.z);
    for (; firstPoint < TI_COLLISION_RING_POINTS; firstPoint += 2) {
        angle = angleIndex * angleStep;
        pFirstX = &x3_tiDrawCollisionRing[firstPoint].x;
        pFirstY = &x3_tiDrawCollisionRing[firstPoint + 1].x;
        pFirstY -= 3;
        *pFirstX = cosf(angle) * scale;
        angle = angleIndex * angleStep;
        nextAngleIndex = angleIndex + 1;
        pSecondX = &x3_tiDrawCollisionRing[firstPoint].x;
        pSecondX += 4;
        *pFirstY = sinf(angle) * scale;
        x3_tiDrawCollisionRing[firstPoint].z = 0.0f;
        x3_tiDrawCollisionRing[firstPoint].w = unitW;
        angle = nextAngleIndex * angleStep;
        pSecondY = &x3_tiDrawCollisionRing[firstPoint + 1].x;
        pSecondY++;
        *pSecondX = cosf(angle) * scale;
        angle = nextAngleIndex * angleStep;
        *pSecondY = sinf(angle) * scale;
        x3_tiDrawCollisionRing[firstPoint + 1].z = 0.0f;
        x3_tiDrawCollisionRing[firstPoint + 1].w = unitW;
        x3_xglCurApplyVector(&x3_tiDrawCollisionRing[firstPoint], &x3_tiDrawCollisionRing[firstPoint]);
        x3_xglCurApplyVector(&x3_tiDrawCollisionRing[firstPoint + 1], &x3_tiDrawCollisionRing[firstPoint + 1]);
        angleIndex = nextAngleIndex;
    }
}

/* Assert strings of tiDrawCollisionDrawRing: the scaffold data at 0x542770 ("pCol"), 0x542778 (the file name)
 * and 0x542790 ("pTransMat"). */
/* Scaffold data after tiDrawCollisionRing (0x4C9220: the transform buffer, 0x4C9520: the screen buffer). */
extern Vector4 x3_tiDrawCollisionRingTransformBuffer[48];
extern ScreenVector4 x3_tiDrawCollisionRingScreenBuffer[48];

/* Draws the ring through the object transform: transforms the ring points, projects them to screen and packs the
 * transformed points into pCol. */
void x3_tiDrawCollisionDrawRing(Matrix4 pTransMat, const unsigned int *pCol) {
    if (pCol == 0) {
        x3_assertFailed("pCol", "TiDrawCollision.euc.c", 51);
    }
    if (pTransMat == 0) {
        x3_assertFailed("pTransMat", "TiDrawCollision.euc.c", 52);
    }
    x3_tiDrawJointTransformPoints(TI_COLLISION_RING_POINTS, pTransMat, x3_tiDrawCollisionRing,
                               x3_tiDrawCollisionRingTransformBuffer);
    x3_tiDrawJointScreenPoints(TI_COLLISION_RING_POINTS, x3_tiDrawCollisionRingTransformBuffer,
                            x3_tiDrawCollisionRingScreenBuffer);
    x3_tiDrawJointPackPoints(TI_COLLISION_RING_POINTS, x3_tiDrawCollisionRingTransformBuffer, pCol, 0);
}

/* Per-frame collision draw of one object: builds the ring at scale, takes the object transform and fills pCol. */
void x3_tiDrawCollisionDrawObjectRing(const Vector4 *position, const unsigned int *pCol, float scale) {
    Matrix4 trans_mat;

    x3_xglMatrixStackUnit();
    x3_tiDrawCollisionBuildRing(scale);
    x3_xglCurSetTranslate(position);
    x3_xglCurMatrixGet(trans_mat);
    x3_tiDrawCollisionDrawRing(trans_mat, pCol);
}

Vector4 x3_tiDrawCollisionRing[TI_COLLISION_RING_POINTS] = {0};
Vector4 x3_tiDrawCollisionRingTransformBuffer[48] = {0};
ScreenVector4 x3_tiDrawCollisionRingScreenBuffer[48] = {0};
