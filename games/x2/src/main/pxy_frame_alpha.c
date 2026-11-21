#include "common.h"
#include "main/pxy_frame_alpha.h"
#include "main/pxy_packet_state.h"
#include "main/gr_screen.h"
#include "x2_draw.h"

/* Members of the render state sRender that the original also named as globals of their own: the frame's pixel
 * format (+0x02), the frame size (+0x04, +0x06) and the depth buffer page (+0x08). */
#define sRenderPsm (x2_sRender.reso.frame_psm)
#define cameraScreenWidth (x2_sRender.reso.frame_width)
#define cameraScreenHeight (x2_sRender.reso.frame_height)
#define sRenderDepthBase (x2_sRender.vram.depth_base)

/* Half the screen size. */
#define SCREEN_HALF_WIDTH ((s16)(cameraScreenWidth / 2))
#define SCREEN_HALF_HEIGHT ((s16)(cameraScreenHeight / 2))

/*
 * The four passes below work on the alpha channel of the picture and on its mask (the top bit of
 * the alpha), between the passes of the models. The original wrote each step as register writes
 * into the model library's direct queue: a state, then one sprite over the whole screen, whose
 * corners it gave in pixels about the primitive origin 2048 (2048 - width / 2 to 2048 + width / 2,
 * the same for the height). The port draws the same sprite into the frame being built, which is
 * the picture buffer the passes work on; the depth buffer is the frame's own.
 *
 * The state of a step is kept from its "state" function to the sprite that follows.
 */
static ZrState pxyFrameAlphaState;

/* A state for the whole screen: no tests, no depth write, scaled to the whole picture. The parts of
 * the models drawn before come first. */
static void pxy_frame_alpha_state_begin(ZrState *state) {
    x2_pxyViewClose();
    x2_draw_state(state);
    x2_draw_test(state, 0, 0, 0, 0, 0, 0, 1, 1);
    x2_draw_depth_write(state, 0);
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
    x2_draw_fill(state, 0, 0, width, height, 0, rgba);
}

/* The state of the clear of the mask: nothing of colour or alpha is written but the top bit of
 * the alpha (the original's write mask 0x7FFFFFFF), the depth test always passes and no depth is
 * written. */
static void pxy_frame_alpha_emit_msb_state(u32 frameBase, int frameWidth, int psm, u32 depthBase) {
    (void)frameBase;
    (void)frameWidth;
    (void)psm;
    (void)depthBase;
    pxy_frame_alpha_state_begin(&pxyFrameAlphaState);
    pxyFrameAlphaState.color_mask = 0;
    pxyFrameAlphaState.mask_write = ZR_MASK_CLEAR;
}

/* The sprite over the screen with alpha 0 and that state: it clears the mask of every pixel. */
static void pxy_frame_alpha_emit_clear_sprite(int x0, int y0, int x1, int y1) {
    pxy_frame_alpha_sprite(&pxyFrameAlphaState, x0, y0, x1, y1, 0x00808080u);
}

/* The original set the picture buffer's write mask back to the caller's and the depth test back
 * to "greater or equal". The model passes set their own state for each draw. */
static void pxy_frame_alpha_emit_restore(u32 frameBase, int frameWidth, int psm, u32 frameMask) {
    (void)frameBase;
    (void)frameWidth;
    (void)psm;
    (void)frameMask;
}

/* A sprite over the screen that writes only the alpha (the original's write mask 0xFFFFFF), as
 * 0x80, which also sets the mask; the depth test always passes and no depth is written. */
static void pxy_frame_alpha_emit_fill_alpha80(u32 frameBase, int frameWidth, int psm, u32 depthBase, u32 frameMask,
                                              int x0, int y0, int x1, int y1) {
    (void)frameBase;
    (void)frameWidth;
    (void)psm;
    (void)depthBase;
    (void)frameMask;
    pxy_frame_alpha_state_begin(&pxyFrameAlphaState);
    pxyFrameAlphaState.color_mask = ZR_WRITE_A;
    pxyFrameAlphaState.mask_write = ZR_MASK_SET;
    pxy_frame_alpha_sprite(&pxyFrameAlphaState, x0, y0, x1, y1, 0x80000000u);
}

/* A sprite over the screen that multiplies every pixel's colour by its own alpha (0x80 is 1).
 * The original blended Cd * Ad with a grey sprite; the same result is the blend
 * (Cd - Cs) * Ad + Cs of a black sprite. Its alpha 0x80 is written, which sets the mask; the depth
 * test always passes and no depth is written. */
static void pxy_frame_alpha_emit_modulate(u32 depthBase, int x0, int y0, int x1, int y1) {
    (void)depthBase;
    pxy_frame_alpha_state_begin(&pxyFrameAlphaState);
    pxyFrameAlphaState.blend = ZR_BLEND_DEST_ALPHA;
    pxyFrameAlphaState.mask_write = ZR_MASK_SET;
    pxy_frame_alpha_sprite(&pxyFrameAlphaState, x0, y0, x1, y1, 0x80000000u);
}

/* The state of the depth clear: no colour or alpha written (the original's write mask 0xFFFFFFFF),
 * only the pixels whose mask is set pass, the depth test always passes and depth is written. */
static void pxy_frame_alpha_emit_depth_clear_state(u32 frameBase, int frameWidth, int psm, u32 depthBase) {
    (void)frameBase;
    (void)frameWidth;
    (void)psm;
    (void)depthBase;
    pxy_frame_alpha_state_begin(&pxyFrameAlphaState);
    x2_draw_test(&pxyFrameAlphaState, 0, 0, 0, 0, 1, 1, 1, 1);
    x2_draw_depth_write(&pxyFrameAlphaState, 1);
    pxyFrameAlphaState.color_mask = 0;
}

/* The sprite over the screen at depth 0 with that state: the depth becomes the farthest where the
 * mask is set. */
static void pxy_frame_alpha_emit_depth_clear_sprite(int x0, int y0, int x1, int y1) {
    pxy_frame_alpha_sprite(&pxyFrameAlphaState, x0, y0, x1, y1, 0);
}

void x2_pxyClearFrameAlphaMsb(u32 frameMask, u32 frameBase) {
    x2_nmlPacketGsInit();
    pxy_frame_alpha_emit_msb_state(frameBase, (s16)(cameraScreenWidth / 64), sRenderPsm, sRenderDepthBase);
    x2_nmlPacketAddGsFlush();

    x2_nmlPacketGsInit();
    pxy_frame_alpha_emit_clear_sprite(0x800 - SCREEN_HALF_WIDTH, 0x800 - SCREEN_HALF_HEIGHT, 0x800 + SCREEN_HALF_WIDTH,
                                      0x800 + SCREEN_HALF_HEIGHT);
    x2_nmlPacketAddGsFlush();

    x2_nmlPacketGsInit();
    pxy_frame_alpha_emit_restore(frameBase, (s16)(cameraScreenWidth / 64), sRenderPsm, frameMask);
    x2_nmlPacketAddGsFlush();
}

void x2_pxyFillFrameAlpha80(u32 frameMask, u32 frameBase) {
    x2_nmlPacketGsInit();
    pxy_frame_alpha_emit_fill_alpha80(frameBase, (s16)(cameraScreenWidth / 64), sRenderPsm, sRenderDepthBase,
                                      frameMask, 0x800 - SCREEN_HALF_WIDTH, 0x800 - SCREEN_HALF_HEIGHT,
                                      0x800 + SCREEN_HALF_WIDTH, 0x800 + SCREEN_HALF_HEIGHT);
    x2_nmlPacketAddGsFlushWide();
}

void x2_pxyModulateFrameByAlpha(int unusedFrameBase, float unusedScale) {
    x2_nmlPacketGsInit();
    pxy_frame_alpha_emit_modulate(sRenderDepthBase, 0x800 - SCREEN_HALF_WIDTH, 0x800 - SCREEN_HALF_HEIGHT,
                                  0x800 + SCREEN_HALF_WIDTH, 0x800 + SCREEN_HALF_HEIGHT);
    x2_nmlPacketAddGsFlushWide();
}

void x2_pxyClearDepthByFrameAlpha(u32 frameMask, u32 frameBase) {
    x2_nmlPacketGsInit();
    pxy_frame_alpha_emit_depth_clear_state(frameBase, (s16)(cameraScreenWidth / 64), sRenderPsm, sRenderDepthBase);
    x2_nmlPacketAddGsFlush();

    x2_nmlPacketGsInit();
    pxy_frame_alpha_emit_depth_clear_sprite(0x800 - SCREEN_HALF_WIDTH, 0x800 - SCREEN_HALF_HEIGHT,
                                            0x800 + SCREEN_HALF_WIDTH, 0x800 + SCREEN_HALF_HEIGHT);
    x2_nmlPacketAddGsFlush();

    x2_nmlPacketGsInit();
    pxy_frame_alpha_emit_restore(frameBase, (s16)(cameraScreenWidth / 64), sRenderPsm, frameMask);
    x2_nmlPacketAddGsFlush();
}
