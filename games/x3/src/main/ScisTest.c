#include "common.h"
#include "shared.h"
#include "gs.h"
#include "main/xgl_2.h"
#include "main/xgl_pad.h"
#include "main/xenoActor.h"
#include "main/assert_fail.h"

/* One direct-queue record: a GS register value and its register address. */
typedef struct QueueRecord {
    u64 value;
    u64 reg;
} QueueRecord;

/* 8-aligned RGBA words, copied with ld/sd; RGB share alias-0 union semantics while alpha is plain int. */
typedef union ColourPair {
    u64 word;
    int i[2];
} ColourPair;

typedef union ColourInt {
    u32 u;
    int i;
} ColourInt;

typedef struct ColourWords {
    ColourPair rg;
    ColourInt blue;
    int alpha;
} ColourWords;

/* A one-int view: the queue count read and written through a struct keeps its own alias set. */
typedef struct SmallInt {
    int value;
} SmallInt;

#define QUEUE_COUNT (((SmallInt *)&x3_xglDirectQueueCount)->value)

extern QueueRecord *x3_xglDirectQueueBuffer;
extern int x3_xglDirectQueueCount;
extern const u32 x3_scisTestColourWords[4];
XglCamera *x3_xglStudioSelectGetActiveCamera(int studio_index);
void x3_xglCurMatrixSet(Matrix4 matrix);
void x3_xglCurApplyVector(Vector4 *outVector, const Vector4 *vector);
void x3_nmlPacketGsInit(void);
void x3_xglDirectQueueDefer(int a, int b);

/* VU0: x and y of the vector to 12.4 fixed point, z to an integer (the GS vertex). */
static inline void gsVertexFixed(ScreenVector4 *screenVertex, const Vector4 *sourceVector) {
    __asm__ __volatile__("lqc2 vf31, 0(%2)\n"
                         "vftoi4.xy vf23, vf31\n"
                         "vftoi0.z vf23, vf31\n"
                         "sqc2 vf23, 0(%1)\n"
                         : "=m"(*screenVertex)
                         : "r"(screenVertex), "r"(sourceVector), "m"(*sourceVector));
}

/* The next free record of the direct queue. */
static inline QueueRecord *queueBegin(void) {
    return (QueueRecord *)x3_xglDirectQueueBuffer + QUEUE_COUNT;
}

/* Adds the committed records to the queue count and defers the direct queue. */
static inline void queueCommit(QueueRecord *nextRecord, QueueRecord *firstRecord) {
    QUEUE_COUNT += ((u32)nextRecord - (u32)firstRecord) >> 4;
    x3_xglDirectQueueDefer(0, 10);
}

/*
 * Draws a small test line strip (it sets no scissor and draws no quad): projects four start points through the
 * active camera, keeps the ones in front of the screen (z >= 0), then queues a GS test state, a PRIM of type 2
 * (line strip) and one coloured vertex per visible point.
 */
void x3_scisTestDrawLineStrip(void) {
    XglCamera *camera;
    ColourWords colour;
    DoublewordAlignedVector4 pointA;
    DoublewordAlignedVector4 pointB;
    ScreenVector4 xyz;
    Vector4 cull;
    Vector4 startPoints[64];
    Vector4 screenPoints[64];
    Vector4 visiblePoints[128];
    QueueRecord *queueStart;
    QueueRecord *queueRecord;
    int visibleCount;
    int i;
    int shade;
    float *yCoord;
    float *zCoord;
    float clipW;
    int pointCount;
    int clipped;
    float *zCursor;

    /* The two start vectors, read as plain (writable-typed) data: a const view reorders their loads. */
    extern DoublewordAlignedVector4 x3_scisTestStartA;
    extern DoublewordAlignedVector4 x3_scisTestStartB;

    visibleCount = 0;
    colour = *(const ColourWords *)x3_scisTestColourWords;
    pointA = x3_scisTestStartA;
    pointB = x3_scisTestStartB;
    camera = x3_xglStudioSelectGetActiveCamera(0);

    pointCount = 0;
    for (i = 0; i < 2; i++) {
        pointA.x = 0.0f;
        pointA.z = (float)i * 0.5f;
        pointB.x = 0.5f;
        pointB.z = (float)i * 0.5f;
        startPoints[pointCount] = pointA;
        pointCount++;
        startPoints[pointCount] = pointB;
        pointCount++;
    }

    for (i = 0; i < pointCount; i++) {
        x3_xglCurMatrixSet(camera->volume[0].viewMatrix);
        x3_xglCurApplyVector(&pointA, &startPoints[i]);
        clipW = pointA.w;
        pointA.x = pointA.x / clipW;
        pointA.y = pointA.y / clipW;
        pointA.z = pointA.z / clipW;
        pointA.w = clipW / clipW;
        pointA.x = pointA.x * camera->screen.screenScale.x;
        pointA.y = pointA.y * camera->screen.screenScale.y;
        screenPoints[i] = pointA;
    }

    i = 0;
    if (pointCount != 0) {
        zCursor = &screenPoints[0].z;
        do {
            clipped = 0;
            if (*zCursor < 0.0f) {
                clipped = 1;
            }
            if (!clipped) {
                visiblePoints[visibleCount] = screenPoints[i];
                visibleCount++;
            }
            zCursor += 4;
        } while (++i < pointCount);
    }

    x3_nmlPacketGsInit();
    queueStart = queueRecord = queueBegin();
    queueRecord->value = GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2);
    queueRecord->reg = GS_TEST_1;
    queueRecord++;
    queueRecord->value = GS_SET_PRIM(2, 0, 0, 0, 0, 0, 0, 0, 0);
    queueRecord->reg = GS_PRIM;
    queueRecord++;

    for (i = 0; i < visibleCount; i++) {
        float *zBase = &visiblePoints[0].y;

        shade = (int)((float)i * 30.0f);
        colour.rg.i[0] = shade;
        colour.rg.i[1] = shade;
        (&visiblePoints[i])->x += camera->screen.screenOffset.x;
        yCoord = &visiblePoints[i].y;
        *yCoord += camera->screen.screenOffset.y;
        /* kept: the z lane is reached by the stride-4 walk from word 1 (the direct &visiblePoints[i].z is NOTSTRICT).
         */
        zCoord = &zBase[i * 4 + 1];
        *zCoord *= camera->screen.screenScale.z;
        *zCoord += camera->screen.screenOffset.z;
        gsVertexFixed(&xyz, &visiblePoints[i]);
        queueRecord->value = GS_SET_RGBAQ(colour.rg.i[0], colour.rg.i[1], colour.blue.i, colour.alpha, 0x3F800000);
        queueRecord->reg = GS_RGBAQ;
        queueRecord++;
        queueRecord->value = GS_SET_XYZ(xyz.x, xyz.y, xyz.z);
        queueRecord->reg = GS_XYZF2;
        queueRecord++;
    }

    queueCommit(queueRecord, queueStart);
}

void x3_scisTestDrawLineStrip(void);

enum ScisTestPath { PATH_MDL, PATH_TEX, PATH_XHR, PATH_XAP, PATH_COUNT };

typedef struct ScisTestPathTable {
    const char *file[2][PATH_COUNT];
} ScisTestPathTable;

extern const ScisTestPathTable x3_scisTestActorPathTable;
extern PadRecord x3_PadData[2];
XenoActor *x3_XenoActorAlloc(void);
int x3_XenoActorRebuildBuffers(XenoActor *actor);
void x3_XenoActorDoit(void);
void x3_XenoActorDisp(void);
void x3_XenoActorPoolInitDefault(void);
void x3_XenoActorReleaseAll(void);
void x3_XenoActorSetHoldFlag(void);
void x3_XenoActorClearHoldFlag(void);
void x3_XenoActorRequestLocalBlend(XenoActor *actor);
void x3_XenoActorSetBlendFrames(XenoActor *actor, float value);
void x3_XenoActorSetMode(XenoActor *actor, u32 mode);
void x3_xglStudioReset(void);
void x3_xglStudioMainCameraInit(void);
void x3_xglCameraSetPadPort(XglCamera *camera, int port);
void x3_xglRenderClearFrame(void);
void x3_xglSleep(void);
u32 x3_xglSRand(void);
void x3_setCurrentStudio(s32 studio_index);
void x3_studioCameraAt(XglCamera **camera, int index);
void x3_pxySetFieldMode(int enabled);
int x3_testLoadFile(int *loadAddr, const char *path);

/* SCIS test data: the colour and start vectors read by scisTestDrawLineStrip and the path table of scisTestRun. */
const u32 x3_scisTestColourWords[4] = {0x80, 0x80, 0x80, 0x80};

const float x3_scisTestStartA[4] = {0.0f, 1.0f, 0.0f, 1.0f};

const float x3_scisTestStartB[4] = {0.0f, 1.0f, 0.0f, 1.0f};

const char x3_gScisTestJrModelPath[48] = "host0:/home/xeno/work/iwase/EP3/C3jr00.pxy";

const char x3_gScisTestJrTexturePath[48] = "host0:/home/xeno/work/iwase/EP3/C3jr00.txy";

const char x3_gScisTestJrHeaderPath[48] = "host0:/home/xeno/work/iwase/EP3/C3jr00.xhr";

const char x3_gScisTestJrModePath[48] = "host0:/home/xeno/work/iwase/EP3/C3jr00.xap";

const char x3_gScisTestZiggyModelPath[48] = "host0:/home/xeno/work/iwase/EP3/C3ziggy00.pxy";

const char x3_gScisTestZiggyTexturePath[48] = "host0:/home/xeno/work/iwase/EP3/C3ziggy00.txy";

const char x3_gScisTestZiggyHeaderPath[48] = "host0:/home/xeno/work/iwase/EP3/C3ziggy00.xhr";

const ScisTestPathTable x3_scisTestActorPathTable = {
    {
        {x3_gScisTestJrModelPath, x3_gScisTestJrTexturePath, x3_gScisTestJrHeaderPath, x3_gScisTestJrModePath},
        {x3_gScisTestZiggyModelPath, x3_gScisTestZiggyTexturePath, x3_gScisTestZiggyHeaderPath, x3_gScisTestJrModePath},
    },
};

/* SCIS test scene: loads the map and the two actor sets of actorPathTable, places the actors, then runs the per-frame
 * control loop until the pad holds 0x0100 with 0x0800 pressed (heldAndPressed, low and high halfword). */
void x3_scisTestRun(void) {
    ScisTestPathTable actorPathTable;
    int loadCursor;
    XglCamera *camera;
    XenoActor *mapActor;
    XenoActor *actors[2];
    u32 i;
    int holdMode;

    loadCursor = 0xE00000;
    actorPathTable = x3_scisTestActorPathTable;
    holdMode = 0;
    x3_XenoActorPoolInitDefault();
    x3_xglStudioReset();
    x3_setCurrentStudio(0);
    x3_xglStudioMainCameraInit();
    camera = ((XglCamera * (*)(int camera_index)) x3_xglStudioGetCamera2)(0);
    camera->cameraState = 2;
    x3_xglCameraSetPadPort(camera, 0);

    mapActor = x3_XenoActorAlloc();
    if (mapActor == 0) {
        x3_assertFailed("pMap", "ScisTest.euc.c", 150);
    }
    mapActor->rsrc[XAct_Rsrc_MDL] = x3_testLoadFile(&loadCursor, "host0:/home/xeno/work/iwase/E2_MOM04_EVA.pxy");
    mapActor->rsrc[XAct_Rsrc_TEX] = x3_testLoadFile(&loadCursor, "host0:/home/xeno/work/iwase/E2_MOM04_EVA.txy");
    if (mapActor->rsrc[XAct_Rsrc_MDL] == 0) {
        x3_assertFailed("pMap->rsrc[XAct_Rsrc_MDL]", "ScisTest.euc.c", 153);
    }
    if (mapActor->rsrc[XAct_Rsrc_TEX] == 0) {
        x3_assertFailed("pMap->rsrc[XAct_Rsrc_TEX]", "ScisTest.euc.c", 154);
    }

    for (i = 0; i < 2; i++) {
        actors[i] = x3_XenoActorAlloc();
        actors[i]->rsrc[XAct_Rsrc_MDL] = x3_testLoadFile(&loadCursor, actorPathTable.file[i][PATH_MDL]);
        actors[i]->rsrc[XAct_Rsrc_TEX] = x3_testLoadFile(&loadCursor, actorPathTable.file[i][PATH_TEX]);
        actors[i]->rsrc[XAct_Rsrc_XHR] = x3_testLoadFile(&loadCursor, actorPathTable.file[i][PATH_XHR]);
        actors[i]->rsrc[XAct_Rsrc_XAP] = x3_testLoadFile(&loadCursor, actorPathTable.file[i][PATH_XAP]);
        if (actors[i]->rsrc[XAct_Rsrc_MDL] == 0) {
            x3_assertFailed("pAct[i]->rsrc[XAct_Rsrc_MDL] != NULL", "ScisTest.euc.c", 165);
        }
        if (actors[i]->rsrc[XAct_Rsrc_TEX] == 0) {
            x3_assertFailed("pAct[i]->rsrc[XAct_Rsrc_TEX] != NULL", "ScisTest.euc.c", 166);
        }
        if (actors[i]->rsrc[XAct_Rsrc_XHR] == 0) {
            x3_assertFailed("pAct[i]->rsrc[XAct_Rsrc_XHR] != NULL", "ScisTest.euc.c", 167);
        }
        if (actors[i]->rsrc[XAct_Rsrc_XAP] == 0) {
            x3_assertFailed("pAct[i]->rsrc[XAct_Rsrc_XAP] != NULL", "ScisTest.euc.c", 168);
        }
        ((DoublewordVector4 *)&actors[i]->position)->vector.x += (float)i;
        ((DoublewordVector4 *)&actors[i]->position)->vector.z -= 1.0f;
        x3_XenoActorRebuildBuffers(actors[i]);
    }

    if ((x3_PadData[0].heldAndPressed & (0x0100 | (0x0800 << 16))) != (0x0100 | (0x0800 << 16))) {
        do {
            x3_studioCameraAt(&camera, 0);
            x3_pxySetFieldMode(1);
            if (x3_PadData[0].repeated & 0x10) {
                OffsetTable *xapModeTable = actors[0]->rsrc[XAct_Rsrc_XAP];
                x3_XenoActorSetBlendFrames(actors[0], 10.0f);
                x3_XenoActorRequestLocalBlend(actors[0]);
                x3_XenoActorSetMode(actors[0], x3_xglSRand() % xapModeTable->count);
            }
            if (x3_PadData[0].repeated & 0x40) {
                OffsetTable *xapModeTable = actors[1]->rsrc[XAct_Rsrc_XAP];
                x3_XenoActorSetBlendFrames(actors[1], 20.0f);
                x3_XenoActorRequestLocalBlend(actors[1]);
                x3_XenoActorSetMode(actors[1], x3_xglSRand() % xapModeTable->count);
            }
            x3_scisTestDrawLineStrip();
            if (x3_PadData[0].pressed & 0x1000) {
                holdMode = holdMode != 1;
            }
            if (x3_PadData[0].repeated & 0x4000) {
                holdMode = 2;
            }
            if (holdMode != 1) {
                x3_XenoActorDoit();
            }
            if (holdMode == 1) {
                x3_XenoActorSetHoldFlag();
            } else {
                x3_XenoActorClearHoldFlag();
            }
            if (holdMode == 2) {
                holdMode = 1;
            }
            x3_XenoActorDisp();
            x3_xglSleep();
        } while ((x3_PadData[0].heldAndPressed & (0x0100 | (0x0800 << 16))) != (0x0100 | (0x0800 << 16)));
    }
    x3_XenoActorReleaseAll();
    x3_xglRenderClearFrame();
}

const unsigned char x3_gTiWaterDebugLabelIntValFour[16] = {0x0d, 0x02, 0x49, 0x6e, 0x74, 0x56, 0x61, 0x6c,
                                                        0x34, 0x20, 0x20, 0x20, 0x25, 0x66, 0x00, 0x00};

const unsigned char x3_gTiWaterDebugLabelIntValThree[16] = {0x0d, 0x02, 0x49, 0x6e, 0x74, 0x56, 0x61, 0x6c,
                                                         0x33, 0x20, 0x20, 0x20, 0x25, 0x66, 0x00, 0x00};

const unsigned char x3_gTiWaterDebugLabelIntValTwo[16] = {0x0d, 0x02, 0x49, 0x6e, 0x74, 0x56, 0x61, 0x6c,
                                                       0x32, 0x20, 0x20, 0x20, 0x25, 0x66, 0x00, 0x00};

const unsigned char x3_gTiWaterDebugLabelIntValOne[16] = {0x0d, 0x02, 0x49, 0x6e, 0x74, 0x56, 0x61, 0x6c,
                                                       0x31, 0x20, 0x20, 0x20, 0x25, 0x66, 0x00, 0x00};

const unsigned char x3_gTiWaterDebugLabelDecrease[16] = {0x0d, 0x02, 0x44, 0x65, 0x63, 0x72, 0x65, 0x61,
                                                      0x73, 0x65, 0x20, 0x20, 0x25, 0x66, 0x00, 0x00};

const unsigned char x3_gTiWaterDebugLabelBlur[16] = {0x0d, 0x02, 0x42, 0x6c, 0x75, 0x72, 0x20, 0x20,
                                                  0x20, 0x20, 0x20, 0x20, 0x25, 0x66, 0x00, 0x00};

const unsigned char x3_gTiWaterDebugLabelFbp[16] = {0x0d, 0x02, 0x46, 0x42, 0x50, 0x20, 0x20, 0x20,
                                                 0x20, 0x20, 0x20, 0x20, 0x25, 0x66, 0x00, 0x00};

const unsigned char x3_gTiWaterDebugLabelAlpha[16] = {0x0d, 0x02, 0x41, 0x6c, 0x70, 0x68, 0x61, 0x20,
                                                   0x20, 0x20, 0x20, 0x20, 0x25, 0x66, 0x00, 0x00};

const unsigned char x3_gTiWaterDebugLabelAlphaType[16] = {0x0d, 0x02, 0x41, 0x6c, 0x70, 0x68, 0x61, 0x54,
                                                       0x79, 0x70, 0x65, 0x20, 0x25, 0x66, 0x00, 0x00};

const unsigned char x3_gTiWaterDebugLabelCy[16] = {0x0d, 0x02, 0x63, 0x79, 0x20, 0x20, 0x20, 0x20,
                                                0x20, 0x20, 0x20, 0x20, 0x25, 0x66, 0x00, 0x00};

const unsigned char x3_gTiWaterDebugLabelCx[16] = {0x0d, 0x02, 0x63, 0x78, 0x20, 0x20, 0x20, 0x20,
                                                0x20, 0x20, 0x20, 0x20, 0x25, 0x66, 0x00, 0x00};

const unsigned char x3_gTiWaterDebugLabelEffectNum[16] = {0x0d, 0x02, 0x45, 0x66, 0x66, 0x65, 0x63, 0x74,
                                                       0x4e, 0x75, 0x6d, 0x20, 0x25, 0x66, 0x00, 0x00};
