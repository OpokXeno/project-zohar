#include "common.h"
#include "shared.h"
#include "main/pxy_packet_state.h"
#include "main/gr_screen.h"
#include "main/xgl_camera.h"
#include "x2_draw.h"
#include "x2_frame.h"
#include "main/step_loop.h"
#include "main/xgl_thread.h"

/*
 * The functions below set drawing registers or draw full-screen sprites. In the original each one opened a packet of
 * the direct queue, added register writes and sent it. Positions in the original were in its drawing space, 12.4 fixed
 * point, where the screen's top left corner (0, 0) is (0x7000, 0x7200). Frame and texture bases are in 2048-word pages.
 *
 * The three picture buffers of the original become, in the port: the frame being built (the page drawn and the page
 * shown alike), the capture slot X2_FRAME_CAPTURE_FLIP (the work page as a copy of the picture, xgl_render.c) and,
 * while the game draws into the work page itself, the auxiliary target of the render services (zr_target_aux_begin),
 * which the screen sprite then samples.
 */

/* The render frame is 512x448 pixels; frame widths count 64-pixel units, so 512 pixels is 8. */
#define GR_FRAME_WIDTH 512
#define GR_FRAME_HEIGHT 448
#define GR_FRAME_WIDTH_PAGES 8

/* What the work page holds. */
enum {
    GR_WORK_CAPTURE = 0, /* the capture slot, darkened grWork.darken times by grFillFrame */
    GR_WORK_AUX = 1      /* what the game drew into it, in the auxiliary target */
};

/* The most darkening steps that change anything: 15 steps of 17 take every channel to 0. */
#define GR_DARKEN_MAX 16
/* grFillFrame takes this much from each channel: 0x80 * 17 / 128. */
#define GR_DARKEN_FIX 17

static struct {
    int source;         /* GR_WORK_ */
    int darken;         /* grFillFrame steps over the capture */
    int aux_open;       /* the draws go to the work page */
    uint32_t aux_frame; /* x2_frame_drawn() when aux_open was set */
} grWork;

static int grAuxOpen(void) {
    if (grWork.aux_open && grWork.aux_frame != x2_frame_drawn()) {
        grWork.aux_open = 0;
    }
    return grWork.aux_open;
}

/* The scissor register of the original, for the 2D draws that apply it (x2_grScissorApply). */
static struct {
    int set;      /* 0: the whole frame */
    int rows_only; /* the columns cover the whole frame: only the rows are limited */
    int x0, x1, y0, y1;
} grScissor;

void x2_grScissorRecord(int x0, int x1, int y0, int y1) {
    int whole_x = x0 <= 0 && x1 >= GR_FRAME_WIDTH - 1;
    int whole_y = y0 <= 0 && y1 >= GR_FRAME_HEIGHT - 1;

    grScissor.set = !(whole_x && whole_y);
    grScissor.rows_only = whole_x;
    grScissor.x0 = x0;
    grScissor.x1 = x1;
    grScissor.y0 = y0;
    grScissor.y1 = y1;
}

void x2_grScissorApply(ZrState *state) {
    int extend;

    if (!grScissor.set) {
        state->scissor_enable = 0;
        return;
    }
    if (grScissor.rows_only) {
        /* Columns over the whole frame reach both sides of a wider picture under any anchor. */
        extend = grAuxOpen() ? 0 : x2_frame_picture_width() - GR_FRAME_WIDTH;
        if (extend < 0)
            extend = 0;
        x2_draw_scissor(state, -extend, GR_FRAME_WIDTH - 1 + extend, grScissor.y0, grScissor.y1);
    } else {
        x2_draw_scissor(state, grScissor.x0, grScissor.x1, grScissor.y0, grScissor.y1);
    }
}

/*
 * The frame later drawing goes to: frameBase in pages, width_pages in 64 pixels, pixel format psm. The work page sends
 * the draws that follow to the auxiliary target of 512 x 448 pixels, which starts empty (the work page was cleared
 * after it was chosen, grResetRenderState); any other page sends them to the frame being built again.
 */
static void grEmitFrame(int frameBase, int width_pages, int psm) {
    ZrFrame *frame = x2_frame_current();

    (void)width_pages;
    (void)psm;
    if (frame == 0) {
        return;
    }
    if (frameBase == x2_sRender.vram.work_buffer_base) {
        if (!grAuxOpen()) {
            zr_target_aux_begin(frame, GR_FRAME_WIDTH, GR_FRAME_HEIGHT);
            grWork.aux_open = 1;
            grWork.aux_frame = x2_frame_drawn();
        }
        grWork.source = GR_WORK_AUX;
    } else if (grAuxOpen()) {
        zr_target_aux_end(frame);
        grWork.aux_open = 0;
    }
}

/* Sets the drawing frame to the work page (sRender.vram.work_buffer_base), 512 pixels wide, PSMCT32. */
void x2_grSetFrameBase(void) {
    grEmitFrame(x2_sRender.vram.work_buffer_base, GR_FRAME_WIDTH_PAGES, 0);
}

/* Sets the drawing frame to the display page of sRender, with the width (in 64-pixel units) and pixel format of the
 * render resolution. */
void x2_grSetRenderFrame(void) {
    grEmitFrame(x2_sRender.display_buffer_base, (s16)(x2_sRender.reso.frame_width / 64), x2_sRender.reso.frame_psm);
}

void x2_grResetRenderState(void) {
    x2_xglPacketInitVuState();
    x2_nmlPacketAddScreenClear(x2_sRender.vram.work_buffer_base, 0xF);
}

/*
 * The work page drawn over the whole screen: depth test always passing, no depth write, texels (1, 1) to (511, 447)
 * bilinearly filtered and clamped to the page, over the pixels (1, 1) to (511, 447) with the corners moved out by
 * expand sixteenths of a pixel, modulated by grey 0x80 with the texture's alpha, and added to the picture by the fixed
 * amount alpha (Cs * FIX + Cd). textureBase is the work page.
 */
static void grEmitScreenSprite(int textureBase, int expand, unsigned char alpha) {
    ZrFrame *frame = x2_frame_current();
    ZrState state;

    (void)textureBase;
    if (frame == 0) {
        return;
    }
    x2_draw_state(&state);
    x2_draw_test(&state, 0, 0, 0, 0, 0, 0, 1, 1);
    x2_draw_depth_write(&state, 0);
    x2_draw_blend(&state, 0, 2, 2, 1, alpha);
    x2_draw_filter(&state, 1);
    state.clamp_u = 1;
    state.clamp_v = 1;
    state.texture_alpha = 1;
    state.texture_function = ZR_TFX_MODULATE;
    if (grWork.source == GR_WORK_AUX) {
        X2DrawVertex corners[2];

        state.texture.kind = ZR_TEXTURE_AUX;
        memset(corners, 0, sizeof(corners));
        corners[0].x = 0x10 - expand;
        corners[0].y = 0x10 - expand;
        corners[0].u = 1 << 4;
        corners[0].v = 1 << 4;
        corners[1].x = (GR_FRAME_WIDTH - 1) * 16 + expand;
        corners[1].y = (GR_FRAME_HEIGHT - 1) * 16 + expand;
        corners[1].u = (GR_FRAME_WIDTH - 1) << 4;
        corners[1].v = (GR_FRAME_HEIGHT - 1) << 4;
        corners[0].rgba = corners[1].rgba = 0x80808080u;
        x2_draw_primitives(&state, X2_DRAW_SPRITES, corners, 2, GR_FRAME_WIDTH, GR_FRAME_HEIGHT);
    } else {
        /* The work page as a copy of the whole picture: drawn back over it, moved by the same amounts. */
        ZrFxRect rect;

        state.anchor = ZR_ANCHOR_COVER;
        rect.x0 = 0x10 - expand;
        rect.y0 = 0x10 - expand;
        rect.x1 = (GR_FRAME_WIDTH - 1) * 16 + expand;
        rect.y1 = (GR_FRAME_HEIGHT - 1) * 16 + expand;
        rect.u0 = 1.0f / GR_FRAME_WIDTH;
        rect.v0 = 1.0f / GR_FRAME_HEIGHT;
        rect.u1 = (GR_FRAME_WIDTH - 1.0f) / GR_FRAME_WIDTH;
        rect.v1 = (GR_FRAME_HEIGHT - 1.0f) / GR_FRAME_HEIGHT;
        rect.rgba = 0x80808080u;
        rect.z = 0;
        zr_fx_draw_capture_rects(frame, X2_FRAME_CAPTURE_FLIP, &state, &rect, 1);
    }
}

/* grDrawScreenSprite(expand, alpha): the work page drawn over the whole 512x448 screen as one textured sprite,
   added with the fixed alpha. The corners move out by `expand` in 1/16 pixel. */
void x2_grDrawScreenSprite(int expand, unsigned char alpha) {
    grEmitScreenSprite(x2_sRender.vram.work_buffer_base, expand, alpha);
}

/* grDrawScreenFade(fade): fade in -0x80..0x80. The sprite grows by 2^24 / (0x800 - fade) - 0x2000 and its alpha
   is (0x80 - |fade|)^2 >> 7, so it is unexpanded and opaque at 0 and vanishes at +-0x80. */
void x2_grDrawScreenFade(int fade) {
    int mag;
    int expand;

    if (fade < -128) {
        fade = -128;
    }
    if (fade > 128) {
        fade = 128;
    }
    mag = fade < 0 ? -fade : fade;
    expand = 0x1000000 / (2048 - fade) - 0x2000;
    /* the same variable carries the clamped fade and then the alpha base */
    fade = (128 - mag) & 0xff;
    x2_grDrawScreenSprite(expand, fade * fade >> 7);
}

/* The darkening of the work page by grFillFrame, drawn over the picture: steps sprites over the whole screen that
 * take GR_DARKEN_FIX from each channel ((0 - Cs) * FIX + Cd with Cs grey 0x80). */
static void grDrawDarken(int steps) {
    ZrState state;
    const float shown = x2_StepShown;
    int i;

    x2_draw_state(&state);
    x2_draw_test(&state, 0, 0, 0, 0, 0, 0, 1, 1);
    x2_draw_depth_write(&state, 0);
    x2_draw_blend(&state, 2, 0, 2, 1, GR_DARKEN_FIX);
    state.anchor = ZR_ANCHOR_FILL;
    /* PORT: a picture at the part r of a logic frame of a loop of pieces shows the step of this logic frame r of the
     * way: the last sprite takes r of GR_DARKEN_FIX. */
    for (i = 0; i < steps; i++) {
        if (i == steps - 1 && shown < 1.0f) {
            const int fix = x2_StepShownBetween(0, GR_DARKEN_FIX, shown);

            if (fix <= 0) {
                break;
            }
            x2_draw_blend(&state, 2, 0, 2, 1, fix);
        }
        x2_draw_fill(&state, 0, 0, GR_FRAME_WIDTH, GR_FRAME_HEIGHT, 0, 0x80808080u);
    }
}

/* PORT: the work page drawn over the picture as the last copy from it drew it (grEmitCopyFrame), at the part of the
 * logic frame that the picture shows: the draw run of a loop whose picture is the darkened work page. */
static void grWorkDrawAgain(void) {
    ZrFrame *frame = x2_frame_current();

    if (frame != 0 && grWork.source == GR_WORK_CAPTURE) {
        zr_fx_draw_capture(frame, X2_FRAME_CAPTURE_FLIP, 0, 0, 0x80808080u);
        grDrawDarken(grWork.darken);
    }
}

void x2_grDarkenLoopFinish(void) {
    x2_StepLoopFinish(grWorkDrawAgain);
}

void x2_grDarkenFrameBegin(void) {
    while (!x2_StepLoopFrameBegin()) {
        x2_StepLoopDrawRunBegin();
        grWorkDrawAgain();
        x2_StepLoopDrawRunEnd();
    }
}

/*
 * The copy of the whole 512 x 448 frame from the page srcBase to the page dstBase (psm the pixel format of both).
 * A copy into the work page captures the picture as drawn so far into X2_FRAME_CAPTURE_FLIP. A copy from the work
 * page draws it over the whole picture: the capture with its darkening steps, or what the game drew into the work page.
 * The page drawn and the page shown are both the frame being built, so a copy between them has nothing to do.
 */
static void grEmitCopyFrame(int dstBase, int srcBase, int psm) {
    ZrFrame *frame = x2_frame_current();
    int work = x2_sRender.vram.work_buffer_base;

    (void)psm;
    if (frame == 0 || dstBase == srcBase) {
        return;
    }
    if (dstBase == work) {
        if (grAuxOpen()) {
            zr_target_aux_end(frame);
            grWork.aux_open = 0;
        }
        zr_target_capture(frame, X2_FRAME_CAPTURE_FLIP);
        grWork.source = GR_WORK_CAPTURE;
        grWork.darken = 0;
    } else if (srcBase == work) {
        if (grWork.source == GR_WORK_AUX) {
            ZrState state;
            X2DrawVertex corners[2];

            x2_draw_state(&state);
            x2_draw_test(&state, 0, 0, 0, 0, 0, 0, 1, 1);
            x2_draw_depth_write(&state, 0);
            state.texture.kind = ZR_TEXTURE_AUX;
            state.texture_alpha = 1;
            state.texture_function = ZR_TFX_DECAL;
            memset(corners, 0, sizeof(corners));
            corners[1].x = GR_FRAME_WIDTH << 4;
            corners[1].y = GR_FRAME_HEIGHT << 4;
            corners[1].u = GR_FRAME_WIDTH << 4;
            corners[1].v = GR_FRAME_HEIGHT << 4;
            corners[0].rgba = corners[1].rgba = 0x80808080u;
            x2_draw_primitives(&state, X2_DRAW_SPRITES, corners, 2, GR_FRAME_WIDTH, GR_FRAME_HEIGHT);
        } else {
            zr_fx_draw_capture(frame, X2_FRAME_CAPTURE_FLIP, 0, 0, 0x80808080u);
            grDrawDarken(grWork.darken);
        }
    }
}

/* grCopyFrame(dstBase, srcBase): copies the 512x448 frame at the source frame base to the destination frame base. */
void x2_grCopyFrame(u16 dstBase, u16 srcBase) {
    grEmitCopyFrame(dstBase, srcBase, x2_sRender.reso.frame_psm);
}

/*
 * The work page darkened by GR_DARKEN_FIX in each channel: the original drew a flat sprite over the whole frame,
 * (0 - Cs) * FIX + Cd with Cs grey 0x80 and FIX 17, depth test always passing. The work page is the capture of the
 * picture here, so the step is counted and drawn with the capture when it is copied back (grEmitCopyFrame); the
 * auxiliary target that grSetFrameBase opened for it is not used.
 */
static void grEmitFillFrame(void) {
    ZrFrame *frame = x2_frame_current();

    if (frame != 0 && grAuxOpen()) {
        zr_target_aux_end(frame);
        grWork.aux_open = 0;
    }
    grWork.source = GR_WORK_CAPTURE;
    if (grWork.darken < GR_DARKEN_MAX) {
        grWork.darken++;
    }
}

/* grFillFrame: sets the frame base, then draws one flat blended sprite over the whole 512x448 frame, and finally sets
   the render frame through grSetRenderFrame. */
void x2_grFillFrame(void) {
    x2_grSetFrameBase();
    grEmitFillFrame();
    x2_grSetRenderFrame();
}

/* The scissor of the draws that follow: the columns x0..x1 and the rows y0..y1, inclusive (x2_grScissorApply). */
static void grEmitScissor(int x0, int x1, int y0, int y1) {
    x2_grScissorRecord(x0, x1, y0, y1);
}

/* grResetScissor: the scissor of the whole 512x448 frame, (0, 0) to (511, 447). */
void x2_grResetScissor(void) {
    grEmitScissor(0, GR_FRAME_WIDTH - 1, 0, GR_FRAME_HEIGHT - 1);
}

/* grSetScissor(x0, y0, x1, y1): the scissor from the two corners, each ordered and clamped to the frame
   (0..511 and 0..447). */
void x2_grSetScissor(int x0, int y0, int x1, int y1) {
    int swapX = x0;
    int swapY;

    if (x1 < x0) {
        x0 = x1;
        x1 = swapX;
    }
    swapY = y0;
    if (y1 < y0) {
        y0 = y1;
        y1 = swapY;
    }
    if (x0 < 0) {
        x0 = 0;
    }
    if (y0 < 0) {
        y0 = 0;
    }
    if (x1 >= GR_FRAME_WIDTH) {
        x1 = GR_FRAME_WIDTH - 1;
    }
    if (y1 >= GR_FRAME_HEIGHT) {
        y1 = GR_FRAME_HEIGHT - 1;
    }
    grEmitScissor(x0, x1, y0, y1);
}

/* The scissor of the font draws that follow, set at its place among them: the columns x0..x1 and the rows y0..y1,
 * inclusive (x2_grScissorApply). */
static void grEmitFontScissor(FontDrawCursor *cursor, int x0, int x1, int y0, int y1) {
    (void)cursor;
    x2_grScissorRecord(x0, x1, y0, y1);
}

/* ScissorSet(cursor, rect): the xglFontPrintExtFunc callback that sets the scissor of the font drawing from the four
   ints of rect (x0, y0, x1, y1), ordered and clamped to sRender's frame width and height. */
void x2_ScissorSet(FontDrawCursor *cursor, void *argument) {
    ScissorRect *rect = argument;
    int x0 = rect->x0;
    int y0 = rect->y0;
    int x1 = rect->x1;
    int y1 = rect->y1;

    if (x1 < x0) {
        x1 = x0;
    }
    if (y1 < y0) {
        y1 = y0;
    }
    if (x0 < 0) {
        x0 = 0;
    } else if (x0 >= x2_sRender.reso.frame_width) {
        x0 = x2_sRender.reso.frame_width;
    }
    if (y0 < 0) {
        y0 = 0;
    } else if (y0 >= x2_sRender.reso.frame_height) {
        y0 = x2_sRender.reso.frame_height;
    }
    if (x1 >= x2_sRender.reso.frame_width) {
        x1 = x2_sRender.reso.frame_width;
    } else if (x1 < 0) {
        x1 = 0;
    }
    if (y1 >= x2_sRender.reso.frame_height) {
        y1 = x2_sRender.reso.frame_height;
    } else if (y1 < 0) {
        y1 = 0;
    }
    grEmitFontScissor(cursor, x0, x1 - 1, y0, y1 - 1);
}
