#ifndef X3_GS_PAGE_H
#define X3_GS_PAGE_H

#include <stdint.h>
#include "zohar/zr.h"

/*
 * The picture's pages for the screen effects (see port/x3_gs_page.c): the page the frame is drawn into, the other picture
 * buffer (the frame before), the work page and the scratch page at the start of texture memory.
 */
enum { X3_GS_PAGE_FRAME = 0, X3_GS_PAGE_OTHER = 1, X3_GS_PAGE_WORK = 2, X3_GS_PAGE_TEXTURE = 3 };
/* The page of a base of picture memory (x3_gRenderStateBlock's display, draw, work or texture base), or -1. */
int x3_gsPageOfBase(unsigned int base);
/* Makes a page the target of the 2D draws that follow. Returns 0 for a page that cannot be drawn into (the other
 * picture buffer) or without a frame. */
int x3_gsPageTarget(int page);
/* The capture slot that shows a page as a texture now (ZR_TEXTURE_CAPTURE), or -1. */
int x3_gsPageTexture(int page);
/* Copies a page whole into another, which is left as the target when it is not the frame's own capture. */
void x3_gsPageCopy(int fromPage, int toPage);
/* Whether a page has been the target of draws or a copy in the frame being built. */
int x3_gsPageDrawnThisFrame(int page);
/* Marks the work page as holding glow drawn in the frame being built (not water reflections). */
void x3_gsPageMarkGlowDrawn(void);
/* Whether glow has been drawn into the work page in the frame being built. */
int x3_gsPageGlowDrawnThisFrame(void);
/* Makes the frame the target again. */
void x3_gsPageDone(void);
/* The end of a pass of effects: the frame is the target again and the picture is kept as page 1 of the next frame
 * while an effect reads that page. */
void x3_gsPageKeepLast(void);
/* A vertex at x, y (sixteenths of a pixel, the drawing origin taken away) with a texture place u, v in sixteenths
 * of a texel of a page. */
void x3_gsPageVertex(Zr2dVertex *vertex, int x, int y, uint32_t z, uint32_t rgba, int u, int v);
/* The anchor x3_gsPageState gives: ZR_ANCHOR_FILL, or ZR_ANCHOR_COVER while a caller draws copies of the picture
 * back moved or inset by distances that keep their pixels in a wider picture. */
void x3_gsPageAnchorSet(int anchor);
/* PORT: on (1) the vertices of the pages' draws that follow are also enlarged downwards and upwards about the middle of
 * a wider picture, as much as ZR_ANCHOR_FILL enlarges them across, together with where they read their page: the
 * shapes of a draw over the whole screen (a tunnel, rings, a ripple, a turn of the screen) stay as they are. */
void x3_gsPageRoundSet(int round);
/* A state for the effects: placed over the whole picture (ZR_ANCHOR_FILL unless x3_gsPageAnchorSet asked for
 * another), depth not written, colours in the original's whole levels (ZrState.integer_color), and with slot >= 0
 * the capture slot as a texture modulated by the vertex colour, clamped at its edges. */
void x3_gsPageState(ZrState *state, int slot, int textureAlpha, int linear);


#endif /* X3_GS_PAGE_H */
