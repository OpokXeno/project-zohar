#include "common.h"
#include "shared.h"

#include "main/xgl_pad.h"
#include "main/xenoActor.h"
#include "ov04/main_calls.h"
#include "main/xgl_render.h"
#include "main/gs_packet_setup.h"

extern struct PadRecord x3_PadData[2];
/* The effect hook slot of the final packet callbacks (the original named it gifStateModeHook). */
#define gifStateModeHook (x3_gRenderStateBlock.finalPacketCallbacks[X3_RENDER_HOOK_GIF_STATE])
struct XglCamera;
float x3_xglAtan2Angle(float x, float y);
void x3_assertFailed(const char *message, const char *file, int line);
void x3_xglRenderClearFrame(void);
void x3_xglSleep(void);
void x3_XenoActorReleaseAll(void);
void x3_studioCameraAt(struct XglCamera **camera, int index);
void x3_pxyEnableFlag8(void);
void x3_XenoActorDoit(void);
void x3_XenoActorDisp(void);
struct XenoActor *x3_XenoActorAlloc(void);
void *x3_testLoadFile(unsigned char **loadCursor, const char *path);

/* The test heap the scene files are loaded into. The original loaded them from the fixed address 0xE00000, the memory
 * from there to the end of the console's 32 MiB. */
#define GLOW_HEAP_SIZE 0x1200000
static unsigned char glowHeap[GLOW_HEAP_SIZE] __attribute__((aligned(16)));

/* Moves the actor with the left stick (x and z) and the up and down buttons (y), and turns it to the stick direction.
 */
void x3_glowUpdateFromPad(struct XenoActor *actor) {
    actor->position.x += x3_PadData[0].leftX * 0.001f;
    actor->position.z += x3_PadData[0].leftY * 0.001f;
    if (x3_PadData[0].held & PAD_UP) {
        actor->position.y += 0.1f;
    }
    if (x3_PadData[0].held & PAD_DOWN) {
        actor->position.y -= 0.1f;
    }
    if (x3_PadData[0].leftX != 0 || x3_PadData[0].leftY != 0) {
        actor->rotation.y = x3_xglAtan2Angle(x3_PadData[0].leftY, x3_PadData[0].leftX);
    }
}

/* Empty update step: nothing is moved (no caller). */
void x3_glowUpdateEmpty(void) {}

/* Glow test scene: loads the landscape (nep.pxy and nep.txy) and Chaos (shionH00.pxy and shionH00.txy) as actors, lets
 * the pad move Chaos until SELECT and START are pressed together, then releases the actors and clears gifStateModeHook.
 */
void x3_glowRunScene(void) {
    struct XenoActor *pLandscape;
    unsigned char *loadCursor;
    struct XglCamera *camera;
    struct XenoActor *pChaos;

    loadCursor = glowHeap;
    x3_XenoActorPoolInitDefault();
    pLandscape = x3_XenoActorAlloc();
    if (pLandscape == 0) {
        x3_assertFailed("pLandscape", "glow.euc.c", 167);
    }
    pLandscape->rsrc[XAct_Rsrc_MDL] = x3_testLoadFile(&loadCursor, "host0:/home/xeno/work/iwase/nep.pxy");
    pLandscape->rsrc[XAct_Rsrc_TEX] = x3_testLoadFile(&loadCursor, "host0:/home/xeno/work/iwase/nep.txy");
    if (pLandscape->rsrc[XAct_Rsrc_MDL] == 0) {
        x3_assertFailed("pLandscape->rsrc[XAct_Rsrc_MDL]", "glow.euc.c", 170);
    }
    if (pLandscape->rsrc[XAct_Rsrc_TEX] == 0) {
        x3_assertFailed("pLandscape->rsrc[XAct_Rsrc_TEX]", "glow.euc.c", 171);
    }

    pChaos = x3_XenoActorAlloc();
    if (pChaos == 0) {
        x3_assertFailed("pChaos", "glow.euc.c", 174);
    }
    pChaos->rsrc[XAct_Rsrc_MDL] = x3_testLoadFile(&loadCursor, "host0:/home/xeno/work/iwase/shionH00.pxy");
    pChaos->rsrc[XAct_Rsrc_TEX] = x3_testLoadFile(&loadCursor, "host0:/home/xeno/work/iwase/shionH00.txy");
    if (pChaos->rsrc[XAct_Rsrc_MDL] == 0) {
        x3_assertFailed("pChaos->rsrc[XAct_Rsrc_MDL]", "glow.euc.c", 177);
    }
    if (pChaos->rsrc[XAct_Rsrc_TEX] == 0) {
        x3_assertFailed("pChaos->rsrc[XAct_Rsrc_TEX]", "glow.euc.c", 178);
    }
    pChaos->position.x = 2.0f;

    while ((x3_PadData[0].heldAndPressed & (PAD_SELECT | (PAD_START << 16))) != (PAD_SELECT | (PAD_START << 16))) {
        x3_xglRenderClearFrame();
        x3_glowUpdateFromPad(pChaos);
        x3_studioCameraAt(&camera, 0);
        x3_pxyEnableFlag8();
        x3_XenoActorDoit();
        x3_XenoActorDisp();
        x3_xglSleep();
    }
    x3_XenoActorReleaseAll();
    x3_xglRenderClearFrame();
    gifStateModeHook = 0;
}
