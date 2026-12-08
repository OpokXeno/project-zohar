#include "common.h"
#include "shared.h"
#include "main/Packet.h"
#include "main/TiWatSim.h"
#include "main/xgl_pad.h"
#include "main/nml_model_set.h"
#include "main/xgl_2.h"
#include "main/xgl_render.h"
#include "x3_frame.h"
#include "main/gs_packet_setup.h"
#include "zohar/zr.h"
#include "main/xeno_actor_motion.h"
#include "main/filter.h"
/* Address at a byte offset read from a header (the offset is data, not a field): base + off bytes. */
#define BYTE_OFFSET(base, off) ((unsigned char *)(base) + (off))
/* The same address typed as `type *`, so each use needs no cast. */
#define BYTE_OFFSET_AS(type, base, off) ((type *)BYTE_OFFSET(base, off))

struct PxyModelHeader;
void x3_tiWaterObjectUpdate(struct PxyModelHeader *pxyModelPack, int stepMode);

void x3_gifStateSetModeParam(unsigned int index, int enabled);
void x3_gifStateSetDecrease(f32 decrease);
void x3_gifStateSetCenter(int centerX, int centerY);
void x3_gifStateSetEffectAlpha(int alphaType, int alpha);
void x3_gifStateSetFbp(int fbp);
void x3_gifStateSetBlur(int blur);
void x3_xglMatrixInverse(Matrix *destination, Matrix *source);
union Matrix;
void x3_nmlPacketClrTextureCache(void);
void x3_nmlPacketClrMatrixCache(void);
void x3_nmlPacketClrModelCache(void);
void x3_xglPacketModeReset(void);
void x3_xglPacketInitVuStateArg(int value);
void x3_pxyRequestTextureCopyPass(void);

extern PadRecord x3_PadData[2];
void x3_tiWatSimStepRain(TiWatSimItem *waterItem);
void x3_tiWatSimRandomizeItem(TiWatSimItem *waterItem, int range);
void x3_tiWatSimUpdate(float step, TiWatSimItem *waterItem);
extern int x3_tiWaterDebugMode;
extern int x3_tiWaterSubCount;
extern TiWaterSub *x3_tiWaterSubList[];
extern const char *x3_tiWaterDebugLabels[];
extern float *x3_tiWaterDebugValues[];
extern float x3_tiWaterDebugSteps[];
extern float x3_gWaterTestEffectCx;
extern float x3_gWaterTestEffectCy;
extern float x3_gWaterTestEffectAlphaType;
extern float x3_gWaterTestEffectAlpha;
extern float x3_gWaterTestEffectFbp;
extern float x3_gWaterTestEffectBlur;
extern float x3_gWaterTestEffectDecrease;
extern float x3_tiWaterIntVals[4];

void x3_xglFontDebugPrintf(int x, int y, const char *format, ...);
struct XglCamera;
struct XglCamera *x3_xglStudioSelectGetActiveCamera(int studio_index);
void x3_xglCurMulRotateY(float angle);
void x3_xglCurMulScaleXYZ(const f32 scale[3]);
void x3_xglCurMatrixGet(Matrix4 matrix);
void x3_xglCurSetTranslate(const Vector4 *vector);
void x3_tiWaterSendFrame(XglCamera *camera, Matrix4 data);
void x3_tiWaterSendDirection(XglCamera *camera, Matrix4 transform);
void x3_tiWaterSendItemPair(float x, float y);
/* The water strips are drawn as they are sent (waterPacketSend.c): the program only tells which view direction it uses. */
void x3_tiWaterSendProgram(int perPointDirection);
/* debug panel mode, toggled by select in the scene loop */
static int tiWaterDebugIndex;
extern const char x3_tiWaterMenuMarker[];

/* Number of debug parameters the panel cycles through. */
#define TI_WATER_DEBUG_PARAMS 12
/* Parameters shown at once, and the line height. */
#define TI_WATER_DEBUG_LINES 3
#define TI_WATER_DEBUG_LINE_HEIGHT 9
/* The "WAT " tag at the start of a water table. */
#define TI_WATER_SUB_MAGIC 0x20544157
/* Most water tables tiWaterSubList holds. */
#define TI_WATER_MAX_SUBS 64
/* Item flag: the item is set up (its block, height buffers, transforms and random heights). */
#define TI_WATER_ITEM_SET_UP 0x100
/* Range of the random heights given to a new item. */
#define TI_WATER_RANDOM_RANGE 30

/* Registers a water table in tiWaterSubList and sets each of its items up once: the block and the height
 * buffers (offsets from the table), the translate, rotate and scale transform, its inverse and random heights.
 * Returns 0 when the list is full or the table is not a water table, 1 otherwise. */
int x3_tiWaterRegisterSub(TiWaterSub *waterSub);

/* Which depth-pass program the original started: set, the one with a view direction per point. */
extern int x3_tiWaterDepthProgramSelect;
extern unsigned char x3_tiWaterSurfaceGridHeader[];
extern unsigned char x3_tiWaterDepthGridHeader[];

/* Item flags: the two draw passes. */
#define TI_WATER_ITEM_DRAW_SURFACE 0x4
#define TI_WATER_ITEM_DRAW_DEPTH 0x2

/* Draws one water item: sends its frame, values and direction, then for each enabled pass the GS state
 * (clamp, frame on the display page, blend, the frame page as texture, Z test) and the VU1 program with
 * the item's grid. */
void x3_tiWaterDrawItem(TiWatSimItem *waterItem);
extern const char x3_tiWaterMenuMarker[4];

/* Resets the debug panel mode and its selected parameter to zero. */
void x3_tiWaterDebugReset(void) {
    x3_tiWaterDebugMode = 0;
    tiWaterDebugIndex = 0;
}

/* Draws the debug panel (the selected parameter and the next two, the selected one marked) and
 * changes the selected value by its step: triangle adds, cross subtracts, held while select is
 * held and repeated otherwise. */
void x3_tiWaterDebugDrawParams(void) {
    unsigned int i;
    unsigned int line;
    unsigned short buttons;

    line = 0;
    x3_xglFontDebugPrintf(0, 0, "\015\002MENU %2d / %2d", tiWaterDebugIndex + 1, TI_WATER_DEBUG_PARAMS);
    i = tiWaterDebugIndex;
    for (; line < TI_WATER_DEBUG_LINES && i < TI_WATER_DEBUG_PARAMS; i++, line++) {
        if (tiWaterDebugIndex == i) {
            x3_xglFontDebugPrintf(0, (line + 1) * TI_WATER_DEBUG_LINE_HEIGHT, x3_tiWaterMenuMarker);
        }
        x3_xglFontDebugPrintf(10, (line + 1) * TI_WATER_DEBUG_LINE_HEIGHT, x3_tiWaterDebugLabels[i], *x3_tiWaterDebugValues[i]);
    }
    buttons = x3_PadData[0].held;
    if (!(buttons & PAD_SELECT)) {
        buttons = x3_PadData[0].repeated;
    }
    if (buttons & PAD_TRIANGLE) {
        *x3_tiWaterDebugValues[tiWaterDebugIndex] += x3_tiWaterDebugSteps[tiWaterDebugIndex];
    }
    if (buttons & PAD_CROSS) {
        *x3_tiWaterDebugValues[tiWaterDebugIndex] -= x3_tiWaterDebugSteps[tiWaterDebugIndex];
    }
}

/* Debug panel step: up and down on pad 0 select the parameter (wrapping), the panel is drawn and
 * every parameter is applied to the GIF state and the four model sub windows. */
void x3_tiWaterDebugUpdate(void) {
    if (x3_PadData[0].pressed & PAD_UP) {
        if (--tiWaterDebugIndex < 0) {
            tiWaterDebugIndex = TI_WATER_DEBUG_PARAMS - 1;
        }
    }
    if (x3_PadData[0].pressed & PAD_DOWN) {
        if (++tiWaterDebugIndex >= TI_WATER_DEBUG_PARAMS) {
            tiWaterDebugIndex = 0;
        }
    }
    x3_tiWaterDebugDrawParams();
    x3_gifStateSetCenter(x3_gWaterTestEffectCx, x3_gWaterTestEffectCy);
    x3_gifStateSetEffectAlpha(x3_gWaterTestEffectAlphaType, x3_gWaterTestEffectAlpha);
    x3_gifStateSetDecrease(x3_gWaterTestEffectDecrease);
    x3_gifStateSetFbp(x3_gWaterTestEffectFbp);
    x3_gifStateSetBlur(x3_gWaterTestEffectBlur);
    x3_gifStateSetModeParam(0, x3_tiWaterIntVals[0]);
    x3_gifStateSetModeParam(1, x3_tiWaterIntVals[1]);
    x3_gifStateSetModeParam(2, x3_tiWaterIntVals[2]);
    x3_gifStateSetModeParam(3, x3_tiWaterIntVals[3]);
}

/* Registers a water table in tiWaterSubList and sets each of its items up once: the block and the height
 * buffers (offsets from the table), the translate, rotate and scale transform, its inverse and random heights.
 * Returns 0 when the list is full or the table is not a water table, 1 otherwise. */
int x3_tiWaterRegisterSub(TiWaterSub *waterSub) {
    unsigned int i;
    TiWatSimItem *waterItem;
    TiWaterSub *registeredSub;

    if (x3_tiWaterSubCount >= TI_WATER_MAX_SUBS) {
        return 0;
    }
    if (waterSub->magic != TI_WATER_SUB_MAGIC) {
        return 0;
    }
    registeredSub = waterSub;
    if (!registeredSub->active) {
        return 1;
    }
    x3_tiWaterSubList[x3_tiWaterSubCount++] = registeredSub;
    waterItem = registeredSub->items;
    for (i = 0; i < registeredSub->active; i += 1, waterItem++) {
        if ((waterItem->flags & TI_WATER_ITEM_SET_UP) == 0) {
            waterItem->height_from_item_a = (int)((char *)registeredSub + waterItem->height_offset_a - (char *)waterItem);
            waterItem->height_from_item_b = (int)((char *)registeredSub + waterItem->height_offset_b - (char *)waterItem);
            waterItem->block_from_item = (int)((char *)registeredSub - (char *)waterItem);
            x3_xglCurSetTranslate(&waterItem->translate);
            x3_xglCurMulRotateY(waterItem->rotateY);
            x3_xglCurMulScaleXYZ(&waterItem->scale.x);
            x3_xglCurMatrixGet(waterItem->transform.rows);
            x3_xglMatrixInverse(&waterItem->matrix, &waterItem->transform);
            x3_tiWatSimRandomizeItem(waterItem, TI_WATER_RANDOM_RANGE);
            waterItem->flags |= TI_WATER_ITEM_SET_UP;
        }
    }
    return 1;
}

/* The original drew the display picture halved into the right half of its work page here (the state template: a
 * sprite textured with the display picture, without depth, with the window scissor), which the surface pass then
 * sampled. The port takes a capture of the picture as it is at this point of the frame instead, and the surface pass
 * samples it at its full size. */
void x3_tiWaterSendStateTemplate(void) {
    ZrFrame *frame = x3_frame_current();

    if (frame != 0) {
        zr_target_capture(frame, X3_FRAME_CAPTURE_WORK);
    }
}

/* The grid sender (waterPacketSend.c) draws the strips of the grid as they are sent. */
void x3_tiWaterSendGrid(TiWatSimItem *waterItem, void *header);

/* Draws one water item: sends its frame, values and direction, then for each enabled pass the grid of the item. The
 * original set the GS state of each pass here (clamp, frame on the display page, blend, the frame page as texture, Z
 * test) and started the VU1 program. Those registers are the state of the pass, which the strips set when they are
 * drawn, so nothing is sent for them. */
void x3_tiWaterDrawItem(TiWatSimItem *waterItem) {
    XglCamera *camera = x3_xglStudioSelectGetActiveCamera(0);

    x3_tiWaterSendFrame(camera, waterItem->transform.rows);
    x3_tiWaterSendItemPair(waterItem->drawPair[0], waterItem->drawPair[1]);
    x3_tiWaterSendDirection(camera, waterItem->transform.rows);
    if (waterItem->flags & TI_WATER_ITEM_DRAW_SURFACE) {
        x3_tiWaterSendProgram(0);
        x3_tiWaterSendGrid(waterItem, x3_tiWaterSurfaceGridHeader);
    }
    if (waterItem->flags & TI_WATER_ITEM_DRAW_DEPTH) {
        x3_tiWaterSendProgram(x3_tiWaterDepthProgramSelect != 0);
        x3_tiWaterSendGrid(waterItem, x3_tiWaterDepthGridHeader);
    }
}

/* Draw callback: in pass 0, draws every registered table (the state template first when it has items, then each
 * item) and empties the list; the packet state is reset afterwards. */
void x3_tiWaterDrawAll(int pass) {
    unsigned int i;
    unsigned int j;
    TiWatSimItem *waterItem;

    if (pass != 0) {
        return;
    }
    for (i = 0; i < x3_tiWaterSubCount; i++) {
        waterItem = x3_tiWaterSubList[i]->items;
        x3_gifStateReset();
        if (x3_tiWaterSubList[i]->active != 0) {
            x3_tiWaterSendStateTemplate();
        }
        for (j = 0; j < x3_tiWaterSubList[i]->active; j++) {
            x3_tiWaterDrawItem(waterItem);
            waterItem++;
        }
    }
    x3_tiWaterSubCount = 0;
    x3_xglPacketModeReset();
    x3_xglPacketInitVuStateArg(pass);
    x3_nmlPacketClrTextureCache();
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
}


/* The angle of (x, y) in [0, 2 pi): atan(y / x) moved into the right half turn. */
float x3_tiWaterVectorAngle(float x, float y) {
    float angle;

    if (x == 0.0f) {
        x = 1e-05f;
    }
    angle = atanf(y / x);
    if (x > 0.0f) {
        if (angle < 0.0f) {
            angle += 6.283184f;
        }
    } else {
        angle += 3.1415927f;
    }
    return angle;
}

#include "main/xenoActor.h"

void x3_tiWatSimDisturbAll(TiWaterSub *table, Vector4 *pPos);
void x3_tiWatSimStoreSourcePos(const Vector4 *position);
void x3_XenoActorRequestLocalBlend(XenoActor *actor);

/* Moves the source actor by the left stick, turns it towards the stick, disturbs every water table at its position
 * while the stick is moved and stores the position as the simulation source. Cross enables the actor's channel. */
void x3_tiWaterUpdateSource(XenoActor *actor) {
    int i;

    actor->previousPosition.x = actor->position.x;
    actor->previousPosition.z = actor->position.z;
    actor->position.x += x3_PadData[0].leftX * 0.001f;
    actor->position.z += x3_PadData[0].leftY * 0.001f;
    if (x3_PadData[0].held & PAD_CROSS) {
        x3_XenoActorRequestLocalBlend(actor);
    }
    if (x3_PadData[0].leftX != 0 || x3_PadData[0].leftY != 0) {
        actor->rotation.y = x3_tiWaterVectorAngle(x3_PadData[0].leftY, x3_PadData[0].leftX);
        for (i = 0; i < x3_tiWaterSubCount; i++) {
            x3_tiWatSimDisturbAll(x3_tiWaterSubList[i], &actor->position);
        }
        (void)__builtin_sqrtf(x3_PadData[0].leftY * x3_PadData[0].leftY + x3_PadData[0].leftX * x3_PadData[0].leftX);
    }
    x3_tiWatSimStoreSourcePos(&actor->position);
}

/* Steps the rain and the simulation of every item of the sub-object. */
void x3_tiWaterStepSub(TiWaterSub *waterSub) {
    TiWatSimItem *waterItem = waterSub->items;
    unsigned int i;

    for (i = 0; i < waterSub->active; i++) {
        x3_tiWatSimStepRain(waterItem);
        x3_tiWatSimUpdate(1.0f, waterItem);
        waterItem++;
    }
}

#define TI_WATER_EXIT (PAD_SELECT | (PAD_START << 16))
#define TI_WATER_FRAMES 120.0f

/* The effect hook slot of the final packet callbacks (the original named it gifStateModeHook). */
#define gifStateModeHook (x3_gRenderStateBlock.finalPacketCallbacks[X3_RENDER_HOOK_GIF_STATE])
typedef struct TiWaterMulColorTable {
    DoublewordAlignedVector4 mulColor;
} TiWaterMulColorTable;

extern const TiWaterMulColorTable x3_tiWaterModelMulColor;
void x3_assertFailed(const char *message, const char *file, int line);
void x3_xglRenderClearFrame(void);
void x3_xglSleep(void);
void x3_XenoActorReleaseAll(void);
void x3_studioCameraAt(struct XglCamera **camera, int index);
void x3_pxyEnableFlag8(void);
void x3_XenoActorDoit(void);
void x3_XenoActorDisp(void);
XenoActor *x3_XenoActorAlloc(void);
void *x3_testLoadFile(unsigned char **bufferCursor, const char *name);

/* The test heap the scene files are loaded into. The original loaded them from the fixed address 0xE00000 of the
 * console memory. */
#define TI_WATER_HEAP_SIZE 0x1000000
static unsigned char tiWaterHeap[TI_WATER_HEAP_SIZE] __attribute__((aligned(16)));
void x3_XenoActorSetBlendFrames(XenoActor *actor, float value);
void x3_XenoActorSetMode(XenoActor *actor, int mode);
void x3_gifStateSetBlurDirection(const DoublewordAlignedVector4 *color);

/* Water test scene: loads the landscape and an actor (named pKosmos, its files are nep.pxy/.txy/.xhr and kosmos00.xap),
 * sets the debug values, then runs the frame loop until select and start are pressed together. Each frame the actor is
 * steered by tiWaterUpdateSource and L2 cycles the debug panel. */
void x3_tiWaterSceneLoop(void) {
    DoublewordAlignedVector4 color;
    unsigned char *loadCursor;
    struct XglCamera *camera;
    XenoActor *pLandscape;
    XenoActor *pKosmos;

    loadCursor = tiWaterHeap;
    x3_XenoActorPoolInitDefault();
    pLandscape = x3_XenoActorAlloc();
    if (pLandscape == 0) {
        x3_assertFailed("pLandscape", "TiWater.euc.c", 569);
    }
    pLandscape->rsrc[XAct_Rsrc_MDL] = x3_testLoadFile(&loadCursor, "host0:/home/xeno/work/iwase/E2_MOM04_EVA.pxy");
    pLandscape->rsrc[XAct_Rsrc_TEX] = x3_testLoadFile(&loadCursor, "host0:/home/xeno/work/iwase/E2_MOM04_EVA.txy");
    if (pLandscape->rsrc[XAct_Rsrc_MDL] == 0) {
        x3_assertFailed("pLandscape->rsrc[XAct_Rsrc_MDL]", "TiWater.euc.c", 572);
    }
    if (pLandscape->rsrc[XAct_Rsrc_TEX] == 0) {
        x3_assertFailed("pLandscape->rsrc[XAct_Rsrc_TEX]", "TiWater.euc.c", 573);
    }
    pKosmos = x3_XenoActorAlloc();
    if (pKosmos == 0) {
        x3_assertFailed("pKosmos", "TiWater.euc.c", 576);
    }
    pKosmos->rsrc[XAct_Rsrc_MDL] = x3_testLoadFile(&loadCursor, "host0:/home/xeno/work/iwase/nep.pxy");
    pKosmos->rsrc[XAct_Rsrc_TEX] = x3_testLoadFile(&loadCursor, "host0:/home/xeno/work/iwase/nep.txy");
    pKosmos->rsrc[XAct_Rsrc_XHR] = x3_testLoadFile(&loadCursor, "host0:/home/xeno/work/iwase/nep.xhr");
    pKosmos->rsrc[XAct_Rsrc_XAP] = x3_testLoadFile(&loadCursor, "host0:/home/xeno/work/iwase/kosmos00.xap");
    pKosmos->rsrc[XAct_Rsrc_XAP_Ext2] = x3_testLoadFile(&loadCursor, "host0:/home/xeno/work/iwase/kosmos00.xap");
    if (pKosmos->rsrc[XAct_Rsrc_MDL] == 0) {
        x3_assertFailed("pKosmos->rsrc[XAct_Rsrc_MDL]", "TiWater.euc.c", 587);
    }
    if (pKosmos->rsrc[XAct_Rsrc_TEX] == 0) {
        x3_assertFailed("pKosmos->rsrc[XAct_Rsrc_TEX]", "TiWater.euc.c", 588);
    }
    if (pKosmos->rsrc[XAct_Rsrc_XHR] == 0) {
        x3_assertFailed("pKosmos->rsrc[XAct_Rsrc_XHR]", "TiWater.euc.c", 589);
    }
    if (pKosmos->rsrc[XAct_Rsrc_XAP] == 0) {
        x3_assertFailed("pKosmos->rsrc[XAct_Rsrc_XAP]", "TiWater.euc.c", 590);
    }
    if (pKosmos->rsrc[XAct_Rsrc_XAP_Ext2] == 0) {
        x3_assertFailed("pKosmos->rsrc[XAct_Rsrc_XAP_Ext2]", "TiWater.euc.c", 591);
    }
    pKosmos->drawFlags |= 0x01000000;
    x3_XenoActorRebuildBuffers(pKosmos);
    x3_XenoActorSetBlendFrames(pKosmos, 8.0f);
    x3_XenoActorSetMode(pKosmos, 0);
    x3_tiWaterDebugReset();
    x3_gifStateSetCenter(x3_gWaterTestEffectCx, x3_gWaterTestEffectCy);
    x3_gifStateSetEffectAlpha(x3_gWaterTestEffectAlphaType, x3_gWaterTestEffectAlpha);
    x3_gifStateSetDecrease(x3_gWaterTestEffectDecrease);
    x3_gifStateSetFbp(x3_gWaterTestEffectFbp);
    x3_gifStateSetBlur(x3_gWaterTestEffectBlur);
    color = x3_tiWaterModelMulColor.mulColor;
    x3_gifStateSetBlurDirection(&color);
    while ((x3_PadData[0].heldAndPressed & TI_WATER_EXIT) != TI_WATER_EXIT) {
        x3_xglRenderClearFrame();
        x3_pxyEnableFlag8();
        if (x3_PadData[0].pressed & PAD_L2) {
            if (++x3_tiWaterDebugMode >= 2) {
                x3_tiWaterDebugMode = 0;
            }
        }
        if (x3_tiWaterDebugMode == 1) {
            x3_tiWaterDebugUpdate();
        }
        pLandscape->frame += 1.0f;
        if (TI_WATER_FRAMES <= pLandscape->frame) {
            pLandscape->frame = 0.0f;
        }
        x3_studioCameraAt(&camera, 0);
        x3_XenoActorDoit();
        x3_XenoActorDisp();
        x3_tiWaterUpdateSource(pKosmos);
        x3_xglSleep();
    }
    x3_XenoActorReleaseAll();
    x3_xglRenderClearFrame();
    gifStateModeHook = 0;
}

/* Per-object update: the word at +0xC0 of the pxy header (waterFlag) is the offset of its water table; registers the
 * table when it has items, steps it unless isPaused is set, and installs the draw callback tiWaterDrawAll. */
void x3_tiWaterObjectUpdate(PxyModelHeader *pxyModelPack, int isPaused) {
    TiWaterSub *waterSub;

    waterSub = BYTE_OFFSET_AS(TiWaterSub, pxyModelPack, pxyModelPack->waterFlag);
    if (waterSub->active != 0) {
        x3_tiWaterRegisterSub(waterSub);
        if (!isPaused) {
            x3_tiWaterStepSub(waterSub);
        }
        x3_pxyRequestTextureCopyPass();
        x3_pxySetDrawCallback(x3_tiWaterDrawAll);
    }
}

extern const char x3_gTiWaterDebugLabelEffectNum[];
extern const char x3_gTiWaterDebugLabelCx[];
extern const char x3_gTiWaterDebugLabelCy[];
extern const char x3_gTiWaterDebugLabelAlphaType[];
extern const char x3_gTiWaterDebugLabelAlpha[];
extern const char x3_gTiWaterDebugLabelFbp[];
extern const char x3_gTiWaterDebugLabelBlur[];
extern const char x3_gTiWaterDebugLabelDecrease[];
extern const char x3_gTiWaterDebugLabelIntValOne[];
extern const char x3_gTiWaterDebugLabelIntValTwo[];
extern const char x3_gTiWaterDebugLabelIntValThree[];
extern const char x3_gTiWaterDebugLabelIntValFour[];

const TiWaterMulColorTable x3_tiWaterModelMulColor = {{1.0f, 0.0f, 0.0f, 1.0f}};

int x3_tiWaterSubCount = 0;

int x3_tiWaterDebugMode = 0;

float x3_gTiWaterEffectNum = 0.0f;

float x3_gWaterTestEffectCx = 256.0f;

float x3_gWaterTestEffectCy = 224.0f;

float x3_gWaterTestEffectAlphaType = 0.0f;

float x3_gWaterTestEffectAlpha = 63.0f;

float x3_gWaterTestEffectFbp = 0.0f;

float x3_gWaterTestEffectBlur = 10.0f;

float x3_gWaterTestEffectDecrease = 0.0133400001f;

const char x3_tiWaterMenuMarker[4] = {13, 2, 42, 0};

int x3_tiWaterDepthProgramSelect = 0;

int x3_gifStateGlowHold = 0;

float x3_tiWaterIntVals[4] = {0.0f, 0.0f, 50.0f, 100.0f};

float x3_tiWaterDebugSteps[12] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.00999999978f, 1.0f, 1.0f, 1.0f, 1.0f};

float *x3_tiWaterDebugValues[12] = {&x3_gTiWaterEffectNum,         &x3_gWaterTestEffectCx,       &x3_gWaterTestEffectCy,
                                 &x3_gWaterTestEffectAlphaType, &x3_gWaterTestEffectAlpha,    &x3_gWaterTestEffectFbp,
                                 &x3_gWaterTestEffectBlur,      &x3_gWaterTestEffectDecrease, &x3_tiWaterIntVals[0],
                                 &x3_tiWaterIntVals[1],         &x3_tiWaterIntVals[2],        &x3_tiWaterIntVals[3]};

const char *x3_tiWaterDebugLabels[12] = {
    x3_gTiWaterDebugLabelEffectNum, x3_gTiWaterDebugLabelCx,          x3_gTiWaterDebugLabelCy,
    x3_gTiWaterDebugLabelAlphaType, x3_gTiWaterDebugLabelAlpha,       x3_gTiWaterDebugLabelFbp,
    x3_gTiWaterDebugLabelBlur,      x3_gTiWaterDebugLabelDecrease,    x3_gTiWaterDebugLabelIntValOne,
    x3_gTiWaterDebugLabelIntValTwo, x3_gTiWaterDebugLabelIntValThree, x3_gTiWaterDebugLabelIntValFour};

unsigned char x3_tiWaterSurfaceGridHeader[16] = {0, 128, 0, 0, 0, 64, 14, 48, 18, 5, 0, 0, 0, 0, 0, 0};

unsigned char x3_tiWaterDepthGridHeader[16] = {0, 128, 0, 0, 0, 64, 46, 48, 18, 5, 0, 0, 0, 0, 0, 0};

TiWaterSub *x3_tiWaterSubList[64] = {0};
