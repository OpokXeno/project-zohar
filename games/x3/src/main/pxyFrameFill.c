/* Lines of the debug view and the passes on the alpha channel of the picture between the passes of the models.
 *
 * Port: the original wrote each step as register writes into the model library's direct queue: a state, then one
 * sprite over the whole screen, whose corners it gave in pixels about the primitive origin 2048 (2048 - width / 2 to
 * 2048 + width / 2, the same for the height). The port draws the same sprite into the frame being built with the 2D
 * interface, as Episode II's port does (games/x2/src/main/pxy_frame_alpha.c, the bodies are taken from it). The state
 * of a step is kept from its "state" function to the sprite that follows. The debug line goes into the library's
 * queue of direct draws as a 2D line strip for its camera. */
#include "common.h"
#include "main/xgl_render.h"
#include "main/xgl_2.h"
#include "main/nml_model_set.h"
#include "main/pxy_packet_state.h"
#include "x3_draw.h"

#include <stdint.h>
#include <string.h>

extern XglRenderStateBlock x3_gRenderStateBlock;
void x3_nmlPacketGsInit(void);
void x3_nmlPacketAddGsFlush(void);
void x3_nmlPacketAddGsFlushWide(void);

/* The frame size of the render state. */
#define cameraScreenWidth (x3_gRenderStateBlock.frame_width)
#define cameraScreenHeight (x3_gRenderStateBlock.frame_height)
/* Half the frame size. */
#define SCREEN_HALF_WIDTH ((s16)(cameraScreenWidth / 2))
#define SCREEN_HALF_HEIGHT ((s16)(cameraScreenHeight / 2))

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

/* The studio cameras a line is drawn for. */
#define PXY_LINE_CAMERAS 4
#define PXY_LINE_COLOR_MAX 0xFF
/* The sort key the queued line is deferred with. */
#define PXY_LINE_QUEUE_KEY 10

/* Draws a line between two world-space points for every enabled studio camera: both points are
 * projected with the camera's view, and when neither is clipped the line (depth tested, in the
 * clamped colour) is queued as a direct draw for that camera under the key 10. The original drew
 * nothing for points that were not quadword aligned or not in the console's main memory: the port
 * keeps the alignment test and drops the memory range, which named no place of the port's memory. */
void x3_pxyDrawWorldLine(Vector4 *fromPoint, Vector4 *toPoint, const PxyLineColor *lineColor) {
    PxyLineColor color;
    ScreenVector4 screenStart;
    ScreenVector4 screenEnd;
    XglCamera *camera;
    ZrState state;
    X3DrawVertex line[2];
    int i;

    color = *lineColor;
    if (((uintptr_t)fromPoint & 0xF) != 0 || ((uintptr_t)toPoint & 0xF) != 0) {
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
                /* TEST: depth test, greater or equal. A line strip of the two projected points. */
                x3_draw_state(&state);
                x3_draw_test(&state, 0, 0, 0, 0, 0, 0, 1, 2);
                memset(line, 0, sizeof(line));
                line[0].x = X3_DRAW_X(screenStart.x);
                line[0].y = X3_DRAW_Y(screenStart.y);
                line[0].z = (u32)screenStart.z;
                line[1].x = X3_DRAW_X(screenEnd.x);
                line[1].y = X3_DRAW_Y(screenEnd.y);
                line[1].z = (u32)screenEnd.z;
                line[0].rgba = line[1].rgba = (u32)color.red | (u32)color.green << 8 | (u32)color.blue << 16 |
                                              (u32)color.alpha << 24;
                x3_nmlModelDirectPrimitivesFlagged(PXY_LINE_QUEUE_KEY, i, &state, X3_DRAW_LINE_STRIP, line, 2, 0, 0);
            }
        }
    }
}

static ZrState pxyFrameAlphaState;

/* A state for the whole screen: no tests, no depth write, scaled to the whole picture. The parts of
 * the models drawn before come first. */
static void pxy_frame_alpha_state_begin(ZrState *state) {
    x3_pxyViewClose();
    x3_draw_state(state);
    x3_draw_test(state, 0, 0, 0, 0, 0, 0, 1, 1);
    x3_draw_depth_write(state, 0);
    state->anchor = ZR_ANCHOR_FILL;
}

/* The sprite over the screen with the corners the original gave about the origin 2048, at depth 0
 * (the farthest). */
static void pxy_frame_alpha_sprite(const ZrState *state, int x0, int y0, int x1, int y1, u32 rgba) {
    int width = x1 - x0;
    int height = y1 - y0;

    if (width <= 0 || height <= 0) {
        return;
    }
    x3_draw_fill(state, 0, 0, width, height, 0, rgba);
}

/* Clears the top alpha bit (bit 31) of every pixel of the frame, leaving the colour channels alone: the original masked
 * FRAME to 0x7FFFFFFF with depth writes off and drew a full-screen sprite of colour (0x80, 0x80, 0x80, 0), then restored
 * FRAME with frameMask and the depth test (the model passes set their own state for each draw). */
void x3_pxyFrameClearAlphaMsb(int frameMask, u32 frameBase) {
    (void)frameMask;
    (void)frameBase;
    x3_nmlPacketGsInit();
    pxy_frame_alpha_state_begin(&pxyFrameAlphaState);
    pxyFrameAlphaState.color_mask = 0;
    pxyFrameAlphaState.mask_write = ZR_MASK_CLEAR;
    x3_nmlPacketAddGsFlush();

    x3_nmlPacketGsInit();
    pxy_frame_alpha_sprite(&pxyFrameAlphaState, 0x800 - SCREEN_HALF_WIDTH, 0x800 - SCREEN_HALF_HEIGHT,
                           0x800 + SCREEN_HALF_WIDTH, 0x800 + SCREEN_HALF_HEIGHT, 0x00808080u);
    x3_nmlPacketAddGsFlush();

    x3_nmlPacketGsInit();
    x3_nmlPacketAddGsFlush();
}

/* Sets the frame alpha to 0x80 over the whole screen (write mask 0xFFFFFF: only the alpha, which also sets the mask
 * bit), then the original restored the frame mask and the depth test. */
void x3_pxyFillFrameAlpha80(u32 frameMask, u32 frameBase) {
    (void)frameMask;
    (void)frameBase;
    x3_nmlPacketGsInit();
    pxy_frame_alpha_state_begin(&pxyFrameAlphaState);
    pxyFrameAlphaState.color_mask = ZR_WRITE_A;
    pxyFrameAlphaState.mask_write = ZR_MASK_SET;
    pxy_frame_alpha_sprite(&pxyFrameAlphaState, 0x800 - SCREEN_HALF_WIDTH, 0x800 - SCREEN_HALF_HEIGHT,
                           0x800 + SCREEN_HALF_WIDTH, 0x800 + SCREEN_HALF_HEIGHT, 0x80000000u);
    x3_nmlPacketAddGsFlushWide();
}

/* Multiplies the frame colour by its own alpha divided by 128. The original blended Cd * Ad with a grey sprite; the
 * same result is the blend (Cd - Cs) * Ad + Cs of a black sprite. Its alpha 0x80 is written, which sets the mask. Both
 * arguments are ignored, as in the original. */
void x3_pxyModulateFrameByAlpha(int unusedFrameBase, float unusedScale) {
    (void)unusedFrameBase;
    (void)unusedScale;
    x3_nmlPacketGsInit();
    pxy_frame_alpha_state_begin(&pxyFrameAlphaState);
    pxyFrameAlphaState.blend = ZR_BLEND_DEST_ALPHA;
    pxyFrameAlphaState.mask_write = ZR_MASK_SET;
    pxy_frame_alpha_sprite(&pxyFrameAlphaState, 0x800 - SCREEN_HALF_WIDTH, 0x800 - SCREEN_HALF_HEIGHT,
                           0x800 + SCREEN_HALF_WIDTH, 0x800 + SCREEN_HALF_HEIGHT, 0x80000000u);
    x3_nmlPacketAddGsFlushWide();
}

/* Writes depth 0 (the farthest value) over the pixels whose top alpha bit is set: no colour or alpha written (write mask
 * 0xFFFFFFFF), the destination alpha test on, depth written, a full-screen sprite at depth 0. The original then restored
 * FRAME with frameMask and the depth test. */
void x3_pxyFrameOpenDepthByAlphaMsb(u32 frameMask, u32 frameBase) {
    (void)frameMask;
    (void)frameBase;
    x3_nmlPacketGsInit();
    pxy_frame_alpha_state_begin(&pxyFrameAlphaState);
    x3_draw_test(&pxyFrameAlphaState, 0, 0, 0, 0, 1, 1, 1, 1);
    x3_draw_depth_write(&pxyFrameAlphaState, 1);
    pxyFrameAlphaState.color_mask = 0;
    x3_nmlPacketAddGsFlush();

    x3_nmlPacketGsInit();
    pxy_frame_alpha_sprite(&pxyFrameAlphaState, 0x800 - SCREEN_HALF_WIDTH, 0x800 - SCREEN_HALF_HEIGHT,
                           0x800 + SCREEN_HALF_WIDTH, 0x800 + SCREEN_HALF_HEIGHT, 0);
    x3_nmlPacketAddGsFlush();

    x3_nmlPacketGsInit();
    x3_nmlPacketAddGsFlush();
}
