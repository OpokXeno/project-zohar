#include "common.h"
#include <stdlib.h>
#include "shared.h"
#include "gs.h"
#include "quadword.h"
#include "main/gifState.h"
#include "main/game_camera.h"
#include "main/nml_model_set.h"
#include "main/TiWater.h"
#include "main/assert_fail.h"
#include "main/msg_state.h"
#include "main/xgl_cur_matrix.h"
#include "main/xgl_cur_mul.h"
#include "main/xgl_2.h"
#include "main/xgl_thread.h"
#include "main/xgl_render.h"
#include "main/xgl_camera.h"
#include "main/xgl_vector_ops.h"
#include "main/xgl_studio.h"
#include "main/game_data.h"
#include "main/gr_screen.h"
#include "main/gs_queue.h"
#include "x2_draw.h"
#include "x2_frame.h"
#include "x2_freecam.h"
#include "zohar/zdbg_freecam.h"
#include "zohar/zstep.h"


void x2_gifStateSetupContext(XglPacket *packet, signed char alphaFix);
extern int x2_gifStateOriginX;
extern int x2_gifStateOriginY;

/* The 512x448 frame buffer in pixels. */
#define GIF_STATE_WIDTH 512
#define GIF_STATE_HEIGHT 448
#define NML_WINDOW_COUNT 4

/* One quadword of gifStatePacket: a data/address pair (A+D) or four raw words (the tag). */
typedef union GifStateQword {
    u64 pair[2]; /* A+D: the data, then the register address */
    u32 word[4];
} GifStateQword;

/*
 * The vertex list the effects build before they hand it to the draw: as many words as the original's 16 KB staging
 * area holds after its leading tag quadword. Two vertex layouts are used, both in the drawing units of the original:
 * - GIF_COLOR_VERTEX_WORDS (12 words): r, g, b, a (0x80 is full intensity); u, v in 1/16 texel and two unused words;
 *   x, y in 1/16 pixel measured from the drawing origin (gifStateOriginX, gifStateOriginY) less 8 and 9 (the pixel
 *   centre bias), z, and one unused word.
 * - GIF_UV_VERTEX_WORDS (8 words): the u, v and x, y, z words of the same layout, without the colour.
 */
#define GIF_STATE_VERTEX_WORDS ((0x4000 - 0x10) / sizeof(u32))
#define GIF_COLOR_VERTEX_WORDS 12
#define GIF_UV_VERTEX_WORDS 8
static u32 gifStateVertexWords[GIF_STATE_VERTEX_WORDS];

/*
 * Drawing of the effects. The original sent each step below to the graphics chip; here each draws at once into the
 * frame being built. The pages are those of x2_sRender (the page the frame is drawn into, the other picture buffer,
 * the work page and the scratch page at the start of texture memory, each 512 pixels wide); gs_queue.c's x2_gsPage
 * functions stand for them with captures of the picture, and a page read as a texture is sampled as a 512 x 448
 * picture. Positions in the vertex lists are the original's (sixteenths of a pixel with the drawing origin added and
 * the pixel centre bias taken away); the corners the sprites are given are plain pixels of the page. Every draw
 * covers the whole of a wider picture (ZR_ANCHOR_FILL), as the captures do, except the glow blur's and the break
 * effect's, which keep their shapes across a wider picture (gif_wide, gifDrawCentred). At a higher internal
 * resolution the draws scale as areas of the picture (ZrState.area_scaled, x2_gsPageState).
 */

/* Vertices of one list at most: as many as the staging area holds in the smaller layout. */
#define GIF_DRAW_VERTEX_MAX ((int)(GIF_STATE_VERTEX_WORDS / GIF_UV_VERTEX_WORDS))
static Zr2dVertex gifDrawVertices[GIF_DRAW_VERTEX_MAX];

/* The state of the draws that follow, as the last state step set it. */
static struct {
    int target;       /* X2_GS_PAGE_ */
    int texture;      /* X2_GS_PAGE_, -1 for none */
    int textureAlpha; /* the texel alpha takes part */
    int linear;
    int blend;        /* ZR_BLEND_ */
    int fixedAlpha;
    int alphaTest;    /* ZR_ATEST_ */
    int alphaRef;
    int depthTest;    /* ZR_DEPTH_ */
    int depthWrite;
    int colorMask;    /* ZR_WRITE_ */
    int maskWrite;    /* ZR_MASK_ */
} gifDraw;

/* PORT: the lists drawn while this is set lie in the middle of a wider picture as they are (ZR_ANCHOR_CENTRE) and take
 * their texels from the same place of the page, which is as wide as the picture: the break effect's shards, so that
 * they keep their shape. */
static int gifDrawCentred;

/* Whether the glow blur has a picture to spread in this frame (gif_blur_emit_add_page). */
static int gifBlurActive;

static int gif_page(unsigned int base) {
    return x2_gsPageOfBase(base);
}

/* The state of gifDraw with its target made current. Returns 0 when it cannot be drawn. */
static int gif_draw_state(ZrState *state) {
    int slot = -1;

    if (!x2_gsPageTarget(gifDraw.target)) {
        return 0;
    }
    if (gifDraw.texture >= 0) {
        slot = x2_gsPageTexture(gifDraw.texture);
        if (slot < 0) {
            return 0;
        }
    }
    x2_gsPageState(state, slot, gifDraw.textureAlpha, gifDraw.linear);
    if (gifDrawCentred) {
        state->anchor = ZR_ANCHOR_CENTRE;
    }
    state->blend = (uint8_t)gifDraw.blend;
    state->fixed_alpha = (uint8_t)gifDraw.fixedAlpha;
    state->alpha_test = (uint8_t)gifDraw.alphaTest;
    state->alpha_ref = (uint8_t)gifDraw.alphaRef;
    state->alpha_fail = ZR_AFAIL_KEEP;
    state->depth_test = (uint8_t)gifDraw.depthTest;
    state->depth_write = (uint8_t)gifDraw.depthWrite;
    state->color_mask = (uint8_t)gifDraw.colorMask;
    state->mask_write = (uint8_t)gifDraw.maskWrite;
    return 1;
}

/* The values of a step: target and texture page, no tests, no blend, nothing masked. */
static void gif_draw_values(int target, int texture, int textureAlpha, int linear) {
    gifDraw.target = target;
    gifDraw.texture = texture;
    gifDraw.textureAlpha = textureAlpha;
    gifDraw.linear = linear;
    gifDraw.blend = ZR_BLEND_NONE;
    gifDraw.fixedAlpha = 0x80;
    gifDraw.alphaTest = ZR_ATEST_ALWAYS;
    gifDraw.alphaRef = 0;
    gifDraw.depthTest = ZR_DEPTH_ALWAYS;
    gifDraw.depthWrite = 0;
    gifDraw.colorMask = ZR_WRITE_ALL;
    gifDraw.maskWrite = ZR_MASK_KEEP;
}

/* The blend of the effects by their alpha type: 1 adds (Cs - 0) * A + Cd, 2 subtracts (0 - Cs) * A + Cd, any other
 * value blends (Cs - Cd) * A + Cd; A is the source alpha or the fixed alpha. */
static int gif_blend_of_type(int alphaType, int sourceAlpha) {
    switch (alphaType) {
    case 1: return sourceAlpha ? ZR_BLEND_ADD : ZR_BLEND_FIXED_ADD;
    case 2: return sourceAlpha ? ZR_BLEND_SUBTRACT : ZR_BLEND_FIXED_SUBTRACT;
    default: return sourceAlpha ? ZR_BLEND_NORMAL : ZR_BLEND_FIXED;
    }
}

/* One sprite in the state of gifDraw: corners in pixels of the page, texels in pixels of the texture page. The corners
 * are placed as the original placed them, half a pixel up and to the left (less 8 and 9 sixteenths): the pixels sample
 * the texture at the middle of their texels, so a copy at the same size takes each texel as it is and a reduced or
 * enlarged copy stays centred on its source. */
static void gif_draw_sprite(int x0, int y0, int x1, int y1, int u0, int v0, int u1, int v1, u32 z, u32 rgba) {
    ZrFrame *frame = x2_frame_current();
    Zr2dVertex corners[2];
    ZrState state;

    if (frame == 0 || !gif_draw_state(&state)) {
        return;
    }
    zr_2d_set_state(frame, &state);
    x2_gsPageVertex(&corners[0], (x0 << 4) - 8, (y0 << 4) - 9, z, rgba, u0 << 4, v0 << 4);
    x2_gsPageVertex(&corners[1], (x1 << 4) - 8, (y1 << 4) - 9, z, rgba, u1 << 4, v1 << 4);
    zr_2d_sprite(frame, corners);
}

/* The glow blur's pages across a wider picture: the original's 512 units of width are the picture's whole width, the
 * reduced levels keep its proportions and the shifted copies keep their distances in units, the same in both
 * directions, so that a glow is as round and as wide as on the original picture. A width in units of the original
 * page in sixteenths of the picture's own units; the same value on the original picture. */
static int gif_wide(ZrFrame *frame, int units) {
    int64_t width = zr_frame_picture_width(frame);

    return (int)((units * 16 * width + GIF_STATE_WIDTH / 2) / GIF_STATE_WIDTH);
}

/* One sprite of the glow blur in the state of gifDraw: corners and texels in sixteenths of the picture's own units
 * (ZR_ANCHOR_PICTURE), the corners placed as the original placed them, half a pixel up and to the left. The texture
 * page is as wide as the picture. */
static void gif_draw_wide_sprite(int x0, int y0, int x1, int y1, int u0, int v0, int u1, int v1, u32 z, u32 rgba) {
    ZrFrame *frame = x2_frame_current();
    Zr2dVertex corners[2];
    ZrState state;
    float width;

    if (frame == 0 || !gif_draw_state(&state)) {
        return;
    }
    state.anchor = ZR_ANCHOR_PICTURE;
    zr_2d_set_state(frame, &state);
    width = (float)zr_frame_picture_width(frame);
    x2_gsPageVertex(&corners[0], x0 - 8, y0 - 9, z, rgba, 0, v0);
    x2_gsPageVertex(&corners[1], x1 - 8, y1 - 9, z, rgba, 0, v1);
    corners[0].s = (float)u0 / (16.0f * width);
    corners[1].s = (float)u1 / (16.0f * width);
    zr_2d_sprite(frame, corners);
}

/* The vertices of a list in one of the two layouts as vertices of the render services. */
static int gif_draw_convert(const u32 *vertices, int count, int colored) {
    ZrFrame *frame = x2_frame_current();
    int i;

    if (count > GIF_DRAW_VERTEX_MAX) {
        count = GIF_DRAW_VERTEX_MAX;
    }
    for (i = 0; i < count; i++) {
        if (colored) {
            const u32 *word = vertices + i * GIF_COLOR_VERTEX_WORDS;
            u32 rgba = (word[0] & 0xFF) | ((word[1] & 0xFF) << 8) | ((word[2] & 0xFF) << 16) | ((word[3] & 0xFF) << 24);

            x2_gsPageVertex(&gifDrawVertices[i], X2_DRAW_X(word[8]), X2_DRAW_Y(word[9]), word[10], rgba, (int)word[4],
                            (int)word[5]);
            if (gifDrawCentred && frame != 0) {
                gifDrawVertices[i].s = (float)((int)word[4] + zr_frame_picture_extend(frame) * 16) /
                                       (16.0f * (float)zr_frame_picture_width(frame));
            }
        } else {
            const u32 *word = vertices + i * GIF_UV_VERTEX_WORDS;

            /* The colour last set: 0x80808080 of the setup copy. */
            x2_gsPageVertex(&gifDrawVertices[i], X2_DRAW_X(word[4]), X2_DRAW_Y(word[5]), word[6], 0x80808080u,
                            (int)word[0], (int)word[1]);
        }
    }
    return count;
}

/* Draws a list as a strip (kind 0), a fan (1) or separate triangles (2) in the state of gifDraw. */
static void gif_draw_list(const u32 *vertices, int count, int colored, int kind) {
    ZrFrame *frame = x2_frame_current();
    ZrState state;

    if (frame == 0 || count < 3 || !gif_draw_state(&state)) {
        return;
    }
    count = gif_draw_convert(vertices, count, colored);
    zr_2d_set_state(frame, &state);
    switch (kind) {
    case 0: zr_2d_strip(frame, gifDrawVertices, count); break;
    case 1: zr_2d_fan(frame, gifDrawVertices, count); break;
    default: zr_2d_triangles(frame, gifDrawVertices, count - count % 3); break;
    }
}

/* Copies the source page whole into the work page (the original's opaque sprite of the whole page). */
static void gif_state_emit_setup_copy(unsigned int sourcePage, unsigned int workPage) {
    x2_gsPageCopy(gif_page(sourcePage), gif_page(workPage));
}

/* The state of the effect that follows: drawn into the frame's page with the work page as its texture (colour only,
 * the vertex alpha), bilinear sampling, the depth test "greater or equal" without depth write, the mask set on the
 * pixels drawn (the original's forced top alpha bit), and the blend of alphaType with the source alpha when
 * sourceAlpha is set (the ring effect) and the fixed alpha fixedAlpha otherwise. */
static void gif_state_emit_effect_context(unsigned int displayPage, unsigned int workPage, int alphaType,
                                          int sourceAlpha, u8 fixedAlpha) {
    gif_draw_values(gif_page(displayPage), gif_page(workPage), 0, 1);
    gifDraw.blend = gif_blend_of_type(alphaType, sourceAlpha);
    gifDraw.fixedAlpha = fixedAlpha;
    gifDraw.depthTest = ZR_DEPTH_GEQUAL;
    gifDraw.maskWrite = ZR_MASK_SET;
}

/* A textured, Gouraud shaded triangle strip of count vertices with their own colours, in the effect's state. */
static void gif_state_emit_color_uv_strip(const u32 *vertices, int count) {
    gif_draw_list(vertices, count, 1, 0);
}

/* A textured triangle fan of count vertices in the colour 0x80808080, in the effect's state. */
static void gif_state_emit_uv_fan(const u32 *vertices, int count) {
    gif_draw_list(vertices, count, 0, 1);
}

/* A textured triangle strip of count vertices in the colour 0x80808080, in the effect's state. */
static void gif_state_emit_uv_strip(const u32 *vertices, int count) {
    gif_draw_list(vertices, count, 0, 0);
}

/* The corner of width x height pixels of the work page copied into the scratch page, colour only, without blending
 * or tests, in the colour 0x7F7F7F7F. */
static void gif_state_emit_copy_work_to_texture(unsigned int texturePage, unsigned int workPage, int width,
                                                int height) {
    gif_draw_values(gif_page(texturePage), gif_page(workPage), 1, 1);
    gifDraw.colorMask = ZR_WRITE_RGB;
    gif_draw_sprite(0, 0, width, height, 0, 0, width, height, 0, 0x7F7F7F7Fu);
}

/* The count copies of a level of the reduced picture (width x height texels of the scratch page) added into the work
 * page in one pass of the render services (zr_fx_add_copies): each a copy over 256 x 224 pixels moved by its offset
 * in pixels, (Cs - 0) * alpha + Cd with the fixed alpha, colour only, bilinear, without tests, in whole levels as the
 * original's sprites added them. Nothing while the blur has no picture to spread. */
static void gif_blur_emit_copies(unsigned int width, unsigned int height, const int (*offsets)[2], int count,
                                 int alpha) {
    ZrFrame *frame = x2_frame_current();
    Zr2dVertex corners[2];
    int16_t moves[ZR_FX_COPIES_MAX][2];
    ZrState state;
    int i;

    if (!gifBlurActive || frame == 0 || count > ZR_FX_COPIES_MAX) {
        return;
    }
    gif_draw_values(gif_page(x2_sRender.vram.work_buffer_base), gif_page(x2_sRender.vram.texture_base), 1, 1);
    gifDraw.blend = ZR_BLEND_FIXED_ADD;
    gifDraw.fixedAlpha = alpha;
    gifDraw.colorMask = ZR_WRITE_RGB;
    if (!gif_draw_state(&state)) {
        return;
    }
    state.anchor = ZR_ANCHOR_PICTURE;
    x2_gsPageVertex(&corners[0], -8, -9, 0, 0x7F7F7F7Fu, 0, 0);
    x2_gsPageVertex(&corners[1], gif_wide(frame, 256) - 8, (224 << 4) - 9, 0, 0x7F7F7F7Fu, 0, (int)height << 4);
    corners[0].s = 0.0f;
    corners[1].s = (float)gif_wide(frame, (int)width) / (16.0f * (float)zr_frame_picture_width(frame));
    for (i = 0; i < count; i++) {
        moves[i][0] = (int16_t)offsets[i][0];
        moves[i][1] = (int16_t)offsets[i][1];
    }
    zr_fx_add_copies(frame, &state, corners, moves, count);
}

/*
 * The first step of the glow blur: the source page (the work page, into which the model library drew the glowing
 * parts after clearing it) added over the frame's page, (Cs - 0) * alpha + Cd, colour only, bilinear, without tests.
 * The blur spreads what the work page holds: the glowing parts, or the water's reflection picture when the model
 * library drew that into it in this frame and no glow pass followed. A work page that nothing drew into in this frame
 * holds an older picture, and the blur draws nothing.
 */
static void gif_blur_emit_add_page(unsigned int framePage, unsigned int sourcePage, int alpha) {
    ZrFrame *frame = x2_frame_current();

    gifBlurActive = x2_gsPageDrawnThisFrame(gif_page(sourcePage)) && frame != 0;
    if (!gifBlurActive) {
        return;
    }
    gif_draw_values(gif_page(framePage), gif_page(sourcePage), 1, 1);
    gifDraw.blend = ZR_BLEND_FIXED_ADD;
    gifDraw.fixedAlpha = alpha;
    gifDraw.colorMask = ZR_WRITE_RGB;
    gif_draw_wide_sprite(0, 0, gif_wide(frame, GIF_STATE_WIDTH), GIF_STATE_HEIGHT << 4, 0, 0,
                         gif_wide(frame, GIF_STATE_WIDTH), GIF_STATE_HEIGHT << 4, 0, 0x7F7F7F7Fu);
}

/* The work page reduced into width x height pixels of the scratch page, colour only, without blending. */
static void gif_blur_emit_shrink_work(unsigned int texturePage, unsigned int workPage, int width, int height) {
    if (!gifBlurActive) {
        return;
    }
    gif_draw_values(gif_page(texturePage), gif_page(workPage), 1, 1);
    gifDraw.colorMask = ZR_WRITE_RGB;
    gif_draw_wide_sprite(0, 0, gif_wide(x2_frame_current(), width), height << 4, 0, 0,
                         gif_wide(x2_frame_current(), GIF_STATE_WIDTH), GIF_STATE_HEIGHT << 4, 0, 0x7F7F7F7Fu);
}

/* The corner of width x height pixels of the work page cleared to black, colour only. */
static void gif_blur_emit_clear_work(unsigned int workPage, unsigned int texturePage, int alpha, int width,
                                     int height) {
    (void)texturePage;
    (void)alpha;
    if (!gifBlurActive) {
        return;
    }
    gif_draw_values(gif_page(workPage), -1, 0, 1);
    gifDraw.colorMask = ZR_WRITE_RGB;
    gif_draw_wide_sprite(0, 0, gif_wide(x2_frame_current(), 256) + ((width - 256) << 4), height << 4, 0, 0, 0, 0, 0, 0);
}

/* The corner of width x height pixels of the scratch page cleared to black, colour only. */
static void gif_blur_emit_clear_texture(unsigned int texturePage, int width, int height) {
    if (!gifBlurActive) {
        return;
    }
    gif_draw_values(gif_page(texturePage), -1, 0, 1);
    gifDraw.colorMask = ZR_WRITE_RGB;
    gif_draw_wide_sprite(0, 0, gif_wide(x2_frame_current(), width), height << 4, 0, 0, 0, 0, 0, 0);
}

/* The 256 x 224 corner of the work page reduced into width x height pixels of the scratch page, colour only, without
 * blending. (The blend the original set after it for the sprites that follow is set by each of them.) */
static void gif_blur_emit_shrink_level(unsigned int texturePage, unsigned int workPage, int width, int height,
                                       int nextAlpha) {
    (void)nextAlpha;
    if (!gifBlurActive) {
        return;
    }
    gif_draw_values(gif_page(texturePage), gif_page(workPage), 1, 1);
    gifDraw.colorMask = ZR_WRITE_RGB;
    gif_draw_wide_sprite(0, 0, gif_wide(x2_frame_current(), width), height << 4, 0, 0,
                         gif_wide(x2_frame_current(), 256), 224 << 4, 0, 0x7F7F7F7Fu);
}

/* The last step of the glow blur: the 256 x 224 corner of the work page enlarged over the frame's page and added,
 * (Cs - 0) * 0x7F + Cd, colour only, bilinear, without tests. */
static void gif_blur_emit_add_to_display(unsigned int displayPage, unsigned int workPage) {
    if (!gifBlurActive) {
        return;
    }
    gif_draw_values(gif_page(displayPage), gif_page(workPage), 1, 1);
    gifDraw.blend = ZR_BLEND_FIXED_ADD;
    gifDraw.fixedAlpha = 0x7F;
    gifDraw.colorMask = ZR_WRITE_RGB;
    gif_draw_wide_sprite(0, 0, gif_wide(x2_frame_current(), GIF_STATE_WIDTH), GIF_STATE_HEIGHT << 4, 0, 0,
                         gif_wide(x2_frame_current(), 256), 224 << 4, 0, 0x7F7F7F7Fu);
    x2_gsPageDone();
}

/* Sets up the frame context of the next draw: the source page selected by gifStatus.fbp is copied into the work
 * page, then the blend, clamp, texture and test state of the effect is set with the work page as its texture. */
void x2_gifStateSetupContext(XglPacket *packet, signed char alphaFix) {
    unsigned int sourcePage;

    switch (x2_gifStatus.fbp) {
    case 1:
        sourcePage = x2_sRender.draw_buffer_base;
        break;
    case 0:
    default:
        sourcePage = x2_sRender.display_buffer_base;
        break;
    }
    gif_state_emit_setup_copy(sourcePage, x2_sRender.vram.work_buffer_base);
    gif_state_emit_effect_context(x2_sRender.display_buffer_base, x2_sRender.vram.work_buffer_base,
                                  x2_gifStatus.effectAlphaType, x2_gifStatus.state == 1, (u8)alphaFix);
}

extern int x2_gifStateRingCount;

#define GIF_X(x) ((x2_gifStateOriginX + (x)) * 16 - 8)
#define GIF_Y(y) ((x2_gifStateOriginY + (y)) * 16 - 9)

/* Draws the shown page again as a ring of sprite points around the effect centre, in two passes: the
 * outer points at the sub-window radii, then the second ring at the radius of subWindow[1] plus subWindow[3]
 * with its ratio-scaled start angle. Nothing is drawn while the ratio is 0; then the ratio is lowered by its
 * step. */
void x2_gifStateDrawRing(XglPacket *packet) {
    int trailAlpha;
    int ringAlpha;
    float step;
    float angle = 0.0f;
    float cosine;
    float sine;
    u32 *cursor;
    u32 *ring;
    u32 *first;
    unsigned int i;
    int count;
    int innerCount;
    int sub3;
    int sub2;
    int sub1;
    int x;
    int y;
    int x2;
    int y2;
    int u;
    int v;

    step = zgs_console_div(6.2831855f, x2_gifStateRingCount);
    if (x2_gifStatus.ratio == 0.0f) {
        return;
    }
    if (x2_gifStatus.subWindow[0] == 0) {
        trailAlpha = x2_gifStatus.ratio * x2_gifStatus.effectAlpha;
        ringAlpha = 0;
    } else {
        ringAlpha = x2_gifStatus.ratio * x2_gifStatus.effectAlpha;
        trailAlpha = 0;
    }
    x2_gifStatus.ratio -= x2_gifStatus.ratioStep;
    sub1 = x2_gifStatus.subWindow[1];
    sub2 = x2_gifStatus.subWindow[2];
    sub3 = x2_gifStatus.subWindow[3];
    if (x2_gifStatus.ratio < 0.0f) {
        x2_gifStatus.ratio = 0.0f;
    }
    x2_gifStateSetupContext(packet, 0);

    /* The outer ring: per step one point at the radius sub1 and one at sub1 + sub2 pulled in by the blur. */
    count = 0;
    cursor = gifStateVertexWords;
    angle = 0.0f;
    for (i = 0; i < 2 * x2_gifStateRingCount; i += 2) {
        cosine = cosf(angle);
        sine = sinf(angle);
        x = cosine * sub1 + x2_gifStatus.centerX;
        y = sine * sub1 + x2_gifStatus.centerY;
        x2 = cosine * (sub1 + sub2) + x2_gifStatus.centerX;
        y2 = sine * (sub1 + sub2) + x2_gifStatus.centerY;
        angle += step;
        x = x < 0 ? 0 : x;
        y = y < 0 ? 0 : y;
        x = x >= GIF_STATE_WIDTH ? GIF_STATE_WIDTH - 1 : x;
        y = y >= GIF_STATE_HEIGHT ? GIF_STATE_HEIGHT - 1 : y;
        cursor[0] = 0x80;
        cursor[1] = 0x80;
        cursor[2] = 0x80;
        cursor[3] = ringAlpha;
        cursor[6] = 0;
        cursor[7] = 0;
        cursor[4] = x << 4;
        cursor[5] = y << 4;
        cursor[8] = GIF_X(x);
        cursor[9] = GIF_Y(y);
        cursor[10] = x2_gifStatus.depth;
        cursor[11] = 0;
        cursor += GIF_COLOR_VERTEX_WORDS;

        cursor[0] = 0x80;
        cursor[1] = 0x80;
        cursor[2] = 0x80;
        cursor[3] = trailAlpha;
        cosine *= x2_gifStatus.blur;
        u = x2 - (int)cosine;
        v = y2 - (int)(sine * x2_gifStatus.blur);
        v = v < 0 ? 0 : v;
        u = u < 0 ? 0 : u;
        v = v >= GIF_STATE_HEIGHT ? GIF_STATE_HEIGHT - 1 : v;
        u = u >= GIF_STATE_WIDTH ? GIF_STATE_WIDTH - 1 : u;
        cursor[6] = 0;
        cursor[7] = 0;
        cursor[5] = v << 4;
        cursor[4] = u << 4;
        cursor[8] = GIF_X(x2);
        cursor[9] = GIF_Y(y2);
        cursor[10] = x2_gifStatus.depth;
        cursor[11] = 0;
        cursor += GIF_COLOR_VERTEX_WORDS;
        count += 2;
    }
    count += 2;
    i = 0;
    innerCount = 0;
    /* Close the strip: the first two points again. */
    first = gifStateVertexWords;
    memcpy(cursor, first, GIF_COLOR_VERTEX_WORDS * sizeof(u32));
    cursor += GIF_COLOR_VERTEX_WORDS;
    first += GIF_COLOR_VERTEX_WORDS;
    memcpy(cursor, first, GIF_COLOR_VERTEX_WORDS * sizeof(u32));
    gif_state_emit_color_uv_strip(gifStateVertexWords, count);

    ring = gifStateVertexWords;
    /* Move each outer point onto its inner neighbour. */
    for (; i < 2 * x2_gifStateRingCount + 2; i += 2) {
        memcpy(ring, ring + GIF_COLOR_VERTEX_WORDS, GIF_COLOR_VERTEX_WORDS * sizeof(u32));
        ring += 2 * GIF_COLOR_VERTEX_WORDS;
    }

    /* The inner ring: the outer points again at the radius sub1 + sub3, from the ratio-scaled start angle. */
    angle = step * x2_gifStatus.ratio;
    ring = gifStateVertexWords;
    for (i = 0; i < 2 * x2_gifStateRingCount; i += 2) {
        int innerX;
        int innerY;

        ring += GIF_COLOR_VERTEX_WORDS;
        cosine = cosf(angle);
        sine = sinf(angle);
        cosine *= sub1 + sub3;
        cosine += x2_gifStatus.centerX;
        innerY = sine * (sub1 + sub3) + x2_gifStatus.centerY;
        innerX = cosine;
        angle += step;
        innerY = innerY < 0 ? 0 : innerY;
        innerX = innerX < 0 ? 0 : innerX;
        innerX = innerX >= GIF_STATE_WIDTH ? GIF_STATE_WIDTH - 1 : innerX;
        innerY = innerY >= GIF_STATE_HEIGHT ? GIF_STATE_HEIGHT - 1 : innerY;
        ring[3] = ringAlpha;
        ring[5] = innerY << 4;
        ring[4] = innerX << 4;
        ring[8] = GIF_X(innerX);
        ring[9] = GIF_Y(innerY);
        ring[10] = x2_gifStatus.depth;
        ring += GIF_COLOR_VERTEX_WORDS;
        innerCount += 2;
    }
    innerCount += 2;
    first = gifStateVertexWords;
    memcpy(ring, first, GIF_COLOR_VERTEX_WORDS * sizeof(u32));
    ring += GIF_COLOR_VERTEX_WORDS;
    first += GIF_COLOR_VERTEX_WORDS;
    memcpy(ring, first, GIF_COLOR_VERTEX_WORDS * sizeof(u32));
    gif_state_emit_color_uv_strip(gifStateVertexWords, innerCount);
}

/* The smallest texture scale of the blur, 0.9 of the ratio. */
extern f32 x2_gifBlurMinScale;
/* The texture scale of each edge point of the blur fan. */
static f32 gifBlurScales[512];

/* The edge points are this far apart at least. */
#define GIF_BLUR_MIN_STEP 4

/* Draws the shown page again as a triangle fan from the effect centre to points around the screen edge, every
 * subWindow[0] pixels; each edge point samples the texture at a random scale between 0.9 and 1.0 of the ratio
 * towards the centre, so the picture blurs radially. The scales are drawn anew and the ratio lowered by its
 * step only while the game is not paused. Nothing is drawn while the ratio is 0. */
void x2_gifStateDrawRadialBlur(XglPacket *packet) {
    u32 *cursor;
    u32 *first;
    int k;
    int count;
    int step;
    int pos;
    float scale = 0.0f;

    if (x2_gifStatus.ratio == scale) {
        return;
    }
    x2_gifBlurMinScale = x2_gifStatus.ratio * 0.9f;
    if (!(x2_gameWork.control & CONTROL_PAUSED)) {
        for (pos = 0; pos < 512; pos++) {
            gifBlurScales[pos] = (x2_xglSRand() % 10U) * 0.01f + x2_gifBlurMinScale;
        }
    }
    k = 0;
    count = 1;
    pos = 0;
    x2_gifStateSetupContext(packet, (int)(x2_gifStatus.effectAlpha * x2_gifStatus.ratio));
    step = x2_gifStatus.subWindow[0];
    if (step < GIF_BLUR_MIN_STEP) {
        step = GIF_BLUR_MIN_STEP;
    }
    cursor = &gifStateVertexWords[0];
    cursor[0] = x2_gifStatus.centerX << 4;
    cursor[1] = x2_gifStatus.centerY << 4;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = ((x2_gifStateOriginX + x2_gifStatus.centerX) << 4) - 8;
    cursor[5] = ((x2_gifStateOriginY + x2_gifStatus.centerY) << 4) - 9;
    cursor[6] = x2_gifStatus.depth;
    cursor[7] = 0;
    cursor = &gifStateVertexWords[GIF_UV_VERTEX_WORDS];
    do {
        scale = gifBlurScales[k++];
        cursor[0] = zgs_console_to_uint((x2_gifStatus.centerX + (pos - x2_gifStatus.centerX) * scale) * 16.0f);
        cursor[1] = zgs_console_to_uint((x2_gifStatus.centerY + (0 - x2_gifStatus.centerY) * scale) * 16.0f);
        cursor[2] = 0;
        cursor[3] = 0;
        count++;
        cursor[4] = ((x2_gifStateOriginX + pos) << 4) - 8;
        pos += step;
        cursor[5] = ((x2_gifStateOriginY + 0) << 4) - 9;
        cursor[6] = x2_gifStatus.depth;
        cursor[7] = 0;
        cursor += GIF_UV_VERTEX_WORDS;
    } while (pos < GIF_STATE_WIDTH);
    for (pos = 0; pos < GIF_STATE_HEIGHT; pos += step) {
        scale = gifBlurScales[k++];
        cursor[0] = zgs_console_to_uint(
            (x2_gifStatus.centerX + ((GIF_STATE_WIDTH - 1) - x2_gifStatus.centerX) * scale) * 16.0f);
        cursor[1] = zgs_console_to_uint((x2_gifStatus.centerY + (pos - x2_gifStatus.centerY) * scale) * 16.0f);
        cursor[2] = 0;
        cursor[3] = 0;
        count++;
        cursor[4] = ((x2_gifStateOriginX + (GIF_STATE_WIDTH - 1)) << 4) - 8;
        cursor[5] = ((x2_gifStateOriginY + pos) << 4) - 9;
        cursor[6] = x2_gifStatus.depth;
        cursor[7] = 0;
        cursor += GIF_UV_VERTEX_WORDS;
    }
    for (pos = GIF_STATE_WIDTH - 1; pos >= 0; pos -= step) {
        scale = gifBlurScales[k++];
        cursor[0] = zgs_console_to_uint((x2_gifStatus.centerX + (pos - x2_gifStatus.centerX) * scale) * 16.0f);
        cursor[1] = zgs_console_to_uint(
            (x2_gifStatus.centerY + ((GIF_STATE_HEIGHT - 1) - x2_gifStatus.centerY) * scale) * 16.0f);
        cursor[2] = 0;
        cursor[3] = 0;
        count++;
        cursor[4] = ((x2_gifStateOriginX + pos) << 4) - 8;
        cursor[5] = ((x2_gifStateOriginY + (GIF_STATE_HEIGHT - 1)) << 4) - 9;
        cursor[6] = x2_gifStatus.depth;
        cursor[7] = 0;
        cursor += GIF_UV_VERTEX_WORDS;
    }
    for (pos = GIF_STATE_HEIGHT - 1; pos >= 0; pos -= step) {
        scale = gifBlurScales[k++];
        cursor[0] = zgs_console_to_uint((x2_gifStatus.centerX + (0 - x2_gifStatus.centerX) * scale) * 16.0f);
        cursor[1] = zgs_console_to_uint((x2_gifStatus.centerY + (pos - x2_gifStatus.centerY) * scale) * 16.0f);
        cursor[2] = 0;
        cursor[3] = 0;
        count++;
        cursor[4] = ((x2_gifStateOriginX + 0) << 4) - 8;
        cursor[5] = ((x2_gifStateOriginY + pos) << 4) - 9;
        cursor[6] = x2_gifStatus.depth;
        cursor[7] = 0;
        cursor += GIF_UV_VERTEX_WORDS;
    }
    count++;
    /* The fan closes on its first edge point: vertex 1 goes once more to the end. */
    first = &gifStateVertexWords[GIF_UV_VERTEX_WORDS];
    memcpy(cursor, first, GIF_UV_VERTEX_WORDS * sizeof(u32));
    gif_state_emit_uv_fan(gifStateVertexWords, count);
    if (!(x2_gameWork.control & CONTROL_PAUSED)) {
        x2_gifStatus.ratio -= x2_gifStatus.ratioStep;
        if (x2_gifStatus.ratio < 0.0f) {
            x2_gifStatus.ratio = 0.0f;
        }
    }
}

/* Draws the shown page again as a 512x448 sprite, offset on the screen by the blur direction turned into
 * the active camera's view and scaled by the blur amount, with the effect alpha faded by the ratio; then
 * lowers the ratio by its step. Nothing is drawn once the ratio is down to 0. */
void x2_gifStateDrawCameraQuad(XglPacket *packet) {
    Vector4 scaled;
    Vector4 offset;
    Matrix matrix;
    int corners[4][2];
    XglCamera *camera = x2_xglStudioSelectGetActiveCamera(0);
    u32 *cursor;
    int x;
    int y;

    if (x2_gifStatus.ratio <= 0.0f) {
        return;
    }
    x2_tiVu0LoadIdentityMatrix();
    x2_xglCurMulRotateY(camera->travel.rotation.y);
    x2_xglCurMulRotateX(camera->travel.rotation.x);
    x2_xglCurMulRotateZ(camera->travel.rotation.z);
    x2_xglCurMatrixGet(matrix.rows);
    x2_xglMatrixInverse(&matrix, &matrix);
    x2_xglVectorScale(&scaled, &x2_gifStatus.mulColor, x2_gifStatus.blur);
    x2_xglVectorMulMat(&offset, matrix.rows, &scaled);
    x = -offset.x;
    y = offset.y;
    corners[0][0] = x;
    corners[0][1] = y;
    corners[1][0] = x;
    corners[1][1] = y;
    corners[2][0] = x;
    corners[2][1] = y;
    corners[3][0] = x;
    corners[3][1] = y;
    x2_gifStateSetupContext(packet, (int)(x2_gifStatus.ratio * x2_gifStatus.effectAlpha));
    cursor = &gifStateVertexWords[0 * GIF_UV_VERTEX_WORDS];
    cursor[0] = 0;
    cursor[1] = 0;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = ((x2_gifStateOriginX + corners[0][0]) << 4) - 8;
    cursor[5] = ((x2_gifStateOriginY + corners[0][1]) << 4) - 9;
    cursor[6] = x2_gifStatus.depth;
    cursor[7] = 0;
    cursor = &gifStateVertexWords[1 * GIF_UV_VERTEX_WORDS];
    cursor[0] = (GIF_STATE_WIDTH - 1) << 4;
    cursor[1] = 0;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = ((x2_gifStateOriginX + corners[1][0] + (GIF_STATE_WIDTH - 1)) << 4) - 8;
    cursor[5] = ((x2_gifStateOriginY + corners[1][1]) << 4) - 9;
    cursor[6] = x2_gifStatus.depth;
    cursor[7] = 0;
    cursor = &gifStateVertexWords[2 * GIF_UV_VERTEX_WORDS];
    cursor[0] = 0;
    cursor[1] = (GIF_STATE_HEIGHT - 1) << 4;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = ((x2_gifStateOriginX + corners[2][0]) << 4) - 8;
    cursor[5] = ((x2_gifStateOriginY + corners[2][1] + (GIF_STATE_HEIGHT - 1)) << 4) - 9;
    cursor[6] = x2_gifStatus.depth;
    cursor[7] = 0;
    cursor = &gifStateVertexWords[3 * GIF_UV_VERTEX_WORDS];
    cursor[0] = (GIF_STATE_WIDTH - 1) << 4;
    cursor[1] = (GIF_STATE_HEIGHT - 1) << 4;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = ((x2_gifStateOriginX + corners[3][0] + (GIF_STATE_WIDTH - 1)) << 4) - 8;
    cursor[5] = ((x2_gifStateOriginY + corners[3][1] + (GIF_STATE_HEIGHT - 1)) << 4) - 9;
    cursor[6] = x2_gifStatus.depth;
    cursor[7] = 0;
    gif_state_emit_uv_strip(gifStateVertexWords, 4);
    x2_gifStatus.ratio -= x2_gifStatus.ratioStep;
}

/* Spacing of the jitter grid in pixels. */
extern int x2_gifStateGridStep;

/* Draws the shown page as a grid of vertices whose texture coordinates are shifted by a random amount scaled by
 * the ratio (never on the left column or the top row): the first pass builds a strip of the first two rows,
 * every later row copies the lower vertex of the strip above and adds a new one, each strip drawn on its own.
 * The ratio is then lowered by its step and clamped at 0. The cursor walks the vertex list eight words (one
 * vertex) at a time; the second vertex of the first pass tests the left column through a flag, which the
 * original keeps as a separate compare. */
void x2_gifStateDrawJitterGrid(XglPacket *packet) {
    u32 *cursor;
    int x;
    int y;
    int count = 0;
    int jitter;
    int leftColumn;

    if (x2_gifStatus.ratio != 0.0f) {
        y = 0;
        x = y;
        count = x;
        cursor = gifStateVertexWords;
        x2_gifStateSetupContext(packet, (int)(x2_gifStatus.effectAlpha * x2_gifStatus.ratio));
        if (x2_gifStatus.blur == 0) {
            x2_gifStatus.blur = 1;
        }
        do {
            if (x == 0) {
                jitter = 0;
            } else {
                jitter = (int)((float)(x2_xglSRand() % x2_gifStatus.blur) * x2_gifStatus.ratio);
            }
            cursor[0] = (x + jitter) << 4;
            cursor[1] = y << 4;
            cursor[2] = 0;
            cursor[3] = 0;
            cursor[4] = ((x2_gifStateOriginX + x) << 4) - 8;
            cursor[5] = ((x2_gifStateOriginY + y) << 4) - 9;
            cursor[6] = x2_gifStatus.depth;
            cursor[7] = 0;
            count++;
            cursor += GIF_UV_VERTEX_WORDS;
            y += x2_gifStateGridStep;
            leftColumn = x == 0;
            if (leftColumn) {
                jitter = x;
            } else {
                jitter = (int)((float)(x2_xglSRand() % x2_gifStatus.blur) * x2_gifStatus.ratio);
            }
            cursor[0] = (x + jitter) << 4;
            cursor[1] = y << 4;
            cursor[2] = 0;
            cursor[3] = 0;
            cursor[4] = ((x2_gifStateOriginX + x) << 4) - 8;
            cursor[5] = ((x2_gifStateOriginY + y) << 4) - 9;
            cursor[6] = x2_gifStatus.depth;
            cursor[7] = 0;
            count++;
            cursor += GIF_UV_VERTEX_WORDS;
            y -= x2_gifStateGridStep;
            x += x2_gifStateGridStep;
        } while (x < GIF_STATE_WIDTH);
        gif_state_emit_uv_strip(gifStateVertexWords, count);

        for (y += x2_gifStateGridStep; y < GIF_STATE_HEIGHT; y += x2_gifStateGridStep) {
            x = 0;
            count = 0;
            cursor = gifStateVertexWords;
            do {
                memcpy(cursor, cursor + GIF_UV_VERTEX_WORDS, GIF_UV_VERTEX_WORDS * sizeof(u32));
                count++;
                cursor += GIF_UV_VERTEX_WORDS;
                y += x2_gifStateGridStep;
                if (x == 0) {
                    jitter = 0;
                } else {
                    jitter = (int)((float)(x2_xglSRand() % x2_gifStatus.blur) * x2_gifStatus.ratio);
                }
                cursor[0] = (x + jitter) << 4;
                if (y == 0) {
                    jitter = 0;
                } else {
                    jitter = (int)((float)(x2_xglSRand() % x2_gifStatus.blur) * x2_gifStatus.ratio);
                }
                cursor[1] = (y + jitter) << 4;
                cursor[2] = 0;
                cursor[3] = 0;
                cursor[4] = ((x2_gifStateOriginX + x) << 4) - 8;
                cursor[5] = ((x2_gifStateOriginY + y) << 4) - 9;
                cursor[6] = x2_gifStatus.depth;
                cursor[7] = 0;
                count++;
                cursor += GIF_UV_VERTEX_WORDS;
                x += x2_gifStateGridStep;
                y -= x2_gifStateGridStep;
            } while (x < GIF_STATE_WIDTH);
            gif_state_emit_uv_strip(gifStateVertexWords, count);
        }
        x2_gifStatus.ratio -= x2_gifStatus.ratioStep;
        if (x2_gifStatus.ratio < 0.0f) {
            x2_gifStatus.ratio = 0.0f;
        }
    }
}

/* Draws the shown page again as a 512x448 sprite whose corners move by the sub-window offsets scaled by
 * the ratio, with the effect alpha faded by the ratio; then lowers the ratio by its step. Nothing is
 * drawn once the ratio is down to 0. */
void x2_gifStateDrawFadeQuad(XglPacket *packet) {
    u32 *cursor;
    int count;

    if (x2_gifStatus.ratio <= 0.0f) {
        return;
    }
    x2_gifStateSetupContext(packet, (int)(x2_gifStatus.ratio * x2_gifStatus.effectAlpha));
    cursor = gifStateVertexWords;
    count = 0;
    cursor[0] = 0;
    cursor[1] = 0;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] =
        zgs_console_to_uint((x2_gifStateOriginX + x2_gifStatus.subWindow[0] * x2_gifStatus.ratio) * 16.0f - 8.0f);
    cursor[5] =
        zgs_console_to_uint((x2_gifStateOriginY + x2_gifStatus.subWindow[1] * x2_gifStatus.ratio) * 16.0f - 9.0f);
    cursor[6] = x2_gifStatus.depth;
    cursor[7] = 0;
    cursor += GIF_UV_VERTEX_WORDS;
    count++;
    cursor[0] = (GIF_STATE_WIDTH - 1) << 4;
    cursor[1] = 0;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = zgs_console_to_uint(
        (x2_gifStateOriginX + (GIF_STATE_WIDTH - 1) + x2_gifStatus.subWindow[0] * x2_gifStatus.ratio) * 16.0f - 8.0f);
    cursor[5] =
        zgs_console_to_uint((x2_gifStateOriginY + x2_gifStatus.subWindow[1] * x2_gifStatus.ratio) * 16.0f - 9.0f);
    cursor[6] = x2_gifStatus.depth;
    cursor[7] = 0;
    cursor += GIF_UV_VERTEX_WORDS;
    count++;
    cursor[0] = 0;
    cursor[1] = (GIF_STATE_HEIGHT - 1) << 4;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] =
        zgs_console_to_uint((x2_gifStateOriginX + x2_gifStatus.subWindow[2] * x2_gifStatus.ratio) * 16.0f - 8.0f);
    cursor[5] = zgs_console_to_uint(
        (x2_gifStateOriginY + (GIF_STATE_HEIGHT - 1) + x2_gifStatus.subWindow[3] * x2_gifStatus.ratio) * 16.0f - 9.0f);
    cursor[6] = x2_gifStatus.depth;
    cursor[7] = 0;
    cursor += GIF_UV_VERTEX_WORDS;
    count++;
    cursor[0] = (GIF_STATE_WIDTH - 1) << 4;
    cursor[1] = (GIF_STATE_HEIGHT - 1) << 4;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = zgs_console_to_uint(
        (x2_gifStateOriginX + (GIF_STATE_WIDTH - 1) + x2_gifStatus.subWindow[2] * x2_gifStatus.ratio) * 16.0f - 8.0f);
    cursor[5] = zgs_console_to_uint(
        (x2_gifStateOriginY + (GIF_STATE_HEIGHT - 1) + x2_gifStatus.subWindow[3] * x2_gifStatus.ratio) * 16.0f - 9.0f);
    cursor[6] = x2_gifStatus.depth;
    cursor[7] = 0;
    count++;
    gif_state_emit_uv_strip(gifStateVertexWords, count);
    x2_gifStatus.ratio -= x2_gifStatus.ratioStep;
}

void x2_gifStateDrawNone(XglPacket *packet) {}

extern int x2_gifStateBlurDivisor;
/* blur divisor of the xglFontCmdAlpha (3) */
extern int x2_gifStateBlurOffset;

/* Size in pixels of the area gifStateCopyDisplayToWork copies. */
extern int x2_gifCopyWidth;
extern int x2_gifCopyHeight;

/* Copies the gifCopyWidth x gifCopyHeight pixels at the origin of the work page into the texture page. */
void x2_gifStateCopyDisplayToWork(XglPacket *packet) {
    gif_state_emit_copy_work_to_texture(x2_sRender.vram.texture_base, x2_sRender.vram.work_buffer_base,
                                        x2_gifCopyWidth, x2_gifCopyHeight);
}

/* The original opened and closed an empty transfer in the frame packet here: nothing is drawn. */
void x2_gifStateFlushEmptyPacket(XglPacket *packet) {}

/* The glow blur of the frame: the work page is added to the shown page, shrunk to half into the texture page and
 * added back eight times around its place at the blur offset; the result is shrunk again to a quarter and to a
 * sixth with eight and four offset copies, and finally added to the shown page. PORT: the original drew each copy as
 * a sprite of its own (gifStateDrawQuad); the copies of each level are added here in one pass, with the same result. */
void x2_gifStateDrawBlurFrame(XglPacket *packet) {
    int alpha = 0x28 / x2_gifStateBlurDivisor;
    float alphaScale = alpha;
    int halfWidth = 256 / 2;
    int halfHeight = 224 / 2;

    /* PORT: the free camera's switch "no filters" leaves the glow out (x2_freecam.h). */
    if (x2_freecam_draw_switches() & ZDBG_FREECAM_NO_FILTERS) {
        return;
    }
    gif_blur_emit_add_page(x2_sRender.display_buffer_base, x2_sRender.vram.work_buffer_base, 0x7F);
    /* PORT: with video.glow on, the render services spread the work page themselves (zr_frame_glow):
     * a bloom of the same mean as the blurs below, and the light of the glowing parts on the
     * surfaces around them, in place of the blurs. */
    if (gifBlurActive && x2_frame_current() != 0) {
        int slot = x2_gsPageTexture(gif_page(x2_sRender.vram.work_buffer_base));

        if (slot >= 0 && zr_frame_glow(x2_frame_current(), slot)) {
            x2_gsPageDone();
            return;
        }
    }
    gif_blur_emit_shrink_work(x2_sRender.vram.texture_base, x2_sRender.vram.work_buffer_base, 256, 224);
    gif_blur_emit_clear_work(x2_sRender.vram.work_buffer_base, x2_sRender.vram.texture_base,
                             0x28 / x2_gifStateBlurDivisor, 276, 244);

    {
        const int o = x2_gifStateBlurOffset;
        const int moves[8][2] = {{o, 0}, {-o, 0}, {0, o}, {0, -o}, {o, o}, {-o, o}, {o, -o}, {-o, -o}};

        gif_blur_emit_copies(256, 224, moves, 8, alpha);
    }

    gif_blur_emit_clear_texture(x2_sRender.vram.texture_base, 256, 224);
    gif_blur_emit_shrink_level(x2_sRender.vram.texture_base, x2_sRender.vram.work_buffer_base, halfWidth, halfHeight,
                               0x30 / x2_gifStateBlurDivisor);

    {
        const int o = x2_gifStateBlurOffset * 2;
        const int moves[8][2] = {{o, 0}, {-o, 0}, {0, o}, {0, -o}, {o, o}, {-o, o}, {o, -o}, {-o, -o}};

        gif_blur_emit_copies(128, 112, moves, 8, (int)(alphaScale * 1.5f));
    }

    gif_blur_emit_clear_texture(x2_sRender.vram.texture_base, halfWidth, halfHeight);
    gif_blur_emit_shrink_level(x2_sRender.vram.texture_base, x2_sRender.vram.work_buffer_base, 85, 74,
                               0x30 / x2_gifStateBlurDivisor);

    {
        const int o = x2_gifStateBlurOffset * 2;
        const int moves[4][2] = {{o, o}, {-o, o}, {o, -o}, {-o, -o}};

        gif_blur_emit_copies(85, 74, moves, 4, (int)(alphaScale * 2.0f));
    }

    gif_blur_emit_add_to_display(x2_sRender.display_buffer_base, x2_sRender.vram.work_buffer_base);
}

/* A screen position of the break effect, in pixels. */
typedef struct GifBreakXY {
    f32 x;
    f32 y;
} GifBreakXY;

#define GIF_SCREEN_BOTTOM 447.0f

/* PORT: the sides of the screen the break effect shatters, in pixels of the original picture: its own 0 and 511, and
 * across a wider picture the wider picture's sides, so that the shards cover it whole without being stretched.
 * gifBreakHalf is half the width. Set when the shards are built. */
static f32 gifBreakLeft = 0.0f;
static f32 gifBreakRight = 511.0f;
static f32 gifBreakHalf = 256.0f;

static void gif_break_sides(void) {
    /* The width of the frame being built, also while the logic frame's own pass is muted (the
     * pictures between two logic frames draw the shards it builds). */
    const int extend = x2_frame_picture_extend();

    gifBreakLeft = (f32)-extend;
    gifBreakRight = (f32)(GIF_STATE_WIDTH - 1 + extend);
    gifBreakHalf = (f32)(GIF_STATE_WIDTH / 2 + extend);
}
#define GIF_SET_POINT(point, px, py) ((point)[0].f = (px), (point)[1].f = (py))
#define GIF_SET_VERTEX(vertex, source) ((vertex)[0].f = (source)[0].f, (vertex)[1].f = (source)[1].f)

/* Breaks the screen into 24 shards around the impact triangle `points`: the triangle's top,
 * left, bottom and right corners are joined to the screen corners, giving eight triangles, and
 * each of them is split at its centroid into three shards. */
void x2_gifStateBuildBreakShards(GifBreakShard *shards, GifBreakPoint *points) {
    GifQuad wedge[8][3];
    GifBreakXY center;
    int i;
    int top;
    int left;
    int bottom;
    int right;
    int otherPoint;
    f32 angle;

    gif_break_sides();

    top = 0;
    otherPoint = 0;
    for (i = 0; i < 3; i++) {
        if (points[i].y < points[top].y) {
            top = i;
        }
    }
    left = 0;
    for (i = 0; i < 3; i++) {
        if (points[i].x < points[left].x) {
            left = i;
        }
    }
    bottom = 0;
    for (i = 0; i < 3; i++) {
        if (points[bottom].y < points[i].y) {
            bottom = i;
        }
    }
    right = 0;
    for (i = 0; i < 3; i++) {
        if (points[right].x < points[i].x) {
            right = i;
        }
    }

    if ((top == left && bottom == right) || (top == right && bottom == left)) {
        if ((top == 0 && bottom == 1) || (top == 1 && bottom == 0)) {
            otherPoint = 2;
        }
        if ((top == 1 && bottom == 2) || (top == 2 && bottom == 1)) {
            otherPoint = 0;
        }
        if ((top == 2 && bottom == 0) || (top == 0 && bottom == 2)) {
            otherPoint = 1;
        }
    }

    GIF_SET_POINT(wedge[0][0], points[top].x, points[top].y);
    GIF_SET_POINT(wedge[0][1], gifBreakLeft, 0.0f);
    GIF_SET_POINT(wedge[0][2], gifBreakRight, 0.0f);
    GIF_SET_POINT(wedge[1][0], points[left].x, points[left].y);
    GIF_SET_POINT(wedge[1][1], gifBreakLeft, 0.0f);
    GIF_SET_POINT(wedge[1][2], gifBreakLeft, GIF_SCREEN_BOTTOM);
    GIF_SET_POINT(wedge[2][0], points[bottom].x, points[bottom].y);
    GIF_SET_POINT(wedge[2][1], gifBreakLeft, GIF_SCREEN_BOTTOM);
    GIF_SET_POINT(wedge[2][2], gifBreakRight, GIF_SCREEN_BOTTOM);
    GIF_SET_POINT(wedge[3][0], points[right].x, points[right].y);
    GIF_SET_POINT(wedge[3][1], gifBreakRight, 0.0f);
    GIF_SET_POINT(wedge[3][2], gifBreakRight, GIF_SCREEN_BOTTOM);

    if (left == top && right != bottom) {
        GIF_SET_POINT(wedge[4][0], points[right].x, points[right].y);
        GIF_SET_POINT(wedge[4][1], points[top].x, points[top].y);
        GIF_SET_POINT(wedge[4][2], gifBreakRight, 0.0f);
        GIF_SET_POINT(wedge[5][0], points[bottom].x, points[bottom].y);
        GIF_SET_POINT(wedge[5][1], points[top].x, points[top].y);
        GIF_SET_POINT(wedge[5][2], gifBreakLeft, GIF_SCREEN_BOTTOM);
        GIF_SET_POINT(wedge[6][0], points[right].x, points[right].y);
        GIF_SET_POINT(wedge[6][1], points[bottom].x, points[bottom].y);
        GIF_SET_POINT(wedge[6][2], gifBreakRight, GIF_SCREEN_BOTTOM);
    } else if (left == bottom && right != top) {
        GIF_SET_POINT(wedge[4][0], points[top].x, points[top].y);
        GIF_SET_POINT(wedge[4][1], points[bottom].x, points[bottom].y);
        GIF_SET_POINT(wedge[4][2], gifBreakLeft, 0.0f);
        GIF_SET_POINT(wedge[5][0], points[bottom].x, points[bottom].y);
        GIF_SET_POINT(wedge[5][1], points[right].x, points[right].y);
        GIF_SET_POINT(wedge[5][2], gifBreakRight, GIF_SCREEN_BOTTOM);
        GIF_SET_POINT(wedge[6][0], points[right].x, points[right].y);
        GIF_SET_POINT(wedge[6][1], points[top].x, points[top].y);
        GIF_SET_POINT(wedge[6][2], gifBreakRight, 0.0f);
    } else if (left == top && right == bottom) {
        angle = x2_tiWaterVectorAngle(points[left].x - points[bottom].x, points[left].y - points[bottom].y);
        if (x2_tiWaterVectorAngle(points[otherPoint].x - points[bottom].x, points[otherPoint].y - points[bottom].y) <
            angle) {
            GIF_SET_POINT(wedge[4][0], points[bottom].x, points[bottom].y);
            GIF_SET_POINT(wedge[4][1], points[left].x, points[left].y);
            GIF_SET_POINT(wedge[4][2], gifBreakRight, 0.0f);
            GIF_SET_POINT(wedge[5][0], points[left].x, points[left].y);
            GIF_SET_POINT(wedge[5][1], points[otherPoint].x, points[otherPoint].y);
            GIF_SET_POINT(wedge[5][2], gifBreakLeft, GIF_SCREEN_BOTTOM);
            GIF_SET_POINT(wedge[6][0], points[otherPoint].x, points[otherPoint].y);
            GIF_SET_POINT(wedge[6][1], points[bottom].x, points[bottom].y);
            GIF_SET_POINT(wedge[6][2], gifBreakLeft, GIF_SCREEN_BOTTOM);
        } else {
            GIF_SET_POINT(wedge[4][0], points[bottom].x, points[bottom].y);
            GIF_SET_POINT(wedge[4][1], points[otherPoint].x, points[otherPoint].y);
            GIF_SET_POINT(wedge[4][2], gifBreakRight, 0.0f);
            GIF_SET_POINT(wedge[5][0], points[otherPoint].x, points[otherPoint].y);
            GIF_SET_POINT(wedge[5][1], points[left].x, points[left].y);
            GIF_SET_POINT(wedge[5][2], gifBreakRight, 0.0f);
            GIF_SET_POINT(wedge[6][0], points[left].x, points[left].y);
            GIF_SET_POINT(wedge[6][1], points[bottom].x, points[bottom].y);
            GIF_SET_POINT(wedge[6][2], gifBreakLeft, GIF_SCREEN_BOTTOM);
        }
    } else if (left == bottom && right == top) {
        angle = x2_tiWaterVectorAngle(points[right].x - points[bottom].x, points[right].y - points[bottom].y);
        if (angle <
            x2_tiWaterVectorAngle(points[otherPoint].x - points[bottom].x, points[otherPoint].y - points[bottom].y)) {
            GIF_SET_POINT(wedge[4][0], points[right].x, points[right].y);
            GIF_SET_POINT(wedge[4][1], points[bottom].x, points[bottom].y);
            GIF_SET_POINT(wedge[4][2], gifBreakLeft, 0.0f);
            GIF_SET_POINT(wedge[5][0], points[bottom].x, points[bottom].y);
            GIF_SET_POINT(wedge[5][1], points[otherPoint].x, points[otherPoint].y);
            GIF_SET_POINT(wedge[5][2], gifBreakRight, GIF_SCREEN_BOTTOM);
            GIF_SET_POINT(wedge[6][0], points[otherPoint].x, points[otherPoint].y);
            GIF_SET_POINT(wedge[6][1], points[right].x, points[right].y);
            GIF_SET_POINT(wedge[6][2], gifBreakRight, GIF_SCREEN_BOTTOM);
        } else {
            GIF_SET_POINT(wedge[4][0], points[right].x, points[right].y);
            GIF_SET_POINT(wedge[4][1], points[otherPoint].x, points[otherPoint].y);
            GIF_SET_POINT(wedge[4][2], gifBreakLeft, 0.0f);
            GIF_SET_POINT(wedge[5][0], points[otherPoint].x, points[otherPoint].y);
            GIF_SET_POINT(wedge[5][1], points[bottom].x, points[bottom].y);
            GIF_SET_POINT(wedge[5][2], gifBreakLeft, 0.0f);
            GIF_SET_POINT(wedge[6][0], points[bottom].x, points[bottom].y);
            GIF_SET_POINT(wedge[6][1], points[right].x, points[right].y);
            GIF_SET_POINT(wedge[6][2], gifBreakRight, GIF_SCREEN_BOTTOM);
        }
    } else if (right == bottom) {
        GIF_SET_POINT(wedge[4][0], points[bottom].x, points[bottom].y);
        GIF_SET_POINT(wedge[4][1], points[top].x, points[top].y);
        GIF_SET_POINT(wedge[4][2], gifBreakRight, 0.0f);
        GIF_SET_POINT(wedge[5][0], points[top].x, points[top].y);
        GIF_SET_POINT(wedge[5][1], points[left].x, points[left].y);
        GIF_SET_POINT(wedge[5][2], gifBreakLeft, 0.0f);
        GIF_SET_POINT(wedge[6][0], points[left].x, points[left].y);
        GIF_SET_POINT(wedge[6][1], points[bottom].x, points[bottom].y);
        GIF_SET_POINT(wedge[6][2], gifBreakLeft, GIF_SCREEN_BOTTOM);
    } else if (right == top) {
        GIF_SET_POINT(wedge[4][0], points[right].x, points[right].y);
        GIF_SET_POINT(wedge[4][1], points[left].x, points[left].y);
        GIF_SET_POINT(wedge[4][2], gifBreakLeft, 0.0f);
        GIF_SET_POINT(wedge[5][0], points[bottom].x, points[bottom].y);
        GIF_SET_POINT(wedge[5][1], points[left].x, points[left].y);
        GIF_SET_POINT(wedge[5][2], gifBreakLeft, GIF_SCREEN_BOTTOM);
        GIF_SET_POINT(wedge[6][0], points[right].x, points[right].y);
        GIF_SET_POINT(wedge[6][1], points[bottom].x, points[bottom].y);
        GIF_SET_POINT(wedge[6][2], gifBreakRight, GIF_SCREEN_BOTTOM);
    }

    GIF_SET_POINT(wedge[7][0], points[0].x, points[0].y);
    GIF_SET_POINT(wedge[7][1], points[1].x, points[1].y);
    GIF_SET_POINT(wedge[7][2], points[2].x, points[2].y);

    for (i = 0; i < 8; i++) {
        center = (GifBreakXY){(wedge[i][0][0].f + wedge[i][1][0].f + wedge[i][2][0].f) / 3.0f,
                              (wedge[i][0][1].f + wedge[i][1][1].f + wedge[i][2][1].f) / 3.0f};
        GIF_SET_POINT(shards[i * 3].vertex[0], center.x, center.y);
        GIF_SET_VERTEX(shards[i * 3].vertex[1], wedge[i][0]);
        GIF_SET_VERTEX(shards[i * 3].vertex[2], wedge[i][1]);
        GIF_SET_POINT(shards[i * 3 + 1].vertex[0], center.x, center.y);
        GIF_SET_VERTEX(shards[i * 3 + 1].vertex[1], wedge[i][1]);
        GIF_SET_VERTEX(shards[i * 3 + 1].vertex[2], wedge[i][2]);
        GIF_SET_POINT(shards[i * 3 + 2].vertex[0], center.x, center.y);
        GIF_SET_VERTEX(shards[i * 3 + 2].vertex[1], wedge[i][2]);
        GIF_SET_VERTEX(shards[i * 3 + 2].vertex[2], wedge[i][0]);
    }

    for (i = 0; i < 24; i++) {
        shards[i].center[0].f = (shards[i].vertex[0][0].f + shards[i].vertex[1][0].f + shards[i].vertex[2][0].f) / 3.0f;
        shards[i].center[1].f = (shards[i].vertex[0][1].f + shards[i].vertex[1][1].f + shards[i].vertex[2][1].f) / 3.0f;
        shards[i].center[2].f = 0.0f;
        shards[i].center[3].f = 1.0f;
        shards[i].vertex[0][2].f = 0.0f;
        shards[i].vertex[0][3].f = 1.0f;
        shards[i].vertex[1][2].f = 0.0f;
        shards[i].vertex[1][3].f = 1.0f;
        shards[i].vertex[2][2].f = 0.0f;
        shards[i].vertex[2][3].f = 1.0f;
        shards[i].vertex[0][0].f = (int)(shards[i].vertex[0][0].f - shards[i].center[0].f);
        shards[i].vertex[0][1].f = (int)(shards[i].vertex[0][1].f - shards[i].center[1].f);
        shards[i].vertex[1][0].f = (int)(shards[i].vertex[1][0].f - shards[i].center[0].f);
        shards[i].vertex[1][1].f = (int)(shards[i].vertex[1][1].f - shards[i].center[1].f);
        shards[i].vertex[2][0].f = (int)(shards[i].vertex[2][0].f - shards[i].center[0].f);
        shards[i].vertex[2][1].f = (int)(shards[i].vertex[2][1].f - shards[i].center[1].f);
        {
            int sign[2] = {1, -1};
            int degrees = (x2_xglSRand() % 20 + 30) * sign[x2_xglSRand() & 1];

            shards[i].spin[0].f = ZGS_DOUBLE_TO_FLOAT(degrees * 3.141592 / 180.0);
            degrees = (x2_xglSRand() % 20 + 30) * sign[x2_xglSRand() & 1];
            shards[i].spin[1].f = ZGS_DOUBLE_TO_FLOAT(degrees * 3.141592 / 180.0);
        }
        shards[i].spin[2].f = 0.0f;
        shards[i].spin[3].f = 1.0f;
        /* PORT: across a wider picture, by the distance from the nearer side of the whole picture. */
        if (shards[i].center[0].f - gifBreakLeft >= gifBreakHalf) {
            shards[i].speed.f =
                (zgs_console_div(2.0f * gifBreakHalf - (shards[i].center[0].f - gifBreakLeft), gifBreakHalf) * 30.0f +
                 5.0f) *
                0.01f;
        } else {
            shards[i].speed.f =
                (zgs_console_div(shards[i].center[0].f - gifBreakLeft, gifBreakHalf) * 30.0f + 5.0f) * 0.01f;
        }
        shards[i].fall.f = 0.0f;
    }

    for (i = 0; i < 24; i++) {
        QuadwordCopy(shards[i].vertex[3], shards[i].vertex[0]);
        QuadwordCopy(shards[i].vertex[4], shards[i].vertex[1]);
        QuadwordCopy(shards[i].vertex[5], shards[i].vertex[2]);
        shards[i].vertex[3][2].f -= 10.0f;
        shards[i].vertex[4][2].f -= 10.0f;
        shards[i].vertex[5][2].f -= 10.0f;
        QuadwordCopy(shards[i].vertex[6], shards[i].vertex[0]);
        QuadwordCopy(shards[i].vertex[7], shards[i].vertex[3]);
        QuadwordCopy(shards[i].vertex[8], shards[i].vertex[4]);
        QuadwordCopy(shards[i].vertex[9], shards[i].vertex[0]);
        QuadwordCopy(shards[i].vertex[10], shards[i].vertex[4]);
        QuadwordCopy(shards[i].vertex[11], shards[i].vertex[1]);
        QuadwordCopy(shards[i].vertex[12], shards[i].vertex[0]);
        QuadwordCopy(shards[i].vertex[13], shards[i].vertex[3]);
        QuadwordCopy(shards[i].vertex[14], shards[i].vertex[5]);
        QuadwordCopy(shards[i].vertex[15], shards[i].vertex[0]);
        QuadwordCopy(shards[i].vertex[16], shards[i].vertex[5]);
        QuadwordCopy(shards[i].vertex[17], shards[i].vertex[2]);
        QuadwordCopy(shards[i].vertex[18], shards[i].vertex[1]);
        QuadwordCopy(shards[i].vertex[19], shards[i].vertex[2]);
        QuadwordCopy(shards[i].vertex[20], shards[i].vertex[4]);
        QuadwordCopy(shards[i].vertex[21], shards[i].vertex[2]);
        QuadwordCopy(shards[i].vertex[22], shards[i].vertex[4]);
        QuadwordCopy(shards[i].vertex[23], shards[i].vertex[5]);
    }
}

#define GIF_BREAK_VERTICES 24
/* Projection depth of the shards: a vertex at z is scaled by (z + depth) / depth. */
#define GIF_BREAK_DEPTH 300.0f
/* The part of the break (1 - ratio) over which the shards spin up. */
#define GIF_BREAK_SPIN_UP 0.05f
/* How fast the spin grows once a shard falls. */
#define GIF_BREAK_SPIN_GROWTH 8.0f
/* Above this ratio the falling shards speed up; below it they come back. */
#define GIF_BREAK_TURN_RATIO 0.5f

/* Moves one shard for the break ratio (1 down to 0). The shard spins up over the first part of the
 * break and then keeps its angle; once 1 - ratio passes its speed it falls: the spin grows and the
 * fall count goes up each frame while the ratio is above one half, below it the angle is reset and
 * the count goes down again while sub-window 0 is on. Its vertices are rotated (X, then Y), projected
 * and moved to its centre, sideways away from the screen middle by twice the squared fall count. */
void x2_gifBreakShardUpdate(GifBreakShard *shard, f32 ratio) {
    Matrix4 matrix;
    Vector4 angle;
    float progress = 1.0f - ratio;
    float depth;
    int i;

    if (shard->speed.f < progress) {
        if (GIF_BREAK_TURN_RATIO < ratio) {
            float scale = (progress - shard->speed.f) * GIF_BREAK_SPIN_GROWTH + 1.0f;

            shard->angle[3].f = 1.0f;
            angle.w = 1.0f;
            shard->fall.i++;
            angle.x = shard->angle[0].f = shard->spin[0].f * scale;
            angle.y = shard->angle[1].f = shard->spin[1].f * scale;
            angle.z = shard->angle[2].f = shard->spin[2].f * scale;
        } else {
            if (shard->fall.i > 0 && x2_gifStatus.subWindow[0] != 0) {
                shard->fall.i--;
            }
            angle.x = 0.0f;
            angle.y = 0.0f;
            angle.z = 0.0f;
        }
    } else if (GIF_BREAK_SPIN_UP < progress) {
        angle.x = shard->angle[0].f;
        angle.y = shard->angle[1].f;
        angle.z = shard->angle[2].f;
        angle.w = shard->angle[3].f;
    } else {
        float scale = progress / GIF_BREAK_SPIN_UP;

        shard->angle[3].f = 1.0f;
        angle.w = 1.0f;
        angle.x = shard->angle[0].f = shard->spin[0].f * scale;
        angle.y = shard->angle[1].f = shard->spin[1].f * scale;
        angle.z = shard->angle[2].f = shard->spin[2].f * scale;
    }
    x2_xglCurSetRotateX(angle.x);
    x2_xglCurMulRotateY(angle.y);
    x2_xglCurMatrixGet(matrix);
    for (i = 0; i < GIF_BREAK_VERTICES; i++) {
        /* A GifQuad has the layout of a Vector4. */
        x2_xglCurApplyVector((Vector4 *)shard->projected[i], (Vector4 *)shard->vertex[i]);
        depth = (shard->projected[i][2].f + GIF_BREAK_DEPTH) / GIF_BREAK_DEPTH;
        shard->projected[i][0].f *= depth;
        shard->projected[i][1].f *= depth;
    }
    if (shard->fall.i != 0) {
        if (GIF_STATE_WIDTH / 2 <= shard->center[0].f) {
            for (i = 0; i < GIF_BREAK_VERTICES; i++) {
                shard->projected[i][0].f += shard->center[0].f + (float)(shard->fall.i * shard->fall.i) * 2;
                shard->projected[i][1].f += shard->center[1].f;
            }
        } else {
            for (i = 0; i < GIF_BREAK_VERTICES; i++) {
                shard->projected[i][0].f += shard->center[0].f - (float)(shard->fall.i * shard->fall.i) * 2;
                shard->projected[i][1].f += shard->center[1].f;
            }
        }
    } else {
        for (i = 0; i < GIF_BREAK_VERTICES; i++) {
            shard->projected[i][0].f += shard->center[0].f;
            shard->projected[i][1].f += shard->center[1].f;
        }
    }
}

#define GIF_BREAK_SHARDS 24

static GifBreakPoint gifBreakPoints[3];
static GifBreakShard gifBreakShards[GIF_BREAK_SHARDS];
extern signed char x2_gifBreakFaceBlueTable[8];

/* The frame's page copied whole into the work page, the picture the shards show. */
static void gif_break_emit_copy_display_to_work(unsigned int workPage, unsigned int displayPage) {
    x2_gsPageCopy(gif_page(displayPage), gif_page(workPage));
    x2_gsPageDone();
}

/* The frame's page filled with dark blue (0x28, 0x30, 0x78, alpha 0) and its depth set to 0, the farthest, without
 * tests or blending. */
static void gif_break_emit_fill_display(unsigned int displayPage) {
    gif_draw_values(gif_page(displayPage), -1, 0, 0);
    gifDraw.depthWrite = 1;
    gif_draw_sprite(0, 0, GIF_STATE_WIDTH, GIF_STATE_HEIGHT, 0, 0, 0, 0, 0, 0x00783028u);
}

/* The state of the shard triangles: drawn into the frame's page with the work page as their texture (colour and
 * alpha), nearest sampling, the depth test "greater or equal" with depth written, the mask set on the pixels drawn,
 * and the blend of alphaType with the fixed alpha effectAlpha. */
static void gif_break_emit_shard_context(unsigned int displayPage, unsigned int workPage, int alphaType,
                                         int effectAlpha) {
    gif_draw_values(gif_page(displayPage), gif_page(workPage), 1, 0);
    gifDraw.blend = gif_blend_of_type(alphaType, 0);
    gifDraw.fixedAlpha = effectAlpha;
    gifDraw.depthTest = ZR_DEPTH_GEQUAL;
    gifDraw.depthWrite = 1;
    gifDraw.maskWrite = ZR_MASK_SET;
}

/* The triangles of one shard (count vertices with their own colours), textured and Gouraud shaded, in the shard
 * state. */
static void gif_state_emit_color_uv_triangles(const u32 *vertices, int count) {
    gif_draw_list(vertices, count, 1, 2);
}

/* The corner of 351 x 153 pixels of the scratch page cleared to black, without tests. */
static void gif_break_emit_clear_texture(unsigned int texturePage) {
    gif_draw_values(gif_page(texturePage), -1, 0, 0);
    gif_draw_wide_sprite(0, 0, gif_wide(x2_frame_current(), 175) + ((351 - 175) << 4), 153 << 4, 0, 0, 0, 0, 0xFFFFFFu, 0);
}

/* The frame's page reduced into 175 x 153 pixels of the scratch page, bilinear, without blending, where the frame's
 * alpha is 1 or less (the background the fill left; the shards carry the alpha of their picture). */
static void gif_break_emit_shrink_display(unsigned int texturePage, unsigned int displayPage) {
    gif_draw_values(gif_page(texturePage), gif_page(displayPage), 1, 1);
    gifDraw.alphaTest = ZR_ATEST_LEQUAL;
    gifDraw.alphaRef = 1;
    gif_draw_wide_sprite(0, 0, gif_wide(x2_frame_current(), 175), 153 << 4, 0, 0, gif_wide(x2_frame_current(), GIF_STATE_WIDTH),
                         GIF_STATE_HEIGHT << 4, 0xFFFFFFu, 0x80808080u);
}

/* The state of one glow pass: the reduced frame added into the scratch page, (Cs - 0) * 0x10 + Cd, where the frame's
 * alpha is 0. */
static void gif_break_emit_glow_state(void) {
    gifDraw.alphaTest = ZR_ATEST_LEQUAL;
    gifDraw.alphaRef = 0;
    gifDraw.blend = ZR_BLEND_FIXED_ADD;
    gifDraw.fixedAlpha = 0x10;
}

/* One glow sprite: the whole frame's page from (x0, y0) to (x1, y1) of the scratch page, in the glow state. */
static void gif_break_emit_glow_sprite(int x0, int y0, int x1, int y1) {
    ZrFrame *frame = x2_frame_current();

    gif_draw_wide_sprite(x0 << 4, y0 << 4, (x0 << 4) + gif_wide(frame, x1 - x0), y1 << 4, 0, 0,
                         gif_wide(frame, GIF_STATE_WIDTH), GIF_STATE_HEIGHT << 4, 0xFFFFFFu, 0x80808080u);
}

/* The glow enlarged from the scratch page (texels 1, 1 to 174, 152) over the frame's page and added,
 * (Cs - 0) * 0x80 + Cd, without tests. */
static void gif_break_emit_add_glow(unsigned int displayPage, unsigned int texturePage) {
    gif_draw_values(gif_page(displayPage), gif_page(texturePage), 1, 1);
    gifDraw.blend = ZR_BLEND_FIXED_ADD;
    gifDraw.fixedAlpha = 0x80;
    gif_draw_wide_sprite(0, 0, gif_wide(x2_frame_current(), GIF_STATE_WIDTH), GIF_STATE_HEIGHT << 4, 1 << 4, 1 << 4,
                         gif_wide(x2_frame_current(), 175) - (1 << 4), 152 << 4, 0xFFFFFFu, 0x80808080u);
}

/* The other picture buffer (the frame before; texels 4, 0 to 508, 448) mixed over the frame's page half and half,
 * (Cs - Cd) * 0x40 + Cd, in the colour (0x80, 0x80, 0x80, alpha), without tests. */
static void gif_break_emit_blend_draw_page(unsigned int displayPage, unsigned int drawPage, u32 alpha) {
    gif_draw_values(gif_page(displayPage), gif_page(drawPage), 1, 1);
    gifDraw.blend = ZR_BLEND_FIXED;
    gifDraw.fixedAlpha = 0x40;
    gif_draw_wide_sprite(0, 0, gif_wide(x2_frame_current(), GIF_STATE_WIDTH), GIF_STATE_HEIGHT << 4, 4 << 4, 0,
                         gif_wide(x2_frame_current(), GIF_STATE_WIDTH) - (4 << 4), GIF_STATE_HEIGHT << 4, 0xFFFFFFu,
                         0x00808080u | ((alpha & 0xFF) << 24));
    x2_gsPageDone();
}

/*
 * PORT: the encounter's break effect in a loop of pieces. Its draw advances the shards (their spins and falls) and
 * lowers its ratio, and it reads the picture before (page 1: the last picture of the logic frame before). The
 * picture of a logic frame runs the draw once for its changes, muted, and every picture draws the effect again from
 * the state it had before that draw, at its ratio on the way from the logic frame before's to the logic frame's; the
 * state that the logic frame left comes back after each picture.
 */
static GifStatusBlock gifEffectKeptStatus;
static unsigned long long gifEffectKeptRandom;
static GifBreakShard gifEffectKeptShards[GIF_BREAK_SHARDS];
void x2_gifStateDrawBreakShards(XglPacket *packet);
static GifBreakPoint gifEffectKeptPoints[3];
static float gifEffectFromRatio;
static uint64_t gifEffectKeptLogic = 0;
static int gifEffectKept;
/* PORT: the ratio that the shards and the last blend are drawn at, below 0 for the logic frame's own: the logic frame's
 * picture of a screen that advances by pieces runs the effect once, deciding by the logic frame's ratio and drawing at
 * the part of the logic frame that the picture shows (main/step_loop.h). */
static float gifDrawRatio = -1.0f;

static void gifEffectDrawAt(XglPacket *packet, float ratio) {
    static GifBreakShard shards[GIF_BREAK_SHARDS];
    GifBreakPoint points[3];
    const GifStatusBlock status = x2_gifStatus;
    const unsigned long long random = x2_xglRandStateGet();
    const __typeof__(x2_ClearEnv.value.target) clearTarget = x2_ClearEnv.value.target;
    void (*const hook)(XglPacket *) = x2_gifStateEffectHook[0];

    memcpy(shards, gifBreakShards, sizeof(shards));
    memcpy(points, gifBreakPoints, sizeof(points));
    x2_gifStatus = gifEffectKeptStatus;
    x2_gifStatus.ratio = ratio;
    x2_xglRandStateSet(gifEffectKeptRandom);
    memcpy(gifBreakShards, gifEffectKeptShards, sizeof(gifBreakShards));
    memcpy(gifBreakPoints, gifEffectKeptPoints, sizeof(gifBreakPoints));
    x2_gifStateDrawBreakShards(packet);
    memcpy(gifBreakShards, shards, sizeof(shards));
    memcpy(gifBreakPoints, points, sizeof(points));
    x2_gifStatus = status;
    x2_xglRandStateSet(random);
    x2_ClearEnv.value.target = clearTarget;
    x2_gifStateEffectHook[0] = hook;
}

void x2_gifStateEffectDraw(XglPacket *packet) {
    void (*const hook)(XglPacket *) = x2_gifStateEffectHook[0];
    const float shown = x2_StepShown < 1.0f ? x2_StepShown : 1.0f;
    const uint64_t logic = x2_xglStepPictureLogicFrame();

    if (!zstep_active()) {
        gifEffectKept = 0;
        if (hook != 0 && !x2_StepDrawRun) {
            hook(packet);
        }
        return;
    }
    if (x2_StepDrawRun) {
        if (hook == x2_gifStateDrawBreakShards || (gifEffectKept && gifEffectKeptLogic == logic)) {
            if (gifEffectKept) {
                gifEffectDrawAt(packet, gifEffectFromRatio + (gifEffectKeptStatus.ratio - gifEffectFromRatio) * shown);
            }
        } else {
            gifEffectKept = 0;
        }
        return;
    }
    if (hook != x2_gifStateDrawBreakShards) {
        gifEffectKept = 0;
        if (hook != 0) {
            hook(packet);
        }
        return;
    }
    gifEffectFromRatio =
        (gifEffectKept && gifEffectKeptLogic + 1 == logic && x2_gifStatus.ratio <= gifEffectKeptStatus.ratio)
            ? gifEffectKeptStatus.ratio
            : x2_gifStatus.ratio;
    gifEffectKeptStatus = x2_gifStatus;
    gifEffectKeptRandom = x2_xglRandStateGet();
    memcpy(gifEffectKeptShards, gifBreakShards, sizeof(gifEffectKeptShards));
    memcpy(gifEffectKeptPoints, gifBreakPoints, sizeof(gifEffectKeptPoints));
    gifEffectKeptLogic = logic;
    gifEffectKept = 1;
    if (shown >= 1.0f) {
        hook(packet);
        return;
    }
    /* The logic frame's pass: it decides by the logic frame's ratio and draws at the part shown. */
    gifDrawRatio = gifEffectFromRatio + (gifEffectKeptStatus.ratio - gifEffectFromRatio) * shown;
    hook(packet);
    gifDrawRatio = -1.0f;
}

void x2_gifStateDrawBreakShards(XglPacket *packet) {
    int i;
    int j;
    int vertexCount;
    u32 *cursor;
    u32 finalAlpha;
    int faceIndex;
    const float drawRatio = gifDrawRatio >= 0.0f ? gifDrawRatio : x2_gifStatus.ratio;

    /* ratio runs from 1.0 down to 0: the shards are built at 1.0 and the screen is cleared below 0.5 */
    const int finished = x2_gifStatus.ratio <= 0.0f;

    if (finished) {
        x2_gifStateEffectHook[0] = 0;
    }
    /* PORT: the logic frame that ends the effect still shows its last part until the picture reaches it. */
    if (drawRatio <= 0.0f) {
        return;
    }
    if (x2_gifStatus.ratio == 1.0f || drawRatio < 0.5f) {
        if (x2_gifStatus.ratio == 1.0f) {
            x2_xglRenderClearDepth();
            gifBreakPoints[0].x = x2_xglSRand() % 200 + 150;
            gifBreakPoints[0].y = x2_xglSRand() % 80 + 70;
            gifBreakPoints[0].z = 0;
            gifBreakPoints[1].x = x2_xglSRand() % 100 + 50;
            gifBreakPoints[1].y = x2_xglSRand() % 100 + 250;
            gifBreakPoints[1].z = 0;
            gifBreakPoints[2].x = x2_xglSRand() % 100 + 350;
            gifBreakPoints[2].y = x2_xglSRand() % 100 + 250;
            gifBreakPoints[2].z = 0;
            memset(gifBreakShards, 0, sizeof(gifBreakShards));
            x2_gifStateBuildBreakShards(gifBreakShards, gifBreakPoints);
        } else {
            x2_xglRenderClearFrame();
            gif_break_emit_copy_display_to_work(x2_sRender.vram.work_buffer_base, x2_sRender.display_buffer_base);
        }
    }

    gif_break_emit_fill_display(x2_sRender.display_buffer_base);
    gif_break_emit_shard_context(x2_sRender.display_buffer_base, x2_sRender.vram.work_buffer_base,
                                 x2_gifStatus.effectAlphaType, x2_gifStatus.effectAlpha);

    for (i = 0; i < GIF_BREAK_SHARDS; i++) {
        /* PORT: the shard keeps the logic frame's state; a picture between logic frames draws a copy moved to the
         * part shown. */
        GifBreakShard drawn = gifBreakShards[i];
        const GifBreakShard *shard = &gifBreakShards[i];

        cursor = gifStateVertexWords;
        vertexCount = 0;
        if (!finished) {
            x2_gifBreakShardUpdate(&gifBreakShards[i], x2_gifStatus.ratio);
        }
        if (finished || drawRatio != x2_gifStatus.ratio) {
            x2_gifBreakShardUpdate(&drawn, drawRatio);
            shard = &drawn;
        }
        if (shard->projected[0][0].f < gifBreakLeft && shard->projected[1][0].f < gifBreakLeft &&
            shard->projected[2][0].f < gifBreakLeft) {
            continue;
        }
        if (shard->projected[0][0].f >= gifBreakRight + 1.0f && shard->projected[1][0].f >= gifBreakRight + 1.0f &&
            shard->projected[2][0].f >= gifBreakRight + 1.0f) {
            continue;
        }
        for (j = 0; j < GIF_BREAK_VERTICES; j++) {
            faceIndex = j / 3;
            cursor[0] = 0x80;
            cursor[1] = 0x80;
            cursor[2] = x2_gifBreakFaceBlueTable[faceIndex];
            cursor[3] = 0x80;
            cursor[4] = zgs_console_to_uint((shard->vertex[j][0].f + shard->center[0].f) * 16.0f);
            cursor[5] = zgs_console_to_uint((shard->vertex[j][1].f + shard->center[1].f) * 16.0f);
            cursor[6] = 0;
            cursor[7] = 0;
            cursor[8] = zgs_console_to_uint((x2_gifStateOriginX + shard->projected[j][0].f) * 16.0f - 8.0f);
            cursor[9] = zgs_console_to_uint((x2_gifStateOriginY + shard->projected[j][1].f) * 16.0f - 9.0f);
            /* The depth goes through a signed conversion, as in the original: a negative z wraps. */
            cursor[10] = (u32)(int)shard->projected[j][2].f + 0xFF0000;
            cursor[11] = 0;
            cursor += GIF_COLOR_VERTEX_WORDS;
            vertexCount++;
        }
        gifDrawCentred = 1;
        gif_state_emit_color_uv_triangles(gifStateVertexWords, vertexCount);
        gifDrawCentred = 0;
    }

    gif_break_emit_clear_texture(x2_sRender.vram.texture_base);
    gif_break_emit_shrink_display(x2_sRender.vram.texture_base, x2_sRender.display_buffer_base);

    for (i = 1; i < 9; i++) {
        int offset[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};

        gif_break_emit_glow_state();
        for (j = 0; j < 4; j++) {
            gif_break_emit_glow_sprite(offset[j][0] * i, offset[j][1] * i, offset[j][0] * i + 175,
                                       offset[j][1] * i + 153);
        }
    }

    finalAlpha = 0x40;
    gif_break_emit_add_glow(x2_sRender.display_buffer_base, x2_sRender.vram.texture_base);

    /* in the second half of the effect the final blend fades in with the ratio */
    if (!(drawRatio > 0.5)) {
        finalAlpha = zgs_console_to_uint(drawRatio * 64.0f * 2.0f);
    }
    gif_break_emit_blend_draw_page(x2_sRender.display_buffer_base, x2_sRender.draw_buffer_base, finalAlpha);

    if (!finished && (0.5f < x2_gifStatus.ratio || x2_gifStatus.subWindow[0] != 0)) {
        x2_gifStatus.ratio -= x2_gifStatus.ratioStep;
    }
}

/* The original waited here until the graphics chip had finished all drawing queued so far. The draws of the frame
 * keep their order, so the copy that follows sees them without waiting. */
static void gif_state_wait_drawing_done(void) {}

void x2_gifStateClearDepthAndFlip(void) {
    gif_state_wait_drawing_done();
    x2_xglRenderClearDepth();
    x2_xglRenderCopyDisp2Flip();
}

/*
 * GIF state packet. gifStateNumPacket (numPacket) counts the register pairs queued in
 * gifStatePacket; entry 0 is the GIF tag word, the pairs follow in packed mode (A+D).
 * The assert text "numPacket < (STATEPACKET_MAX - 1)" names both.
 */
static int gifStateNumPacket;
static GifStateQword gifStatePacket[128];

/* GIF tag words: end-of-packet flag in the low word, one register descriptor (NREG = 1) in word 1. */
#define GIF_TAG_EOP 0x8000
#define GIF_TAG_NREG_1 0x10000000

/* Empties the queue and writes the tag header: one register per loop, A+D descriptor. */
void x2_gifStateReset(void) {
    gifStateNumPacket = 0;
    gifStatePacket[0].word[0] = GIF_TAG_EOP;
    gifStatePacket[0].word[1] = GIF_TAG_NREG_1;
    gifStatePacket[0].word[2] = GIF_AD;
    gifStatePacket[0].word[3] = 0;
}

/* The assert text and the file name of the packet queue asserts. */
const char x2_gifStatePacketAssert[40] = "numPacket < (STATEPACKET_MAX - 1)";
const char x2_gifStateSourceFile[24] = "../gifState.euc.c";

/* The queue size the assert names: numPacket < (STATEPACKET_MAX - 1). */
#define STATEPACKET_MAX 0x80

/* Queues the A+D pair (gifAddress, gifData) as the next quadword of gifStatePacket (asserts while the
 * packet is not full). */
void x2_gifStateAddReg(int gifAddress, u64 gifData) {
    if ((unsigned int)gifStateNumPacket >= STATEPACKET_MAX - 1) {
        x2_assertFailed(x2_gifStatePacketAssert, x2_gifStateSourceFile, 37);
    }
    gifStateNumPacket++;
    gifStatePacket[gifStateNumPacket].pair[0] = gifData;
    gifStatePacket[gifStateNumPacket].pair[1] = gifAddress;
}

/* Queues four raw words as one quadword of gifStatePacket (asserts while the packet is not full). */
void x2_gifStateAddRawQword(u32 word0, u32 word1, u32 word2, u32 word3) {
    if ((unsigned int)gifStateNumPacket >= STATEPACKET_MAX - 1) {
        x2_assertFailed(x2_gifStatePacketAssert, x2_gifStateSourceFile, 50);
    }
    gifStateNumPacket++;
    gifStatePacket[gifStateNumPacket].word[0] = word0;
    gifStatePacket[gifStateNumPacket].word[1] = word1;
    gifStatePacket[gifStateNumPacket].word[2] = word2;
    gifStatePacket[gifStateNumPacket].word[3] = word3;
}

/*
 * The register state the queue left: the original sent the queue to the graphics chip as one transfer (the tag, then
 * one register write per quadword). The writes the queue's users make (TiWater.c) only set state for the draws that
 * follow them, so they are kept here as values of a state (x2_gifStateQueuedState) for those draws to take.
 */
static struct {
    int valid;
    u64 alpha;
    u64 test;
    u64 tex0;
    u64 tex1;
    u64 frame;
    u64 zbuf;
    int fba;
} gifQueued;

static void gif_state_emit_register_queue(const GifStateQword *queue, int count) {
    int i;

    for (i = 1; i < count; i++) {
        u64 data = queue[i].pair[0];

        switch ((int)queue[i].pair[1]) {
        case GS_ALPHA_1: gifQueued.alpha = data; break;
        case GS_TEST_1: gifQueued.test = data; break;
        case GS_TEX0_1: gifQueued.tex0 = data; break;
        case GS_TEX1_1: gifQueued.tex1 = data; break;
        case GS_FRAME_1: gifQueued.frame = data; break;
        case GS_ZBUF_1: gifQueued.zbuf = data; break;
        case GS_FBA_1: gifQueued.fba = (int)(data & 1); break;
        default: break;
        }
    }
    gifQueued.valid = 1;
}

int x2_gifStateQueuedState(ZrState *state) {
    u64 a = gifQueued.alpha;
    unsigned int frameMask;
    int slot = -1;
    int page;

    if (!gifQueued.valid) {
        return 0;
    }
    /* The target: the page at the frame register's base. */
    page = x2_gsPageOfBase((unsigned int)(gifQueued.frame & 0x1FF));
    if (page < 0 || !x2_gsPageTarget(page)) {
        return 0;
    }
    /* The texture: a page of the picture read through its capture, else a texture set uploaded. */
    page = x2_gsPageOfBase((unsigned int)((gifQueued.tex0 & 0x3FFF) >> 5));
    if (page >= 0) {
        slot = x2_gsPageTexture(page);
    }
    x2_gsPageState(state, slot, (int)((gifQueued.tex0 >> 34) & 1), (int)((gifQueued.tex1 >> 5) & 1));
    if (page < 0) {
        x2_draw_texture_word(state, gifQueued.tex0, 0, 0);
        x2_draw_filter(state, (int)((gifQueued.tex1 >> 5) & 1));
    }
    x2_draw_blend(state, (int)(a & 3), (int)((a >> 2) & 3), (int)((a >> 4) & 3), (int)((a >> 6) & 3),
                  (int)((a >> 32) & 0xFF));
    x2_draw_test_word(state, (u32)gifQueued.test);
    x2_draw_depth_write(state, !((gifQueued.zbuf >> 32) & 1));
    frameMask = (unsigned int)(gifQueued.frame >> 32);
    state->color_mask = (uint8_t)(((frameMask & 0x00FFFFFFu) != 0x00FFFFFFu ? ZR_WRITE_RGB : 0) |
                                  ((frameMask & 0xFF000000u) != 0xFF000000u ? ZR_WRITE_A : 0));
    state->mask_write = gifQueued.fba ? ZR_MASK_SET : ZR_MASK_KEEP;
    return 1;
}

/* Sends the queued pairs (tag + pairs) and empties the queue; an empty queue sends nothing. */
void x2_gifStateFlush(void) {
    int count;
    int tag;

    count = gifStateNumPacket;
    tag = count | GIF_TAG_EOP;
    if (count != 0) {
        gifStatePacket[0].word[0] = tag;
        gif_state_emit_register_queue(gifStatePacket, count + 1);
        gifStateNumPacket = 0;
    }
}

/* GS TEXFLUSH with no data. */
void x2_gifStateTexFlush(void) {
    x2_gifStateAddReg(GS_TEXFLUSH, 0);
}

/* GS ALPHA_1: (Cs - Cd) * FIX + Cd with a fixed alpha. */
void x2_gifStateSetAlphaFix(int fixedAlpha) {
    x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, fixedAlpha));
}

/* Sets the drawing scissor rectangle (SCISSOR_1). */
void x2_gifStateSetScissor(int minX, int minY, int maxX, int maxY) {
    x2_gifStateAddReg(GS_SCISSOR_1, GS_SET_SCISSOR(minX, maxX, minY, maxY));
}

/* GS ZBUF_1 at page 0 with the Z format code 0x31 in the PSM field. */
void x2_gifStateSetZBufFormat(void) {
    x2_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, 0x31, 0));
}

/* Sets the direction vector of the camera quad effect (a quadword copy into gifStatus.mulColor). */
void x2_nmlModelSetMulColor(Vector4 *color) {
    QuadwordCopy(&x2_gifStatus.mulColor, color);
}

/* Sets the alpha type and the alpha value of the effect (gifStatus +0x0C/+0x10). */
void x2_gifStateSetEffectAlpha(int alphaType, int alpha) {
    x2_gifStatus.effectAlphaType = alphaType;
    x2_gifStatus.effectAlpha = alpha;
}

/* Sets the ratio step of the effect: the draw functions lower the ratio by it each frame. */
void x2_gifStateSetDecrease(f32 decrease) {
    x2_gifStatus.ratioStep = decrease;
}

/* Sets the centre of the effect (gifStatus +0x04/+0x08). */
void x2_gifStateSetCenter(int centerX, int centerY) {
    x2_gifStatus.centerX = centerX;
    x2_gifStatus.centerY = centerY;
}

/* Stores the Z of the camera quad (gifStatus +0x1C). */
void x2_gifStateSetDepth(int value) {
    x2_gifStatus.depth = value;
}

/* Selects the source page of the effect texture: 0 is the display page, 1 the draw page (gifStateSetupContext). */
void x2_gifStateSetFbp(int fbp) {
    x2_gifStatus.fbp = fbp;
}

/* Stores the blur amount of the effect. */
void x2_gifStateSetBlur(int blur) {
    x2_gifStatus.blur = blur;
}

void x2_nmlModelUseSubWindow(unsigned int index, int enabled) {
    if (index < NML_WINDOW_COUNT) {
        x2_gifStatus.subWindow[index] = enabled;
    }
}

void x2_nmlModelSetSubWindowValue(u32 index, f32 value) {
    if (index < 4U) {
        x2_gifStatus.subWindowValue[index] = value;
    }
}

/* The draw function of each effect mode. */
extern GifEffectDraw x2_gifStateEffectDraws[];

/* Selects one of the seven GIF effects: its draw function becomes the effect hook, the state word and a
 * full ratio. */
void x2_gifStateSetMode(int mode) {
    if (mode < GIF_EFFECT_COUNT) {
        x2_gifStatus.state = mode;
        gifStateModeHook = x2_gifStateEffectDraws[mode];
        x2_gifStatus.ratio = 1.0f;
    }
}

/*
 * PORT: the effect of the mode in a loop that advances by pieces. Its draw reads the picture as it is (it copies the
 * shown page into the work page and draws it back moved, blurred or faded) and then lowers its ratio and draws from
 * the game's generator. The picture of the logic frame draws it as the original did and keeps the state it drew
 * from; each picture between two logic frames draws it again from that state over its own picture, and the state
 * the logic frame left comes back after it. A kept copy of the logic frame's draws would draw its page copies as
 * plain sprites and darken the pictures between.
 */
static GifStatusBlock gifModeKeptStatus;
static unsigned long long gifModeKeptRandom;
static f32 gifModeKeptBlurMinScale;
static GifEffectDraw gifModeKeptHook;
static f32 gifModeKeptFromRatio;
static uint64_t gifModeKeptLogic = ~(uint64_t)0;

void x2_gifStateModeDraw(XglPacket *packet) {
    const GifEffectDraw hook = (GifEffectDraw)gifStateModeHook;
    GifStatusBlock status;
    unsigned long long random;
    f32 blurMinScale;

    if (!x2_StepDrawRun) {
        if (!zstep_active()) {
            if (hook != 0) {
                hook(packet);
            }
            return;
        }
        {
            const uint64_t logic = x2_xglStepPictureLogicFrame();
            f32 fromRatio = x2_gifStatus.ratio;

            if (gifModeKeptLogic != ~(uint64_t)0 && gifModeKeptLogic + 1 == logic && gifModeKeptHook == hook &&
                x2_gifStatus.ratio <= gifModeKeptStatus.ratio) {
                fromRatio = gifModeKeptStatus.ratio;
            }
            gifModeKeptStatus = x2_gifStatus;
            gifModeKeptRandom = x2_xglRandStateGet();
            gifModeKeptBlurMinScale = x2_gifBlurMinScale;
            gifModeKeptHook = hook;
            gifModeKeptFromRatio = fromRatio;
            gifModeKeptLogic = logic;

            if (hook == 0) {
                return;
            }
            if (x2_StepShown >= 1.0f || fromRatio == x2_gifStatus.ratio) {
                hook(packet);
                return;
            }
            /* Advance live state and RNG identically to 30 fps without emitting draws, then draw at the
             * interpolated ratio from the snapshot and restore live post-step state. */
            x2_frame_mute(1);
            hook(packet);
            x2_frame_mute(0);

            status = x2_gifStatus;
            random = x2_xglRandStateGet();
            blurMinScale = x2_gifBlurMinScale;

            x2_gifStatus = gifModeKeptStatus;
            x2_gifStatus.ratio = fromRatio + (gifModeKeptStatus.ratio - fromRatio) * x2_StepShown;
            x2_xglRandStateSet(gifModeKeptRandom);
            x2_gifBlurMinScale = gifModeKeptBlurMinScale;
            hook(packet);

            x2_gifStatus = status;
            x2_xglRandStateSet(random);
            x2_gifBlurMinScale = blurMinScale;
            return;
        }
    }
    if (hook == 0 || hook != gifModeKeptHook) {
        return;
    }
    status = x2_gifStatus;
    random = x2_xglRandStateGet();
    blurMinScale = x2_gifBlurMinScale;

    x2_gifStatus = gifModeKeptStatus;
    if (zstep_active() && x2_StepShown < 1.0f && gifModeKeptFromRatio != gifModeKeptStatus.ratio) {
        x2_gifStatus.ratio = gifModeKeptFromRatio + (gifModeKeptStatus.ratio - gifModeKeptFromRatio) * x2_StepShown;
    }
    x2_xglRandStateSet(gifModeKeptRandom);
    x2_gifBlurMinScale = gifModeKeptBlurMinScale;
    hook(packet);

    x2_gifStatus = status;
    x2_xglRandStateSet(random);
    x2_gifBlurMinScale = blurMinScale;
}

void x2_gifStateClearModeHook(void) {
    gifStateModeHook = 0;
}

void x2_gifStateClearScreenAndMessages(void) {
    x2_pxySkipOverlayDraw();
    x2_gifStateClearDepthAndFlip();
    x2_msgStateReset();
}

/* Starts the screen effect: full effect alpha, the decrease rate, source page 1 (draw page), the sub window off,
 * the break shard hook, state GIF_EFFECT_BREAK_SHARDS and ratio 1, then shows panel entry 0x151 at x 0x151, y 0x4E
 * (msg_state.c's msgPanelShowDefault shows the same entry at y 8). */
void x2_gifStateEnableEffect(void) {
    gifEffectKept = 0;
    x2_pxySkipOverlayDraw();
    x2_gifStateSetEffectAlpha(0, 0x80);
    x2_gifStateSetDecrease(0.01334f);
    x2_gifStateSetFbp(1);
    x2_nmlModelUseSubWindow(0, 0);
    x2_gifStatus.state = GIF_EFFECT_BREAK_SHARDS;
    x2_gifStatus.ratio = 1.0f;
    x2_gifStateEffectHook[0] = x2_gifStateDrawBreakShards;
    x2_msgPanelShow(0x151, 0x4E);
}

void x2_nmlModelEnableSubWindow0(void) {
    x2_nmlModelUseSubWindow(0U, 1);
}

int x2_gifStateEffectReady(void) {
    if (x2_gifStateEffectHook[0] != 0 && x2_gifStatus.state == GIF_EFFECT_BREAK_SHARDS) {
        if (!(0.5f <= x2_gifStatus.ratio)) {
            return 1;
        }
        return 0;
    }
    return 1;
}

/* PORT: the encounter's break effect is drawn: it draws the picture before into the next, so the
 * battle's loop ends whole logic frames while it plays. */
int x2_gifStateBreakEffectLive(void) {
    return x2_gifStateEffectHook[0] == x2_gifStateDrawBreakShards;
}

void x2_gifStateDisableEffect(void) {
    gifEffectKept = 0;
    x2_gifStatus.ratio = 0.0f;
    x2_gifStateEffectHook[0] = 0;
}

/* The colour of the white screen effect (RGB). */
#define GIF_STATE_WHITE 0xFFFFFF

/* Starts the white screen effect for an actor and sets up its move state (XenoActorUpdateClipSweep, state 3). */
void x2_gifStateStartWhiteShake(struct XenoActor *actor) {
    x2_gifStateSetDepth(GIF_STATE_WHITE);
    x2_gifStateSetCenter(0x100, 0xE0);
    x2_gifStateSetEffectAlpha(0, 100);
    x2_gifStateSetDecrease(0.006f);
    x2_gifStateSetFbp(1);
    x2_gifStateSetBlur(1);
    x2_nmlModelUseSubWindow(0, 0);
    x2_nmlModelUseSubWindow(1, 0);
    x2_gifStateSetMode(GIF_EFFECT_RADIAL_BLUR);
    actor->sweepPhase = -0.6f;
    actor->clipPlaneValue = 3.019999f;
    actor->sweepSpeed = 0.6f;
    actor->clipPlaneCount = 4;
    actor->clipPlaneValue3 = 1.0f;
    actor->moveState = 3;
}

extern int x2_gifStateDrawHookSuppressed;

void x2_gifStateSuppressDrawHook(void) {
    x2_gifStateDrawHookSuppressed = 1;
}

/* The draw hook is slot 1 of the final packet callbacks of x2_sRender (+0x28 in the original). */
#define gifStateDrawHook (x2_sRender.final_packet_callback[1])

void x2_gifStateUpdateDrawHook(void) {
    if (x2_StepDrawRun) {
        return;
    }
    if (x2_pxyGlowPendingGet() != 0 && x2_gifStateDrawHookSuppressed == 0) {
        gifStateDrawHook = x2_gifStateDrawBlurFrame;
        return;
    }
    x2_gifStateDrawHookSuppressed = 0;
    gifStateDrawHook = 0;
}

/* .data of this file, in address order. The original's packet setup data and tag templates between these
 * objects are described at the emit functions that replace them. */
int x2_gifStateOriginX = 0x700;
int x2_gifStateOriginY = 0x720;
u32 x2_gifStateReservedWords[2] = {0, 0};
int x2_gifStateRingCount = 0x5A;
f32 x2_gifBlurMinScale = 0.8f;
int x2_gifStateGridStep = 0xA;
int x2_gifStateBlurDivisor = 3;
int x2_gifCopyWidth = 0xCC;
int x2_gifCopyHeight = 0xB3;
int x2_gifStateBlurOffset = 1;
int x2_gifStateReservedPad[2] = {0, 0};
signed char x2_gifBreakFaceBlueTable[8] = {-128, -16, -96, -96, -64, -64, -32, -32};
GifEffectDraw x2_gifStateEffectDraws[16] = {x2_gifStateDrawRadialBlur, x2_gifStateDrawRing,     x2_gifStateDrawCameraQuad,
                                         x2_gifStateDrawJitterGrid, x2_gifStateDrawFadeQuad, x2_gifStateDrawBreakShards,
                                         x2_gifStateDrawNone};
GifStatusBlock x2_gifStatus = {0};
int x2_gifStateDrawHookSuppressed = 0;
int x2_gifStateSpareFlag = 0;
