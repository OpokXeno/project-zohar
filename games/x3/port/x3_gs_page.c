/*
 * The picture's pages for the screen passes of the model library and the effects (Episode II's gs_queue.c keeps the
 * same code with its queue of 2D primitives, which Episode III does not have).
 *
 * Delegates target, texture, copy, drawn-this-frame, done and keep-last state to x3_page.c so that both page layers
 * share a single authoritative view of capture slots, first-use fills, per-frame drawn marks, and LAST/LAST_NEXT swaps.
 */
#include "common.h"
#include "x3_gs_page.h"
#include "x3_page.h"
#include "x3_frame.h"
#include "main/xgl_render.h"
#include "zohar/zr.h"

#include <string.h>

extern XglRenderStateBlock x3_gRenderStateBlock;

#define GS_PAGE_WIDTH 512
#define GS_PAGE_HEIGHT 448

static int gsPageToPage(int page) {
    switch (page) {
    case X3_GS_PAGE_FRAME: return X3_PAGE_FRAME;
    case X3_GS_PAGE_OTHER: return X3_PAGE_LAST;
    case X3_GS_PAGE_WORK: return X3_PAGE_WORK;
    case X3_GS_PAGE_TEXTURE: return X3_PAGE_TEXTURE;
    default: return -1;
    }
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

int x3_gsPageTarget(int page) {
    return x3_pageTarget(gsPageToPage(page));
}

int x3_gsPageDrawnThisFrame(int page) {
    return x3_pageDrawnThisFrame(gsPageToPage(page));
}

void x3_gsPageMarkGlowDrawn(void) {
    x3_pageMarkGlowDrawn();
}

int x3_gsPageGlowDrawnThisFrame(void) {
    return x3_pageGlowDrawnThisFrame();
}

int x3_gsPageTexture(int page) {
    return x3_pageTexture(gsPageToPage(page));
}

void x3_gsPageCopy(int fromPage, int toPage) {
    x3_pageCopy(gsPageToPage(fromPage), gsPageToPage(toPage));
}

void x3_gsPageDone(void) {
    x3_pageDone();
}

void x3_gsPageKeepLast(void) {
    x3_pageKeepLast();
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

