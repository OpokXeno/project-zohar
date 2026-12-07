#include "common.h"
#include "shared.h"
#include "main/assert_fail.h"
#include "main/xgl_pad.h"
#include "main/xenoActor.h"
#include "main/xgl_2.h"

enum XstAnimTestRsrc {
    XAct_Rsrc_XST = 14 /* the xst slot lies beyond XActRsrc */
};

typedef struct XstAnimTestPaths {
    const char *mdl;
    const char *tex;
    const char *xhr;
    const char *xst;
} XstAnimTestPaths;

typedef struct XstAnimTestPathTable {
    XstAnimTestPaths actor[2];
} XstAnimTestPathTable;

const XstAnimTestPathTable x3_gXstAnimTestActorPaths = {{
    {"host0:/home/xeno/work/iwase/xst_test/gaignunH01.pxy", "host0:/home/xeno/work/iwase/xst_test/gaignunH01.txy",
     "host0:/home/xeno/work/iwase/xst_test/gaignunH01.xhr", "host0:/home/xeno/work/iwase/xst_test/gaignunH01.xst"},
    {"host0:/home/xeno/work/iwase/xst_test/jrH01.pxy", "host0:/home/xeno/work/iwase/xst_test/jrH01.txy",
     "host0:/home/xeno/work/iwase/xst_test/jrH01.xhr", "host0:/home/xeno/work/iwase/xst_test/jrH01.xst"},
}};
extern PadRecord x3_PadData[2];
XenoActor *x3_XenoActorAlloc(void);
int x3_XenoActorRebuildBuffers(XenoActor *actor);
void x3_XenoActorDoit(void);
void x3_XenoActorDisp(void);
void x3_XenoActorPoolInitDefault(void);
void x3_XenoActorReleaseAll(void);
void x3_XenoActorSetHoldFlag(void);
void x3_XenoActorClearHoldFlag(void);
void x3_xglStudioReset(void);
void x3_xglStudioMainCameraInit(void);
void x3_xglCameraSetPadPort(XglCamera *camera, int port);
void x3_xglRenderClearFrame(void);
void x3_xglSleep(void);
void x3_setCurrentStudio(int studio);
void x3_studioCameraAt(XglCamera **camera, int index);
void x3_pxySetFieldMode(int enabled);
int x3_testLoadFile(int *loadAddr, const char *path);

/* Test loop for the XstAnimTest scene: loads the map and two actors (gaignun, jr) from host0 paths,
   then runs until SELECT and START are held together. Pad bits 0x10 / 0x80 held count the frame up / down every pass,
   0x1000 toggles hold mode, 0x4000 sets hold mode 2 (which ends as 1). */
void x3_XstAnimTestMain(void) {
    XstAnimTestPathTable actorPathTable = x3_gXstAnimTestActorPaths;
    int loadCursor;
    XglCamera *camera;
    XenoActor *mapActor;
    XenoActor *actors[2];
    XstAnimTestPaths *actorPaths;
    u32 i;
    int holdMode;
    int frame;

    loadCursor = 0xE00000;
    frame = 0;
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
        x3_assertFailed("pMap", "XstAnimTest.euc.c", 52);
    }
    mapActor->rsrc[XAct_Rsrc_MDL] = x3_testLoadFile(&loadCursor, "host0:/home/xeno/work/iwase/E2_MOM04_EVA.pxy");
    mapActor->rsrc[XAct_Rsrc_TEX] = x3_testLoadFile(&loadCursor, "host0:/home/xeno/work/iwase/E2_MOM04_EVA.txy");
    if (mapActor->rsrc[XAct_Rsrc_MDL] == 0) {
        x3_assertFailed("pMap->rsrc[XAct_Rsrc_MDL]", "XstAnimTest.euc.c", 55);
    }
    if (mapActor->rsrc[XAct_Rsrc_TEX] == 0) {
        x3_assertFailed("pMap->rsrc[XAct_Rsrc_TEX]", "XstAnimTest.euc.c", 56);
    }

    for (i = 0; i < 2; i++) {
        actors[i] = x3_XenoActorAlloc();
        actorPaths = &actorPathTable.actor[i];
        actors[i]->rsrc[XAct_Rsrc_MDL] = x3_testLoadFile(&loadCursor, actorPaths->mdl);
        actors[i]->rsrc[XAct_Rsrc_TEX] = x3_testLoadFile(&loadCursor, actorPaths->tex);
        actors[i]->rsrc[XAct_Rsrc_XHR] = x3_testLoadFile(&loadCursor, actorPaths->xhr);
        actors[i]->rsrc[XAct_Rsrc_XST] = x3_testLoadFile(&loadCursor, actorPaths->xst);
        if (actors[i]->rsrc[XAct_Rsrc_MDL] == 0) {
            x3_assertFailed("pAct[i]->rsrc[XAct_Rsrc_MDL] != NULL", "XstAnimTest.euc.c", 67);
        }
        if (actors[i]->rsrc[XAct_Rsrc_TEX] == 0) {
            x3_assertFailed("pAct[i]->rsrc[XAct_Rsrc_TEX] != NULL", "XstAnimTest.euc.c", 68);
        }
        if (actors[i]->rsrc[XAct_Rsrc_XHR] == 0) {
            x3_assertFailed("pAct[i]->rsrc[XAct_Rsrc_XHR] != NULL", "XstAnimTest.euc.c", 69);
        }
        if (actors[i]->rsrc[XAct_Rsrc_XST] == 0) {
            x3_assertFailed("pAct[i]->rsrc[XAct_Rsrc_XST] != NULL", "XstAnimTest.euc.c", 70);
        }
        ((DoublewordVector4 *)&actors[i]->position)->vector.x += (float)i;
        x3_XenoActorRebuildBuffers(actors[i]);
    }

    if ((x3_PadData[0].heldAndPressed & (PAD_SELECT | (PAD_START << 16))) != (PAD_SELECT | (PAD_START << 16))) {
        do {
            x3_studioCameraAt(&camera, 0);
            x3_pxySetFieldMode(1);
            if (x3_PadData[0].held & 0x80) {
                frame--;
            }
            if (x3_PadData[0].held & 0x10) {
                frame++;
            }
            for (i = 0; i < 2; i++) {
                actors[i]->frame = (float)frame;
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
