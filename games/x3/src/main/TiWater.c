#include "common.h"
#include "shared.h"
#include "main/Packet.h"
#include "main/TiWatSim.h"
#include "main/xgl_pad.h"
#include "main/nml_model_set.h"
#include "main/xgl_2.h"
#include "main/xgl_render.h"
/* Address at a byte offset read from a header (the offset is data, not a field): base + off bytes. */
#define BYTE_OFFSET(base, off) ((unsigned char *)(base) + (off))
/* The same address typed as `type *`, so each use needs no cast. */
#define BYTE_OFFSET_AS(type, base, off) ((type *)BYTE_OFFSET(base, off))

struct PxyModelHeader;
void x3_tiWaterObjectUpdate(struct PxyModelHeader *pxyModelPack, int stepMode);

#define GS_TEX0_1 0x06
#define GS_CLAMP_1 0x08
#define GS_TEX1_1 0x14
#define GS_TEXFLUSH 0x3F
#define GS_ALPHA_1 0x42
#define GS_TEST_1 0x47
#define GS_FBA_1 0x4A
#define GS_FRAME_1 0x4C
#define GS_ZBUF_1 0x4E
#define GS_SET_TEX0(tbp, tbw, psm, tw, th, tcc, tfx, cbp, cpsm, csm, csa, cld)                                         \
    ((tbp) | ((tbw) << 14) | ((psm) << 20) | ((tw) << 26) | ((u64)(th) << 30) | ((u64)(tcc) << 34) |                   \
     ((u64)(tfx) << 35) | ((u64)(cbp) << 37) | ((u64)(cpsm) << 51) | ((u64)(csm) << 55) | ((u64)(csa) << 56) |         \
     ((u64)(cld) << 61))
#define GS_SET_TEX1(lcm, mxl, mmag, mmin, mtba, l, k)                                                                  \
    ((lcm) | ((mxl) << 2) | ((mmag) << 5) | ((mmin) << 6) | ((mtba) << 9) | ((l) << 19) | ((u64)(k) << 32))
#define GS_SET_CLAMP(wms, wmt, minu, maxu, minv, maxv)                                                                 \
    ((wms) | ((wmt) << 2) | ((minu) << 4) | ((maxu) << 14) | ((u64)(minv) << 24) | ((u64)(maxv) << 34))
#define GS_SET_ALPHA(a, b, c, d, fix) ((a) | ((b) << 2) | ((c) << 4) | ((d) << 6) | ((u64)(fix) << 32))
#define GS_SET_TEST(ate, atst, aref, afail, date, datm, zte, ztst)                                                     \
    ((u64)(ate) | ((atst) << 1) | ((aref) << 4) | ((afail) << 12) | ((date) << 14) | ((datm) << 15) | ((zte) << 16) |  \
     ((ztst) << 17))
#define GS_SET_FRAME(fbp, fbw, psm, fbmsk) ((fbp) | ((fbw) << 16) | ((psm) << 24) | ((u64)(fbmsk) << 32))
#define GS_SET_ZBUF(zbp, psm, zmsk) ((zbp) | ((psm) << 24) | ((u64)(zmsk) << 32))
/* CLAMP wrap modes. */
#define GS_REGION_CLAMP 2

struct XglPacket;
void x3_gifStateSetModeParam(unsigned int index, int enabled);
void x3_gifStateAddReg(int gifAddress, u64 gifData);
void x3_gifStateSetDecrease(f32 decrease);
void x3_gifStateSetCenter(int centerX, int centerY);
void x3_gifStateSetEffectAlpha(int alphaType, int alpha);
void x3_gifStateSetFbp(int fbp);
void x3_gifStateSetBlur(int blur);
void x3_gifStateReset(void);
void x3_gifStateFlush(void);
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
extern XglRenderState sRender;

void x3_xglFontDebugPrintf(int x, int y, const char *format, ...);
struct XglCamera;
struct XglCamera *x3_xglStudioSelectGetActiveCamera(int studio_index);
void x3_xglCurMulRotateY(float angle);
void x3_xglCurMulScaleXYZ(const f32 scale[3]);
void x3_xglCurMatrixGet(Matrix4 matrix);
void x3_xglCurSetTranslate(const Vector4 *vector);
XglPacket *x3_xglPacketGetCurrent(void);
void sceVif1PkCnt(XglPacket *packet, unsigned int count);
void sceVif1PkAddCode(XglPacket *packet, unsigned int tag);
void sceVif1PkAddDataN(XglPacket *packet, const void *data, unsigned int qwc);
void sceVif1PkOpenDirectHLCode(XglPacket *packet, unsigned int count);
void sceVif1PkCloseDirectHLCode(XglPacket *packet);
void x3_tiWaterSendFrame(XglCamera *camera, Matrix4 data);
void x3_tiWaterSendDirection(XglCamera *camera, Matrix4 transform);
void x3_tiWaterSendItemPair(float x, float y);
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

void x3_tiWaterSendStateTemplate(void);
void x3_tiWaterSendGrid(TiWatSimItem *waterItem, void *program);
/* VU1 microprogram entry points of the water drawing (VU1 micro memory addresses, linked as absolute symbols
 * like sv_get_image_item.c's D_50 / D_80) and the grid tables sent with them. */
extern unsigned char D_688[];
/* the surface pass */
extern unsigned char D_7F0[];
/* the depth pass while tiWaterDepthProgramSelect is set */
extern unsigned char D_9F0[];
/* the depth pass otherwise */
extern int x3_tiWaterDepthProgramSelect;
extern unsigned char x3_tiWaterSurfaceGridHeader[];
extern unsigned char x3_tiWaterDepthGridHeader[];

/* VIF MSCAL: start the VU1 microprogram at the given address (in 8-byte units). */
#define TI_WATER_VIF_MSCAL(address) (0x14000000 | ((unsigned int)(address) >> 3))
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
            waterItem->height_buffer_a = BYTE_OFFSET_AS(float, registeredSub, waterItem->height_offset_a);
            waterItem->height_buffer_b = BYTE_OFFSET_AS(float, registeredSub, waterItem->height_offset_b);
            waterItem->block = (u8 *)registeredSub;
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

#define GS_SCISSOR_1 0x40
#define GS_SET_SCISSOR(x0, x1, y0, y1) ((u64)(x0) | ((u64)(x1) << 16) | ((u64)(y0) << 32) | ((u64)(y1) << 48))

typedef struct TiWaterTemplateHalves {
    unsigned int low;
    unsigned int high;
} TiWaterTemplateHalves;

typedef struct TiWaterStateTemplate {
    unsigned char unk_00[0x60];
    u64 frame_1;
    unsigned char unk_68[0x8];
    u64 tex0_1;
    unsigned char unk_78[0x28];
    TiWaterTemplateHalves coordA;
    unsigned char unk_a8[0x18];
    TiWaterTemplateHalves coordB;
    unsigned char unk_c8[0x38];
} TiWaterStateTemplate;

extern TiWaterStateTemplate x3_tiWaterStateTemplate;

/* Window edge in GS 12.4 coordinates: the centre minus half the span, times 16, less 8. */
static inline unsigned int tiWaterCoordinate(float centre, float span) {
    return (unsigned int)((centre - span * 0.5f) * 16.0f - 8.0f);
}

u64 __fixunssfdi(f32 value);
extern u16 x3_gRenderStateBlock[];

/* Fills the water GIF state template (frame, texture, two coordinate highs) and sends it in a VIF1 direct packet
 * with the two scissor rectangles. */
void x3_tiWaterSendStateTemplate(void) {
    XglPacket *packet = x3_xglPacketGetCurrent();
    XglCamera *camera = x3_xglStudioSelectGetActiveCamera(0);
    TiWaterStateTemplate *waterStateTemplate = &x3_tiWaterStateTemplate;
    float windowSpan;

    /* kept: the block scopes decide the emitted order (STRICT). */
    {
        TiWaterStateTemplate *stateTemplate = &x3_tiWaterStateTemplate;
        u64 frame = GS_SET_FRAME((u64)x3_gRenderStateBlock[7], 8, 0, 0);

        stateTemplate->frame_1 = frame;
        stateTemplate->tex0_1 = GS_SET_TEX0(x3_gRenderStateBlock[11] << 5, 8, 0, 9, 9, 1, 0, 0, 0, 0, 0, 0);
    }
    windowSpan = (camera->screen.window.vector.w + camera->screen.window.vector.y) * 0.5f -
                 camera->screen.resolution.vector.y * 0.5f;
    waterStateTemplate->coordA.high = tiWaterCoordinate(1824.0f, windowSpan);
    {
        TiWaterStateTemplate *coordTemplate = &x3_tiWaterStateTemplate;

        coordTemplate->coordB.high = tiWaterCoordinate(2048.0f, windowSpan);
    }
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_SCISSOR_1, GS_SET_SCISSOR(0, 512, 0, 448));
    x3_gifStateFlush();
    sceVif1PkAddDataN(packet, &x3_tiWaterStateTemplate, TI_WATER_MAX_SUBS);
    x3_gifStateReset();
    {
        u64 scissor;
        u64 scissorY1;
        u64 scissorY0;
        scissor = __fixunssfdi(camera->screen.window.vector.x + 1.0f);
        scissorY1 = __fixunssfdi(camera->screen.window.vector.w - 1.0f);
        scissor |= scissorY1 << 48;
        scissorY0 = __fixunssfdi(camera->screen.window.vector.y + 1.0f);
        scissorY0 <<= 32;
        scissorY0 |= __fixunssfdi(camera->screen.window.vector.z - 1.0f) << 16;
        scissor |= scissorY0;
        x3_gifStateAddReg(GS_SCISSOR_1, scissor);
    }
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
}

/* Draws one water item: sends its frame, values and direction, then for each enabled pass the GS state
 * (clamp, frame on the display page, blend, the frame page as texture, Z test) and the VU1 program with
 * the item's grid. */
void x3_tiWaterDrawItem(TiWatSimItem *waterItem) {
    XglPacket *packet = x3_xglPacketGetCurrent();
    XglCamera *camera = x3_xglStudioSelectGetActiveCamera(0);

    x3_tiWaterSendFrame(camera, waterItem->transform.rows);
    x3_tiWaterSendItemPair(waterItem->drawPair[0], waterItem->drawPair[1]);
    x3_tiWaterSendDirection(camera, waterItem->transform.rows);
    if (waterItem->flags & TI_WATER_ITEM_DRAW_SURFACE) {
        sceVif1PkCnt(packet, 0);
        sceVif1PkOpenDirectHLCode(packet, 0);
        x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(GS_REGION_CLAMP, GS_REGION_CLAMP, 256, 510, 0, 222));
        x3_gifStateAddReg(GS_FBA_1, 1);
        x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock[11], 8, 0, 0));
        x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, 0x4F));
        x3_gifStateAddReg(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock[7] << 5, 8, 0, 9, 9, 0, 0, 0, 0, 0, 0, 0));
        x3_gifStateAddReg(GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
        x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
        x3_gifStateAddReg(GS_TEXFLUSH, 0);
        x3_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, 0x31, 1));
        x3_gifStateFlush();
        sceVif1PkCloseDirectHLCode(packet);
        sceVif1PkCnt(packet, 0);
        sceVif1PkAddCode(packet, TI_WATER_VIF_MSCAL(D_688));
        x3_tiWaterSendGrid(waterItem, x3_tiWaterSurfaceGridHeader);
    }
    if (waterItem->flags & TI_WATER_ITEM_DRAW_DEPTH) {
        sceVif1PkCnt(packet, 0);
        sceVif1PkOpenDirectHLCode(packet, 0);
        x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(GS_REGION_CLAMP, GS_REGION_CLAMP, 0, 254, 0, 222));
        x3_gifStateAddReg(GS_FBA_1, 1);
        x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock[11], 8, 0, 0));
        x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, 0x40));
        x3_gifStateAddReg(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock[7] << 5, 8, 0, 8, 8, 1, 0, 0, 0, 0, 0, 0));
        x3_gifStateAddReg(GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
        x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
        x3_gifStateAddReg(GS_TEXFLUSH, 0);
        x3_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, 0x31, 0));
        x3_gifStateFlush();
        sceVif1PkCloseDirectHLCode(packet);
        sceVif1PkCnt(packet, 0);
        if (x3_tiWaterDepthProgramSelect != 0) {
            sceVif1PkAddCode(packet, TI_WATER_VIF_MSCAL(D_7F0));
        } else {
            sceVif1PkAddCode(packet, TI_WATER_VIF_MSCAL(D_9F0));
        }
        x3_tiWaterSendGrid(waterItem, x3_tiWaterDepthGridHeader);
    }
}

/* Draw callback: in pass 0, draws every registered table (CLAMP_1 and the state template first when
 * it has items, then each item) and empties the list; the packet state is reset afterwards. */
void x3_tiWaterDrawAll(int pass) {
    XglPacket *packet = x3_xglPacketGetCurrent();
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
            sceVif1PkCnt(packet, 0);
            sceVif1PkOpenDirectHLCode(packet, 0);
            x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(0, 0, 0xFF, 0xFF, 0, 0));
            x3_gifStateFlush();
            sceVif1PkCloseDirectHLCode(packet);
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

extern void *gifStateModeHook[];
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
void x3_XenoActorPoolInitDefault(void);
XenoActor *x3_XenoActorAlloc(void);
int x3_testLoadFile(int *loadAddr, const char *path);
void x3_XenoActorRebuildBuffers(XenoActor *actor);
void x3_XenoActorSetBlendFrames(XenoActor *actor, float value);
void x3_XenoActorSetMode(XenoActor *actor, int mode);
void x3_gifStateSetBlurDirection(const DoublewordAlignedVector4 *color);

/* Water test scene: loads the landscape and an actor (named pKosmos, its files are nep.pxy/.txy/.xhr and kosmos00.xap),
 * sets the debug values, then runs the frame loop until select and start are pressed together. Each frame the actor is
 * steered by tiWaterUpdateSource and L2 cycles the debug panel. */
void x3_tiWaterSceneLoop(void) {
    DoublewordAlignedVector4 color;
    int loadCursor;
    struct XglCamera *camera;
    XenoActor *pLandscape;
    XenoActor *pKosmos;

    loadCursor = 0x00e00000;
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
    gifStateModeHook[0] = 0;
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

TiWaterStateTemplate x3_tiWaterStateTemplate = {
    {0,   0,   0,   0,  0,  0,   0,  0, 0,  0, 0, 0,  14, 0, 0, 81, 1,  128, 0, 0, 0, 64, 139, 208,
     238, 238, 238, 49, 53, 229, 14, 0, 0,  0, 0, 49, 1,  0, 0, 0,  78, 0,   0, 0, 0, 0,  0,   0,
     1,   16,  7,   0,  0,  0,   0,  0, 71, 0, 0, 0,  0,  0, 0, 0,  0,  0,   0, 0, 0, 0,  0,   0,
     20,  0,   0,   0,  0,  0,   0,  0, 1,  0, 0, 0,  0,  0, 0, 0,  74, 0,   0, 0, 0, 0,  0,   0},
    0x0,
    {76, 0, 0, 0, 0, 0, 0, 0},
    0x0,
    {6, 0, 0, 0, 0, 0, 0, 0, 128, 0, 0, 0, 128, 0, 0, 0, 128, 0, 0, 0,
     0, 0, 0, 0, 0, 0, 0, 0, 0,   0, 0, 0, 0,   0, 0, 0, 0,   0, 0, 0},
    {0x7FF8, 0x71F7},
    {255, 255, 255, 255, 0, 0, 0, 0, 0, 32, 0, 0, 0, 28, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0x8FF8, 0x7FF7},
    {255, 255, 255, 255, 0,  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 63, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
     0,   0,   0,   0,   74, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};

unsigned char x3_tiWaterSurfaceGridHeader[16] = {0, 128, 0, 0, 0, 64, 14, 48, 18, 5, 0, 0, 0, 0, 0, 0};

unsigned char x3_tiWaterDepthGridHeader[16] = {0, 128, 0, 0, 0, 64, 46, 48, 18, 5, 0, 0, 0, 0, 0, 0};

TiWaterSub *x3_tiWaterSubList[64] = {0};
