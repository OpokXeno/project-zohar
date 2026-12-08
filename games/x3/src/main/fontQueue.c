#include "common.h"

#include "main/fontQueue.h"
#include "main/helpLine.h"
#include "main/xgl_font.h"
#include "main/xgl_font_codes.h"
#include "main/xgl_render.h"
#include "x3_frame.h"
#include "x3_ui2d.h"

#include "zohar/zr.h"

/* The 2D primitives of the menus and windows (boxes, frames, lines, gauges) and the font's colour, depth and scale
 * state. The original wrote each primitive as drawing register records into the shared direct queue. The port sets
 * the same values on the 2D state of x3_ui2d.h and draws the primitive there. Vertices are the original's register
 * values: x and y in sixteenths of a pixel with the drawing origin (0x7000, 0x7200) added, z the font depth index. */

extern s32 x3_gFontStateMask;
extern s32 x3_gFontDepthIndex;
extern XglRenderStateBlock x3_gRenderStateBlock;
int x3_fontColorModulateRgba(unsigned int color);
u32 x3_colorBlendAverageAlpha(u32 colorA, u32 colorB, int alpha);
u32 x3_colorAddSaturated(u32 colorA, u32 colorB, int alpha);

/* The most vertices one primitive of this file has. */
#define FONT_PRIM_VERTICES 16

/* One primitive being written: each vertex takes the colour of the 2D state when it is written, as each vertex
 * register write took the colour register's value. */
typedef struct FontPrim {
    X3DrawVertex vertices[FONT_PRIM_VERTICES];
    int count;
} FontPrim;

static void primVertex(FontPrim *prim, u32 x, u32 y, s32 z) {
    X3DrawVertex *vertex = &prim->vertices[prim->count++];

    vertex->x = (s32)(x & 0xFFFF);
    vertex->y = (s32)(y & 0xFFFF);
    vertex->z = (u32)z;
    vertex->rgba = x3_ui2d_current_color();
    vertex->u = 0;
    vertex->v = 0;
}

/* The colour register: the font colour converted by the colour and alpha scales. */
static void primColor(u32 color) {
    x3_ui2d_color((u32)x3_fontColorModulateRgba(color));
}

/* Font colour setup: stores the font state mask, sets the normal blend and the converted colour. */
void x3_fontQueueColorState(int mask) {
    int fontColor;

    x3_gFontStateMask = mask;
    fontColor = x3_fontColorModulateRgba(mask);
    x3_ui2d_blend(0, 1, 0, 1, 0x80);
    x3_ui2d_color((u32)fontColor);
}

/* The same as fontQueueColorState with the mask itself as the colour. Sets gFontStateMask last. */
void x3_fontQueueColorStateRaw(int mask) {
    x3_ui2d_blend(0, 1, 0, 1, 0x80);
    x3_ui2d_color((u32)mask);
    x3_gFontStateMask = mask;
}

/* The depth test and depth write: depthTest set selects the depth compare "greater" with depth written, otherwise the
 * test always passes and depth is not written. */
void x3_fontQueueDepthTest(int depthTest) {
    if (depthTest) {
        x3_ui2d_test(0, 0, 0, 0, 0, 0, 1, 3);
        x3_ui2d_depth_write(1);
    } else {
        x3_ui2d_test(0, 0, 0, 0, 0, 0, 1, 1);
        x3_ui2d_depth_write(0);
    }
}

/* The blend: additive when alphaBlendMode is set, normal otherwise. */
void x3_fontQueueAlphaBlend(int alphaBlendMode) {
    if (alphaBlendMode) {
        x3_ui2d_blend(0, 2, 0, 1, 0x80);
    } else {
        x3_ui2d_blend(0, 1, 0, 1, 0x80);
    }
}

/* The corners of the whole 512 x 448 picture, half a pixel up and left. */
#define FONT_SCREEN_LEFT 0x6FF8
#define FONT_SCREEN_TOP 0x71F8
#define FONT_SCREEN_RIGHT 0x8FF8
#define FONT_SCREEN_BOTTOM 0x8DF8

/* PORT: draws a sprite that covers the original picture over the whole of a wider one, whatever anchor the caller's
 * element has. */
static void primWholePicture(const FontPrim *prim) {
    const int anchor = x3_frame_anchor();

    x3_frame_anchor_set(ZR_ANCHOR_FILL);
    x3_ui2d_draw(X3_DRAW_SPRITES, X3_UI2D_AREA_SCALED, prim->vertices, prim->count);
    x3_frame_anchor_set(anchor);
}

/* Covers the whole picture with black at depth 0 (no test, depth written, no blend), then turns the depth test off
 * and sets gFontDepthIndex back to 1. */
void x3_fontQueueSpriteReset(void) {
    FontPrim prim;

    x3_ui2d_test(0, 0, 0, 0, 0, 0, 1, 1);
    x3_ui2d_depth_write(1);
    x3_ui2d_blend(0, 1, 0, 1, 0x80);
    x3_ui2d_color(0x80000000u);
    prim.count = 0;
    primVertex(&prim, FONT_SCREEN_LEFT, FONT_SCREEN_TOP, 0);
    primVertex(&prim, FONT_SCREEN_RIGHT, FONT_SCREEN_BOTTOM, 0);
    primWholePicture(&prim);
    x3_fontQueueDepthTest(0);
    x3_gFontDepthIndex = 1;
}

/* Sets the depth of the whole picture to 0 and leaves its colours: the alpha test never passes and a failing pixel
 * still writes its depth. Then turns the depth test off. */
void x3_fontQueueSpriteBlack(void) {
    FontPrim prim;

    x3_ui2d_test(1, 0, 0, 2, 0, 0, 1, 1);
    x3_ui2d_depth_write(1);
    x3_ui2d_blend(0, 1, 0, 1, 0x80);
    x3_ui2d_color(0);
    prim.count = 0;
    primVertex(&prim, FONT_SCREEN_LEFT, FONT_SCREEN_TOP, 0);
    primVertex(&prim, FONT_SCREEN_RIGHT, FONT_SCREEN_BOTTOM, 0);
    primWholePicture(&prim);
    x3_fontQueueDepthTest(0);
}

/* The picture drawn into: the page of picture memory. The pixel format of the original's page is that of the port's
 * pages whatever psm says. */
void x3_fontQueueFrameBuffer(u16 page, s32 psm) {
    (void)psm;
    x3_ui2d_target(page);
}

/* The picture drawn into: the page the frame is drawn into. */
void x3_fontQueueDisplayFrameBuffer(void) {
    x3_ui2d_target(x3_gRenderStateBlock.display_buffer_base);
}

#define SCISSOR_MAX(a, b) ((a) > (b) ? (a) : (b))
#define SCISSOR_MIN(a, b) ((a) < (b) ? (a) : (b))

/* The scissor for the rectangle (left, top) to (right, bottom): an empty or inverted rectangle becomes an empty
 * scissor (nothing drawn) and the corners clamp to the frame (right at most 511 + widening, bottom at most 447). */
void x3_fontQueueScissor(int scissorLeft, int scissorTop, int scissorRight, int scissorBottom) {
    int maxRight;

    if (scissorLeft >= scissorRight || scissorTop >= scissorBottom) {
        x3_ui2d_scissor(0, 0, -1, -1);
        return;
    }
    maxRight = 0x1FF + x3_frame_span_widening();
    scissorLeft = SCISSOR_MAX(scissorLeft, 0);
    scissorTop = SCISSOR_MAX(scissorTop, 0);
    scissorRight = SCISSOR_MIN(scissorRight, maxRight);
    scissorBottom = SCISSOR_MIN(scissorBottom, 0x1BF);
    x3_ui2d_scissor(scissorLeft, scissorTop, scissorRight, scissorBottom);
}

/* The scissor of the whole frame. */
void x3_fontQueueFullScissor(void) {
    x3_ui2d_scissor(0, 0, 512 - 1 + x3_frame_span_widening(), 448 - 1);
}

/* One blended line from (startX, startY) to (endX, endY) at the font depth, in the current colour. */
void x3_fontQueueLine(u16 startX, u16 startY, u16 endX, u16 endY) {
    FontPrim prim;

    prim.count = 0;
    primVertex(&prim, startX, startY, x3_gFontDepthIndex);
    primVertex(&prim, endX, endY, x3_gFontDepthIndex);
    x3_ui2d_draw(X3_DRAW_LINES, X3_UI2D_BLEND, prim.vertices, prim.count);
}

/* A blended line strip through the (x, y) pairs of points at the font depth, in the current colour. */
void x3_fontQueuePoints(u16 *points, int pointCount) {
    FontPrim prim;
    int i;

    prim.count = 0;
    for (i = 0; i < pointCount && prim.count < FONT_PRIM_VERTICES; i++) {
        primVertex(&prim, points[i * 2], points[i * 2 + 1], x3_gFontDepthIndex);
    }
    x3_ui2d_draw(X3_DRAW_LINE_STRIP, X3_UI2D_BLEND, prim.vertices, prim.count);
}

/* A blended, shaded line strip through the points from the last to the first: each takes the colour of the next
 * 4-bit index of nibbles in colourTable. Then restores the font colour. */
void x3_fontQueueColoredPoints(ScreenPoint *points, u32 *colourTable, u32 nibbles, int pointCount) {
    int i;
    int savedFontMask = x3_gFontStateMask;
    FontPrim prim;

    prim.count = 0;
    for (i = pointCount - 1; i >= 0 && prim.count < FONT_PRIM_VERTICES; i--) {
        primColor(colourTable[nibbles & 0xF]);
        nibbles >>= 4;
        primVertex(&prim, points[i].x, points[i].y, x3_gFontDepthIndex);
    }
    x3_ui2d_draw(X3_DRAW_LINE_STRIP, X3_UI2D_BLEND | X3_UI2D_GOURAUD, prim.vertices, prim.count);
    x3_fontQueueColorState(savedFontMask);
}

/* One blended sprite from (startX, startY) to (endX, endY) at the font depth, in the current colour. */
void x3_fontQueueSprite(u16 startX, u16 startY, u16 endX, u16 endY) {
    FontPrim prim;
    const int anchor = x3_frame_anchor();
    /* PORT: a sprite that runs across the whole original picture (a dim over the screen, a bar) runs across a wider
     * one, unless the element that draws it has an anchor of its own. Full-screen sprites use ZR_ANCHOR_FILL so they
     * cover ultra-wide edges; horizontal bars use ZR_ANCHOR_SPAN. */
    const int across = anchor == ZR_ANCHOR_CENTRE && startX <= CELL_GS_X(0) && endX >= CELL_GS_X(0x200);
    const int fullScreen = across && startY <= CELL_GS_Y(0) && endY >= CELL_GS_Y(0x1C0);

    prim.count = 0;
    primVertex(&prim, startX, startY, x3_gFontDepthIndex);
    primVertex(&prim, endX, endY, x3_gFontDepthIndex);
    if (across) {
        x3_frame_anchor_set(fullScreen ? ZR_ANCHOR_FILL : ZR_ANCHOR_SPAN);
    }
    x3_ui2d_draw(X3_DRAW_SPRITES,
                 X3_UI2D_BLEND | (fullScreen && (startX & 0xF) == 8 ? X3_UI2D_AREA_SCALED : 0),
                 prim.vertices, prim.count);
    if (across) {
        x3_frame_anchor_set(anchor);
    }
}

/* A filled rect with four colours: colours[] indexed by the nibbles of colourNibbles (top-left corner from the highest
 * nibble), then restores the font colour. */
void x3_fontQueueRectFourColors(FontRect *rect, u32 *colours, u32 colourNibbles) {
    FontPrim prim;
    u32 savedStateMask;

    savedStateMask = x3_gFontStateMask;
    prim.count = 0;
    primColor(colours[(colourNibbles >> 12) & 0xF]);
    primVertex(&prim, rect->left, rect->top, x3_gFontDepthIndex);
    primColor(colours[(colourNibbles >> 8) & 0xF]);
    primVertex(&prim, rect->right, rect->top, x3_gFontDepthIndex);
    primColor(colours[(colourNibbles >> 4) & 0xF]);
    primVertex(&prim, rect->left, rect->bottom, x3_gFontDepthIndex);
    primColor(colours[colourNibbles & 0xF]);
    primVertex(&prim, rect->right, rect->bottom, x3_gFontDepthIndex);
    x3_ui2d_draw(X3_DRAW_TRIANGLE_STRIP, X3_UI2D_BLEND | X3_UI2D_GOURAUD, prim.vertices, prim.count);
    x3_fontQueueColorState(savedStateMask);
}

/* As fontQueueRectFourColors with two colours (firstColour, secondColour) picked by one bit per corner of
 * colourNibbles. */
void x3_fontQueueRectTwoColors(FontRect *rect, u32 firstColour, u32 secondColour, u32 colourNibbles) {
    FontPrim prim;
    u32 colours[2];
    int savedStateMask;

    savedStateMask = x3_gFontStateMask;
    colours[0] = firstColour;
    colours[1] = secondColour;
    prim.count = 0;
    primColor(colours[(colourNibbles >> 12) & 1]);
    primVertex(&prim, rect->left, rect->top, x3_gFontDepthIndex);
    primColor(colours[(colourNibbles >> 8) & 1]);
    primVertex(&prim, rect->right, rect->top, x3_gFontDepthIndex);
    primColor(colours[(colourNibbles >> 4) & 1]);
    primVertex(&prim, rect->left, rect->bottom, x3_gFontDepthIndex);
    primColor(colours[colourNibbles & 1]);
    primVertex(&prim, rect->right, rect->bottom, x3_gFontDepthIndex);
    x3_ui2d_draw(X3_DRAW_TRIANGLE_STRIP, X3_UI2D_BLEND | X3_UI2D_GOURAUD, prim.vertices, prim.count);
    x3_fontQueueColorState(savedStateMask);
}

/* A blended, shaded triangle fan of the points from the last to the first: each takes colourTable[index] for the
 * 4-bit index in colourIndexes (low nibble first). Then restores the font colour. */
void x3_fontQueueFanPoints(ScreenPoint *points, u32 *colourTable, u32 colourIndexes, int pointCount) {
    int i;
    int savedStateMask = x3_gFontStateMask;
    FontPrim prim;

    prim.count = 0;
    for (i = pointCount - 1; i >= 0 && prim.count < FONT_PRIM_VERTICES; i--) {
        primColor(colourTable[colourIndexes & 0xF]);
        colourIndexes >>= 4;
        primVertex(&prim, points[i].x, points[i].y, x3_gFontDepthIndex);
    }
    x3_ui2d_draw(X3_DRAW_TRIANGLE_FAN, X3_UI2D_BLEND | X3_UI2D_GOURAUD, prim.vertices, prim.count);
    x3_fontQueueColorState(savedStateMask);
}

/* The outline of a rect: four blended lines through its points offset by 16 in the four directions in the outline
 * colour (the state colour with a quarter of its alpha), then a fifth line, the rect's diagonal itself, in the state
 * colour one depth step further. */
void x3_fontQueueOutline(u16 startX, u16 startY, u16 endX, u16 endY) {
    FontPrim prim;
    u32 color = x3_gFontStateMask;
    u32 outlineColor = (color & 0xFFFFFF) | ((color >> 26) << 24);

    prim.count = 0;
    primColor(outlineColor);
    primVertex(&prim, endX + 16, endY, x3_gFontDepthIndex);
    primVertex(&prim, startX + 16, startY, x3_gFontDepthIndex);
    primVertex(&prim, startX, startY + 16, x3_gFontDepthIndex);
    primVertex(&prim, endX, endY + 16, x3_gFontDepthIndex);
    primVertex(&prim, endX - 16, endY, x3_gFontDepthIndex);
    primVertex(&prim, startX - 16, startY, x3_gFontDepthIndex);
    primVertex(&prim, startX, startY - 16, x3_gFontDepthIndex);
    primVertex(&prim, endX, endY - 16, x3_gFontDepthIndex);
    primColor(color);
    primVertex(&prim, startX, startY, x3_gFontDepthIndex + 1);
    primVertex(&prim, endX, endY, x3_gFontDepthIndex + 1);
    x3_ui2d_draw(X3_DRAW_LINES, X3_UI2D_BLEND, prim.vertices, prim.count);
}

/* The inner rect of a frame: inset packs the x step (high bits, or the whole value when they are 0) and the y step
 * (low nibble), in pixels. */
static void bevelInner(FontRect *inner, const FontRect *rect, int inset) {
    int insetX = inset >> 4;
    int insetY = (inset & 0xF) << 4;

    if (insetX == 0) {
        insetX = inset;
    }
    insetX <<= 4;
    inner->left = rect->left + insetX;
    inner->top = rect->top + insetY;
    inner->right = rect->right - insetX;
    inner->bottom = rect->bottom - insetY;
}

/* A two-colour frame of rect: the top and right edges of the ring between rect and the inner rect in firstColor, the
 * left and bottom edges in secondColor, as two blended strips. Then restores the font colour. */
void x3_fontQueueBevelFrame(FontRect *rect, int inset, int firstColor, int secondColor) {
    FontPrim prim;
    FontRect inner;
    int savedStateMask;

    if (inset != 0) {
        bevelInner(&inner, rect, inset);
        savedStateMask = x3_gFontStateMask;
        prim.count = 0;
        primColor(firstColor);
        primVertex(&prim, rect->left, rect->top, x3_gFontDepthIndex);
        primVertex(&prim, inner.left, inner.top, x3_gFontDepthIndex);
        primVertex(&prim, rect->right, rect->top, x3_gFontDepthIndex);
        primVertex(&prim, inner.right, inner.top, x3_gFontDepthIndex);
        primVertex(&prim, rect->right, rect->bottom, x3_gFontDepthIndex);
        primVertex(&prim, inner.right, inner.bottom, x3_gFontDepthIndex);
        x3_ui2d_draw(X3_DRAW_TRIANGLE_STRIP, X3_UI2D_BLEND, prim.vertices, prim.count);
        prim.count = 0;
        primColor(secondColor);
        primVertex(&prim, rect->left, rect->top, x3_gFontDepthIndex);
        primVertex(&prim, inner.left, inner.top, x3_gFontDepthIndex);
        primVertex(&prim, rect->left, rect->bottom, x3_gFontDepthIndex);
        primVertex(&prim, inner.left, inner.bottom, x3_gFontDepthIndex);
        primVertex(&prim, rect->right, rect->bottom, x3_gFontDepthIndex);
        primVertex(&prim, inner.right, inner.bottom, x3_gFontDepthIndex);
        x3_ui2d_draw(X3_DRAW_TRIANGLE_STRIP, X3_UI2D_BLEND, prim.vertices, prim.count);
        x3_fontQueueColorState(savedStateMask);
    }
}

/* As fontQueueBevelFrame, with the frame vertices in the reverse order. */
void x3_fontQueueBevelFrameReversed(FontRect *rect, int inset, int firstColor, int secondColor) {
    FontPrim prim;
    FontRect inner;
    int savedStateMask;

    if (inset != 0) {
        bevelInner(&inner, rect, inset);
        savedStateMask = x3_gFontStateMask;
        prim.count = 0;
        primColor(firstColor);
        primVertex(&prim, rect->right, rect->top, x3_gFontDepthIndex);
        primVertex(&prim, inner.right, inner.top, x3_gFontDepthIndex);
        primVertex(&prim, rect->left, rect->top, x3_gFontDepthIndex);
        primVertex(&prim, inner.left, inner.top, x3_gFontDepthIndex);
        primVertex(&prim, rect->left, rect->bottom, x3_gFontDepthIndex);
        primVertex(&prim, inner.left, inner.bottom, x3_gFontDepthIndex);
        x3_ui2d_draw(X3_DRAW_TRIANGLE_STRIP, X3_UI2D_BLEND, prim.vertices, prim.count);
        prim.count = 0;
        primColor(secondColor);
        primVertex(&prim, rect->right, rect->top, x3_gFontDepthIndex);
        primVertex(&prim, inner.right, inner.top, x3_gFontDepthIndex);
        primVertex(&prim, rect->right, rect->bottom, x3_gFontDepthIndex);
        primVertex(&prim, inner.right, inner.bottom, x3_gFontDepthIndex);
        primVertex(&prim, rect->left, rect->bottom, x3_gFontDepthIndex);
        primVertex(&prim, inner.left, inner.bottom, x3_gFontDepthIndex);
        x3_ui2d_draw(X3_DRAW_TRIANGLE_STRIP, X3_UI2D_BLEND, prim.vertices, prim.count);
        x3_fontQueueColorState(savedStateMask);
    }
}

/* A framed rect: the two-colour frame of fontQueueBevelFrame, then the inner rect, filled with colour through
 * fontQueueRectTwoColors when blend is set and as a sprite in the current colour otherwise. */
void x3_fontDrawFramedRect(FontRect *rect, int inset, u32 colour, u32 blend) {
    FontRect inner;
    u32 mask;
    u32 tint;
    u32 blended;
    int stepX;
    int dy;

    mask = x3_gFontStateMask;
    stepX = inset >> 4;
    tint = x3_colorAddSaturated(mask, 0x202020, mask >> 24);
    if (stepX == 0) {
        stepX = inset;
    }
    if (blend != 0) {
        blended = x3_colorBlendAverageAlpha(colour, 0, colour >> 24);
    } else {
        blended = x3_colorBlendAverageAlpha(mask, 0, mask >> 24);
    }
    x3_fontQueueBevelFrame(rect, inset, tint, blended);
    dy = (inset & 0xF) * 16;
    if (blend != 0) {
        inner.left = rect->left + stepX * 16;
        inner.top = rect->top + dy;
        inner.right = rect->right - stepX * 16;
        inner.bottom = rect->bottom - dy;
        x3_fontQueueRectTwoColors(&inner, colour, mask, 0x1100);
        x3_fontQueueColorState(mask);
    } else {
        x3_fontQueueSprite((u16)(rect->left + stepX * 16), (u16)(rect->top + dy), (u16)(rect->right - stepX * 16),
                           (u16)(rect->bottom - dy));
    }
}

/* The tinted box of a font rect (the reversed frame), then either its inner rect in two colours (blendMode set) or a
 * sprite of it in the current colour. inset as for fontQueueBevelFrame. */
void x3_xglFontDrawBoxBlend(FontRect *rect, int inset, u32 colour, u32 blendMode) {
    FontRect innerRect;
    u32 stateMask;
    u32 tintColour;
    u32 fillColour;
    int insetX;
    int insetY;

    stateMask = x3_gFontStateMask;
    insetX = inset >> 4;
    tintColour = x3_colorAddSaturated(stateMask, 0x202020, stateMask >> 24);
    if (insetX == 0) {
        insetX = inset;
    }
    if (blendMode != 0) {
        fillColour = x3_colorBlendAverageAlpha(colour, 0, colour >> 24);
    } else {
        fillColour = x3_colorBlendAverageAlpha(stateMask, 0, stateMask >> 24);
    }
    x3_fontQueueBevelFrameReversed(rect, inset, tintColour, fillColour);
    insetY = (inset & 0xF) * 16;
    if (blendMode != 0) {
        innerRect.left = rect->left + insetX * 16;
        innerRect.top = rect->top + insetY;
        innerRect.right = rect->right - insetX * 16;
        innerRect.bottom = rect->bottom - insetY;
        x3_fontQueueRectTwoColors(&innerRect, colour, stateMask, 0x1100);
        x3_fontQueueColorState(stateMask);
    } else {
        x3_fontQueueSprite((rect->left + insetX * 16), (rect->top + insetY), (rect->right - insetX * 16),
                           (rect->bottom - insetY));
    }
}

/* The framed font box of rect with the depth test on: two blended corner-bevel strips in two colours and a black
 * triangle in front (depth + 1) at the bottom right, the rect in two colours, then an overlay pass when overlayLevel
 * is set. */
void x3_xglFontDrawFramedRect(FontRect *rect, s32 overlayLevel, s32 overlayColour) {
    FontPrim prim;
    s32 depth;

    x3_fontQueueDepthTest(1);
    depth = x3_gFontDepthIndex;
    prim.count = 0;
    primColor(0x73443C3A);
    primVertex(&prim, rect->right, rect->top, depth);
    primVertex(&prim, rect->right - 0x20, rect->top + 0x20, depth);
    primVertex(&prim, rect->left, rect->top, depth);
    primVertex(&prim, rect->left + 0x20, rect->top + 0x20, depth);
    primVertex(&prim, rect->left, rect->bottom, depth);
    primVertex(&prim, rect->left + 0x20, rect->bottom - 0x20, depth);
    x3_ui2d_draw(X3_DRAW_TRIANGLE_STRIP, X3_UI2D_BLEND, prim.vertices, prim.count);
    prim.count = 0;
    primColor(0x73181514);
    primVertex(&prim, rect->right, rect->top, depth);
    primVertex(&prim, rect->right - 0x20, rect->top + 0x20, depth);
    primVertex(&prim, rect->right, rect->bottom - 0x80, depth);
    primVertex(&prim, rect->right - 0x20, rect->bottom - 0x90, depth);
    primVertex(&prim, rect->right - 0x80, rect->bottom, depth);
    primVertex(&prim, rect->right - 0x90, rect->bottom - 0x20, depth);
    primVertex(&prim, rect->left, rect->bottom, depth);
    primVertex(&prim, rect->left + 0x20, rect->bottom - 0x20, depth);
    x3_ui2d_draw(X3_DRAW_TRIANGLE_STRIP, X3_UI2D_BLEND, prim.vertices, prim.count);
    prim.count = 0;
    x3_ui2d_color(0);
    primVertex(&prim, rect->right, rect->bottom, depth + 1);
    primVertex(&prim, rect->right - 0x80, rect->bottom, depth + 1);
    primVertex(&prim, rect->right, rect->bottom - 0x80, depth + 1);
    x3_ui2d_draw(X3_DRAW_TRIANGLES, X3_UI2D_BLEND, prim.vertices, prim.count);
    x3_fontQueueRectTwoColors(rect, 0x73221E1D, 0x73312A29, 0x11);
    if (overlayLevel != 0) {
        x3_gFontDepthIndex += 1;
        x3_fontQueueRectTwoColors(rect, (overlayColour & 0xFFFFFF) | (overlayLevel << 24), overlayColour & 0xFFFFFF,
                                  0x101);
        x3_gFontDepthIndex -= 1;
    }
    x3_fontQueueDepthTest(0);
}

/* Draws rect as a framed rect (xglFontDrawFramedRect) at level with the default colour 0xA8B234. */
void x3_xglFontDrawDefault(FontRect *rect, s32 level) {
    x3_xglFontDrawFramedRect(rect, level, 0xA8B234);
}

extern u8 x3_gFontAlphaScale;

/* Sets the font alpha scale gFontAlphaScale. */
void x3_xglFontSetAlphaScale(s32 alphaScale) {
    x3_gFontAlphaScale = alphaScale;
}

/* Returns the font alpha scale gFontAlphaScale. */
s32 x3_xglFontGetAlphaScale(void) {
    return x3_gFontAlphaScale;
}

/* Scales the low byte of alpha by gFontAlphaScale (>> 7), clamped to 0xFF, and returns that byte. */
s32 x3_xglFontScaleAlpha(s32 alpha) {
    s32 scaled;

    scaled = ((alpha & 0xFF) * x3_gFontAlphaScale) >> 7;
    if (scaled >= 0x100) {
        scaled = 0xFF;
    }
    return scaled & 0xFF;
}

/* Scales the top byte (alpha) of color by gFontAlphaScale (>> 7), clamped to 0xFF; the RGB bits are kept. */
s32 x3_xglFontScaleColorAlpha(u32 color) {
    s32 scaled;

    scaled = (color >> 0x18) * x3_gFontAlphaScale;
    scaled >>= 7;
    if (scaled >= 0x100) {
        scaled = 0xFF;
    }
    return (color & 0xFFFFFF) | (scaled << 0x18);
}

extern u8 x3_gFontColorScale;

/* Sets the font colour scale gFontColorScale. */
void x3_xglFontSetColorScale(u8 colorScale) {
    x3_gFontColorScale = colorScale;
}

/* Returns the font colour scale gFontColorScale. */
u8 x3_xglFontGetColorScale(void) {
    return x3_gFontColorScale;
}

/* Scales the low byte of channelValue by gFontColorScale (>> 7), clamped to 0xFF, and returns that byte. */
s32 x3_xglFontScaleColorChannel(s32 channelValue) {
    s32 scaled;

    scaled = ((channelValue & 0xFF) * x3_gFontColorScale) >> 7;
    if (scaled >= 0x100) {
        scaled = 0xFF;
    }
    return scaled & 0xFF;
}

/* Sets the font depth index gFontDepthIndex. */
void x3_xglFontSetDepthIndex(s32 depthIndex) {
    x3_gFontDepthIndex = depthIndex;
}

/* Increments the font depth index gFontDepthIndex by one. */
void x3_xglFontDepthIndexInc(void) {
    x3_gFontDepthIndex += 1;
}

/* Decrements the font depth index gFontDepthIndex by one. */
void x3_xglFontDepthIndexDec(void) {
    x3_gFontDepthIndex -= 1;
}

/* Adds delta to the font depth index gFontDepthIndex. */
void x3_xglFontDepthIndexAdd(s32 delta) {
    x3_gFontDepthIndex += delta;
}

/* Returns the font depth index gFontDepthIndex. */
s32 x3_xglFontGetDepthIndex(void) {
    return x3_gFontDepthIndex;
}

/* Prints text at x, y at depth gFontDepthIndex + 2 (through xglFontPrint). */
void x3_xglFontPrintIndexed(s32 x, s32 y, const char *text) {
    x3_xglFontPrint(x, y, x3_gFontDepthIndex + 2, text);
}

/* Returns the font state mask gFontStateMask. */
s32 x3_xglFontGetStateMask(void) {
    return x3_gFontStateMask;
}

/* The button picture a text asks for with "%button<digit>" (gPendingGlyphRequest and its fellows, main/helpLine.h):
 * the font draws it at the end of the title text (xglFontPrintTitledText), and the help line at the end of its own. */

/* Text callback of "%button<digit>": records a pending button picture of kind buttonKind at the cursor (its x and
 * y + 4, and the cursor's alpha as its shade), then moves the cursor past it (15 pixels for kinds 4 and up, 20
 * otherwise). */
void x3_xglFontQueueButtonGlyph(FontDrawCursor *cursor, unsigned int buttonKind) {
    unsigned short positionX;
    unsigned short positionY;

    x3_gPendingGlyphButton = (unsigned char)buttonKind;
    positionY = cursor->y;
    positionX = cursor->x;
    x3_gPendingGlyphY = positionY + 4;
    x3_gPendingGlyphShade = cursor->alpha;
    x3_gPendingGlyphX = positionX;
    if ((unsigned char)buttonKind >= 4u) {
        cursor->x = positionX + 0xF;
    } else {
        cursor->x = positionX + 0x14;
    }
    x3_gPendingGlyphRequest = 1;
}

/* Rewrites each "%button<digit>" in text, in place, into the callback code that calls xglFontQueueButtonGlyph with
 * the digit: the code, three bytes that name the callback and the four bytes of its argument (the eight bytes of
 * the tag). A callback code already in place is skipped whole. PORT: the three bytes hold the number the font gave
 * the function (xglFontRegisterExtFunc) where the original wrote its address. */
void x3_xglFontExpandButtonEscapes(char *text) {
    unsigned int callback;

    if (text == 0) {
        return;
    }
    callback = (unsigned int)x3_xglFontRegisterExtFunc(x3_xglFontQueueButtonGlyph);
    while (*text != 0) {
        if (*text & 0x80) {
            text++;
        } else if (*text == '%' && text[1] == 'b' && text[2] == 'u' && text[3] == 't' && text[4] == 't' &&
                   text[5] == 'o' && text[6] == 'n' && text[7] != 0) {
            u8 buttonDigit = text[7] - '0';

            text[0] = FONT_OP_CALLBACK;
            text[1] = callback >> 16;
            text[2] = callback >> 8;
            text[3] = callback;
            text[4] = 0;
            text[5] = 0;
            text[6] = 0;
            text[7] = buttonDigit;
            text += 7;
        } else if (*text == FONT_OP_CALLBACK) {
            text += 7;
        }
        text++;
    }
}

extern char *x3_gFontNumberBuffer;

/* Copies text into gFontNumberBuffer: a control code (below 32) is copied whole, and a literal backslash-n becomes a
 * line feed followed by the code 7. Used by xglFontPrintTitledText. */
char *x3_xglFontCopyWithLineBreaks(char *text) {
    char *cursor = x3_gFontNumberBuffer;

    if (text != 0) {
        while (*text != 0) {
            if ((u8)*text < 32) {
                int remainingParamBytes = x3_xglFontGetSPcodeSize((u8)text[0], (const unsigned char *)text);

                while (remainingParamBytes > 0) {
                    *cursor++ = *text++;
                    remainingParamBytes--;
                }
            } else if (*text == '\\' && text[1] == 'n') {
                *cursor++ = '\n';
                *cursor++ = 7;
                text += 2;
                continue;
            }
            *cursor++ = *text++;
        }
    }
    *cursor = 0;
    return x3_gFontNumberBuffer;
}

/* Same as xglFontCopyWithLineBreaks, but a literal backslash-n becomes a space followed by the code 7. */
char *x3_xglFontCopyWithSpaceBreaks(const char *text) {
    char *cursor = x3_gFontNumberBuffer;

    if (text != 0) {
        while (*text != 0) {
            if ((u8)*text < 32) {
                int remainingParamBytes = x3_xglFontGetSPcodeSize((u8)text[0], (const unsigned char *)text);

                while (remainingParamBytes > 0) {
                    *cursor++ = *text++;
                    remainingParamBytes--;
                }
            } else if (*text == '\\' && text[1] == 'n') {
                *cursor++ = ' ';
                *cursor++ = 7;
                text += 2;
                continue;
            }
            *cursor++ = *text++;
        }
    }
    *cursor = 0;
    return x3_gFontNumberBuffer;
}

void x3_xglFontPrintTitle(void);
void x3_xglFontPrintScaleEscape(s32 code);
void x3_xglFontPrintShadowEffect(s32 a, s32 b, s32 c);
void x3_xglFontSetColor(s32 r, s32 g, s32 b);
void x3_xglFontPrintAlphaCommand(s32 a, s32 b, s32 c);
void x3_xglFontResetState(void);
void x3_xglFontQueueFlaggedRow(u16 x, u16 y, s32 rowFlagMask);

/* Prints a text with the button tags expanded: first sets up the title state (xglFontPrintTitle, the shadow effect, the
 * RGB of gFontStateMask at colour scale 0x80 and the old colour scale as alpha, then xglFontTitleString, line height
 * 22), then prints text (backslash-n turned into a line feed and the code 7) at (x, y) at depth index + 2. Then it
 * draws the pending button picture when the text asked for one and clears the request. labelValue only fed a label
 * record of the original that nothing read. */
void x3_xglFontPrintTitledText(s32 x, s32 y, char *text, s32 labelValue) {
    u8 colorScale;
    s32 stateMask;
    char *escapedText;
    u8 fadeLevel;

    (void)labelValue;
    if (text != 0) {
        colorScale = x3_xglFontGetColorScale();
        stateMask = x3_xglFontGetStateMask();
        x3_xglFontExpandButtonEscapes(text);
        x3_xglFontPrintTitle();
        x3_xglFontPrintScaleEscape(14);
        x3_xglFontPrintShadowEffect(0, 0, 0);
        x3_xglFontSetColorScale(128);
        x3_xglFontSetColor(stateMask & 0xff, (stateMask & 0xff00) >> 8, ((u32)stateMask >> 16) & 0xff);
        x3_xglFontPrintAlphaCommand(68, 0, colorScale);
        x3_xglFontSetColorScale(colorScale);
        x3_xglFontPrintIndexed(0, 0, x3_xglFontTitleString);
        escapedText = x3_xglFontCopyWithLineBreaks(text);
        x3_xglFontPrintIndexed(x, y, escapedText);
        x3_xglFontResetState();
        fadeLevel = x3_gPendingGlyphShade;
        if (x3_gPendingGlyphRequest != 0) {
            x3_fontQueueColorState((s32)((u32)fadeLevel << 24 | 0x808080));
            x3_xglFontQueueFlaggedRow(((x3_gPendingGlyphX * 16) + 0x6FF8) & 0xFFF8, ((x3_gPendingGlyphY * 16) + 0x71F8) & 0xFFF8,
                                      1 << x3_gPendingGlyphButton);
            x3_gPendingGlyphRequest = 0;
        }
    }
}

/* The title string (the line height 22) and the font state mask. */
const char x3_xglFontTitleString[8] = {0x15, 0x02, 0x01, 0x16, 0x00, 0x00, 0x00, 0x00};
s32 x3_gFontStateMask = 0;
