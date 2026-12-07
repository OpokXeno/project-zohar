#include "common.h"
#include "shared.h"

#include "main/xgl_2.h"
#include "main/xenoActor.h"
#include "main/TiXacAnimCurve.h"
#include "quadword.h"


void x3_tiDrawJointScreenPoints(unsigned int pointCount, const Vector4 *inputPoints, ScreenVector4 *screenPoints);
void x3_tiDrawJointTransformPoints(unsigned int pointCount, Matrix4 matrix, const Vector4 *inputPoints,
                                Vector4 *outputPoints);
void x3_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, const Vector4 *vector);
void x3_xglMatrixStackLoad(Matrix4 matrix);
void x3_xglMatrixStackPush(void);
void x3_xglMatrixStackPop(u32 value);
void x3_xglMatrixStackRTPS(ScreenVector4 *destination, const Vector4 *point, Vector4 *screenScale, Vector4 *screenOffset);
void x3_XrgQuaternionToMatrix(Matrix4 matrix, const Vector4 *quaternion);
int x3_XrgQuaternionFromVectors(Vector4 *destination, const Vector4 *left, const Vector4 *right);
struct XglCamera;
struct XglCamera *x3_xglStudioGetActiveCamera(void);
void x3_xglMatrixMul(Matrix4 destination, Matrix4 left, Matrix4 right);
void x3_xglMatrixStackUnit(void);
extern const char x3_gTiDrawJointPGlobalMatText[16];
extern unsigned int x3_gTiDrawJointJointColors[8];
extern unsigned int x3_gTiDrawJointDynamicColors[8];

/* Two debug settings of the joint drawing: the extent of the joint mesh and the axis length (no axes when 0). The
 * original read them from a block of the program's data that nothing in the game writes, so both stay 0. */
static struct {
    float pointExtent;
    float pointValue;
} gTiDrawJointGlobals;

/* Points of the 16-point mesh after orientation (filled by tiDrawJointOrientMesh). */
static Vector4 tiDrawJointMeshPoints[16];
/* Base of the 16-point mesh, before orientation. */
extern Vector4 x3_tiDrawJointMeshBase[16];
extern Vector4 x3_tiDrawJointRefAxis[1];

/* Empty placeholder; its X2 homolog in TiDrawCollision.c is empty too. */
void x3_tiDrawCollisionDummy(void) {}

/* Debug drawing, not drawn here. The original wrote the GS packet tag of the debug lines (RGBAQ, ST, XYZ2 per vertex)
 * for the joint axes and meshes. The port draws no debug lines, so the tag and the state that described it are gone. */

/* Transforms count points through the active camera's view matrix and screen (RTPS). */
void x3_tiDrawJointScreenPoints(unsigned int pointCount, const Vector4 *inputPoints, ScreenVector4 *screenPoints) {
    XglCamera *camera;
    const Vector4 *pointCursor;

    pointCursor = inputPoints;
    x3_xglMatrixStackPush();
    camera = x3_xglStudioGetActiveCamera();
    x3_xglMatrixStackLoad(camera->volume[0].viewMatrix);
    while (pointCount != 0) {
        x3_xglMatrixStackRTPS(screenPoints, pointCursor, &camera->screen.screenScale, &camera->screen.screenOffset);
        pointCursor += 1;
        screenPoints += 1;
        pointCount -= 1;
    }
    x3_xglMatrixStackPop(1);
}

/* Transforms count points by matrix into destination; each result gets w = 1. */
void x3_tiDrawJointTransformPoints(unsigned int pointCount, Matrix4 matrix, const Vector4 *inputPoints,
                                Vector4 *outputPoints) {
    unsigned int pointIndex;

    pointIndex = 0;
    if (pointCount != 0) {
        do {
            x3_xglVectorMulMat(outputPoints, matrix, inputPoints);
            outputPoints->w = 1.0f;
            pointIndex += 1;
            inputPoints += 1;
            outputPoints += 1;
        } while (pointIndex < pointCount);
    }
}

void x3_assertFailed(const char *message, const char *file, int line);
extern const char x3_tiDrawJointAssertFile[];

/* Debug drawing, not drawn here. The original asserted both pointers (lines 86 and 87) and then built the debug line
 * packet from the screen points. The port keeps the asserts only. */
void x3_tiDrawJointPackPoints(unsigned int pointCount, const Vector4 *inputPoints, const unsigned int *colour,
                           int unused_flag) {
    unsigned int pointIndex;

    if (inputPoints == 0) {
        x3_assertFailed("pSrc", x3_tiDrawJointAssertFile, 86);
    }
    if (colour == 0) {
        x3_assertFailed("pCol", x3_tiDrawJointAssertFile, 87);
    }
    pointIndex = 0;
    if (pointCount != 0) {
        do {
            pointIndex += 2;
        } while (pointIndex < pointCount);
    }
}

extern Vector4 x3_tiDrawJointAxisXPoints[2];
extern Vector4 x3_tiDrawJointAxisYPoints[2];
extern Vector4 x3_tiDrawJointAxisZPoints[2];
extern unsigned int x3_tiDrawJointAxisXColour[4];
extern unsigned int x3_tiDrawJointAxisYColour[4];
extern unsigned int x3_tiDrawJointAxisZColour[4];

/* Draws the three axis stages (matrix asserted at line 121): each transforms two points through matrix, screens
 * them and packs them with its colour block. value is written into point 1 of each stage first. */
void x3_tiDrawJointDrawAxes(Matrix4 matrix, float axisScale) {
    ScreenVector4 screenPoints[2];
    Vector4 localPoints[2];

    if (matrix == 0) {
        x3_assertFailed("pTransMat", x3_tiDrawJointAssertFile, 121);
    }
    x3_tiDrawJointAxisXPoints[1].x = axisScale;
    x3_tiDrawJointAxisYPoints[1].y = axisScale;
    x3_tiDrawJointAxisZPoints[1].z = axisScale;
    x3_tiDrawJointTransformPoints(2, matrix, x3_tiDrawJointAxisXPoints, localPoints);
    x3_tiDrawJointScreenPoints(2, localPoints, screenPoints);
    x3_tiDrawJointPackPoints(2, localPoints, x3_tiDrawJointAxisXColour, 1);
    x3_tiDrawJointTransformPoints(2, matrix, x3_tiDrawJointAxisYPoints, localPoints);
    x3_tiDrawJointScreenPoints(2, localPoints, screenPoints);
    x3_tiDrawJointPackPoints(2, localPoints, x3_tiDrawJointAxisYColour, 1);
    x3_tiDrawJointTransformPoints(2, matrix, x3_tiDrawJointAxisZPoints, localPoints);
    x3_tiDrawJointScreenPoints(2, localPoints, screenPoints);
    x3_tiDrawJointPackPoints(2, localPoints, x3_tiDrawJointAxisZColour, 1);
}

/* Transformed and screened copies of the mesh, filled by tiDrawJointDrawMesh. */
static Vector4 tiDrawJointMeshTransformed[16];
static ScreenVector4 tiDrawJointMeshScreen[16];

/* Draws the 16-point mesh tiDrawJointMeshPoints through currentMatrix (asserted at line 146). Its points are
 * transformed into tiDrawJointMeshTransformed, screened into tiDrawJointMeshScreen, then packed with colour and flag 0.
 */
void x3_tiDrawJointDrawMesh(Matrix4 currentMatrix, const unsigned int *colour) {
    if (currentMatrix == 0) {
        x3_assertFailed("pCurrMat", x3_tiDrawJointAssertFile, 146);
    }
    x3_tiDrawJointTransformPoints(16, currentMatrix, tiDrawJointMeshPoints, tiDrawJointMeshTransformed);
    x3_tiDrawJointScreenPoints(16, tiDrawJointMeshTransformed, tiDrawJointMeshScreen);
    x3_tiDrawJointPackPoints(16, tiDrawJointMeshTransformed, colour, 0);
}

/* Normalises the axis into a Vector4 with w = 1, records its length in four table points, then
 * transforms the table: negated when XrgQuaternionFromVectors returns 0, else through the quaternion matrix. */
void x3_tiDrawJointOrientMesh(const float *axis) {
    Vector4 normal;
    Vector4 quaternion;
    Matrix4 matrix;
    float length;
    float inverseLength;
    unsigned int meshIndex;

    length = __builtin_sqrtf(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    if (length != 1.0f) {
        if (length == 0.0f) {
            length = 1.0e-7f;
        }
        inverseLength = 1.0f / length;
        normal.x = axis[0] * inverseLength;
        normal.y = axis[1] * inverseLength;
        normal.z = axis[2] * inverseLength;
    } else {
        normal.x = axis[0];
        normal.y = axis[1];
        normal.z = axis[2];
    }
    normal.w = 1.0f;
    x3_tiDrawJointMeshBase[9].x = length;
    x3_tiDrawJointMeshBase[11].x = length;
    x3_tiDrawJointMeshBase[13].x = length;
    x3_tiDrawJointMeshBase[15].x = length;
    if (x3_XrgQuaternionFromVectors(&quaternion, x3_tiDrawJointRefAxis, &normal) == 0) {
        for (meshIndex = 0; meshIndex < 16; meshIndex += 1) {
            tiDrawJointMeshPoints[meshIndex].x = -x3_tiDrawJointMeshBase[meshIndex].x;
            tiDrawJointMeshPoints[meshIndex].y = -x3_tiDrawJointMeshBase[meshIndex].y;
            tiDrawJointMeshPoints[meshIndex].z = -x3_tiDrawJointMeshBase[meshIndex].z;
            tiDrawJointMeshPoints[meshIndex].w = 1.0f;
        }
    } else {
        x3_XrgQuaternionToMatrix(matrix, &quaternion);
        for (meshIndex = 0; meshIndex < 16; meshIndex += 1) {
            x3_xglVectorMulMat(&tiDrawJointMeshPoints[meshIndex], matrix, &x3_tiDrawJointMeshBase[meshIndex]);
        }
    }
}

/* The hierarchy data of the actor (pHrcData, +0x630), read through the actor at each use. */
static inline TiHrcData *tiDrawJointHrc(XenoActor *actor) {
    /* kept: pHrcData is struct XenoHrc * (include/main/xenoActor.h); TiHrcData is the view of it. */
    return (TiHrcData *)actor->pHrcData;
}

/* Byte offset from a base: the hierarchy's table offsets are bytes from the hierarchy data. */
#define TI_DRAW_JOINT_BYTES_AT(base, offset) ((char *)(base) + (offset))

/* Draws one actor's hierarchy: the root locator's axes, then every joint, second joint, third joint, skip, dynamics
 * node and static locator as a mesh, with its axes when gTiDrawJointGlobals.pointValue is set. The point table is first
 * rebuilt from pointExtent. */
void x3_tiDrawJointDrawActor(XenoActor *actor, float (*pGlobalMat)[4][4], float (*currentMatrix)[4][4]) {
    float jointMatrix[4][4];
    TiHrcData *hrcData;
    TiHrcLocator *locators;
    TiHrcJoint *joints;
    TiHrcJoint *secondJoints;
    TiHrcJoint *thirdJoints;
    TiHrcSkip *skips;
    TiHrcDynamics *dynamicNodes;
    TiHrcLocator *staticLocators;
    unsigned int drawCount;
    unsigned int i;
    char *collisionEntries;
    unsigned int collisionStride;

    hrcData = (TiHrcData *)actor->pHrcData;
    locators = hrcData->locators;
    joints = (TiHrcJoint *)&hrcData->locators[1];
    secondJoints = (TiHrcJoint *)TI_DRAW_JOINT_BYTES_AT(hrcData, hrcData->joint2Offset);
    thirdJoints = (TiHrcJoint *)TI_DRAW_JOINT_BYTES_AT(hrcData, hrcData->joint3Offset);
    skips = (TiHrcSkip *)TI_DRAW_JOINT_BYTES_AT(hrcData, hrcData->skipOffset);
    dynamicNodes = (TiHrcDynamics *)TI_DRAW_JOINT_BYTES_AT(hrcData, hrcData->dynamicsOffset);
    staticLocators = (TiHrcLocator *)TI_DRAW_JOINT_BYTES_AT(hrcData, hrcData->staticOffset);
    if (pGlobalMat == 0) {
        x3_assertFailed(x3_gTiDrawJointPGlobalMatText, x3_tiDrawJointAssertFile, 245);
    }
    drawCount = 0;
    /* The box corners of the 16-point mesh, set from the point extent. */
    x3_tiDrawJointMeshBase[1].x = gTiDrawJointGlobals.pointExtent;
    x3_tiDrawJointMeshBase[1].y = gTiDrawJointGlobals.pointExtent;
    x3_tiDrawJointMeshBase[3].x = gTiDrawJointGlobals.pointExtent;
    x3_tiDrawJointMeshBase[3].y = -gTiDrawJointGlobals.pointExtent;
    x3_tiDrawJointMeshBase[5].x = gTiDrawJointGlobals.pointExtent;
    x3_tiDrawJointMeshBase[5].z = gTiDrawJointGlobals.pointExtent;
    x3_tiDrawJointMeshBase[7].x = gTiDrawJointGlobals.pointExtent;
    x3_tiDrawJointMeshBase[7].z = -gTiDrawJointGlobals.pointExtent;
    x3_tiDrawJointMeshBase[8].x = gTiDrawJointGlobals.pointExtent;
    x3_tiDrawJointMeshBase[8].y = gTiDrawJointGlobals.pointExtent;
    x3_tiDrawJointMeshBase[10].x = gTiDrawJointGlobals.pointExtent;
    x3_tiDrawJointMeshBase[10].y = -gTiDrawJointGlobals.pointExtent;
    x3_tiDrawJointMeshBase[12].x = gTiDrawJointGlobals.pointExtent;
    x3_tiDrawJointMeshBase[12].z = gTiDrawJointGlobals.pointExtent;
    x3_tiDrawJointMeshBase[14].x = gTiDrawJointGlobals.pointExtent;
    x3_tiDrawJointMeshBase[14].z = -gTiDrawJointGlobals.pointExtent;
    /* The original sent a GS setup packet here (texture flush, test, frame and depth buffer registers) for the debug
     * lines. The port draws no debug lines and sets no GS registers. */
    x3_xglMatrixStackUnit();

    /* Root locator: its axes only. */
    for (i = 0; i < 1; i++) {
        if (locators[i].parent >= 0) {
            x3_xglMatrixMul(jointMatrix, *currentMatrix, pGlobalMat[locators[i].parent]);
        } else {
            QuadwordCopyMatrix(jointMatrix, currentMatrix);
        }
        if (gTiDrawJointGlobals.pointValue != 0.0f) {
            x3_xglMatrixMul(jointMatrix, *currentMatrix, pGlobalMat[drawCount++]);
            x3_tiDrawJointDrawAxes(jointMatrix, gTiDrawJointGlobals.pointValue);
        }
    }

    for (i = 0; i < tiDrawJointHrc(actor)->jointCount - 1; i += 1) {
        if (joints[i].parent >= 0) {
            x3_tiDrawJointOrientMesh(joints[i].translationDefault);
            x3_xglMatrixMul(jointMatrix, *currentMatrix, pGlobalMat[joints[i].parent]);
            x3_tiDrawJointDrawMesh(jointMatrix, x3_gTiDrawJointJointColors);
            if (gTiDrawJointGlobals.pointValue != 0.0f) {
                x3_xglMatrixMul(jointMatrix, *currentMatrix, pGlobalMat[drawCount++]);
                x3_tiDrawJointDrawAxes(jointMatrix, gTiDrawJointGlobals.pointValue);
            }
        }
    }

    if (tiDrawJointHrc(actor)->joint2Offset != 0) {
        i = 0;
        if (tiDrawJointHrc(actor)->joint2Count != 0) {
            do {
                if (secondJoints[i].parent >= 0) {
                    x3_tiDrawJointOrientMesh(secondJoints[i].translationDefault);
                    x3_xglMatrixMul(jointMatrix, *currentMatrix, pGlobalMat[secondJoints[i].parent]);
                    x3_tiDrawJointDrawMesh(jointMatrix, x3_gTiDrawJointJointColors);
                    if (gTiDrawJointGlobals.pointValue != 0.0f) {
                        x3_xglMatrixMul(jointMatrix, *currentMatrix, pGlobalMat[drawCount++]);
                        x3_tiDrawJointDrawAxes(jointMatrix, gTiDrawJointGlobals.pointValue);
                    }
                }
                i += 1;
            } while (i < tiDrawJointHrc(actor)->joint2Count);
        }
    }

    if (tiDrawJointHrc(actor)->joint3Offset != 0) {
        i = 0;
        if (tiDrawJointHrc(actor)->joint3Count != 0) {
            do {
                if (thirdJoints[i].parent >= 0) {
                    x3_tiDrawJointOrientMesh(thirdJoints[i].translationDefault);
                    x3_xglMatrixMul(jointMatrix, *currentMatrix, pGlobalMat[thirdJoints[i].parent]);
                    x3_tiDrawJointDrawMesh(jointMatrix, x3_gTiDrawJointJointColors);
                    if (gTiDrawJointGlobals.pointValue != 0.0f) {
                        x3_xglMatrixMul(jointMatrix, *currentMatrix, pGlobalMat[drawCount++]);
                        x3_tiDrawJointDrawAxes(jointMatrix, gTiDrawJointGlobals.pointValue);
                    }
                }
                i += 1;
            } while (i < tiDrawJointHrc(actor)->joint3Count);
        }
    }

    if (tiDrawJointHrc(actor)->skipOffset != 0) {
        i = 0;
        if (tiDrawJointHrc(actor)->skipCount != 0) {
            do {
                if (skips[i].parent >= 0) {
                    x3_tiDrawJointOrientMesh(skips[i].translationDefault);
                    x3_xglMatrixMul(jointMatrix, *currentMatrix, pGlobalMat[skips[i].parent]);
                    x3_tiDrawJointDrawMesh(jointMatrix, x3_gTiDrawJointJointColors);
                    if (gTiDrawJointGlobals.pointValue != 0.0f) {
                        x3_xglMatrixMul(jointMatrix, *currentMatrix, pGlobalMat[drawCount++]);
                        x3_tiDrawJointDrawAxes(jointMatrix, gTiDrawJointGlobals.pointValue);
                    }
                }
                i += 1;
            } while (i < tiDrawJointHrc(actor)->skipCount);
        }
    }

    i = 0;
    if (tiDrawJointHrc(actor)->dynamicsCount != 0) {
        do {
            collisionStride = (dynamicNodes->sphereCount + dynamicNodes->matrixCount + dynamicNodes->capsuleCount) << 4;
            if (dynamicNodes->parent >= 0) {
                x3_tiDrawJointOrientMesh(&dynamicNodes->translationDefault.x);
                x3_xglMatrixMul(jointMatrix, *currentMatrix, pGlobalMat[dynamicNodes->parent]);
                x3_tiDrawJointDrawMesh(jointMatrix, x3_gTiDrawJointDynamicColors);
                if (gTiDrawJointGlobals.pointValue != 0.0f) {
                    x3_xglMatrixMul(jointMatrix, *currentMatrix, pGlobalMat[drawCount++]);
                    x3_tiDrawJointDrawAxes(jointMatrix, gTiDrawJointGlobals.pointValue);
                }
            }
            collisionEntries = (char *)(dynamicNodes + 1);
            dynamicNodes = (TiHrcDynamics *)(collisionEntries + collisionStride);
            i += 1;
        } while (i < tiDrawJointHrc(actor)->dynamicsCount);
    }

    if (tiDrawJointHrc(actor)->staticOffset != 0) {
        i = 0;
        if (tiDrawJointHrc(actor)->staticCount != 0) {
            do {
                if (staticLocators[i].parent >= 0) {
                    x3_xglMatrixMul(jointMatrix, *currentMatrix, pGlobalMat[staticLocators[i].parent]);
                } else {
                    QuadwordCopyMatrix(jointMatrix, currentMatrix);
                }
                if (gTiDrawJointGlobals.pointValue != 0.0f) {
                    x3_xglMatrixMul(jointMatrix, *currentMatrix, pGlobalMat[drawCount++]);
                    x3_tiDrawJointDrawAxes(jointMatrix, gTiDrawJointGlobals.pointValue);
                }
                i += 1;
            } while (i < tiDrawJointHrc(actor)->staticCount);
        }
    }
}

/* .data: the axis and mesh tables, in address order. */
Vector4 x3_tiDrawJointAxisXPoints[2] = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
unsigned int x3_tiDrawJointAxisXColour[4] = {0xFF, 0, 0, 0xFF};
Vector4 x3_tiDrawJointAxisYPoints[2] = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
unsigned int x3_tiDrawJointAxisYColour[4] = {0, 0xFF, 0, 0xFF};
Vector4 x3_tiDrawJointAxisZPoints[2] = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
unsigned int x3_tiDrawJointAxisZColour[4] = {0, 0, 0xFF, 0xFF};
Vector4 x3_tiDrawJointMeshBase[16] = {
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f},  {0.0f, -0.0f, 0.0f, 1.0f},
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f},  {0.0f, 0.0f, -0.0f, 1.0f},
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, -0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f},
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
Vector4 x3_tiDrawJointRefAxis[1] = {{1.0f, 0.0f, 0.0f, 1.0f}};
unsigned int x3_gTiDrawJointJointColors[8] = {0x60, 0x60, 0xAA, 0xFF, 0xCC, 0xAA, 0xFF, 0xFF};
unsigned int x3_gTiDrawJointDynamicColors[8] = {0xAA, 0x60, 0x60, 0xFF, 0xFF, 0xCC, 0xAA, 0xFF};

/* .rodata: the assert file name and the pGlobalMat literal of tiDrawJointDrawActor. */
const char x3_tiDrawJointAssertFile[24] = "TiDrawJoint.euc.c";
const char x3_gTiDrawJointPGlobalMatText[16] = "pGlobalMat";
