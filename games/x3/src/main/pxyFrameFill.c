#include "common.h"
#include "gs.h"
#include "main/xgl_render.h"
#include "main/xgl_2.h"
#include "main/xgl_direct_queue.h"

extern XglDirectQueueEntry *x3_xglDirectQueueBuffer;
extern int x3_xglDirectQueueCount;
extern XglRenderStateBlock x3_gRenderStateBlock;
void x3_nmlPacketGsInit(void);
void x3_nmlPacketAddGsFlushWide(void);

/* GS primitive coordinates are 12.4 fixed point around the 2048 origin; Q = 1.0f as raw bits. */
#define GS_ORIGIN 0x800
#define GS_Q_ONE 0x3F800000
/* XYZ2 vertex at (x, y) in pixels. */
#define XY(x, y) GS_SET_XYZ((x) << 4, (y) << 4, 0)
/* Half the frame size. */
#define SCREEN_HALF_WIDTH ((s16)(x3_gRenderStateBlock.frame_width / 2))
#define SCREEN_HALF_HEIGHT ((s16)(x3_gRenderStateBlock.frame_height / 2))
/* FRAME buffer width of the frame (64-pixel units). */
#define SCREEN_FBW ((s16)(x3_gRenderStateBlock.frame_width / 64))

/* A line colour, one int per channel; pxyDrawWorldLine clamps a copy of it to 0..255. */
typedef struct PxyLineColor {
    int red;
    int green;
    int blue;
    int alpha;
} PxyLineColor;

extern int x3_pxyCameraEnabled[4];
XglCamera *x3_xglStudioSelectGetActiveCamera(int index);
void x3__CurMatrixSet(Matrix4 *matrix);
void x3__CurSetViewScaleTrans(Vector4 *scale, Vector4 *translation);
int x3__CurRotTransPersClipScreen(ScreenVector4 *screenOut, const Vector4 *point);
void x3_xglDirectQueueDefer(int sendFlag, int key);

/* The studio cameras a line is drawn for. */
#define PXY_LINE_CAMERAS 4
/* The line's points must be quadword aligned and in main RAM (0x100000 .. 0x1FAFFFF). */
#define PXY_LINE_RAM_START 0x100000
#define PXY_LINE_RAM_LAST 0x1EAFFFF /* bytes from PXY_LINE_RAM_START */
#define PXY_LINE_COLOR_MAX 0xFF
/* PRIM: line strip, flat, untextured. */
#define PXY_PRIM_LINE_STRIP 2
/* The sort key the queued line is deferred with. */
#define PXY_LINE_QUEUE_KEY 10

/* Draws a line between two world-space points for every enabled studio camera: both points are
 * projected with the camera's view, and when neither is clipped the line (depth tested, in the
 * clamped colour) goes into the direct GS queue for that camera. Points that are not quadword
 * aligned or not in main RAM draw nothing. */
void x3_pxyDrawWorldLine(Vector4 *fromPoint, Vector4 *toPoint, const PxyLineColor *lineColor) {
    PxyLineColor color;
    ScreenVector4 screenStart;
    ScreenVector4 screenEnd;
    XglCamera *camera;
    int queueIndex;
    u64 *cursor;
    u64 *queueStart;
    int i;

    color = *lineColor;
    if (((u32)fromPoint & 0xF) != 0 || (u32)fromPoint - PXY_LINE_RAM_START > PXY_LINE_RAM_LAST ||
        ((u32)toPoint & 0xF) != 0) {
        return;
    }
    color.red = color.red < 0 ? 0 : color.red;
    color.green = color.green < 0 ? 0 : color.green;
    color.blue = color.blue < 0 ? 0 : color.blue;
    color.alpha = color.alpha < 0 ? 0 : color.alpha;
    if (color.red > PXY_LINE_COLOR_MAX) {
        color.red = PXY_LINE_COLOR_MAX;
    }
    if (color.green > PXY_LINE_COLOR_MAX) {
        color.green = PXY_LINE_COLOR_MAX;
    }
    if (color.blue > PXY_LINE_COLOR_MAX) {
        color.blue = PXY_LINE_COLOR_MAX;
    }
    if (color.alpha > PXY_LINE_COLOR_MAX) {
        color.alpha = PXY_LINE_COLOR_MAX;
    }
    for (i = 0; i < PXY_LINE_CAMERAS; i++) {
        camera = x3_xglStudioSelectGetActiveCamera(i);
        if (x3_pxyCameraEnabled[i] != 0 && camera != 0) {
            x3__CurMatrixSet(&camera->volume[0].viewMatrix);
            x3__CurSetViewScaleTrans(&camera->screen.screenScale, &camera->screen.screenOffset);
            if (x3__CurRotTransPersClipScreen(&screenStart, fromPoint) == 0 &&
                x3__CurRotTransPersClipScreen(&screenEnd, toPoint) == 0) {
                x3_nmlPacketGsInit();
                queueIndex = x3_xglDirectQueueCount;
                cursor = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
                queueStart = cursor;
                GS_PUT(cursor, GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
                GS_PUT(cursor, GS_RGBAQ, GS_SET_RGBAQ(color.red, color.green, color.blue, color.alpha, GS_Q_ONE));
                GS_PUT(cursor, GS_PRIM, PXY_PRIM_LINE_STRIP);
                GS_PUT(cursor, GS_XYZF2, GS_SET_XYZ(screenStart.x, screenStart.y, screenStart.z));
                GS_PUT(cursor, GS_XYZF2, GS_SET_XYZ(screenEnd.x, screenEnd.y, screenEnd.z));
                x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)queueStart) >> 4);
                x3_xglDirectQueueDefer(i, PXY_LINE_QUEUE_KEY);
            }
        }
    }
}

void x3_nmlPacketAddGsFlush(void);

/* An A+D record written as two unsigned long words: the register value and the GS register address. The first
 * corner of the full-screen sprites goes through it; that store's own alias set lets the scheduler place the
 * PRIM record's address word as the original does. */
typedef struct PxyAdRecord {
    x3_u64 registerValue;
    x3_u64 gsRegister;
} PxyAdRecord;

/* Clears the top alpha bit (bit 31) of every pixel of the frame, leaving the colour channels alone: FRAME is masked
 * to 0x7FFFFFFF with depth writes off, a full-screen sprite of colour (0x80, 0x80, 0x80, 0) is drawn, then FRAME is
 * restored with frameMask and the depth test. */
void x3_pxyFrameClearAlphaMsb(int frameMask, u32 frameBase) {
    {
        int queueIndex;
        u64 *cursor;
        u64 *packetStart;

        x3_nmlPacketGsInit();
        queueIndex = x3_xglDirectQueueCount;
        cursor = (u64 *)&QUEUE_BUFFER[queueIndex];
        packetStart = cursor;
        GS_PUT(cursor, GS_FBA_1, 0);
        GS_PUT(cursor, GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 1));
        GS_PUT(cursor, GS_FRAME_1, GS_SET_FRAME(frameBase, SCREEN_FBW, x3_gRenderStateBlock.psm, 0x7FFFFFFF));
        GS_PUT(cursor, GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
        QUEUE_COUNT = queueIndex + (((u32)cursor - (u32)packetStart) >> 4);
        x3_nmlPacketAddGsFlush();
    }

    {
        int queueIndex;
        u64 *cursor;
        u64 *packetStart;
        PxyAdRecord *corner;

        x3_nmlPacketGsInit();
        queueIndex = x3_xglDirectQueueCount;
        cursor = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
        packetStart = cursor;
        GS_PUT(cursor, GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0, GS_Q_ONE));
        GS_PUT(cursor, GS_PRIM, 6);
        corner = (PxyAdRecord *)cursor;
        corner->registerValue = XY(GS_ORIGIN - SCREEN_HALF_WIDTH, GS_ORIGIN - SCREEN_HALF_HEIGHT);
        corner->gsRegister = GS_XYZF2;
        cursor += 2;
        GS_PUT(cursor, GS_XYZF2, XY(GS_ORIGIN + SCREEN_HALF_WIDTH, GS_ORIGIN + SCREEN_HALF_HEIGHT));
        x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)packetStart) >> 4);
        x3_nmlPacketAddGsFlush();
    }

    {
        int queueIndex;
        u64 *cursor;
        u64 *packetStart;

        x3_nmlPacketGsInit();
        queueIndex = x3_xglDirectQueueCount;
        cursor = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
        packetStart = cursor;
        GS_PUT(cursor, GS_FRAME_1, GS_SET_FRAME(frameBase, SCREEN_FBW, x3_gRenderStateBlock.psm, frameMask));
        GS_PUT(cursor, GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
        x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)packetStart) >> 4);
        x3_nmlPacketAddGsFlush();
    }
}

/* Sets the frame alpha to 0x80 over the whole screen, then restores the frame mask and the
 * depth test. */
void x3_pxyFillFrameAlpha80(u32 frameMask, u32 frameBase) {
    int queueIndex;
    u64 *cursor;
    u64 *packetStart;

    x3_nmlPacketGsInit();
    queueIndex = x3_xglDirectQueueCount;
    cursor = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
    packetStart = cursor;
    GS_PUT(cursor, GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 1));
    GS_PUT(cursor, GS_FRAME_1, GS_SET_FRAME(frameBase, SCREEN_FBW, x3_gRenderStateBlock.psm, 0xFFFFFF));
    GS_PUT(cursor, GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    GS_PUT(cursor, GS_RGBAQ, GS_SET_RGBAQ(0, 0, 0, 0x80, GS_Q_ONE));
    GS_PUT(cursor, GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
    GS_PUT(cursor, GS_XYZF2, XY(GS_ORIGIN - SCREEN_HALF_WIDTH, GS_ORIGIN - SCREEN_HALF_HEIGHT));
    GS_PUT(cursor, GS_XYZF2, XY(GS_ORIGIN + SCREEN_HALF_WIDTH, GS_ORIGIN + SCREEN_HALF_HEIGHT));
    GS_PUT(cursor, GS_FRAME_1, GS_SET_FRAME(frameBase, SCREEN_FBW, x3_gRenderStateBlock.psm, frameMask));
    GS_PUT(cursor, GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
    x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)packetStart) >> 4);
    x3_nmlPacketAddGsFlushWide();
}

/* Multiplies the frame colour by its own alpha divided by 128 (a blended full-screen sprite). Both arguments are
 * ignored. */
void x3_pxyModulateFrameByAlpha(int unusedFrameBase, float unusedScale) {
    int queueIndex;
    u64 *cursor;
    u64 *packetStart;

    x3_nmlPacketGsInit();
    queueIndex = x3_xglDirectQueueCount;
    cursor = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
    packetStart = cursor;
    GS_PUT(cursor, GS_ALPHA_1, GS_SET_ALPHA(1, 2, 1, 2, 0));
    GS_PUT(cursor, GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 1));
    GS_PUT(cursor, GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    GS_PUT(cursor, GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, GS_Q_ONE));
    GS_PUT(cursor, GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 1, 0, 0, 0, 0));
    GS_PUT(cursor, GS_XYZF2, XY(GS_ORIGIN - SCREEN_HALF_WIDTH, GS_ORIGIN - SCREEN_HALF_HEIGHT));
    GS_PUT(cursor, GS_XYZF2, XY(GS_ORIGIN + SCREEN_HALF_WIDTH, GS_ORIGIN + SCREEN_HALF_HEIGHT));
    GS_PUT(cursor, GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
    x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)packetStart) >> 4);
    x3_nmlPacketAddGsFlushWide();
}

/* Writes depth 0 (the farthest value) over the pixels whose top alpha bit is set and no colour: depth writes on, FRAME
 * masked to 0xFFFFFFFF, destination alpha test on, a full-screen sprite, then FRAME is restored with frameMask and the
 * depth test. */
void x3_pxyFrameOpenDepthByAlphaMsb(u32 frameMask, u32 frameBase) {
    {
        int queueIndex;
        u64 *cursor;
        u64 *packetStart;

        x3_nmlPacketGsInit();
        queueIndex = x3_xglDirectQueueCount;
        cursor = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
        packetStart = cursor;
        cursor[0] = GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 0);
        cursor[1] = GS_ZBUF_1;
        cursor += 2;
        GS_PUT(cursor, GS_FRAME_1, GS_SET_FRAME(frameBase, SCREEN_FBW, x3_gRenderStateBlock.psm, 0xFFFFFFFF));
        GS_PUT(cursor, GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 1, 1, 1, 1));
        GS_PUT(cursor, GS_RGBAQ, GS_SET_RGBAQ(0, 0, 0, 0, GS_Q_ONE));
        x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)packetStart) >> 4);
        x3_nmlPacketAddGsFlush();
    }

    {
        int queueIndex;
        u64 *cursor;
        u64 *packetStart;
        PxyAdRecord *corner;

        x3_nmlPacketGsInit();
        queueIndex = x3_xglDirectQueueCount;
        cursor = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
        packetStart = cursor;
        GS_PUT(cursor, GS_PRIM, 6);
        corner = (PxyAdRecord *)cursor;
        corner->registerValue = XY(GS_ORIGIN - SCREEN_HALF_WIDTH, GS_ORIGIN - SCREEN_HALF_HEIGHT);
        corner->gsRegister = GS_XYZF2;
        cursor += 2;
        GS_PUT(cursor, GS_XYZF2, XY(GS_ORIGIN + SCREEN_HALF_WIDTH, GS_ORIGIN + SCREEN_HALF_HEIGHT));
        x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)packetStart) >> 4);
        x3_nmlPacketAddGsFlush();
    }

    {
        int queueIndex;
        u64 *cursor;
        u64 *packetStart;

        x3_nmlPacketGsInit();
        queueIndex = x3_xglDirectQueueCount;
        cursor = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
        packetStart = cursor;
        GS_PUT(cursor, GS_FRAME_1, GS_SET_FRAME(frameBase, SCREEN_FBW, x3_gRenderStateBlock.psm, frameMask));
        GS_PUT(cursor, GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
        x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)packetStart) >> 4);
        x3_nmlPacketAddGsFlush();
    }
}
