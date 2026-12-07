/*
 * The picture's pages for the screen passes of the model library and the effects (Episode II's gs_queue.c keeps the
 * same code with its queue of 2D primitives, which Episode III does not have).
 */
#include "common.h"
#include "x3_gs_page.h"
#include "x3_frame.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "zohar/zlog.h"
#include "zohar/zr.h"

extern XglRenderStateBlock x3_gRenderStateBlock;

/* ---- The picture's pages ----
 *
 * The original kept three pictures of 512 x 448 in picture memory and its effects drew them into
 * each other: the page the frame is drawn into (the display page of the render state, 0 in the
 * draw records), the other picture buffer (1), which still holds the frame before, and the work
 * page (2); the glow and break effects also drew reduced copies into the start of texture memory
 * (3 here). The render services have one game target and capture slots: page 0 read as a texture
 * is a capture of the target made just before the draw, page 1 the picture as the effects left it
 * in the frame before (x3_gsPageKeepLast), pages 2 and 3 capture slots of their own. To draw into
 * page 2 or 3, the frame is kept in a capture (page 0 read as a texture while another page is the
 * target) and the draws go into the page's slot itself (zr_target_page_begin), with the game
 * target's depth and mask; the game target keeps the frame until page 0 is the target again. A
 * draw that reads the page it draws into reads a copy of it.
 *
 * A texture coordinate of a page is in texels of a 512 x 512 texture; a capture holds the
 * 512 x 448 picture (the whole width of a wider one), so v is divided by 448. The draws of the
 * effects are placed with ZR_ANCHOR_FILL, which spreads the original's 512 units over the whole
 * picture as the captures do, and at a higher internal resolution scale as areas of the picture
 * (ZrState.area_scaled), so that chains of copies keep their place.
 */
#define GS_PAGE_COUNT 4
#define GS_PAGE_WIDTH 512
#define GS_PAGE_HEIGHT 448

/* The capture slot of each page read as a texture. Page 0's slot also keeps the frame while
 * another page is the target. */
static int gsPageSlots[GS_PAGE_COUNT] = {X3_FRAME_CAPTURE_WORK, X3_FRAME_CAPTURE_LAST, X3_FRAME_CAPTURE_FLIP,
                                         X3_FRAME_CAPTURE_TEXTURE};
/* The page the game target holds now, and the frame (count of flips) it was made the target in. */
static int gsPageOpen;
static uint32_t gsPageOpenFlips;
/* Whether page 3 has been drawn into since the start. */
static int gsPageTextureFilled;
/* The frame in which each page was last drawn or copied into. */
static uint32_t gsPageDrawnFlips[GS_PAGE_COUNT] = {0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu};
/* The frame whose picture the slot of page 1 holds, and the last frame that read page 1. */
static uint32_t gsPageLastFlips = 0xFFFFFFFFu;
static uint32_t gsPageLastWanted = 0xFFFFFFFEu;

/*
 * PORT: page 1 is the picture of the logic frame before. The frames are counted in logic frames
 * (x3_frame_drawn_logic), and the last picture that a logic frame leaves is kept in a slot of its own
 * until the next logic frame begins to read, so that the draw runs between two logic frames
 * (x3_StepDrawRun) read the page that the logic frame read. At the original rate every frame is
 * a logic frame and the page is the frame before, as in the original.
 */
#define GS_PAGE_LAST_NONE 0xFFFFFFFFu
static int gsPageLastNextSlot = X3_FRAME_CAPTURE_LAST_NEXT;
static uint32_t gsPageLastNextFlips = GS_PAGE_LAST_NONE;
/*
 * PORT: the logic frame whose page 1 is a stand-in (the frame as it was when an effect first read it,
 * with no picture of the logic frame before kept), and the frame drawn that took it. The original
 * read its own picture there: each picture between two logic frames takes the frame as it is when
 * it first reads the page, so that the last picture of the logic frame is the original's.
 */
static uint32_t gsPageStandInFlips = GS_PAGE_LAST_NONE;
static uint32_t gsPageStandInDrawn = GS_PAGE_LAST_NONE;

static void gsPageLastTake(uint32_t flips) {
    int slot;

    if (gsPageLastNextFlips == GS_PAGE_LAST_NONE || gsPageLastNextFlips == flips) {
        return;
    }
    slot = gsPageSlots[X3_GS_PAGE_OTHER];
    gsPageSlots[X3_GS_PAGE_OTHER] = gsPageLastNextSlot;
    gsPageLastNextSlot = slot;
    gsPageLastFlips = gsPageLastNextFlips;
    gsPageLastNextFlips = GS_PAGE_LAST_NONE;
}

int x3_gsPageOfBase(unsigned int base) {
    if (base == x3_gRenderStateBlock.display_buffer_base) {
        return X3_GS_PAGE_FRAME;
    }
    if (base == x3_gRenderStateBlock.flip_base) {
        return X3_GS_PAGE_OTHER;
    }
    if (base == x3_gRenderStateBlock.work_buffer_base) {
        return X3_GS_PAGE_WORK;
    }
    if (base == x3_gRenderStateBlock.texture_base) {
        return X3_GS_PAGE_TEXTURE;
    }
    return -1;
}

/* A new frame starts with the frame as the target. */
static void gsPageSync(void) {
    if (gsPageOpen != X3_GS_PAGE_FRAME && gsPageOpenFlips != x3_frame_drawn()) {
        gsPageOpen = X3_GS_PAGE_FRAME;
    }
}

/* Draws a capture over the whole target as it is, colour and alpha, without touching depth or mask. */
static void gsPageShow(ZrFrame *frame, int slot) {
    ZrState state;

    zr_state_default(&state);
    state.depth_test = ZR_DEPTH_ALWAYS;
    state.depth_write = 0;
    state.texture_function = ZR_TFX_DECAL;
    state.texture_alpha = 1;
    zr_fx_draw_capture(frame, slot, &state, 0, 0x80808080u);
}

int x3_gsPageTarget(int page) {
    ZrFrame *frame = x3_frame_current();

    if (frame == 0 || page < 0 || page >= GS_PAGE_COUNT) {
        return 0;
    }
    gsPageSync();
    if (page == X3_GS_PAGE_OTHER) {
        static int reported;

        if (!reported) {
            reported = 1;
            zlog_write(zlog_channel("x3.draw"), ZLOG_WARN,
                       "a screen effect draws into the other picture buffer, which is left out");
        }
        return 0;
    }
    if (page == gsPageOpen) {
        return 1;
    }
    /* PORT: page 0 read as a texture while another page is the target reads this copy; every frame
     * that reads page 0 makes it again first, so it is left out when nothing of this frame reads it. */
    if (gsPageOpen == X3_GS_PAGE_FRAME) {
        zr_target_capture_for_frame(frame, gsPageSlots[X3_GS_PAGE_FRAME]);
    }
    /* PORT: the draws go into the page's slot (zr_target_page_begin) until page 0 is the target. */
    if (page == X3_GS_PAGE_FRAME) {
        zr_target_page_end(frame);
    } else {
        zr_target_page_begin(frame, gsPageSlots[page]);
    }
    if (page == X3_GS_PAGE_TEXTURE && !gsPageTextureFilled) {
        /* A page never drawn into is black. */
        ZrState state;
        Zr2dVertex corners[2];

        zr_state_default(&state);
        state.depth_write = 0;
        state.anchor = ZR_ANCHOR_PICTURE;
        zr_2d_set_state(frame, &state);
        memset(corners, 0, sizeof(corners));
        corners[1].x = zr_frame_picture_width(frame) * 16;
        corners[1].y = GS_PAGE_HEIGHT * 16;
        corners[0].q = corners[1].q = 1.0f;
        corners[0].fog = corners[1].fog = 255;
        zr_2d_sprite(frame, corners);
        gsPageTextureFilled = 1;
    }
    gsPageOpen = page;
    gsPageOpenFlips = x3_frame_drawn();
    gsPageDrawnFlips[page] = gsPageOpenFlips;
    return 1;
}

int x3_gsPageDrawnThisFrame(int page) {
    if (page < 0 || page >= GS_PAGE_COUNT) {
        return 0;
    }
    return gsPageDrawnFlips[page] == x3_frame_drawn();
}

int x3_gsPageTexture(int page) {
    ZrFrame *frame = x3_frame_current();
    uint32_t flips;

    if (frame == 0 || page < 0 || page >= GS_PAGE_COUNT) {
        return -1;
    }
    gsPageSync();
    flips = x3_frame_drawn();
    switch (page) {
    case X3_GS_PAGE_FRAME:
        if (gsPageOpen == X3_GS_PAGE_FRAME) {
            zr_target_capture(frame, gsPageSlots[X3_GS_PAGE_FRAME]);
        }
        break;
    case X3_GS_PAGE_OTHER:
        flips = x3_frame_drawn_logic();
        gsPageLastTake(flips);
        gsPageLastWanted = flips;
        if (gsPageLastFlips + 1 != flips && gsPageLastFlips != flips) {
            /* No picture of the frame before: the frame as it is stands in, as on the first frame
             * of an effect. */
            if (gsPageOpen != X3_GS_PAGE_FRAME) {
                return gsPageSlots[X3_GS_PAGE_FRAME];
            }
            zr_target_capture(frame, gsPageSlots[X3_GS_PAGE_OTHER]);
            gsPageLastFlips = flips;
            gsPageStandInFlips = flips;
            gsPageStandInDrawn = x3_frame_drawn();
        } else if (gsPageStandInFlips == flips && gsPageStandInDrawn != x3_frame_drawn()) {
            /* A later picture of a logic frame whose page is a stand-in takes the frame as it is now. */
            if (gsPageOpen != X3_GS_PAGE_FRAME) {
                return gsPageSlots[X3_GS_PAGE_FRAME];
            }
            zr_target_capture(frame, gsPageSlots[X3_GS_PAGE_OTHER]);
            gsPageStandInDrawn = x3_frame_drawn();
        }
        break;
    default:
        if (gsPageOpen == page) {
            /* The page the draws go into, read as a texture: a copy of it as it is now. */
            zr_target_capture(frame, X3_FRAME_CAPTURE_PAGE_COPY);
            return X3_FRAME_CAPTURE_PAGE_COPY;
        }
        break;
    }
    return gsPageSlots[page];
}

void x3_gsPageCopy(int fromPage, int toPage) {
    ZrFrame *frame = x3_frame_current();
    int slot;

    if (frame == 0) {
        return;
    }
    gsPageSync();
    if (fromPage == X3_GS_PAGE_FRAME && gsPageOpen == X3_GS_PAGE_FRAME && toPage != X3_GS_PAGE_OTHER &&
        toPage != X3_GS_PAGE_FRAME) {
        /* The frame straight into the page's slot. */
        zr_target_capture(frame, gsPageSlots[toPage]);
        if (toPage == X3_GS_PAGE_TEXTURE) {
            gsPageTextureFilled = 1;
        }
        gsPageDrawnFlips[toPage] = x3_frame_drawn();
        return;
    }
    slot = x3_gsPageTexture(fromPage);
    if (slot < 0 || !x3_gsPageTarget(toPage)) {
        return;
    }
    gsPageShow(frame, slot);
}

void x3_gsPageDone(void) {
    ZrFrame *frame = x3_frame_current();

    if (frame == 0) {
        return;
    }
    gsPageSync();
    if (gsPageOpen != X3_GS_PAGE_FRAME) {
        x3_gsPageTarget(X3_GS_PAGE_FRAME);
    }
}

void x3_gsPageKeepLast(void) {
    ZrFrame *frame = x3_frame_current();
    uint32_t flips = x3_frame_drawn_logic();

    if (frame == 0) {
        return;
    }
    x3_gsPageDone();
    /* Kept while an effect reads it: in this logic frame or the one before. A draw run keeps its
     * picture in place of the one before it in the same logic frame: the page of the next logic
     * frame is the last picture of this one, the original's picture of the logic frame when the
     * pictures between two logic frames show cameras on their way (x3_StepReached). */
    if (!x3_StepDrawRun && (gsPageLastWanted == flips || gsPageLastWanted + 1 == flips)) {
        gsPageLastTake(flips);
        zr_target_capture(frame, gsPageLastNextSlot);
        gsPageLastNextFlips = flips;
    } else if (x3_StepDrawRun && gsPageLastNextFlips == flips) {
        zr_target_capture(frame, gsPageLastNextSlot);
    }
}

/* Whether the pages' draws that follow keep their shapes on a wider picture (x3_gsPageRoundSet). */
static int gsPageRound;

void x3_gsPageRoundSet(int round) {
    gsPageRound = round;
}

void x3_gsPageVertex(Zr2dVertex *vertex, int x, int y, uint32_t z, uint32_t rgba, int u, int v) {
    memset(vertex, 0, sizeof(*vertex));
    vertex->x = x;
    vertex->y = y;
    vertex->z = z & 0xFFFFFFu;
    vertex->rgba = rgba;
    vertex->s = (float)u / (16.0f * GS_PAGE_WIDTH);
    vertex->t = (float)v / (16.0f * GS_PAGE_HEIGHT);
    vertex->q = 1.0f;
    vertex->fog = 255;
    if (gsPageRound) {
        /* PORT: the draws spread over a wider picture's width (ZR_ANCHOR_FILL) are enlarged as much downwards and
         * upwards about the middle of the picture, and the page is read at the same place, so that their circles
         * stay round; what goes beyond the top and the bottom is not seen. */
        const int width = x3_frame_picture_width();

        if (width > GS_PAGE_WIDTH) {
            const double scale = (double)width / GS_PAGE_WIDTH;
            const int64_t middle = (GS_PAGE_HEIGHT / 2) * 16;

            vertex->y = (int32_t)(middle + (int64_t)((double)(y - middle) * scale));
            vertex->t = (float)(0.5 + ((double)vertex->t - 0.5) * scale);
        }
    }
}

/* The anchor of the pages' draws: ZR_ANCHOR_FILL unless a caller that draws copies of the picture back moved or
 * inset asks for ZR_ANCHOR_COVER for its draws (x3_gsPageAnchorSet). */
static int gsPageAnchor = ZR_ANCHOR_FILL;

void x3_gsPageAnchorSet(int anchor) {
    gsPageAnchor = anchor;
}

void x3_gsPageState(ZrState *state, int slot, int textureAlpha, int linear) {
    zr_state_default(state);
    state->anchor = (uint8_t)gsPageAnchor;
    state->depth_write = 0;
    /* The rasteriser of the original computed the texture function and the factor of an added blend
     * in whole levels: the glow's chains of faint shifted copies sum as they did there only so. */
    state->integer_color = 1;
    /* At a higher internal resolution each pixel of the original stands for the same area of the picture, so that the
     * copies, reductions and enlargements of the pages keep their place however many of them follow each other. */
    state->area_scaled = 1;
    if (slot >= 0) {
        state->texture.kind = ZR_TEXTURE_CAPTURE;
        state->texture.slot = (uint8_t)slot;
        state->texture_function = ZR_TFX_MODULATE;
        state->texture_alpha = textureAlpha != 0;
        state->filter_linear = linear != 0;
        state->clamp_u = 1;
        state->clamp_v = 1;
    }
}

