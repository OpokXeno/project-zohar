/*
 * TiWater: the water scene (file ../TiWater.euc.c in the assert strings): the scene loop, the
 * debug parameter panel, the object registry (tiWaterSubCount count, tiWaterSubList list of TiWaterSub
 * tables) and the drawing. Names are proposals (see the proposal file).
 */
#include "common.h"
#include "main/TiWater.h"
#include "gs.h"
#include "main/xgl_thread.h"
#include "main/gifState.h"
#include "main/nml_model_set.h"
#include "main/pad.h"
#include "main/xgl_camera.h"
#include "main/test_129.h"
#include "main/assert_fail.h"
#include "main/pxy_packet_state.h"
#include "main/game_camera.h"
#include "main/gr_screen.h"
#include "main/xenoActor.h"
#include "main/xgl_font.h"
#include "main/xgl_studio.h"
#include "main/xgl_render.h"
#include "main/xgl_cur_mul.h"
#include "main/xgl_cur_matrix.h"
#include "main/TiWatSim.h"
#include "main/xgl_packet_unpack.h"
#include "x2_frame.h"
#include "zohar/zr.h"

/* debug panel mode, toggled by select in the scene loop */
static int tiWaterDebugIndex;
/* selected debug parameter, 0..11 */

/* Resets the debug panel mode and its selected parameter to zero. */
void x2_tiWaterDebugReset(void) {
    x2_tiWaterDebugMode = 0;
    tiWaterDebugIndex = 0;
}

extern const char x2_tiWaterMenuFormat[];
extern const char x2_tiWaterMenuMarker[];

/* Number of debug parameters the panel cycles through. */
#define TI_WATER_DEBUG_PARAMS 12
/* Parameters shown at once, and the line height. */
#define TI_WATER_DEBUG_LINES 3
#define TI_WATER_DEBUG_LINE_HEIGHT 9

/* Draws the debug panel (the selected parameter and the next two, the selected one marked) and
 * changes the selected value by its step: triangle adds, cross subtracts, held while select is
 * held and repeated otherwise. */
void x2_tiWaterDebugDrawParams(void) {
    unsigned int i;
    unsigned int line;
    unsigned short buttons;

    line = 0;
    x2_xglFontDebugPrintf(0, 0, x2_tiWaterMenuFormat, tiWaterDebugIndex + 1, TI_WATER_DEBUG_PARAMS);
    i = tiWaterDebugIndex;
    for (; line < TI_WATER_DEBUG_LINES && i < TI_WATER_DEBUG_PARAMS; i++, line++) {
        if (tiWaterDebugIndex == i) {
            x2_xglFontDebugPrintf(0, (line + 1) * TI_WATER_DEBUG_LINE_HEIGHT, x2_tiWaterMenuMarker);
        }
        x2_xglFontDebugPrintf(10, (line + 1) * TI_WATER_DEBUG_LINE_HEIGHT, x2_tiWaterDebugLabels[i], *x2_tiWaterDebugValues[i]);
    }
    buttons = x2_PadData[0].held;
    if (!(buttons & PAD_SELECT)) {
        buttons = x2_PadData[0].repeated;
    }
    if (buttons & PAD_TRIANGLE) {
        *x2_tiWaterDebugValues[tiWaterDebugIndex] += x2_tiWaterDebugSteps[tiWaterDebugIndex];
    }
    if (buttons & PAD_CROSS) {
        *x2_tiWaterDebugValues[tiWaterDebugIndex] -= x2_tiWaterDebugSteps[tiWaterDebugIndex];
    }
}

/* Debug panel step: up and down on pad 0 select the parameter (wrapping), the panel is drawn and
 * every parameter is applied to the GIF state and the four model sub windows. */
void x2_tiWaterDebugUpdate(void) {
    if (x2_PadData[0].pressed & PAD_UP) {
        if (--tiWaterDebugIndex < 0) {
            tiWaterDebugIndex = TI_WATER_DEBUG_PARAMS - 1;
        }
    }
    if (x2_PadData[0].pressed & PAD_DOWN) {
        if (++tiWaterDebugIndex >= TI_WATER_DEBUG_PARAMS) {
            tiWaterDebugIndex = 0;
        }
    }
    x2_tiWaterDebugDrawParams();
    x2_gifStateSetCenter(x2_tiWaterCx, x2_tiWaterCy);
    x2_gifStateSetEffectAlpha(x2_tiWaterAlphaType, x2_tiWaterAlpha);
    x2_gifStateSetDecrease(x2_tiWaterDecrease);
    x2_gifStateSetFbp(x2_tiWaterFbp);
    x2_gifStateSetBlur(x2_tiWaterBlur);
    x2_nmlModelUseSubWindow(0, x2_tiWaterIntVals[0]);
    x2_nmlModelUseSubWindow(1, x2_tiWaterIntVals[1]);
    x2_nmlModelUseSubWindow(2, x2_tiWaterIntVals[2]);
    x2_nmlModelUseSubWindow(3, x2_tiWaterIntVals[3]);
}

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
int x2_tiWaterRegisterSub(TiWaterSub *sub) {
    unsigned int i;
    int index;
    unsigned int flags;
    int range;
    TiWatSimItem *item;

    if (x2_tiWaterSubCount >= TI_WATER_MAX_SUBS) {
        return 0;
    }
    if (sub->magic != TI_WATER_SUB_MAGIC) {
        return 0;
    }
    if (!sub->active) {
        return 1;
    }
    range = TI_WATER_RANDOM_RANGE;
    x2_tiWaterSubList[x2_tiWaterSubCount++] = sub;
    item = sub->items;
    for (i = 0; i < sub->active; i += 1, item++) {
        if ((item->flags & TI_WATER_ITEM_SET_UP) == 0) {
            item->height_from_item_a = (int)((char *)sub + item->height_offset_a - (char *)item);
            item->height_from_item_b = (int)((char *)sub + item->height_offset_b - (char *)item);
            item->block_from_item = (int)((char *)sub - (char *)item);
            x2_xglCurSetTranslate(&item->translate);
            x2_xglCurMulRotateY(item->rotateY);
            x2_xglCurMulScaleXYZ(&item->scale.x);
            x2_xglCurMatrixGet(item->transform.rows);
            x2_xglMatrixInverse(&item->matrix, &item->transform);
            x2_tiWatSimRandomizeItem(item, TI_WATER_RANDOM_RANGE);
            item->flags |= TI_WATER_ITEM_SET_UP;
        }
    }
    return 1;
}

/* The two doublewords tiWaterSendStateTemplate patches: the data of the FRAME_1 and TEX0_1 A+D pairs (bytes 0x60 and
 * 0x70 of the template). */
#define TI_WATER_TEMPLATE_FRAME_1 (0x60 / 8)
#define TI_WATER_TEMPLATE_TEX0_1 (0x70 / 8)

/* The original added a VIF1 CNT tag and opened a DIRECTHL code here, the GIF register queue of gifState (filled by the
 * x2_gifStateAddReg calls that follow and sent by x2_gifStateFlush) went in as its data, and the code was closed after
 * it. Those registers are the state of the pass that follows (clamp, frame, blend, texture, filter, test and depth
 * writes), which the strips of the pass set when they are drawn (tiWaterEmitStrip of xgl_packet_unpack.c), so nothing
 * is sent. */
static void ti_water_emit_direct_begin(void) {}
static void ti_water_emit_direct_end(void) {}

/* The original drew the display picture halved into the right half of its work page here (the state template: a
 * 256 x 224 sprite textured with the 512 x 448 picture, without depth), which the surface pass then sampled. The port
 * takes a capture of the picture as it is at this point of the frame instead, and the surface pass samples it at its
 * full size (the same texels, without the halving). */
static void ti_water_emit_state_template(const u64 *data, int doublewordCount) {
    ZrFrame *frame = x2_frame_current();

    (void)data;
    (void)doublewordCount;
    if (frame != 0) {
        zr_target_capture(frame, X2_FRAME_CAPTURE_WORK);
    }
}

/* VU1 microprogram entry points of the water drawing: VU1 micro memory addresses (absolute symbols D_688, D_7F0 and
 * D_9F0 in the original): the surface pass, the grazing-angle pass with a per-vertex view direction
 * (tiWaterPerVertexDirection set) and the one with one direction per sheet. */
#define TI_WATER_VU1_SURFACE 0x688
#define TI_WATER_VU1_GRAZING_PER_VERTEX 0x7F0
#define TI_WATER_VU1_GRAZING_PER_SHEET 0x9F0
/* The original started the water program here at vu1Address for the grid sent next: the surface pass, or the
 * reflection pass with one view direction per point or per sheet. The strips are drawn as they are sent and the pass
 * is known by the header of each strip, so the draw takes only which direction the program uses. */
static void ti_water_emit_microprogram(unsigned int vu1Address) {
    x2_tiWaterSendProgram(vu1Address == TI_WATER_VU1_GRAZING_PER_VERTEX);
}

/* Sends the water state template: FRAME_1 at the frame buffer and TEX0_1 on the display buffer
 * (512 x 512, with alpha) are patched in, then the template goes out as direct data. */
void x2_tiWaterSendStateTemplate(void) {
    x2_tiWaterStateTemplate[TI_WATER_TEMPLATE_FRAME_1] = GS_SET_FRAME(x2_sRender.vram.work_buffer_base, 8, 0, 0);
    x2_tiWaterStateTemplate[TI_WATER_TEMPLATE_TEX0_1] =
        GS_SET_TEX0(x2_sRender.display_buffer_base << 5, 8, 0, 9, 9, 1, 0, 0, 0, 0, 0, 0);
    ti_water_emit_state_template(x2_tiWaterStateTemplate, TI_WATER_STATE_TEMPLATE_DOUBLEWORDS);
}

/* The definition (xgl_packet_unpack.c) takes the item as its own view of the grid fields (WaterStripGrid, block as a
 * u32): typing it TiWatSimItem (block as a pointer) reschedules tiWaterSendStrip, so the prototype stays here. */
void x2_tiWaterSendGrid(TiWatSimItem *item, void *program);
/* Item flags: the two draw passes. */
#define TI_WATER_ITEM_DRAW_SURFACE 0x4
#define TI_WATER_ITEM_DRAW_GRAZING 0x2

/* Draws one water item: sends its frame, values and direction, then for each enabled pass the GS state
 * (clamp, frame on the display page, blend, the frame page as texture, Z test) and the VU1 program with
 * the item's grid. */
void x2_tiWaterDrawItem(TiWatSimItem *item) {
    XglCamera *camera = x2_xglStudioSelectGetActiveCamera(0);

    x2_tiWaterSendFrame(camera, item->transform.rows);
    x2_tiWaterSendBrightnessPair(item->drawPair[0], item->drawPair[1]);
    x2_tiWaterSendDirection(camera, item->transform.rows);
    if (item->flags & TI_WATER_ITEM_DRAW_SURFACE) {
        ti_water_emit_direct_begin();
        x2_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(GS_REGION_CLAMP, GS_REGION_CLAMP, 256, 510, 0, 222));
        x2_gifStateAddReg(GS_FBA_1, 1);
        x2_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(x2_sRender.display_buffer_base, 8, 0, 0));
        x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, 0x4F));
        x2_gifStateAddReg(GS_TEX0_1, GS_SET_TEX0(x2_sRender.vram.work_buffer_base << 5, 8, 0, 9, 9, 0, 0, 0, 0, 0, 0, 0));
        x2_gifStateAddReg(GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
        x2_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
        x2_gifStateAddReg(GS_TEXFLUSH, 0);
        x2_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, 0x31, 0));
        x2_gifStateFlush();
        ti_water_emit_direct_end();
        ti_water_emit_microprogram(TI_WATER_VU1_SURFACE);
        x2_tiWaterSendGrid(item, x2_tiWaterSurfaceGridHeader);
    }
    if (item->flags & TI_WATER_ITEM_DRAW_GRAZING) {
        ti_water_emit_direct_begin();
        x2_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(GS_REGION_CLAMP, GS_REGION_CLAMP, 0, 254, 0, 222));
        x2_gifStateAddReg(GS_FBA_1, 1);
        x2_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(x2_sRender.display_buffer_base, 8, 0, 0));
        x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, 0x40));
        x2_gifStateAddReg(GS_TEX0_1, GS_SET_TEX0(x2_sRender.vram.work_buffer_base << 5, 8, 0, 8, 8, 1, 0, 0, 0, 0, 0, 0));
        x2_gifStateAddReg(GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
        x2_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
        x2_gifStateAddReg(GS_TEXFLUSH, 0);
        x2_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, 0x31, 0));
        x2_gifStateFlush();
        ti_water_emit_direct_end();
        if (x2_tiWaterPerVertexDirection[0] != 0) {
            ti_water_emit_microprogram(TI_WATER_VU1_GRAZING_PER_VERTEX);
        } else {
            ti_water_emit_microprogram(TI_WATER_VU1_GRAZING_PER_SHEET);
        }
        x2_tiWaterSendGrid(item, x2_tiWaterDepthGridHeader);
    }
}

/* Draw callback: in pass 0, draws every registered table (CLAMP_1 and the state template first when
 * it has items, then each item) and empties the list; the packet state is reset afterwards. */
void x2_tiWaterDrawAll(int pass) {
    unsigned int i;
    unsigned int j;
    TiWatSimItem *item;

    if (pass != 0) {
        return;
    }
    for (i = 0; i < x2_tiWaterSubCount; i++) {
        item = x2_tiWaterSubList[i]->items;
        x2_gifStateReset();
        if (x2_tiWaterSubList[i]->active != 0) {
            ti_water_emit_direct_begin();
            x2_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(0, 0, 0xFF, 0xFF, 0, 0));
            x2_gifStateFlush();
            ti_water_emit_direct_end();
            x2_tiWaterSendStateTemplate();
        }
        for (j = 0; j < x2_tiWaterSubList[i]->active; j++) {
            x2_tiWaterDrawItem(item);
            item++;
        }
    }
    x2_tiWaterSubCount = 0;
    x2_xglPacketModeReset();
    x2_xglPacketInitVuStateArg(pass);
    x2_nmlPacketClrTextureCache();
    x2_nmlPacketClrModelCache();
    x2_nmlPacketClrMatrixCache();
}


/* The angle of (x, y) in [0, 2 pi): atan(y / x) moved into the right half turn. */
float x2_tiWaterVectorAngle(float x, float y) {
    float angle;

    if (x == 0.0f) {
        x = 1e-05f;
    }
    angle = atanf(y / x);
    if (x > 0.0f) {
        if (angle < 0.0f) {
            angle += x2_tiWaterTwoPi;
        }
    } else {
        angle += 3.1415927f;
    }
    return angle;
}

/* Source steps per unit of pad direction. */
#define TI_WATER_SOURCE_STEP 0.001f

/* Moves the water source actor by the pad direction of port 0 (cross enables its channel). While a direction
 * is held, it turns the actor towards it and disturbs every registered water table at the actor's position.
 * Then stores the source position for the simulation. */
void x2_tiWaterUpdateSource(struct XenoActor *actor) {
    int i;

    actor->previousPosition.x = actor->position.x;
    actor->previousPosition.z = actor->position.z;
    actor->position.x += x2_PadData[0].leftX * TI_WATER_SOURCE_STEP;
    actor->position.z += x2_PadData[0].leftY * TI_WATER_SOURCE_STEP;
    if (x2_PadData[0].held & PAD_CROSS) {
        x2_XenoActorSetBlendLocal(actor);
    }
    if (x2_PadData[0].leftX != 0 || x2_PadData[0].leftY != 0) {
        actor->rotation.y = x2_tiWaterVectorAngle(x2_PadData[0].leftY, x2_PadData[0].leftX);
        for (i = 0; i < x2_tiWaterSubCount; i++) {
            x2_tiWatSimDisturbAll(x2_tiWaterSubList[i], &actor->position);
        }
        /* The original computes the length of the direction here and drops it. */
        (void)__builtin_sqrtf(x2_PadData[0].leftY * x2_PadData[0].leftY + x2_PadData[0].leftX * x2_PadData[0].leftX);
    }
    x2_tiWatSimStoreSourcePos(&actor->position);
}

/* Steps the rain and the simulation of every item of the sub-object. */
void x2_tiWaterStepSub(TiWaterSub *sub) {
    TiWatSimItem *item = sub->items;
    unsigned int i;

    for (i = 0; i < sub->active; i++) {
        x2_tiWatSimStepRain(item);
        x2_tiWatSimUpdate(1.0f, item);
        item++;
    }
}

void x2_tiWaterSetEffectMode(void) {
    x2_gifStateClearDepthAndFlip();
    x2_gifStateSetDepth(0xFFFFFF);
    x2_gifStateSetMode((int)x2_tiWaterEffectNum);
}

extern const char x2_tiWaterLandscapeName[];
extern const char x2_tiWaterSourceFile[];
extern const char x2_tiWaterLandscapeModelPath[];
extern const char x2_tiWaterLandscapeTexturePath[];
extern const char x2_tiWaterLandscapeModelAssert[];
extern const char x2_tiWaterLandscapeTextureAssert[];
extern const char x2_tiWaterKosmosName[];
extern const char x2_tiWaterKosmosModelPath[];
extern const char x2_tiWaterKosmosTexturePath[];
extern const char x2_tiWaterKosmosHierarchyPath[];
extern const char x2_tiWaterKosmosMotionPath[];
extern const char x2_tiWaterKosmosMotionExt2Path[];
extern const char x2_tiWaterKosmosModelAssert[];
extern const char x2_tiWaterKosmosTextureAssert[];
extern const char x2_tiWaterKosmosHierarchyAssert[];
extern const char x2_tiWaterKosmosMotionAssert[];
extern const char x2_tiWaterKosmosMotionExt2Assert[];
extern const DoublewordAlignedVector4 x2_tiWaterMulColor;

/* The test heap the scene files are loaded into. The original loaded them from the fixed address 0x1000000, the
 * upper 16 MiB of the console's memory. */
#define TI_WATER_HEAP_SIZE 0x1000000
static unsigned char tiWaterHeap[TI_WATER_HEAP_SIZE] __attribute__((aligned(16)));
/* XenoActor drawFlags bit set on the source actor. */
#define TI_WATER_SOURCE_DRAW_FLAG 0x800000
/* Select held and start pressed end the scene. */
#define TI_WATER_EXIT (PAD_SELECT | (PAD_START << 16))
/* The landscape frame counts up to this and starts again. */
#define TI_WATER_FRAMES 120.0f

/* The water test scene: loads the landscape and the KOS-MOS source actor from the host, sets the GIF effect
 * up from the debug parameters and runs the frame loop (L2 toggles the debug panel, circle applies the effect
 * mode) until select is held with start pressed. */
void x2_tiWaterSceneLoop(void) {
    DoublewordAlignedVector4 color;
    unsigned char *heap;
    XglCamera *camera;
    struct XenoActor *landscape;
    struct XenoActor *kosmos;

    heap = tiWaterHeap;
    x2_tiWaterInitStudio();
    x2_XenoActorPoolInitDefault();
    landscape = x2_XenoActorAlloc();
    if (landscape == 0) {
        x2_assertFailed(x2_tiWaterLandscapeName, x2_tiWaterSourceFile, 578);
    }
    landscape->rsrc[XAct_Rsrc_MDL] = x2_testLoadFile(&heap, x2_tiWaterLandscapeModelPath);
    landscape->rsrc[XAct_Rsrc_TEX] = x2_testLoadFile(&heap, x2_tiWaterLandscapeTexturePath);
    if (landscape->rsrc[XAct_Rsrc_MDL] == 0) {
        x2_assertFailed(x2_tiWaterLandscapeModelAssert, x2_tiWaterSourceFile, 581);
    }
    if (landscape->rsrc[XAct_Rsrc_TEX] == 0) {
        x2_assertFailed(x2_tiWaterLandscapeTextureAssert, x2_tiWaterSourceFile, 582);
    }
    kosmos = x2_XenoActorAlloc();
    if (kosmos == 0) {
        x2_assertFailed(x2_tiWaterKosmosName, x2_tiWaterSourceFile, 585);
    }
    kosmos->rsrc[XAct_Rsrc_MDL] = x2_testLoadFile(&heap, x2_tiWaterKosmosModelPath);
    kosmos->rsrc[XAct_Rsrc_TEX] = x2_testLoadFile(&heap, x2_tiWaterKosmosTexturePath);
    kosmos->rsrc[XAct_Rsrc_XHR] = x2_testLoadFile(&heap, x2_tiWaterKosmosHierarchyPath);
    kosmos->rsrc[XAct_Rsrc_XAP] = x2_testLoadFile(&heap, x2_tiWaterKosmosMotionPath);
    kosmos->rsrc[XAct_Rsrc_XAP_Ext2] = x2_testLoadFile(&heap, x2_tiWaterKosmosMotionExt2Path);
    if (kosmos->rsrc[XAct_Rsrc_MDL] == 0) {
        x2_assertFailed(x2_tiWaterKosmosModelAssert, x2_tiWaterSourceFile, 596);
    }
    if (kosmos->rsrc[XAct_Rsrc_TEX] == 0) {
        x2_assertFailed(x2_tiWaterKosmosTextureAssert, x2_tiWaterSourceFile, 597);
    }
    if (kosmos->rsrc[XAct_Rsrc_XHR] == 0) {
        x2_assertFailed(x2_tiWaterKosmosHierarchyAssert, x2_tiWaterSourceFile, 598);
    }
    if (kosmos->rsrc[XAct_Rsrc_XAP] == 0) {
        x2_assertFailed(x2_tiWaterKosmosMotionAssert, x2_tiWaterSourceFile, 599);
    }
    if (kosmos->rsrc[XAct_Rsrc_XAP_Ext2] == 0) {
        x2_assertFailed(x2_tiWaterKosmosMotionExt2Assert, x2_tiWaterSourceFile, 600);
    }
    kosmos->drawFlags |= TI_WATER_SOURCE_DRAW_FLAG;
    x2_XenoActorAllocMatrices(kosmos);
    x2_XenoActorSetBlendFrames(kosmos, 8.0f);
    x2_XenoActorSetMode(kosmos, 0);
    x2_tiWaterDebugReset();
    x2_gifStateSetCenter(x2_tiWaterCx, x2_tiWaterCy);
    x2_gifStateSetEffectAlpha(x2_tiWaterAlphaType, x2_tiWaterAlpha);
    x2_gifStateSetDecrease(x2_tiWaterDecrease);
    x2_gifStateSetFbp(x2_tiWaterFbp);
    x2_gifStateSetBlur(x2_tiWaterBlur);
    color = x2_tiWaterMulColor;
    x2_nmlModelSetMulColor(&color);
    while ((x2_PadData[0].heldAndPressed & TI_WATER_EXIT) != TI_WATER_EXIT) {
        x2_xglRenderClearFrame();
        x2_pxyRequestOverlayPass();
        if ((unsigned short)(x2_PadData[0].pressed & PAD_L2)) {
            if (++x2_tiWaterDebugMode >= 2) {
                x2_tiWaterDebugMode = 0;
            }
        }
        if (x2_tiWaterDebugMode == 1) {
            x2_tiWaterDebugUpdate();
        }
        if (x2_PadData[0].pressed & PAD_CIRCLE) {
            x2_tiWaterSetEffectMode();
        }
        landscape->frame += 1.0f;
        if (TI_WATER_FRAMES <= landscape->frame) {
            landscape->frame = 0.0f;
        }
        x2_xglStudioGetCamera(&camera, 0);
        x2_XenoActorDoit();
        x2_XenoActorDisp();
        x2_tiWaterUpdateSource(kosmos);
        x2_xglSleep();
    }
    x2_XenoActorReleaseAll();
    x2_xglRenderClearFrame();
    gifStateModeHook = 0;
}

/* Per-object update: the word at +0xC0 of the pxy header (waterOffset) is the offset of its water table; registers the
 * table when it has items, steps it when stepMode is 0, and installs the draw callback tiWaterDrawAll. */
void x2_tiWaterObjectUpdate(PxyHeader *header, int stepMode) {
    TiWaterSub *sub;

    sub = (TiWaterSub *)((char *)header + header->waterOffset);
    if (sub->active != 0) {
        x2_tiWaterRegisterSub(sub);
        if (stepMode == 0) {
            x2_tiWaterStepSub(sub);
        }
        x2_pxyRequestTextureCopyPass();
        x2_pxySetDrawCallback(x2_tiWaterDrawAll);
    }
}

/* Starts the studio with its main camera, clears the camera's rotation and position, marks it active in
 * state 2 and moves the studio. */
void x2_tiWaterInitStudio(void) {
    XglCamera *camera;
    XglCamera *current;

    x2_xglStudioInit();
    x2_xglStudioChange(0);
    x2_xglStudioMainCameraInit();
    x2_xglStudioGetCamera(&camera, 0);
    camera->travel.rotation.x = 0.0f;
    camera->travel.rotation.y = 0.0f;
    camera->travel.rotation.z = 0.0f;
    camera->travel.position.x = 0.0f;
    camera->travel.position.y = 0.0f;
    camera->travel.position.z = 0.0f;
    current = camera;
    current->active = 1;
    current->state = 2;
    x2_xglStudioMove();
}


/* The fine camera steps: distance per frame and angle per frame. */
#define TI_WATER_CAMERA_FINE_STEP 0.2f
#define TI_WATER_CAMERA_FINE_TURN 0.02f
/* The coarse camera step (the turn step is the fine one). */
#define TI_WATER_CAMERA_STEP 5.0f

/* Debug camera control on pad 0 (held buttons) like tiWaterCameraPadControlFine, with a step of 5;
 * with start held, square/circle turn the roll instead of the heading. */
void x2_tiWaterCameraPadControl(XglCamera *camera) {
    float step = TI_WATER_CAMERA_STEP;
    float forward = cosf(camera->travel.rotation.y) * step;
    float side = sinf(camera->travel.rotation.y) * step;

    if (x2_PadData[0].held & PAD_RIGHT) {
        camera->travel.position.x += forward;
        camera->travel.position.z -= side;
    }
    if (x2_PadData[0].held & PAD_LEFT) {
        camera->travel.position.x -= forward;
        camera->travel.position.z += side;
    }
    if (x2_PadData[0].held & PAD_UP) {
        camera->travel.position.x -= side;
        camera->travel.position.z -= forward;
    }
    if (x2_PadData[0].held & PAD_DOWN) {
        camera->travel.position.x += side;
        camera->travel.position.z += forward;
    }
    if (x2_PadData[0].held & PAD_R2) {
        camera->travel.position.y -= step;
    }
    if (x2_PadData[0].held & PAD_R1) {
        camera->travel.position.y += step;
    }
    if (x2_PadData[0].held & PAD_TRIANGLE) {
        camera->travel.rotation.x += TI_WATER_CAMERA_FINE_TURN;
        if (camera->travel.rotation.x > x2_tiWaterTwoPi) {
            camera->travel.rotation.x -= x2_tiWaterTwoPi;
        }
    }
    if (x2_PadData[0].held & PAD_CROSS) {
        camera->travel.rotation.x -= TI_WATER_CAMERA_FINE_TURN;
        if (camera->travel.rotation.x < 0.0f) {
            camera->travel.rotation.x += x2_tiWaterTwoPi;
        }
    }
    if (x2_PadData[0].held & PAD_SQUARE) {
        if (x2_PadData[0].held & PAD_START) {
            camera->travel.rotation.z += TI_WATER_CAMERA_FINE_TURN;
            if (camera->travel.rotation.z > x2_tiWaterTwoPi) {
                camera->travel.rotation.z -= x2_tiWaterTwoPi;
            }
        } else {
            camera->travel.rotation.y += TI_WATER_CAMERA_FINE_TURN;
            if (camera->travel.rotation.y > x2_tiWaterTwoPi) {
                camera->travel.rotation.y -= x2_tiWaterTwoPi;
            }
        }
    }
    if (x2_PadData[0].held & PAD_CIRCLE) {
        if (x2_PadData[0].held & PAD_START) {
            camera->travel.rotation.z -= TI_WATER_CAMERA_FINE_TURN;
            if (camera->travel.rotation.z < 0.0f) {
                camera->travel.rotation.z += x2_tiWaterTwoPi;
            }
        } else {
            camera->travel.rotation.y -= TI_WATER_CAMERA_FINE_TURN;
            if (camera->travel.rotation.y < 0.0f) {
                camera->travel.rotation.y += x2_tiWaterTwoPi;
            }
        }
    }
}

/* Fine debug camera control on pad 0 (held buttons): the d-pad moves in the heading's plane, R2/R1
 * move down/up, triangle/cross change the pitch and square/circle the heading (both kept in
 * [0, 2 pi)). */
void x2_tiWaterCameraPadControlFine(XglCamera *camera) {
    float step = TI_WATER_CAMERA_FINE_STEP;
    float forward = cosf(camera->travel.rotation.y) * step;
    float side = sinf(camera->travel.rotation.y) * step;

    if (x2_PadData[0].held & PAD_RIGHT) {
        camera->travel.position.x += forward;
        camera->travel.position.z -= side;
    }
    if (x2_PadData[0].held & PAD_LEFT) {
        camera->travel.position.x -= forward;
        camera->travel.position.z += side;
    }
    if (x2_PadData[0].held & PAD_UP) {
        camera->travel.position.x -= side;
        camera->travel.position.z -= forward;
    }
    if (x2_PadData[0].held & PAD_DOWN) {
        camera->travel.position.x += side;
        camera->travel.position.z += forward;
    }
    if (x2_PadData[0].held & PAD_R2) {
        camera->travel.position.y -= step;
    }
    if (x2_PadData[0].held & PAD_R1) {
        camera->travel.position.y += step;
    }
    if (x2_PadData[0].held & PAD_TRIANGLE) {
        camera->travel.rotation.x += TI_WATER_CAMERA_FINE_TURN;
        if (camera->travel.rotation.x > x2_tiWaterTwoPi) {
            camera->travel.rotation.x -= x2_tiWaterTwoPi;
        }
    }
    if (x2_PadData[0].held & PAD_CROSS) {
        camera->travel.rotation.x -= TI_WATER_CAMERA_FINE_TURN;
        if (camera->travel.rotation.x < 0.0f) {
            camera->travel.rotation.x += x2_tiWaterTwoPi;
        }
    }
    if (x2_PadData[0].held & PAD_SQUARE) {
        camera->travel.rotation.y += TI_WATER_CAMERA_FINE_TURN;
        if (camera->travel.rotation.y > x2_tiWaterTwoPi) {
            camera->travel.rotation.y -= x2_tiWaterTwoPi;
        }
    }
    if (x2_PadData[0].held & PAD_CIRCLE) {
        camera->travel.rotation.y -= TI_WATER_CAMERA_FINE_TURN;
        if (camera->travel.rotation.y < 0.0f) {
            camera->travel.rotation.y += x2_tiWaterTwoPi;
        }
    }
}

/* Data of this TU (the scaffold items, in address order). */
const char x2_tiWaterMenuFormat[24] = "\x0d"
                                   "\x02"
                                   "MENU %2d / %2d";
const char x2_tiWaterMenuMarker[8] = "\x0d"
                                  "\x02"
                                  "*";
const char x2_tiWaterLandscapeName[16] = "pLandscape";
const char x2_tiWaterSourceFile[24] = "../TiWater.euc.c";
const char x2_tiWaterLandscapeModelPath[48] = "host0:/home/xeno/work/iwase/E2_MOM17.pxy";
const char x2_tiWaterLandscapeTexturePath[48] = "host0:/home/xeno/work/iwase/E2_MOM17.txy";
const char x2_tiWaterLandscapeModelAssert[32] = "pLandscape->rsrc[XAct_Rsrc_MDL]";
const char x2_tiWaterLandscapeTextureAssert[32] = "pLandscape->rsrc[XAct_Rsrc_TEX]";
const char x2_tiWaterKosmosName[8] = "pKosmos";
const char x2_tiWaterKosmosModelPath[40] = "host0:/home/xeno/work/iwase/jr00.pxy";
const char x2_tiWaterKosmosTexturePath[40] = "host0:/home/xeno/work/iwase/jr00.txy";
const char x2_tiWaterKosmosHierarchyPath[40] = "host0:/home/xeno/work/iwase/jr00.xhr";
const char x2_tiWaterKosmosMotionPath[40] = "host0:/home/xeno/work/iwase/jr00.xap";
const char x2_tiWaterKosmosMotionExt2Path[48] = "host0:/home/xeno/work/iwase/x2/ziggy00.xap";
const char x2_tiWaterKosmosModelAssert[32] = "pKosmos->rsrc[XAct_Rsrc_MDL]";
const char x2_tiWaterKosmosTextureAssert[32] = "pKosmos->rsrc[XAct_Rsrc_TEX]";
const char x2_tiWaterKosmosHierarchyAssert[32] = "pKosmos->rsrc[XAct_Rsrc_XHR]";
const char x2_tiWaterKosmosMotionAssert[32] = "pKosmos->rsrc[XAct_Rsrc_XAP]";
const char x2_tiWaterKosmosMotionExt2Assert[48] = "pKosmos->rsrc[XAct_Rsrc_XAP_Ext2]";
const DoublewordAlignedVector4 x2_tiWaterMulColor = {1.0f, 0.0f, 0.0f, 1.0f};
