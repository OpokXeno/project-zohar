#include "common.h"
#include "main/assert_fail.h"
#include "main/TiDrawJoint.h"
#include "main/TiMRPackage.h"
#include "main/xgl_2.h"
#include "main/ti_dynamics_node.h"
#include "main/xgl_studio.h"

/* Four-word GIF tag quadword written to the scratchpad packet. */
typedef struct TiDrawJointGifTag {
    unsigned int nloop_eop;     /* NLOOP (bits 0-14) and EOP (bit 15) */
    unsigned int nreg_flg_prim; /* NREG (28-31), FLG (26-27), PRE (14) and PRIM (15-25) */
    unsigned int regs_lo;       /* register list, one nibble per register */
    unsigned int regs_hi;
} TiDrawJointGifTag;

/* Per-joint GIF tag state: each field is one bit group of the tag. */
typedef struct TiDrawJointGifState {
    unsigned char eop; /* +0x00 */
    unsigned char unmodeled_01[0x3];
    int nloop;               /* +0x04 */
    unsigned char nreg;      /* +0x08 */
    unsigned char flg;       /* +0x09 */
    unsigned char pre;       /* +0x0A */
    unsigned char prim_type; /* +0x0B */
    unsigned char prim_iip;  /* +0x0C */
    unsigned char prim_tme;  /* +0x0D */
    unsigned char prim_fge;  /* +0x0E */
    unsigned char prim_abe;  /* +0x0F */
    unsigned char prim_aa1;  /* +0x10 */
    unsigned char prim_ctxt; /* +0x11 */
    unsigned char prim_fix;  /* +0x12 */
} TiDrawJointGifState;

/* Debug drawing, not drawn here. The original wrote the GIF tag header for state into the packet: NLOOP from
 * state->nloop with EOP when state->eop is set, NREG, FLG, PRE and the PRIM bits (type, IIP, TME, FGE, ABE, AA1, CTXT,
 * FIX) from state, and the register list RGBAQ, ST, XYZ2. */
void x2_tiDrawJointSetGifTag(TiDrawJointGifTag *tag, const TiDrawJointGifState *state) {}

#include "main/xgl_camera.h"
#include "main/xenoActor.h"

/* Transforms count points through the active camera's view matrix and screen (RTPS). */
void x2_tiDrawJointScreenPoints(unsigned int count, const Vector4 *source, ScreenVector4 *destination) {
    XglCamera *camera;
    const Vector4 *points;

    points = source;
    x2_xglMatrixStackPush();
    camera = x2_xglStudioGetActiveCamera();
    x2_xglMatrixStackLoad(camera->volume[0].viewMatrix);
    while (count != 0) {
        x2_xglMatrixStackRTPS(destination, points, &camera->screen.screenScale, &camera->screen.screenOffset);
        points += 1;
        destination += 1;
        count -= 1;
    }
    x2_xglMatrixStackPop(1);
}

#include "shared.h"

/* Transforms count points by matrix into destination; each result gets w = 1. */
void x2_tiDrawJointTransformPoints(unsigned int count, Matrix4 matrix, const Vector4 *source, Vector4 *destination) {
    unsigned int index;

    index = 0;
    if (count != 0) {
        do {
            x2_xglVectorMulMat(destination, matrix, source);
            destination->w = 1.0f;
            index += 1;
            source += 1;
            destination += 1;
        } while (index < count);
    }
}

extern TiDrawJointGifState x2_tiDrawJointGifState;
const char x2_tiDrawJointAssertSrc[8] = "pSrc";
const char x2_tiDrawJointFileName[24] = "../TiDrawJoint.euc.c";
const char x2_tiDrawJointAssertCol[8] = "pCol";
const char x2_tiDrawJointAssertVif1Pk[8] = "pVIF1PK";

/* Debug drawing, not drawn here. The original asserted source (pSrc) and colour (pCol), cleared the TME bit of
 * tiDrawJointGifState and built, in the scratchpad, count / 2 lines from the screen points taken two at a time: per
 * vertex an RGBAQ quadword (colour[0..2], alpha 255), an ST quadword of zeros and an XYZ2 quadword (x, y, and z = the
 * first point's z when flag is set, else 0xFFFF00). It stopped at the first pair with a point outside the 16-bit
 * GS window or a negative z. With vertices built, it asserted the current packet (pVIF1PK), set the tag's NLOOP to
 * the vertex count, wrote the GIF tag (tiDrawJointSetGifTag from tiDrawJointGifState: EOP, PRE, NREG 3, PRIM type 1 = lines, Gouraud) and sent
 * the tag and the vertices (3 quadwords each) as VIF1 CNT + DIRECTHL data. */
void x2_tiDrawJointPackPoints(unsigned int count, const ScreenVector4 *source, const unsigned int *colour, int flag) {}

const char x2_tiDrawJointAssertTransMat[16] = "pTransMat";
extern AlignedVector4 x2_tiDrawJointAxisPointsX[];
extern Vector4 x2_tiDrawJointAxisPointsY[];
extern Vector4 x2_tiDrawJointAxisPointsZ[];
extern unsigned int x2_tiDrawJointAxisColourX[];
extern unsigned int x2_tiDrawJointAxisColourY[];
extern unsigned int x2_tiDrawJointAxisColourZ[];

/* Draws the three point stages: each transforms two points through matrix, screens them and
 * packs them with its colour block. value is written into one point of each stage first. */
void x2_tiDrawJointDrawAxes(Matrix4 matrix, float value) {
    ScreenVector4 screen[2];
    Vector4 local[2];

    if (matrix == 0) {
        x2_assertFailed(x2_tiDrawJointAssertTransMat, x2_tiDrawJointFileName, 185);
    }
    x2_tiDrawJointAxisPointsX[1].x = value;
    x2_tiDrawJointAxisPointsY[1].y = value;
    x2_tiDrawJointAxisPointsZ[1].z = value;
    x2_tiDrawJointTransformPoints(2, matrix, x2_tiDrawJointAxisPointsX, local);
    x2_tiDrawJointScreenPoints(2, local, screen);
    x2_tiDrawJointPackPoints(2, screen, x2_tiDrawJointAxisColourX, 1);
    x2_tiDrawJointTransformPoints(2, matrix, x2_tiDrawJointAxisPointsY, local);
    x2_tiDrawJointScreenPoints(2, local, screen);
    x2_tiDrawJointPackPoints(2, screen, x2_tiDrawJointAxisColourY, 1);
    x2_tiDrawJointTransformPoints(2, matrix, x2_tiDrawJointAxisPointsZ, local);
    x2_tiDrawJointScreenPoints(2, local, screen);
    x2_tiDrawJointPackPoints(2, screen, x2_tiDrawJointAxisColourZ, 1);
}

const char x2_tiDrawJointAssertCurrMat[16] = "pCurrMat";
static Vector4 tiDrawJointMeshPoints[16];
static Vector4 tiDrawJointMeshTransformed[16];
static ScreenVector4 tiDrawJointMeshScreenPoints[16];

/* Draws the 16-point mesh tiDrawJointMeshPoints through current_matrix (asserted as pCurrMat).
 * colour reaches the packet builder in its colour position (asserted as pCol there). */
void x2_tiDrawJointDrawMesh(Matrix4 current_matrix, const unsigned int *colour) {
    if (current_matrix == 0) {
        x2_assertFailed(x2_tiDrawJointAssertCurrMat, x2_tiDrawJointFileName, 210);
    }
    x2_tiDrawJointTransformPoints(16, current_matrix, tiDrawJointMeshPoints, tiDrawJointMeshTransformed);
    x2_tiDrawJointScreenPoints(16, tiDrawJointMeshTransformed, tiDrawJointMeshScreenPoints);
    x2_tiDrawJointPackPoints(16, tiDrawJointMeshScreenPoints, colour, 0);
}

extern Vector4 x2_tiDrawJointMeshBase[];
extern Vector4 x2_tiDrawJointRefAxis[];

/* Normalises the axis into a Vector4 with w = 1, records its length in four table points, then
 * transforms the table: negated when XrgQuaternionFromVectors returns 0, else through the quaternion matrix. */
void x2_tiDrawJointOrientMesh(const float *axis) {
    Vector4 normal;
    Vector4 quaternion;
    Matrix4 matrix;
    float length;
    float scale;
    unsigned int index;

    length = __builtin_sqrtf(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    if (length != 1.0f) {
        if (length == 0.0f) {
            length = 1.0e-7f;
        }
        scale = 1.0f / length;
        normal.x = axis[0] * scale;
        normal.y = axis[1] * scale;
        normal.z = axis[2] * scale;
    } else {
        normal.x = axis[0];
        normal.y = axis[1];
        normal.z = axis[2];
    }
    normal.w = 1.0f;
    x2_tiDrawJointMeshBase[9].x = length;
    x2_tiDrawJointMeshBase[11].x = length;
    x2_tiDrawJointMeshBase[13].x = length;
    x2_tiDrawJointMeshBase[15].x = length;
    if (x2_XrgQuaternionFromVectors(&quaternion, x2_tiDrawJointRefAxis, &normal) == 0) {
        for (index = 0; index < 16; index += 1) {
            tiDrawJointMeshPoints[index].x = -x2_tiDrawJointMeshBase[index].x;
            tiDrawJointMeshPoints[index].y = -x2_tiDrawJointMeshBase[index].y;
            tiDrawJointMeshPoints[index].z = -x2_tiDrawJointMeshBase[index].z;
            tiDrawJointMeshPoints[index].w = 1.0f;
        }
    } else {
        x2_XrgQuaternionToMatrix(matrix, &quaternion);
        for (index = 0; index < 16; index += 1) {
            x2_xglVectorMulMat(&tiDrawJointMeshPoints[index], matrix, &x2_tiDrawJointMeshBase[index]);
        }
    }
}

#include "quadword.h"

extern unsigned int x2_tiDrawJointColourDefault[];
extern unsigned int x2_tiDrawJointColourSelectA[];
extern unsigned int x2_tiDrawJointColourDefaultE[];
extern unsigned int x2_tiDrawJointColourSelectE[];
const char x2_tiDrawJointAssertGlobalMat[16] = "pGlobalMat";

/* Two debug settings of the joint drawing: the extent of the joint mesh and the axis length (no axes when 0). The
 * original read them at +0xF40 and +0xF44 of a .bss block (tiDrawJointGlobals, 0xACBA00) that nothing in the game
 * writes, so both stay 0. */
static struct {
    float pointExtent;
    float pointValue;
} tiDrawJointGlobals;

/* Builds the point table from the extent, then draws the six list groups of the actor's hierarchy through the
 * current matrix; the actor's two selection cursors (itemCursorA, itemCursorB) pick the highlighted meshes and are
 * reset to -1 at the end. */
void x2_tiDrawJointDrawLists(struct XenoActor *actor, float (*pGlobalMat)[4][4], float (*current)[4][4]) {
    TiHrcData *hrc = actor->pack.hrcData;
    float jointMatrix[4][4];
    int meshCount;
    unsigned int drawCount;
    unsigned int i;
    unsigned int count5;
    unsigned int stride;
    char *nextPart;
    TiHrcJoint *partsA;
    TiHrcJoint *partsB;
    TiHrcJoint *partsC;
    TiHrcSkip *partsD;
    TiHrcDynamics *partsE;
    TiHrcStatic *partsF;
    TiHrcLocator *head;

    partsA = hrc->joints;
    partsB = (TiHrcJoint *)((char *)hrc + hrc->joint2Offset);
    partsC = (TiHrcJoint *)((char *)hrc + hrc->joint3Offset);
    partsD = (TiHrcSkip *)((char *)hrc + hrc->skipOffset);
    partsE = (TiHrcDynamics *)((char *)hrc + hrc->dynamicsOffset);
    partsF = (TiHrcStatic *)((char *)hrc + hrc->staticOffset);
    head = hrc->locators;
    meshCount = 0;
    if (pGlobalMat == 0) {
        x2_assertFailed(x2_tiDrawJointAssertGlobalMat, x2_tiDrawJointFileName, 309);
    }
    x2_tiDrawJointMeshBase[1].x = tiDrawJointGlobals.pointExtent;
    x2_tiDrawJointMeshBase[1].y = tiDrawJointGlobals.pointExtent;
    x2_tiDrawJointMeshBase[3].x = tiDrawJointGlobals.pointExtent;
    x2_tiDrawJointMeshBase[3].y = -tiDrawJointGlobals.pointExtent;
    x2_tiDrawJointMeshBase[5].x = tiDrawJointGlobals.pointExtent;
    x2_tiDrawJointMeshBase[5].z = tiDrawJointGlobals.pointExtent;
    x2_tiDrawJointMeshBase[7].x = tiDrawJointGlobals.pointExtent;
    x2_tiDrawJointMeshBase[7].z = -tiDrawJointGlobals.pointExtent;
    x2_tiDrawJointMeshBase[8].x = tiDrawJointGlobals.pointExtent;
    x2_tiDrawJointMeshBase[8].y = tiDrawJointGlobals.pointExtent;
    x2_tiDrawJointMeshBase[10].x = tiDrawJointGlobals.pointExtent;
    x2_tiDrawJointMeshBase[10].y = -tiDrawJointGlobals.pointExtent;
    x2_tiDrawJointMeshBase[14].z = -tiDrawJointGlobals.pointExtent;
    x2_tiDrawJointMeshBase[12].x = tiDrawJointGlobals.pointExtent;
    x2_tiDrawJointMeshBase[12].z = tiDrawJointGlobals.pointExtent;
    x2_tiDrawJointMeshBase[14].x = tiDrawJointGlobals.pointExtent;
    x2_xglMatrixStackUnit();

    drawCount = 0;
    {
        i = 0;
        do {
            if (head[i].parent >= 0) {
                x2_xglMatrixMul(jointMatrix, *current, pGlobalMat[head[i].parent]);
            } else {
                QuadwordCopyMatrix(jointMatrix, current);
            }
            if (tiDrawJointGlobals.pointValue != 0.0f) {
                x2_xglMatrixMul(jointMatrix, *current, pGlobalMat[drawCount++]);
                x2_tiDrawJointDrawAxes(jointMatrix, tiDrawJointGlobals.pointValue);
            }
            i += 1;
        } while (i < 2);
    }

    {
        for (i = 0; i < hrc->jointCount - 2; i += 1) {
            if (partsA[i].parent >= 0) {
                x2_tiDrawJointOrientMesh(partsA[i].translationDefault);
                x2_xglMatrixMul(jointMatrix, *current, pGlobalMat[partsA[i].parent]);
                if ((int)i - 2 == actor->itemCursorA) {
                    x2_tiDrawJointDrawMesh(jointMatrix, x2_tiDrawJointColourSelectA);
                } else {
                    x2_tiDrawJointDrawMesh(jointMatrix, x2_tiDrawJointColourDefault);
                }
                if (tiDrawJointGlobals.pointValue != 0.0f) {
                    x2_xglMatrixMul(jointMatrix, *current, pGlobalMat[drawCount++]);
                    x2_tiDrawJointDrawAxes(jointMatrix, tiDrawJointGlobals.pointValue);
                }
            }
        }
    }

    if (hrc->joint2Offset != 0) {
        i = 0;
        if (hrc->joint2Count != 0) {
            do {
                if (partsB[i].parent >= 0) {
                    x2_tiDrawJointOrientMesh(partsB[i].translationDefault);
                    x2_xglMatrixMul(jointMatrix, *current, pGlobalMat[partsB[i].parent]);
                    x2_tiDrawJointDrawMesh(jointMatrix, x2_tiDrawJointColourDefault);
                    if (tiDrawJointGlobals.pointValue != 0.0f) {
                        x2_xglMatrixMul(jointMatrix, *current, pGlobalMat[drawCount++]);
                        x2_tiDrawJointDrawAxes(jointMatrix, tiDrawJointGlobals.pointValue);
                    }
                }
                i += 1;
            } while (i < hrc->joint2Count);
        }
    }

    if (hrc->joint3Offset != 0) {
        i = 0;
        if (hrc->joint3Count != 0) {
            do {
                if (partsC[i].parent >= 0) {
                    x2_tiDrawJointOrientMesh(partsC[i].translationDefault);
                    x2_xglMatrixMul(jointMatrix, *current, pGlobalMat[partsC[i].parent]);
                    x2_tiDrawJointDrawMesh(jointMatrix, x2_tiDrawJointColourDefault);
                    if (tiDrawJointGlobals.pointValue != 0.0f) {
                        x2_xglMatrixMul(jointMatrix, *current, pGlobalMat[drawCount++]);
                        x2_tiDrawJointDrawAxes(jointMatrix, tiDrawJointGlobals.pointValue);
                    }
                }
                i += 1;
            } while (i < hrc->joint3Count);
        }
    }

    if (hrc->skipOffset != 0) {
        i = 0;
        if (hrc->skipCount != 0) {
            do {
                if (partsD[i].parent >= 0) {
                    x2_tiDrawJointOrientMesh(partsD[i].translationDefault);
                    x2_xglMatrixMul(jointMatrix, *current, pGlobalMat[partsD[i].parent]);
                    x2_tiDrawJointDrawMesh(jointMatrix, x2_tiDrawJointColourDefault);
                    if (tiDrawJointGlobals.pointValue != 0.0f) {
                        x2_xglMatrixMul(jointMatrix, *current, pGlobalMat[drawCount++]);
                        x2_tiDrawJointDrawAxes(jointMatrix, tiDrawJointGlobals.pointValue);
                    }
                }
                i += 1;
            } while (i < hrc->skipCount);
        }
    }

    i = 0;
    if (hrc->dynamicsCount != 0) {
        do {
            stride = (partsE->sphereCount + partsE->matrixCount + partsE->capsuleCount) << 4;
            if (partsE->parent >= 0) {
                x2_tiDrawJointOrientMesh(&partsE->translationDefault.x);
                x2_xglMatrixMul(jointMatrix, *current, pGlobalMat[partsE->parent]);
                if (meshCount == actor->itemCursorB) {
                    x2_tiDrawJointDrawMesh(jointMatrix, x2_tiDrawJointColourSelectE);
                } else {
                    x2_tiDrawJointDrawMesh(jointMatrix, x2_tiDrawJointColourDefaultE);
                }
                if (tiDrawJointGlobals.pointValue != 0.0f) {
                    x2_xglMatrixMul(jointMatrix, *current, pGlobalMat[drawCount++]);
                    x2_tiDrawJointDrawAxes(jointMatrix, tiDrawJointGlobals.pointValue);
                }
            }
            nextPart = (char *)(partsE + 1);
            partsE = (TiHrcDynamics *)(nextPart + stride);
            meshCount++;
            i += 1;
        } while (i < hrc->dynamicsCount);
    }

    if (hrc->staticOffset != 0) {
        i = 0;
        if (hrc->staticCount != 0) {
            do {
                if (partsF[i].transform.parent >= 0) {
                    x2_xglMatrixMul(jointMatrix, *current, pGlobalMat[partsF[i].transform.parent]);
                } else {
                    QuadwordCopyMatrix(jointMatrix, current);
                }
                if (tiDrawJointGlobals.pointValue != 0.0f) {
                    x2_xglMatrixMul(jointMatrix, *current, pGlobalMat[drawCount++]);
                    x2_tiDrawJointDrawAxes(jointMatrix, tiDrawJointGlobals.pointValue);
                }
                i += 1;
            } while (i < hrc->staticCount);
        }
    }

    actor->itemCursorA = -1;
    actor->itemCursorB = -1;
}
/* Per-joint GIF tag state; the struct is 19 bytes, the rest of its 32-byte slot is alignment fill. */
TiDrawJointGifState x2_tiDrawJointGifState = {1, {0, 0, 0}, 0, 3, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0};

/* Axis end points (index 1 is moved to the axis length) and their colours. */
AlignedVector4 x2_tiDrawJointAxisPointsX[2] = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
unsigned int x2_tiDrawJointAxisColourX[4] = {0xffu, 0u, 0u, 0xffu};
Vector4 x2_tiDrawJointAxisPointsY[2] = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
unsigned int x2_tiDrawJointAxisColourY[4] = {0u, 0xffu, 0u, 0xffu};
Vector4 x2_tiDrawJointAxisPointsZ[2] = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
unsigned int x2_tiDrawJointAxisColourZ[4] = {0u, 0u, 0xffu, 0xffu};

/* Base of the 16-point mesh, before orientation. */
Vector4 x2_tiDrawJointMeshBase[16] = {
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f},  {0.0f, -0.0f, 0.0f, 1.0f},
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f},  {0.0f, 0.0f, -0.0f, 1.0f},
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, -0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f},
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};

Vector4 x2_tiDrawJointRefAxis[1] = {{1.0f, 0.0f, 0.0f, 1.0f}};

unsigned int x2_tiDrawJointColourDefault[4] = {0x60u, 0x60u, 0xaau, 0xffu};
unsigned int x2_tiDrawJointColourSelectA[4] = {0xccu, 0xaau, 0xffu, 0xffu};
unsigned int x2_tiDrawJointColourDefaultE[4] = {0xaau, 0x60u, 0x60u, 0xffu};
unsigned int x2_tiDrawJointColourSelectE[4] = {0xffu, 0xccu, 0xaau, 0xffu};
