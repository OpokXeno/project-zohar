#include "common.h"
#include "shared.h"
#include "main/pad.h"
#include "main/TiWater.h"
#include "main/game_camera.h"

/* Moves the glow actor by the pad direction of port 0 (x and z), raises and lowers it with the up and
 * down buttons, and turns it towards a held direction. */
void x2_glowUpdateFromPad(struct XenoActor *actor) {
    actor->position.x += x2_PadData[0].leftX * 0.001f;
    actor->position.z += x2_PadData[0].leftY * 0.001f;
    if (x2_PadData[0].held & PAD_UP) {
        actor->position.y += 0.1f;
    }
    if (x2_PadData[0].held & PAD_DOWN) {
        actor->position.y -= 0.1f;
    }
    if (x2_PadData[0].leftX != 0 || x2_PadData[0].leftY != 0) {
        actor->rotation.y = x2_tiWaterVectorAngle(x2_PadData[0].leftY, x2_PadData[0].leftX);
    }
}

#include "main/xenoActor.h"
#include "main/test_129.h"
#include "main/glow.h"
#include "main/assert_fail.h"
#include "main/gifState.h"
#include "main/xgl_cd.h"
#include "main/xgl_render.h"
#include "main/xgl_studio.h"
#include "main/xgl_thread.h"
#include "main/nml_model_set.h"

extern const char x2_glowLandscapeAssertText[];
/* "pLandscape" */
extern const char x2_glowSourceName[];
/* "../glow.euc.c" */
extern const char x2_glowLandscapeModelPath[];
/* "host0:/home/xeno/work/iwase/glow3.pxy" */
extern const char x2_glowLandscapeTexturePath[];
/* "host0:/home/xeno/work/iwase/glow3.txy" */
extern const char x2_glowLandscapeModelAssertText[];
/* "pLandscape->rsrc[XAct_Rsrc_MDL]" */
extern const char x2_glowLandscapeTextureAssertText[];
/* "pLandscape->rsrc[XAct_Rsrc_TEX]" */
extern const char x2_glowChaosAssertText[];
/* "pChaos" */
extern const char x2_glowChaosModelPath[];
/* "host0:/home/xeno/work/iwase/ziggy00.pxy" */
extern const char x2_glowChaosTexturePath[];
/* "host0:/home/xeno/work/iwase/ziggy00.txy" */
extern const char x2_glowChaosHierarchyPath[];
/* "host0:/home/xeno/work/iwase/ziggy00.xhr" */
extern const char x2_glowChaosMotionPath[];
/* "host0:/home/xeno/work/iwase/ziggy00.xap" */
extern const char x2_glowChaosModelAssertText[];
/* "pChaos->rsrc[XAct_Rsrc_MDL]" */
extern const char x2_glowChaosTextureAssertText[];
/* "pChaos->rsrc[XAct_Rsrc_TEX]" */
extern const char x2_glowCitizenTexturePath[];

/* The test heap the scene files are loaded into. The original loaded them from the fixed address 0x1000000, the
 * upper 16 MiB of the console's memory. */
#define GLOW_HEAP_SIZE 0x1000000
static unsigned char glowHeap[GLOW_HEAP_SIZE] __attribute__((aligned(16)));

/* Loads the landscape and the chaos models, then runs the scene until SELECT and START are pressed. */
void x2_glowRunScene(void) {
    struct XenoActor *pLandscape;
    int cdState;
    unsigned char *bufAddr;
    unsigned char *loadAddr;
    struct XglCamera *camera;
    struct XenoActor *pChaos;

    loadAddr = glowHeap;
    x2_tiWaterInitStudio();
    x2_XenoActorPoolInitDefault();
    pLandscape = x2_XenoActorAlloc();
    if (pLandscape == 0) {
        x2_assertFailed(x2_glowLandscapeAssertText, x2_glowSourceName, 72);
    }
    pLandscape->rsrc[XAct_Rsrc_MDL] = x2_testLoadFile(&loadAddr, x2_glowLandscapeModelPath);
    pLandscape->rsrc[XAct_Rsrc_TEX] = x2_testLoadFile(&loadAddr, x2_glowLandscapeTexturePath);
    if (pLandscape->rsrc[XAct_Rsrc_MDL] == 0) {
        x2_assertFailed(x2_glowLandscapeModelAssertText, x2_glowSourceName, 75);
    }
    if (pLandscape->rsrc[XAct_Rsrc_TEX] == 0) {
        x2_assertFailed(x2_glowLandscapeTextureAssertText, x2_glowSourceName, 76);
    }

    pChaos = x2_XenoActorAlloc();
    if (pChaos == 0) {
        x2_assertFailed(x2_glowChaosAssertText, x2_glowSourceName, 79);
    }
    pChaos->rsrc[XAct_Rsrc_MDL] = x2_testLoadFile(&loadAddr, x2_glowChaosModelPath);
    pChaos->rsrc[XAct_Rsrc_TEX] = x2_testLoadFile(&loadAddr, x2_glowChaosTexturePath);
    pChaos->rsrc[XAct_Rsrc_XHR] = x2_testLoadFile(&loadAddr, x2_glowChaosHierarchyPath);
    pChaos->rsrc[XAct_Rsrc_XAP] = x2_testLoadFile(&loadAddr, x2_glowChaosMotionPath);
    if (pChaos->rsrc[XAct_Rsrc_MDL] == 0) {
        x2_assertFailed(x2_glowChaosModelAssertText, x2_glowSourceName, 84);
    }
    if (pChaos->rsrc[XAct_Rsrc_TEX] == 0) {
        x2_assertFailed(x2_glowChaosTextureAssertText, x2_glowSourceName, 85);
    }
    cdState = -1;
    pChaos->position.x = 2.0f;
    x2_XenoActorAllocMatrices(pChaos);
    x2_XenoActorSetBlendFrames(pChaos, 8.0f);
    x2_XenoActorSetMode(pChaos, 0);
    bufAddr = loadAddr;
    x2_xglCdReadFile(x2_glowCitizenTexturePath, bufAddr, 1, CD_NOTIFY_DUMMY);

    while ((x2_PadData[0].heldAndPressed & (PAD_SELECT | (PAD_START << 16))) != (PAD_SELECT | (PAD_START << 16))) {
        x2_xglRenderClearFrame();
        if (x2_PadData[0].pressed & PAD_L2) {
            x2_xglCdReadFile(x2_glowCitizenTexturePath, bufAddr, 1, CD_NOTIFY_DUMMY);
            cdState = 0;
        }
        if (cdState >= 0) {
            cdState = x2_xglCdServiceIfPending() ? cdState + 1 : -1;
        }
        x2_glowUpdateFromPad(pChaos);
        x2_xglStudioGetCamera(&camera, 0);
        x2_pxyRequestOverlayPass();
        x2_XenoActorDoit();
        x2_XenoActorDisp();
        x2_xglSleep();
    }
    x2_XenoActorReleaseAll();
    x2_xglRenderClearFrame();
    gifStateModeHook = 0;
}

const char x2_glowLandscapeAssertText[16] = "pLandscape";
const char x2_glowSourceName[16] = "../glow.euc.c";
const char x2_glowLandscapeModelPath[40] = "host0:/home/xeno/work/iwase/glow3.pxy";
const char x2_glowLandscapeTexturePath[40] = "host0:/home/xeno/work/iwase/glow3.txy";
const char x2_glowLandscapeModelAssertText[32] = "pLandscape->rsrc[XAct_Rsrc_MDL]";
const char x2_glowLandscapeTextureAssertText[32] = "pLandscape->rsrc[XAct_Rsrc_TEX]";
const char x2_glowChaosAssertText[8] = "pChaos";
const char x2_glowChaosModelPath[40] = "host0:/home/xeno/work/iwase/ziggy00.pxy";
const char x2_glowChaosTexturePath[40] = "host0:/home/xeno/work/iwase/ziggy00.txy";
const char x2_glowChaosHierarchyPath[40] = "host0:/home/xeno/work/iwase/ziggy00.xhr";
const char x2_glowChaosMotionPath[40] = "host0:/home/xeno/work/iwase/ziggy00.xap";
const char x2_glowChaosModelAssertText[32] = "pChaos->rsrc[XAct_Rsrc_MDL]";
const char x2_glowChaosTextureAssertText[32] = "pChaos->rsrc[XAct_Rsrc_TEX]";
const char x2_glowCitizenTexturePath[32] = "iwase\\citizen.xtx";
