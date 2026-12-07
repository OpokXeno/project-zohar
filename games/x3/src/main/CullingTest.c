#include "common.h"
#include "shared.h"
#include "main/assert_fail.h"
#include "main/xgl_pad.h"
#include "main/xenoActor.h"
#include "main/xgl_2.h"

typedef struct CullingTestPaths {
    const char *mdl;
    const char *tex;
    const char *xhr;
    const char *xap;
} CullingTestPaths;

typedef struct CullingTestPathTable {
    CullingTestPaths actor[2];
} CullingTestPathTable;

extern PadRecord x3_PadData[2];
XenoActor *x3_XenoActorAlloc(void);
int x3_XenoActorRebuildBuffers(XenoActor *actor);
void x3_xglCullingMapLoad(int rsrc);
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
void x3_xglCullingMapClear(void);
void x3_xglRenderClearFrame(void);
void x3_xglSleep(void);
u32 x3_xglSRand(void);
void x3_setCurrentStudio(int studio);
void x3_studioCameraAt(XglCamera **camera, int index);
void x3_pxySetFieldMode(int enabled);
int x3_testLoadFile(int *loadAddr, const char *path);

/* Culling test: loads the test map and two actors, then runs the pad loop until SELECT+START. */
void x3_cullingTestMain(void) {
    CullingTestPathTable actorPathTable = {
        {{"host0:/home/xeno/work/iwase/boy400.pxy", "host0:/home/xeno/work/iwase/boy400.txy",
          "host0:/home/xeno/work/iwase/boy400.xhr", "host0:/home/xeno/work/iwase/kosmos01.xap"},
         {"host0:/home/xeno/work/iwase/kosmos01.pxy", "host0:/home/xeno/work/iwase/kosmos01.txy",
          "host0:/home/xeno/work/iwase/kosmos01.xhr", "host0:/home/xeno/work/iwase/kosmos01.xap"}}};
    int loadCursor;
    XglCamera *camera;
    XenoActor *mapActor;
    XenoActor *actors[2];
    CullingTestPaths *actorPaths;
    XenoActor **actorSlot;
    u32 i;
    int holdMode;

    loadCursor = 0xE00000;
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
        x3_assertFailed("pMap", "CullingTest.euc.c", 65);
    }
    mapActor->rsrc[XAct_Rsrc_MDL] = x3_testLoadFile(&loadCursor, "host0:/home/xeno/work/iwase/anim_test.pxy");
    mapActor->rsrc[XAct_Rsrc_TEX] = x3_testLoadFile(&loadCursor, "host0:/home/xeno/work/iwase/anim_test.txy");
    if (mapActor->rsrc[XAct_Rsrc_MDL] == 0) {
        x3_assertFailed("pMap->rsrc[XAct_Rsrc_MDL]", "CullingTest.euc.c", 68);
    }
    if (mapActor->rsrc[XAct_Rsrc_TEX] == 0) {
        x3_assertFailed("pMap->rsrc[XAct_Rsrc_TEX]", "CullingTest.euc.c", 69);
    }
    x3_XenoActorRebuildBuffers(mapActor);

    actorPaths = actorPathTable.actor;
    actorSlot = actors;
    for (i = 0; i < 2; i++) {
        *actorSlot = x3_XenoActorAlloc();
        (*actorSlot)->rsrc[XAct_Rsrc_MDL] = x3_testLoadFile(&loadCursor, actorPaths->mdl);
        (*actorSlot)->rsrc[XAct_Rsrc_TEX] = x3_testLoadFile(&loadCursor, actorPaths->tex);
        (*actorSlot)->rsrc[XAct_Rsrc_XHR] = x3_testLoadFile(&loadCursor, actorPaths->xhr);
        (*actorSlot)->rsrc[XAct_Rsrc_XAP] = x3_testLoadFile(&loadCursor, actorPaths->xap);
        if ((*actorSlot)->rsrc[XAct_Rsrc_MDL] == 0) {
            x3_assertFailed("pAct[i]->rsrc[XAct_Rsrc_MDL] != NULL", "CullingTest.euc.c", 81);
        }
        if ((*actorSlot)->rsrc[XAct_Rsrc_TEX] == 0) {
            x3_assertFailed("pAct[i]->rsrc[XAct_Rsrc_TEX] != NULL", "CullingTest.euc.c", 82);
        }
        if ((*actorSlot)->rsrc[XAct_Rsrc_XHR] == 0) {
            x3_assertFailed("pAct[i]->rsrc[XAct_Rsrc_XHR] != NULL", "CullingTest.euc.c", 83);
        }
        if ((*actorSlot)->rsrc[XAct_Rsrc_XAP] == 0) {
            x3_assertFailed("pAct[i]->rsrc[XAct_Rsrc_XAP] != NULL", "CullingTest.euc.c", 84);
        }
        ((DoublewordVector4 *)&(*actorSlot)->position)->vector.x += (float)i;
        x3_XenoActorRebuildBuffers(*actorSlot);
        actorSlot++;
        actorPaths++;
    }

    x3_xglCullingMapClear();
    x3_xglCullingMapLoad(mapActor->rsrc[XAct_Rsrc_MDL]);
    if ((x3_PadData[0].heldAndPressed & (PAD_SELECT | (PAD_START << 16))) != (PAD_SELECT | (PAD_START << 16))) {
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
    x3_XenoActorReleaseAll();
    x3_xglRenderClearFrame();
}
