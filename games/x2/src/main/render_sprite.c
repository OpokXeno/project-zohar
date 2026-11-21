#include "common.h"
#include "main/yg2path.h"
#include "shared.h"
#include "main/gr_screen.h"
#include "main/xgl_font.h"
#include "main/render_sprite.h"

#include "x2_draw.h"
#include "x2_frame.h"

/*
 * The functions below draw 2D primitives. Positions given to the emit functions are pixels in the drawing space of
 * the original, the screen position plus renderOriginX and renderOriginY. The original turned a pixel position (x, y)
 * into the vertex ((x << 4) - 8, (y << 4) - 9) in sixteenths of a pixel (in renderFadeBand the x offsets of the
 * columns are given with each vertex); RENDER_X and RENDER_Y do the same without the drawing origin.
 */

/* RGBA of the fade columns of renderFadeBand: black with alpha 0. */
#define RENDER_FADE_COLOUR 0x00000000
#define RENDER_X(x) X2_DRAW_X(((x) << 4) - 8)
#define RENDER_Y(y) X2_DRAW_Y(((y) << 4) - 9)
#define RENDER_FAR_DEPTH 0xFFFFFF
#define RENDER_FADE_PASSES 5
#define RENDER_FADE_COLUMNS 5
/* The sprites read through a palette: 8-bit pictures 1024 texels across, their palette clutOffset blocks after the
 * base of the texture area (the original named it 0x3800 + clutOffset, which is that base). The plain sprite: a 32-bit
 * picture 512 texels across at the base of the texture area. */
#define RENDER_CLUT_FORMAT 0x13
#define RENDER_CLUT_BUFFER_WIDTH 16
#define RENDER_PLAIN_FORMAT 0x00
#define RENDER_PLAIN_BUFFER_WIDTH 8
#define RENDER_GREY 0x80808080u

extern unsigned int x2_draw_texture_base_blocks(void);

/*
 * A band added to the picture (Cs * As + Cd), no texture, depth test always passing and depth not written: one
 * triangle strip of five columns of two vertices each, at the far depth, drawn five times over. Column x positions in
 * sixteenths: mid * 16 - 0x198 in fadeColour, mid * 16 - 0x38, mid * 16 - 8 and mid * 16 + 0x28 in fillColour,
 * x1 * 16 - 8 in fadeColour; each column runs from y0 to y1 (y * 16 - 9).
 */
static void renderFadeBandEmit(int mid, int y0, int x1, int y1, u32 fadeColour, u32 fillColour) {
    static const int columnOffset[RENDER_FADE_COLUMNS - 1] = {-0x198, -0x38, -8, 0x28};
    X2DrawVertex strip[RENDER_FADE_COLUMNS * 2];
    ZrState state;
    int column, pass;

    x2_draw_state(&state);
    x2_draw_depth_write(&state, 0);
    x2_draw_test(&state, 0, 0, 0, 0, 0, 0, 1, 1);
    x2_draw_blend(&state, 0, 2, 0, 1, 0);
    memset(strip, 0, sizeof(strip));
    for (column = 0; column < RENDER_FADE_COLUMNS; column++) {
        int x = column < RENDER_FADE_COLUMNS - 1 ? mid * 16 + columnOffset[column] : x1 * 16 - 8;
        u32 colour = column == 0 || column == RENDER_FADE_COLUMNS - 1 ? fadeColour : fillColour;

        strip[column * 2].x = strip[column * 2 + 1].x = X2_DRAW_X(x);
        strip[column * 2].y = RENDER_Y(y0);
        strip[column * 2 + 1].y = RENDER_Y(y1);
        strip[column * 2].z = strip[column * 2 + 1].z = RENDER_FAR_DEPTH;
        strip[column * 2].rgba = strip[column * 2 + 1].rgba = colour;
    }
    for (pass = 0; pass < RENDER_FADE_PASSES; pass++) {
        x2_draw_primitives(&state, X2_DRAW_TRIANGLE_STRIP, strip, RENDER_FADE_COLUMNS * 2, 0, 0);
    }
}

/* One textured sprite: texels (0, 0) to (width, height) over (left, top) to (right, bottom), in rgba. */
static void renderSpriteDraw(const ZrState *state, int left, int top, int right, int bottom, int width, int height,
                             u32 rgba, int textureWidth, int textureHeight) {
    X2DrawVertex corners[2];

    memset(corners, 0, sizeof(corners));
    corners[0].x = RENDER_X(left);
    corners[0].y = RENDER_Y(top);
    corners[1].x = RENDER_X(right);
    corners[1].y = RENDER_Y(bottom);
    corners[1].u = width << 4;
    corners[1].v = height << 4;
    corners[0].rgba = corners[1].rgba = rgba;
    x2_draw_primitives(state, X2_DRAW_SPRITES, corners, 2, textureWidth, textureHeight);
}

void x2_renderBlendBackByDestAlpha(int x0, int y0, int x1, int y1) {
    ZrFrame *frame = x2_frame_current();
    float pictureWidth = (float)x2_frame_picture_width();
    int shift = x2_frame_anchor_shift(x2_frame_anchor());
    ZrFxRect rect;
    ZrState back;

    if (frame == 0 || pictureWidth <= 0.0f) {
        return;
    }
    x2_draw_state(&back);
    x2_draw_depth_write(&back, 0);
    x2_draw_test(&back, 0, 0, 0, 0, 0, 0, 1, 1);
    back.blend = ZR_BLEND_DEST_ALPHA;
    rect.x0 = x0;
    rect.y0 = y0;
    rect.x1 = x1;
    rect.y1 = y1;
    rect.u0 = ((float)x0 / 16.0f + (float)shift) / pictureWidth;
    rect.u1 = ((float)x1 / 16.0f + (float)shift) / pictureWidth;
    rect.v0 = (float)y0 / 16.0f / ZR_GAME_HEIGHT;
    rect.v1 = (float)y1 / 16.0f / ZR_GAME_HEIGHT;
    rect.rgba = RENDER_GREY;
    rect.z = 0;
    zr_fx_draw_capture_rects(frame, X2_FRAME_CAPTURE_WORK, &back, &rect, 1);
}

/* Whether renderSpriteClutAlphaEmit copied the picture for the renderSpriteClutEmit that follows it. */
static struct {
    int taken;
} renderBackground;

/* The state the three sprites share: depth test always passing, depth written, texels repeated. */
static void renderSpriteState(ZrState *state) {
    x2_draw_state(state);
    x2_draw_depth_write(state, 1);
    x2_draw_test(state, 0, 0, 0, 0, 0, 0, 1, 1);
}

/* Draws a five-pass triangle strip of fillColour from the middle of x0 and x1 to x1, between y0 and y1, with
 * transparent outer columns at both ends. */
void x2_renderFadeBand(int x0, int y0, int x1, int y1, u32 fillColour) {
    x2_xglFontFlush();
    x0 = x0 + x1;
    x0 += (unsigned int)x0 >> 31;
    x0 >>= 1;
    renderFadeBandEmit(x2_renderOriginX + x0, x2_renderOriginY + y0, x2_renderOriginX + x1, x2_renderOriginY + y1,
                       RENDER_FADE_COLOUR, fillColour);
}

/*
 * The 32-bit picture at the base of the texture area, texels (0, 0) to (width, height), over (left, top) to (right,
 * bottom): modulated by grey 0x80 with its own alpha, mixed with the picture by the fixed amount alpha
 * ((Cs - Cd) * FIX + Cd), bilinear filtering off, the mask bit set on the pixels drawn.
 */
static void renderSpriteEmit(int left, int top, int right, int bottom, int width, int height, int alpha) {
    unsigned int base = x2_draw_texture_base_blocks();
    ZrState state;
    int textureWidth, textureHeight;

    renderSpriteState(&state);
    x2_draw_blend(&state, 0, 1, 2, 1, alpha);
    state.mask_write = ZR_MASK_SET;
    if (!x2_draw_texture(&state, base, RENDER_PLAIN_BUFFER_WIDTH, RENDER_PLAIN_FORMAT, base, 1, 0, &textureWidth,
                         &textureHeight)) {
        return;
    }
    renderSpriteDraw(&state, left, top, right, bottom, width, height, RENDER_GREY, textureWidth, textureHeight);
}

/* Draws a width x height sprite textured from the second page (vram.texture_base) at (x, y) into the display page,
 * blended with the fixed alpha. */
void x2_renderSprite(int x, int y, int width, int height, int alpha) {
    renderSpriteEmit(x2_renderOriginX + x, x2_renderOriginY + y, x2_renderOriginX + x + width,
                     x2_renderOriginY + y + height, width, height, alpha);
}

/*
 * The 8-bit picture at the base of the texture area through the palette clutOffset blocks after it, texels (0, 0) to
 * (width, height) over (left, top) to (right, bottom), nearest sampling, its colour alone (alpha 0x80), mixed with the
 * picture by the alpha that renderSpriteClutAlpha wrote there: (Cs - Cd) * Ad + Cd.
 *
 * The render services have no blend by the destination's alpha in that order, so the same result is drawn in two
 * steps: the picture is drawn over the rectangle without blending and without touching the alpha that the alpha sprite
 * left, then the copy of the picture taken before (renderSpriteClutAlphaEmit) is drawn back over the same rectangle
 * with (Cd - Cs) * Ad + Cs, which is the picture where the alpha is 0x80 and the background where it is 0.
 */
static void renderSpriteClutEmit(int left, int top, int right, int bottom, int width, int height, int clutOffset) {
    unsigned int base = x2_draw_texture_base_blocks();
    ZrFrame *frame = x2_frame_current();
    ZrState state;
    int textureWidth, textureHeight;

    if (frame == 0) {
        return;
    }
    renderSpriteState(&state);
    x2_draw_blend(&state, 0, 0, 0, 0, 0);
    x2_draw_filter(&state, 0);
    state.color_mask = ZR_WRITE_RGB;
    if (!x2_draw_texture(&state, base, RENDER_CLUT_BUFFER_WIDTH, RENDER_CLUT_FORMAT, base + (unsigned int)clutOffset,
                         0, 0, &textureWidth, &textureHeight)) {
        return;
    }
    renderSpriteDraw(&state, left, top, right, bottom, width, height, RENDER_GREY, textureWidth, textureHeight);
    if (renderBackground.taken) {
        x2_renderBlendBackByDestAlpha(RENDER_X(left), RENDER_Y(top), RENDER_X(right), RENDER_Y(bottom));
        renderBackground.taken = 0;
    }
}

/* Draws a width x height sprite textured from the second page (vram.texture_base) at (x, y) into the display page, read
 * through the CLUT at clutOffset. */
void x2_renderSpriteClut(int x, int y, int width, int height, int clutOffset) {
    renderSpriteClutEmit(x2_renderOriginX + x, x2_renderOriginY + y, x2_renderOriginX + x + width,
                         x2_renderOriginY + y + height, width, height, clutOffset);
}

/*
 * The alpha of the next renderSpriteClut: the 8-bit picture at the base of the texture area through the palette
 * clutOffset blocks after it, texels (0, 0) to (width, height) over (left, top) to (right, bottom), nearest sampling,
 * its alpha times alpha / 0x80 written into the picture's alpha only (colour untouched), depth written. Then the
 * picture is copied (X2_FRAME_CAPTURE_WORK) for the second step of renderSpriteClutEmit.
 */
static void renderSpriteClutAlphaEmit(int left, int top, int right, int bottom, int width, int height, int clutOffset,
                                      int alpha) {
    unsigned int base = x2_draw_texture_base_blocks();
    ZrFrame *frame = x2_frame_current();
    ZrState state;
    int textureWidth, textureHeight;

    renderBackground.taken = 0;
    if (frame == 0) {
        return;
    }
    renderSpriteState(&state);
    x2_draw_blend(&state, 0, 0, 0, 0, 0);
    x2_draw_filter(&state, 0);
    state.color_mask = ZR_WRITE_A;
    if (!x2_draw_texture(&state, base, RENDER_CLUT_BUFFER_WIDTH, RENDER_CLUT_FORMAT, base + (unsigned int)clutOffset,
                         1, 0, &textureWidth, &textureHeight)) {
        return;
    }
    renderSpriteDraw(&state, left, top, right, bottom, width, height, 0x00808080u | ((u32)(alpha & 0xFF) << 24),
                     textureWidth, textureHeight);
    zr_target_capture(frame, X2_FRAME_CAPTURE_WORK);
    renderBackground.taken = 1;
}

/* Draws a width x height sprite textured from the second page (vram.texture_base) at (x, y) into the display page, read
 * through the CLUT at clutOffset, with the alpha in the vertex colour. */
void x2_renderSpriteClutAlpha(int x, int y, int width, int height, int clutOffset, int alpha) {
    renderSpriteClutAlphaEmit(x2_renderOriginX + x, x2_renderOriginY + y, x2_renderOriginX + x + width,
                              x2_renderOriginY + y + height, width, height, clutOffset, alpha);
}
