#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "main/xgl_pad.h"
#include "main/xenoActor.h"
#include "main/assert_fail.h"
#include "main/test.h"
#include "x3_draw.h"

extern const u32 x3_scisTestColourWords[4];
XglCamera *x3_xglStudioSelectGetActiveCamera(int studio_index);
void x3_xglCurMatrixSet(Matrix4 matrix);
void x3_xglCurApplyVector(Vector4 *outVector, const Vector4 *vector);
/* Queues primitives of the 2D interface for the direct queue group key, played at the end of the frame. */
void x3_nmlModelDirectPrimitives(int key, const ZrState *state, int kind, const X2DrawVertex *vertices, int count,
                                 int width, int height);

/* The most points the test strip keeps. */
#define SCIS_TEST_MAX_VISIBLE 128

/*
 * Draws a small test line strip (it sets no scissor and draws no quad): projects four start points through the
 * active camera, keeps the ones in front of the screen (z >= 0), then draws a strip with the depth test greater or
 * equal and one coloured vertex per visible point. The original queued a GS test state, a PRIM of type 2 (line strip)
 * and the vertices in the direct queue. The port gives the same state and vertices to the 2D interface for the
 * end of the frame (group key 10). A vertex is x and y in sixteenths of a pixel and z as an integer.
 */
void x3_scisTestDrawLineStrip(void) {
    XglCamera *camera;
    u32 colourRed;
    u32 colourGreen;
    u32 colourBlue;
    u32 colourAlpha;
    DoublewordAlignedVector4 pointA;
    DoublewordAlignedVector4 pointB;
    Vector4 startPoints[64];
    Vector4 screenPoints[64];
    Vector4 visiblePoints[SCIS_TEST_MAX_VISIBLE];
    X2DrawVertex strip[SCIS_TEST_MAX_VISIBLE];
    ZrState state;
    int visibleCount;
    int i;
    int shade;
    float clipW;
    int pointCount;
    int clipped;

    /* The two start vectors. */
    extern const DoublewordAlignedVector4 x3_scisTestStartA;
    extern const DoublewordAlignedVector4 x3_scisTestStartB;

    visibleCount = 0;
    colourRed = x3_scisTestColourWords[0];
    colourGreen = x3_scisTestColourWords[1];
    colourBlue = x3_scisTestColourWords[2];
    colourAlpha = x3_scisTestColourWords[3];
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
        pointA.x = zgs_console_div(pointA.x, clipW);
        pointA.y = zgs_console_div(pointA.y, clipW);
        pointA.z = zgs_console_div(pointA.z, clipW);
        pointA.w = zgs_console_div(clipW, clipW);
        pointA.x = pointA.x * camera->screen.screenScale.x;
        pointA.y = pointA.y * camera->screen.screenScale.y;
        screenPoints[i] = pointA;
    }

    for (i = 0; i < pointCount; i++) {
        clipped = 0;
        if (screenPoints[i].z < 0.0f) {
            clipped = 1;
        }
        if (!clipped) {
            visiblePoints[visibleCount] = screenPoints[i];
            visibleCount++;
        }
    }

    x3_draw_state(&state);
    x3_draw_test(&state, 0, 0, 0, 0, 0, 0, 1, 2);
    for (i = 0; i < visibleCount; i++) {
        shade = (int)((float)i * 30.0f);
        colourRed = shade;
        colourGreen = shade;
        visiblePoints[i].x += camera->screen.screenOffset.x;
        visiblePoints[i].y += camera->screen.screenOffset.y;
        visiblePoints[i].z *= camera->screen.screenScale.z;
        visiblePoints[i].z += camera->screen.screenOffset.z;
        /* The vertex register took x and y as 12.4 fixed point (the vector unit's conversion truncates toward zero)
         * and z as an integer. The origin of the drawing is the camera's screen offset, which the interface takes
         * away again. */
        strip[i].x = X3_DRAW_X((int32_t)(visiblePoints[i].x * 16.0f));
        strip[i].y = X3_DRAW_Y((int32_t)(visiblePoints[i].y * 16.0f));
        strip[i].z = (uint32_t)(int32_t)visiblePoints[i].z & 0xFFFFFF;
        strip[i].rgba = (colourRed & 0xFF) | ((colourGreen & 0xFF) << 8) | ((colourBlue & 0xFF) << 16) |
                        ((colourAlpha & 0xFF) << 24);
        strip[i].u = 0;
        strip[i].v = 0;
    }
    x3_nmlModelDirectPrimitives(10, &state, X3_DRAW_LINE_STRIP, strip, visibleCount, 0, 0);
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
void x3_setCurrentStudio(s32 studio_index);
void x3_studioCameraAt(XglCamera **camera, int index);
void x3_pxySetFieldMode(s32 enabled);

/* SCIS test data: the colour and start vectors read by scisTestDrawLineStrip and the path table of scisTestRun. */
const u32 x3_scisTestColourWords[4] = {0x80, 0x80, 0x80, 0x80};

const DoublewordAlignedVector4 x3_scisTestStartA = {0.0f, 1.0f, 0.0f, 1.0f};

const DoublewordAlignedVector4 x3_scisTestStartB = {0.0f, 1.0f, 0.0f, 1.0f};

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
    unsigned char *loadCursor;
    XglCamera *camera;
    XenoActor *mapActor;
    XenoActor *actors[2];
    u32 i;
    int holdMode;

    loadCursor = x3_testHeapBase();
    actorPathTable = x3_scisTestActorPathTable;
    holdMode = 0;
    x3_XenoActorPoolInitDefault();
    x3_xglStudioReset();
    x3_setCurrentStudio(0);
    x3_xglStudioMainCameraInit();
    camera = x3_xglStudioGetCamera2(0);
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
        actors[i]->position.x += (float)i;
        actors[i]->position.z -= 1.0f;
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
