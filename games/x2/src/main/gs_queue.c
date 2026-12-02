#include "common.h"
#include "main/xgl_camera.h"
#include "main/gs_queue.h"
#include "main/gs_make_frame.h"
#include "main/gs_make_tex0.h"
#include "main/gr_screen.h"
#include "x2_frame.h"
#include "main/xgl_thread.h"
#include "zohar/zlog.h"
#include "zohar/zr.h"

/*
 * The queue of 2D primitives that the screen effects draw with.
 *
 * A batch is started for one kind of primitive with the values of a draw record (the page drawn
 * to, the page used as texture, the colour and the blend kind), takes colours and vertices, and
 * is drawn when it is flushed. The original built the batch as a list of drawing registers and
 * sent it with the frame's packet. Here the vertices are gathered as primitives and go to the
 * render services.
 *
 * A vertex either only enters the primitive ("vertex") or also completes one and draws it
 * ("kick vertex"): a strip draws a triangle from the last three vertices at each kick, a fan from
 * the first vertex and the last two, a sprite from the last two, a line from the last two, a point
 * from the vertex itself.
 *
 * A batch names its target and its texture as pages of picture memory (x2_gsPage*, below): the
 * page the frame is drawn into, the other picture buffer that holds the frame before, and the
 * work page. A batch drawn into the other picture buffer is counted and left out.
 */

/* ---- The picture's pages ----
 *
 * The original kept three pictures of 512 x 448 in picture memory and its effects drew them into
 * each other: the page the frame is drawn into (the display page of the render state, 0 in the
 * draw records), the other picture buffer (1), which still holds the frame before, and the work
 * page (2); the glow and break effects also drew reduced copies into the start of texture memory
 * (3 here). The render services have one game target and capture slots: page 0 read as a texture
 * is a capture of the target made just before the draw, page 1 the picture as the effects left it
 * in the frame before (x2_gsPageKeepLast), pages 2 and 3 capture slots of their own. To draw into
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
static int gsPageSlots[GS_PAGE_COUNT] = {X2_FRAME_CAPTURE_WORK, X2_FRAME_CAPTURE_LAST, X2_FRAME_CAPTURE_FLIP,
                                         X2_FRAME_CAPTURE_TEXTURE};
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
 * (x2_frame_drawn_logic), and the last picture that a logic frame leaves is kept in a slot of its own
 * until the next logic frame begins to read, so that the draw runs between two logic frames
 * (x2_StepDrawRun) read the page that the logic frame read. At the original rate every frame is
 * a logic frame and the page is the frame before, as in the original.
 */
#define GS_PAGE_LAST_NONE 0xFFFFFFFFu
static int gsPageLastNextSlot = X2_FRAME_CAPTURE_LAST_NEXT;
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
    slot = gsPageSlots[X2_GS_PAGE_OTHER];
    gsPageSlots[X2_GS_PAGE_OTHER] = gsPageLastNextSlot;
    gsPageLastNextSlot = slot;
    gsPageLastFlips = gsPageLastNextFlips;
    gsPageLastNextFlips = GS_PAGE_LAST_NONE;
}

int x2_gsPageOfBase(unsigned int base) {
    if (base == x2_sRender.display_buffer_base) {
        return X2_GS_PAGE_FRAME;
    }
    if (base == x2_sRender.draw_buffer_base) {
        return X2_GS_PAGE_OTHER;
    }
    if (base == x2_sRender.vram.work_buffer_base) {
        return X2_GS_PAGE_WORK;
    }
    if (base == x2_sRender.vram.texture_base) {
        return X2_GS_PAGE_TEXTURE;
    }
    return -1;
}

/* A new frame starts with the frame as the target. */
static void gsPageSync(void) {
    if (gsPageOpen != X2_GS_PAGE_FRAME && gsPageOpenFlips != x2_frame_drawn()) {
        gsPageOpen = X2_GS_PAGE_FRAME;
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

int x2_gsPageTarget(int page) {
    ZrFrame *frame = x2_frame_current();

    if (frame == 0 || page < 0 || page >= GS_PAGE_COUNT) {
        return 0;
    }
    gsPageSync();
    if (page == X2_GS_PAGE_OTHER) {
        static int reported;

        if (!reported) {
            reported = 1;
            zlog_write(zlog_channel("x2.draw"), ZLOG_WARN,
                       "a screen effect draws into the other picture buffer, which is left out");
        }
        return 0;
    }
    if (page == gsPageOpen) {
        return 1;
    }
    /* PORT: page 0 read as a texture while another page is the target reads this copy; every frame
     * that reads page 0 makes it again first, so it is left out when nothing of this frame reads it. */
    if (gsPageOpen == X2_GS_PAGE_FRAME) {
        zr_target_capture_for_frame(frame, gsPageSlots[X2_GS_PAGE_FRAME]);
    }
    /* PORT: the draws go into the page's slot (zr_target_page_begin) until page 0 is the target. */
    if (page == X2_GS_PAGE_FRAME) {
        zr_target_page_end(frame);
    } else {
        zr_target_page_begin(frame, gsPageSlots[page]);
    }
    if (page == X2_GS_PAGE_TEXTURE && !gsPageTextureFilled) {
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
    gsPageOpenFlips = x2_frame_drawn();
    gsPageDrawnFlips[page] = gsPageOpenFlips;
    return 1;
}

int x2_gsPageDrawnThisFrame(int page) {
    if (page < 0 || page >= GS_PAGE_COUNT) {
        return 0;
    }
    return gsPageDrawnFlips[page] == x2_frame_drawn();
}

int x2_gsPageTexture(int page) {
    ZrFrame *frame = x2_frame_current();
    uint32_t flips;

    if (frame == 0 || page < 0 || page >= GS_PAGE_COUNT) {
        return -1;
    }
    gsPageSync();
    flips = x2_frame_drawn();
    switch (page) {
    case X2_GS_PAGE_FRAME:
        if (gsPageOpen == X2_GS_PAGE_FRAME) {
            zr_target_capture(frame, gsPageSlots[X2_GS_PAGE_FRAME]);
        }
        break;
    case X2_GS_PAGE_OTHER:
        flips = x2_frame_drawn_logic();
        gsPageLastTake(flips);
        gsPageLastWanted = flips;
        if (gsPageLastFlips + 1 != flips && gsPageLastFlips != flips) {
            /* No picture of the frame before: the frame as it is stands in, as on the first frame
             * of an effect. */
            if (gsPageOpen != X2_GS_PAGE_FRAME) {
                return gsPageSlots[X2_GS_PAGE_FRAME];
            }
            zr_target_capture(frame, gsPageSlots[X2_GS_PAGE_OTHER]);
            gsPageLastFlips = flips;
            gsPageStandInFlips = flips;
            gsPageStandInDrawn = x2_frame_drawn();
        } else if (gsPageStandInFlips == flips && gsPageStandInDrawn != x2_frame_drawn()) {
            /* A later picture of a logic frame whose page is a stand-in takes the frame as it is now. */
            if (gsPageOpen != X2_GS_PAGE_FRAME) {
                return gsPageSlots[X2_GS_PAGE_FRAME];
            }
            zr_target_capture(frame, gsPageSlots[X2_GS_PAGE_OTHER]);
            gsPageStandInDrawn = x2_frame_drawn();
        }
        break;
    default:
        if (gsPageOpen == page) {
            /* The page the draws go into, read as a texture: a copy of it as it is now. */
            zr_target_capture(frame, X2_FRAME_CAPTURE_PAGE_COPY);
            return X2_FRAME_CAPTURE_PAGE_COPY;
        }
        break;
    }
    return gsPageSlots[page];
}

void x2_gsPageCopy(int fromPage, int toPage) {
    ZrFrame *frame = x2_frame_current();
    int slot;

    if (frame == 0) {
        return;
    }
    gsPageSync();
    if (fromPage == X2_GS_PAGE_FRAME && gsPageOpen == X2_GS_PAGE_FRAME && toPage != X2_GS_PAGE_OTHER &&
        toPage != X2_GS_PAGE_FRAME) {
        /* The frame straight into the page's slot. */
        zr_target_capture(frame, gsPageSlots[toPage]);
        if (toPage == X2_GS_PAGE_TEXTURE) {
            gsPageTextureFilled = 1;
        }
        gsPageDrawnFlips[toPage] = x2_frame_drawn();
        return;
    }
    slot = x2_gsPageTexture(fromPage);
    if (slot < 0 || !x2_gsPageTarget(toPage)) {
        return;
    }
    gsPageShow(frame, slot);
}

void x2_gsPageDone(void) {
    ZrFrame *frame = x2_frame_current();

    if (frame == 0) {
        return;
    }
    gsPageSync();
    if (gsPageOpen != X2_GS_PAGE_FRAME) {
        x2_gsPageTarget(X2_GS_PAGE_FRAME);
    }
}

void x2_gsPageKeepLast(void) {
    ZrFrame *frame = x2_frame_current();
    uint32_t flips = x2_frame_drawn_logic();

    if (frame == 0) {
        return;
    }
    x2_gsPageDone();
    /* Kept while an effect reads it: in this logic frame or the one before. A draw run keeps its
     * picture in place of the one before it in the same logic frame: the page of the next logic
     * frame is the last picture of this one, the original's picture of the logic frame when the
     * pictures between two logic frames show cameras on their way (x2_StepReached). */
    if (!x2_StepDrawRun && (gsPageLastWanted == flips || gsPageLastWanted + 1 == flips)) {
        gsPageLastTake(flips);
        zr_target_capture(frame, gsPageLastNextSlot);
        gsPageLastNextFlips = flips;
    } else if (x2_StepDrawRun && gsPageLastNextFlips == flips) {
        zr_target_capture(frame, gsPageLastNextSlot);
    }
}

/* Whether the pages' draws that follow keep their shapes on a wider picture (x2_gsPageRoundSet). */
static int gsPageRound;

void x2_gsPageRoundSet(int round) {
    gsPageRound = round;
}

void x2_gsPageVertex(Zr2dVertex *vertex, int x, int y, uint32_t z, uint32_t rgba, int u, int v) {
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
        const int width = x2_frame_picture_width();

        if (width > GS_PAGE_WIDTH) {
            const double scale = (double)width / GS_PAGE_WIDTH;
            const int64_t middle = (GS_PAGE_HEIGHT / 2) * 16;

            vertex->y = (int32_t)(middle + (int64_t)((double)(y - middle) * scale));
            vertex->t = (float)(0.5 + ((double)vertex->t - 0.5) * scale);
        }
    }
}

/* The anchor of the pages' draws: ZR_ANCHOR_FILL unless a caller that draws copies of the picture back moved or
 * inset asks for ZR_ANCHOR_COVER for its draws (x2_gsPageAnchorSet). */
static int gsPageAnchor = ZR_ANCHOR_FILL;

void x2_gsPageAnchorSet(int anchor) {
    gsPageAnchor = anchor;
}

void x2_gsPageState(ZrState *state, int slot, int textureAlpha, int linear) {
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

/* The kinds of primitive, by the numbers the original gave them. */
#define GS_QUEUE_POINTS 0
#define GS_QUEUE_LINES 1
#define GS_QUEUE_TRISTRIP 4
#define GS_QUEUE_TRIFAN 5
#define GS_QUEUE_SPRITES 6

/* The pages a batch names: 0 the page shown, 1 the page being drawn, 2 the work page. */
#define GS_QUEUE_PAGE_DRAW 1

/* Triangles, sprites or lines of one batch. A batch that fills up is drawn and goes on. */
#define GS_QUEUE_VERTEX_MAX 1536

typedef struct GsQueueBatch {
    int primitive;
    int textured;
    int frame;      /* the page drawn to */
    int tex0;       /* the page used as texture */
    int blendKind;  /* 1 add, 2 subtract, 3 the difference without the destination, else normal */
    int alphaTest;  /* pixels of alpha 0 are left out */
    int textureAlpha; /* the texel's alpha times the vertex alpha, else the vertex alpha alone */
    int filter;     /* linear when not 0 */
    unsigned int rgba; /* the colour of the vertices that follow */
    float uv[2];       /* the texture place of the vertex that follows, in texels */
    Zr2dVertex window[3]; /* the first vertex and the last two */
    int entered;          /* vertices entered since the start of the primitive */
    Zr2dVertex out[GS_QUEUE_VERTEX_MAX];
    int outCount;
} GsQueueBatch;

static GsQueueBatch gsQueue;
static void (*gsQueueBeginHandler)(GsQueueContext *context);
static unsigned int gsQueueSkipped;

/* The filter of the texture register (TEX1) that the batches inherit: the original set it to bilinear before the
 * records (recordRenderAll), the records that drew the picture with their own registers set it to nearest, a batch
 * of textured points to bilinear, and every other batch kept what the draws before it had left. */
static int gsQueueTexLinear = 1;

void x2_gsQueueTexFilterKept(int linear) {
    gsQueueTexLinear = linear != 0;
}

int x2_gsQueueAlphaTest = 0;
int x2_gsQueueTexAlphaExpand = 0;
int x2_gsQueueTextured = 0;

void x2_gsQueueAddRgbaq(unsigned int color, int halveRgb);

/* Far depth (the largest 24-bit Z) for the screen quads below. */
#define GS_QUAD_FAR_Z 16777215.0f

/* gsQuadHalfScreenFill: fills a four-vertex screen quad (x, y, z per vertex) for kind 0 or 1. */
void x2_gsQuadHalfScreenFill(int kind, Vector4 *quad) {
    if (kind < 2U) {
        switch (kind) {
        case 0:
            quad[0].x = 0.0f;
            quad[0].y = 224.0f;
            quad[0].z = GS_QUAD_FAR_Z;
            quad[1].x = 128.0f;
            quad[1].y = 0.0f;
            quad[1].z = GS_QUAD_FAR_Z;
            quad[2].x = 128.0f;
            quad[2].y = 448.0f;
            quad[2].z = GS_QUAD_FAR_Z;
            quad[3].x = 256.0f;
            quad[3].y = 224.0f;
            quad[3].z = GS_QUAD_FAR_Z;
            break;
        case 1:
            quad[0].x = 384.0f;
            quad[0].y = 0.0f;
            quad[0].z = GS_QUAD_FAR_Z;
            quad[1].x = 512.0f;
            quad[1].y = 224.0f;
            quad[1].z = GS_QUAD_FAR_Z;
            quad[2].x = 256.0f;
            quad[2].y = 224.0f;
            quad[2].z = GS_QUAD_FAR_Z;
            quad[3].x = 384.0f;
            quad[3].y = 448.0f;
            quad[3].z = GS_QUAD_FAR_Z;
            break;
        }
    }
}

/* Draws what the batch holds and empties it: into the page the batch names, with the page it names
 * as its texture. The record pass had masked depth writes; the depth test passes above the depth
 * already there. */
static void gsQueueDraw(void) {
    ZrFrame *frame = x2_frame_current();
    ZrState state;
    int slot = -1;

    if (gsQueue.outCount == 0) {
        return;
    }
    if (frame == 0 || !x2_gsPageTarget(gsQueue.frame) ||
        (gsQueue.textured && (slot = x2_gsPageTexture(gsQueue.tex0)) < 0)) {
        if (gsQueueSkipped++ == 0) {
            zlog_write(zlog_channel("x2.draw"), ZLOG_WARN,
                       "a batch of the screen effects is not drawn (texture %d of page %d, drawn to page %d)",
                       gsQueue.textured, gsQueue.tex0, gsQueue.frame);
        }
        gsQueue.outCount = 0;
        return;
    }
    x2_gsPageState(&state, gsQueue.textured ? slot : -1, gsQueue.textureAlpha, gsQueue.filter);
    switch (gsQueue.blendKind) {
    case 1: state.blend = ZR_BLEND_ADD; break;
    case 2: state.blend = ZR_BLEND_SUBTRACT; break;
    case 3: state.blend = ZR_BLEND_DIFFERENCE; break;
    default: state.blend = ZR_BLEND_NORMAL; break;
    }
    state.depth_test = ZR_DEPTH_GREATER;
    state.depth_write = 0;
    if (gsQueue.alphaTest) {
        state.alpha_test = ZR_ATEST_GREATER;
        state.alpha_ref = 0;
        state.alpha_fail = gsQueue.primitive == GS_QUEUE_POINTS ? ZR_AFAIL_COLOR_ONLY : ZR_AFAIL_KEEP;
    }
    zr_2d_set_state(frame, &state);
    switch (gsQueue.primitive) {
    case GS_QUEUE_SPRITES: {
        int i;

        for (i = 0; i + 1 < gsQueue.outCount; i += 2) {
            zr_2d_sprite(frame, &gsQueue.out[i]);
        }
        break;
    }
    case GS_QUEUE_LINES: zr_2d_lines(frame, gsQueue.out, gsQueue.outCount); break;
    case GS_QUEUE_POINTS: {
        /* A point is one pixel: a sprite of that pixel. */
        int i;

        for (i = 0; i < gsQueue.outCount; i++) {
            Zr2dVertex corners[2];

            corners[0] = corners[1] = gsQueue.out[i];
            corners[1].x += 16;
            corners[1].y += 16;
            zr_2d_sprite(frame, corners);
        }
        break;
    }
    default: zr_2d_triangles(frame, gsQueue.out, gsQueue.outCount); break;
    }
    gsQueue.outCount = 0;
}

static void gsQueueOut(const Zr2dVertex *vertices, int count) {
    int i;

    if (gsQueue.outCount + count > GS_QUEUE_VERTEX_MAX) {
        gsQueueDraw();
    }
    for (i = 0; i < count; i++) {
        gsQueue.out[gsQueue.outCount++] = vertices[i];
    }
}

/* Takes one vertex into the primitive and, with kick, draws what it completes. */
static void gsQueueVertex(const Vector4 *pos, const Vector4 *uv, int kick) {
    Zr2dVertex vertex;
    Zr2dVertex triangle[3];
    int u = 0;
    int v = 0;

    if (uv != 0 && gsQueue.textured) {
        /* Texels of the page with four fraction bits. */
        u = (int)(uv->x * 16.0f);
        v = (int)(uv->y * 16.0f);
    }
    /* The original added the drawing origin (1792, 1824) and kept four fraction bits. */
    x2_gsPageVertex(&vertex, (int)((pos->x + 1792.0f) * 16.0f) - (1792 << 4),
                    (int)((pos->y + 1824.0f) * 16.0f) - (1824 << 4), (unsigned int)zgs_console_to_uint(pos->z),
                    gsQueue.rgba, u, v);
    switch (gsQueue.primitive) {
    case GS_QUEUE_TRISTRIP:
        if (kick && gsQueue.entered >= 2) {
            triangle[0] = gsQueue.window[1];
            triangle[1] = gsQueue.window[2];
            triangle[2] = vertex;
            gsQueueOut(triangle, 3);
        }
        break;
    case GS_QUEUE_TRIFAN:
        if (kick && gsQueue.entered >= 2) {
            triangle[0] = gsQueue.window[0];
            triangle[1] = gsQueue.window[2];
            triangle[2] = vertex;
            gsQueueOut(triangle, 3);
        }
        break;
    case GS_QUEUE_SPRITES:
    case GS_QUEUE_LINES:
        if (kick && gsQueue.entered >= 1) {
            triangle[0] = gsQueue.window[2];
            triangle[1] = vertex;
            /* A sprite has one colour and one depth, those of its second vertex. */
            if (gsQueue.primitive == GS_QUEUE_SPRITES) {
                triangle[0].rgba = vertex.rgba;
                triangle[0].z = vertex.z;
            }
            gsQueueOut(triangle, 2);
        }
        break;
    default:
        if (kick) {
            gsQueueOut(&vertex, 1);
        }
        break;
    }
    if (gsQueue.entered == 0) {
        gsQueue.window[0] = vertex;
    }
    gsQueue.window[1] = gsQueue.window[2];
    gsQueue.window[2] = vertex;
    gsQueue.entered++;
}

/* Starts a batch of one kind of primitive from the words of the record. */
static void gsQueueBegin(GsQueueContext *context, int primitive, void (*handler)(GsQueueContext *context)) {
    gsQueueDraw();
    gsQueue.primitive = primitive;
    gsQueue.textured = context->u.queue.textured;
    gsQueue.frame = context->u.queue.frame;
    gsQueue.tex0 = context->u.queue.tex0;
    gsQueue.blendKind = context->u.queue.blend_kind;
    gsQueue.alphaTest = x2_gsQueueAlphaTest == 1;
    /* The original's texture register took the texel's alpha (TCC) with the alpha test: a copy of a page then
     * leaves out the pixels whose alpha an earlier draw set to 0, as the trail of event 8095 does with a mask
     * of the far background. */
    gsQueue.textureAlpha = x2_gsQueueAlphaTest == 1;
    if (primitive == GS_QUEUE_POINTS && gsQueue.textured) {
        gsQueueTexLinear = 1;
    }
    gsQueue.filter = primitive == GS_QUEUE_POINTS || gsQueueTexLinear;
    gsQueue.entered = 0;
    x2_gsQueueTextured = gsQueue.textured;
    x2_gsQueueAddRgbaq((unsigned int)context->u.queue.color, gsQueue.textured);
    gsQueueBeginHandler = handler;
}

/* gsQueueBeginTriStrip: starts a batch of triangle strips and stores itself as the begin handler. */
void x2_gsQueueBeginTriStrip(GsQueueContext *context) {
    gsQueueBegin(context, GS_QUEUE_TRISTRIP, x2_gsQueueBeginTriStrip);
}

/* gsQueueAddPrimTriStrip: starts a new triangle strip inside the batch, textured when the argument is nonzero. */
void x2_gsQueueAddPrimTriStrip(int textured) {
    gsQueue.primitive = GS_QUEUE_TRISTRIP;
    gsQueue.textured = textured;
    gsQueue.entered = 0;
}

/* gsQueueBeginTriFan: starts a batch of triangle fans. */
void x2_gsQueueBeginTriFan(GsQueueContext *context) {
    gsQueueBegin(context, GS_QUEUE_TRIFAN, x2_gsQueueBeginTriFan);
}

/* gsQueueBeginLines: starts a batch of lines. */
void x2_gsQueueBeginLines(GsQueueContext *context) {
    gsQueueBegin(context, GS_QUEUE_LINES, x2_gsQueueBeginLines);
}

/* gsQueueBeginSprites: starts a batch of sprites. */
void x2_gsQueueBeginSprites(GsQueueContext *context) {
    gsQueueBegin(context, GS_QUEUE_SPRITES, x2_gsQueueBeginSprites);
}

/* gsQueueBeginPoints: starts a batch of points; no alpha test, and a point that fails it would keep its colour. */
void x2_gsQueueBeginPoints(GsQueueContext *context) {
    gsQueueBegin(context, GS_QUEUE_POINTS, x2_gsQueueBeginPoints);
    gsQueue.alphaTest = 0;
}

/* gsQueueAddTexturedQuad: four vertices with their texture places; the second row of two draws. */
void x2_gsQueueAddTexturedQuad(XglPacket *packet, float pos[][4], float uv[][4], GsQueueContext *context) {
    int row, col;

    (void)packet;
    (void)context;
    for (row = 0; row < 2; row++) {
        for (col = 0; col < 2; col++) {
            gsQueueVertex((const Vector4 *)pos[row * 2 + col], (const Vector4 *)uv[row * 2 + col], row == 1);
        }
    }
}

/* gsQueueAddTriangle: a textured triangle; the third vertex draws. */
void x2_gsQueueAddTriangle(XglPacket *packet, DoublewordVector4 *pos, Vector4 *uv, GsQueueContext *context) {
    int i;

    (void)packet;
    (void)context;
    for (i = 0; i < 3; i++) {
        gsQueueVertex(&pos[i].vector, &uv[i], i == 2);
    }
}

/* gsQueueAddTexturedKickVertex: one vertex that draws, with its texture place when the batch is textured. */
void x2_gsQueueAddTexturedKickVertex(XglPacket *packet, Vector4 *pos, Vector4 *uv, GsQueueContext *context) {
    (void)packet;
    (void)context;
    gsQueueVertex(pos, uv, 1);
}

/* gsQueueAddTexturedVertex: one vertex that does not draw, with its texture place when the batch is textured. */
void x2_gsQueueAddTexturedVertex(XglPacket *unused, Vector4 *pos, Vector4 *uv, GsQueueContext *context) {
    (void)unused;
    (void)context;
    gsQueueVertex(pos, uv, 0);
}

/* gsQueueAddKickVertex: one untextured vertex that draws. */
void x2_gsQueueAddKickVertex(XglPacket *packet, Vector4 *pos, GsQueueContext *context) {
    (void)packet;
    (void)context;
    gsQueueVertex(pos, 0, 1);
}

/* gsQueueAddVertex: one untextured vertex that does not draw. */
void x2_gsQueueAddVertex(XglPacket *unused, Vector4 *pos, GsQueueContext *batch) {
    (void)unused;
    (void)batch;
    gsQueueVertex(pos, 0, 0);
}

/* gsQueueAddColor: sets the colour of the vertices that follow. */
void x2_gsQueueAddColor(XglPacket *packet, int color, GsQueueContext *context) {
    (void)packet;
    x2_gsQueueAddRgbaq((unsigned int)color, context->u.queue.textured);
}

/* gsQueueAddContextColor: as gsQueueAddColor, the colour is taken from the context. */
void x2_gsQueueAddContextColor(XglPacket *packet, GsQueueContext *context) {
    (void)packet;
    x2_gsQueueAddRgbaq((unsigned int)context->u.queue.color, context->u.queue.textured);
}

/* gsQueueRestart: calls the batch-begin handler stored by the last begin. */
void x2_gsQueueRestart(GsQueueContext *context) {
    gsQueueBeginHandler(context);
}

/* gsQueueFlush: draws the batch. */
void x2_gsQueueFlush(XglPacket *packet) {
    (void)packet;
    gsQueueDraw();
}

/* gsQueueSetFrame: the page the batch is drawn to. */
void x2_gsQueueSetFrame(int buffer) {
    gsQueue.frame = buffer;
}

/* gsQueueSetTex0: the page the batch uses as its texture. */
void x2_gsQueueSetTex0(int value) {
    gsQueue.tex0 = value;
}

/* gsQueueSetBlendColor: the blend kind, then the colour (gsQueueAddRgbaq). */
void x2_gsQueueSetBlendColor(int kind, unsigned int color, int halveRgb) {
    gsQueue.blendKind = kind;
    x2_gsQueueAddRgbaq(color, halveRgb);
}

/* gsQueueAddRgbaq: sets the colour of the vertices that follow; the flag halves R, G and B (a texture doubles them). */
void x2_gsQueueAddRgbaq(unsigned int color, int halveRgb) {
    if (halveRgb) {
        gsQueue.rgba = (color & 0xFF000000) | (((color & 0xFF0000) >> 1) & 0xFF0000) | ((color >> 1) & 0x7F00) |
                       ((color & 0xFF) >> 1);
    } else {
        gsQueue.rgba = color;
    }
}

/* gsQueueSetAlphaFlags: stores the texture-alpha expand flag and the alpha-test flag for the batches that follow. */
void x2_gsQueueSetAlphaFlags(int texAlphaExpand, int alphaTest, int unusedArg) {
    (void)unusedArg;
    x2_gsQueueTexAlphaExpand = texAlphaExpand;
    x2_gsQueueAlphaTest = alphaTest;
}

/* gsQueueSetTest: takes the alpha test from gsQueueAlphaTest. */
void x2_gsQueueSetTest(void) {
    gsQueue.alphaTest = x2_gsQueueAlphaTest == 1;
}

/* gsQueueSetClamp: the original limited the texture's u (mode 0) or v (mode not 0) to 0..value. The captures
 * that stand for the pages are clamped at the picture's edges. */
void x2_gsQueueSetClamp(XglPacket *unused, int mode, int value) {
    (void)unused;
    (void)mode;
    (void)value;
}

/* gsQueueSetTexA: the original set how a texel without alpha gets one (gsQueueTexAlphaExpand). */
void x2_gsQueueSetTexA(void) {
}

/* gsQueueFlushTexture: the original told the hardware that the texture pages changed. */
void x2_gsQueueFlushTexture(void) {
}

/* gsQueueSetTexFilter: nearest (0) or linear (1) sampling of the texture. */
void x2_gsQueueSetTexFilter(int filter) {
    gsQueue.filter = filter;
    gsQueueTexLinear = filter != 0;
}