#include "common.h"

#include "shared.h"
#include "main/assert_fail.h"
#include "main/xgl_pad.h"
#include "main/xenoActor.h"
#include "main/xgl_2.h"

int x3_battleResultRunOnce(int mode);

/* Runs the result screen (battleResultRunOnce) with option 0. It touches no blend state; nothing calls it. */
void x3_resultScreenRunDefault(void) {
    x3_battleResultRunOnce(0);
}

/* Empty start hook (the BRAVE STORY launcher row uses the stop one); nothing calls it. */
void x3_blendNoopStart(void) {}

/* Empty function: the action of the BRAVE STORY row of the debug launcher. */
void x3_blendNoopStop(void) {}

enum BlendTestPath { PATH_MDL, PATH_TEX, PATH_XHR, PATH_XAP, PATH_COUNT };

typedef struct BlendTestPathTable {
    const char *file[2][PATH_COUNT];
} BlendTestPathTable;

extern const char x3_gTestSourceFileName[];
extern const BlendTestPathTable x3_gBlendTestPathTable;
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
void x3_xglCameraSetWindow(XglCamera *camera, int left, int top, int right, int bottom);
XglCamera *x3_xglStudioSelectGetActiveCamera(int studio_index);
void x3_xglRenderClearFrame(void);
void x3_xglSleep(void);
u32 x3_xglSRand(void);
void x3_setCurrentStudio(int studio);
void x3_studioCameraAt(XglCamera **camera, int index);
void x3_pxySetFieldMode(int enabled);
int x3_testLoadFile(int *loadAddr, const char *path);

const BlendTestPathTable x3_gBlendTestPathTable = {
    {
        {x3_gTestSourceFileName + 0x10, x3_gTestSourceFileName + 0x38, x3_gTestSourceFileName + 0x60,
         x3_gTestSourceFileName + 0x88},
        {x3_gTestSourceFileName + 0xB8, x3_gTestSourceFileName + 0xE8, x3_gTestSourceFileName + 0x118,
         x3_gTestSourceFileName + 0x88},
    },
};

/* Blend test: loads the test map and two actors, then runs the pad loop until SELECT+START. */
void x3_blendTestMain(void) {
    BlendTestPathTable actorPathTable;
    int loadCursor;
    XglCamera *camera;
    XenoActor *mapActor;
    XenoActor *actors[2];
    u32 i;
    int holdMode;

    loadCursor = 0xE00000;
    actorPathTable = x3_gBlendTestPathTable;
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
        x3_assertFailed("pMap", "BlendTest.euc.c", 62);
    }
    mapActor->rsrc[XAct_Rsrc_MDL] = x3_testLoadFile(&loadCursor, "host0:/home/xeno/work/iwase/E2_MOM04_EVA.pxy");
    mapActor->rsrc[XAct_Rsrc_TEX] = x3_testLoadFile(&loadCursor, "host0:/home/xeno/work/iwase/E2_MOM04_EVA.txy");
    if (mapActor->rsrc[XAct_Rsrc_MDL] == 0) {
        x3_assertFailed("pMap->rsrc[XAct_Rsrc_MDL]", "BlendTest.euc.c", 65);
    }
    if (mapActor->rsrc[XAct_Rsrc_TEX] == 0) {
        x3_assertFailed("pMap->rsrc[XAct_Rsrc_TEX]", "BlendTest.euc.c", 66);
    }

    for (i = 0; i < 2; i++) {
        actors[i] = x3_XenoActorAlloc();
        actors[i]->rsrc[XAct_Rsrc_MDL] = x3_testLoadFile(&loadCursor, actorPathTable.file[i][PATH_MDL]);
        actors[i]->rsrc[XAct_Rsrc_TEX] = x3_testLoadFile(&loadCursor, actorPathTable.file[i][PATH_TEX]);
        actors[i]->rsrc[XAct_Rsrc_XHR] = x3_testLoadFile(&loadCursor, actorPathTable.file[i][PATH_XHR]);
        actors[i]->rsrc[XAct_Rsrc_XAP] = x3_testLoadFile(&loadCursor, actorPathTable.file[i][PATH_XAP]);
        if (actors[i]->rsrc[XAct_Rsrc_MDL] == 0) {
            x3_assertFailed("pAct[i]->rsrc[XAct_Rsrc_MDL] != NULL", "BlendTest.euc.c", 77);
        }
        if (actors[i]->rsrc[XAct_Rsrc_TEX] == 0) {
            x3_assertFailed("pAct[i]->rsrc[XAct_Rsrc_TEX] != NULL", "BlendTest.euc.c", 78);
        }
        if (actors[i]->rsrc[XAct_Rsrc_XHR] == 0) {
            x3_assertFailed("pAct[i]->rsrc[XAct_Rsrc_XHR] != NULL", "BlendTest.euc.c", 79);
        }
        if (actors[i]->rsrc[XAct_Rsrc_XAP] == 0) {
            x3_assertFailed("pAct[i]->rsrc[XAct_Rsrc_XAP] != NULL", "BlendTest.euc.c", 80);
        }
        ((DoublewordVector4 *)&actors[i]->position)->vector.x += (float)i;
        x3_XenoActorRebuildBuffers(actors[i]);
    }

    if ((x3_PadData[0].heldAndPressed & (PAD_SELECT | (PAD_START << 16))) != (PAD_SELECT | (PAD_START << 16))) {
        do {
            x3_studioCameraAt(&camera, 0);
            x3_pxySetFieldMode(1);
            if (x3_PadData[0].held & 0x8000) {
                x3_xglCameraSetWindow(x3_xglStudioSelectGetActiveCamera(0), 0, 0, 512, 448);
            } else {
                x3_xglCameraSetWindow(x3_xglStudioSelectGetActiveCamera(0), 0, 28, 512, 348);
            }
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
        } while ((x3_PadData[0].heldAndPressed & (PAD_SELECT | (PAD_START << 16))) != (PAD_SELECT | (PAD_START << 16)));
    }
    x3_xglCameraSetWindow(x3_xglStudioSelectGetActiveCamera(0), 0, 0, 512, 448);
    x3_XenoActorReleaseAll();
    x3_xglRenderClearFrame();
}
