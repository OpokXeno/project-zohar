#include "common.h"

#include "main/balloonTail.h"
#include "main/fontQueue.h"
#include "main/selectBox.h"
#include "main/textPacketWrite.h"
#include "main/textStep.h"
#include "main/windowFrame.h"
#include "main/xgl_font.h"
#include "main/xgl_render.h"
#include "shared.h"
#include "x3_balloon.h"
#include "x3_frame.h"
#include "x3_nj_draw.h"
#include "x3_picture.h"
#include "x3_ui2d.h"

/* Port: the window frames, the name plate, the page cursor, the button pictures and the fades draw at once on the
 * 2D layer (x3_nj_draw.h, x3_ui2d.h, x3_balloon.h). The original wrote their drawing registers into GIF packets that
 * the deferred queue sent later, so their functions took the packet and a record count. None of that is left: a drawer
 * is called from the deferred queue or the font queue at the time it draws. */

extern s32 x3_gNameplateInactive;
extern u8 x3_gMenuAtlasBuffer[];

void x3_scratchWindowLocalToScreen(f32 *screen, const f32 *point);
struct XglTextureTransSet;
struct XglTextureTransSet *x3_fontResourceGet(void);
void x3_xglTextureTransSetUpload(struct XglTextureTransSet *textureSet);
void x3_xglPacketTextureTrans(void *buffer);

_Static_assert(offsetof(TextStep, rectLeft) == offsetof(WindowBoxView, coords), "window box view");
_Static_assert(offsetof(TextStep, visibility) == offsetof(WindowBoxView, scale), "window box view");
_Static_assert(offsetof(TextStep, openTimer) == offsetof(WindowBoxView, progress), "window box view");
_Static_assert(offsetof(TextStep, colourText) == offsetof(WindowBoxView, fontMask), "window box view");
_Static_assert(offsetof(TextStep, colourBox) == offsetof(WindowBoxView, boxColour), "window box view");
_Static_assert(offsetof(struct SelectBox, posX) == offsetof(WindowBoxView, coords), "window box view");
_Static_assert(offsetof(struct SelectBox, scale) == offsetof(WindowBoxView, scale), "window box view");
_Static_assert(offsetof(struct SelectBox, fadeLevel) == offsetof(WindowBoxView, progress), "window box view");
_Static_assert(offsetof(struct SelectBox, colorWord0) == offsetof(WindowBoxView, fontMask), "window box view");
_Static_assert(offsetof(struct SelectBox, colorWord1) == offsetof(WindowBoxView, boxColour), "window box view");

/* The atlas the font and the window pieces are cut from has 32 blocks of texture memory to a base of texture_base. */
#define WINDOW_ATLAS_BLOCKS_PER_BASE 32
#define WINDOW_ATLAS_BUFFER_WIDTH 16
#define WINDOW_ATLAS_FORMAT 0x13

/* Clears gNameplateInactive: the name plate goes back to its normal colours. */
void x3_nameplateResetInactive(void) {
    x3_gNameplateInactive = 0;
}

/* The drawing state of the font queue for a box: no depth test, full alpha scale, the colour state and the page the
 * box is drawn into (the page on show). */
static void windowBoxQueueState(u32 fontMask) {
    x3_fontQueueDepthTest(0);
    x3_xglFontSetAlphaScale(128);
    x3_fontQueueColorState((s32)fontMask);
    x3_fontQueueFrameBuffer(x3_gRenderStateBlock.display_buffer_base, 0);
}

/* Writes the GS 12.4 rect of a dialogue band into rectOut: x is fixed, y comes from coords[1] and
 * coords[3] shifted by yOffset. Returns the shifted top y. */
f32 x3_dialogueBandRectWrite(FontRect *rectOut, const f32 *coords, f32 yOffset) {
    f32 rectTopY;

    rectTopY = coords[1] + yOffset;
    rectOut->left = 0x6F88;
    rectOut->right = (u16)-0x6F98;
    rectOut->bottom = (u16)((((s32)(coords[3] - yOffset)) * 0x10) + 0x71F8);
    rectOut->top = (u16)((((s32)rectTopY) * 0x10) + 0x71F8);
    return rectTopY;
}

/* Writes the rect of a dialogue band that collapses toward its middle:
 * the offset is half the box height times (1 - animationProgress). */
f32 x3_dialogueBandRectCollapse(FontRect *rectOut, const WindowBoxView *sprite) {
    f32 height = sprite->coords[3] - sprite->coords[1];
    f32 remaining = 1.0f - sprite->progress;
    f32 collapseOffset = ZGS_DOUBLE_TO_FLOAT(height * 0.5 * remaining);
    return x3_dialogueBandRectWrite(rectOut, sprite->coords, collapseOffset);
}

/* Writes the rect of a dialogue band that bobs: the offset is (1 - sin(animationProgress * 1.57)) times half the box
 * height. */
void x3_dialogueBandRectBob(FontRect *rectOut, const WindowBoxView *sprite) {
    f32 bobOffset;

    bobOffset = (1.0f - sinf(sprite->progress * 1.57f)) * ((sprite->coords[3] - sprite->coords[1]) * 0.5f);
    x3_dialogueBandRectWrite(rectOut, sprite->coords, bobOffset);
}

/* Writes the rect of a dialogue band that slides in: the offset is (1 - animationProgress) * -35. */
void x3_dialogueBandRectSlideIn(FontRect *rectOut, const WindowBoxView *sprite) {
    x3_dialogueBandRectWrite(rectOut, sprite->coords, (1.0f - sprite->progress) * -35.0f);
}

/* Queues the dialogue band of one window; its rect and alpha come from the slide-in, bob or static path chosen by
 * flags. */
void x3_dialogueBandDraw(const WindowBoxView *sprite) {
    FontRect rect;
    f32 alphaScale;
    u32 channelAlphas[2];

    if ((sprite->flags & 0x6) != 0) {
        if ((sprite->flags & 0x40) != 0) {
            alphaScale = sprite->scale * ((sprite->progress * 2.0f) - 1.0f);
            if (alphaScale < 0.0f) {
                return;
            }
            x3_dialogueBandRectSlideIn(&rect, sprite);
        } else {
            alphaScale = sprite->scale * sprite->progress;
            if ((sprite->flags & 0x20) != 0) {
                x3_dialogueBandRectBob(&rect, sprite);
            } else {
                x3_dialogueBandRectCollapse(&rect, sprite);
            }
        }
    } else {
        x3_dialogueBandRectWrite(&rect, sprite->coords, 0.0f);
        alphaScale = sprite->scale;
    }
    channelAlphas[0] = zgs_console_to_uint((sprite->fontMask >> 24) * alphaScale);
    channelAlphas[1] = zgs_console_to_uint((sprite->boxColour >> 24) * alphaScale);
    windowBoxQueueState((sprite->fontMask & 0x00FFFFFF) | (channelAlphas[0] << 24));
    {
        int savedAnchor = x3_frame_anchor();

        x3_frame_anchor_set(ZR_ANCHOR_SPAN);
        x3_xglFontDrawBoxBlend(&rect, 4, (sprite->boxColour & 0x00FFFFFF) | (channelAlphas[1] << 24), 1);
        x3_frame_anchor_set(savedAnchor);
    }
}

/* The GS 12.4 rect of a window box from its coords (0x7000/0x7200 origin). */
static void windowBoxRect(FontRect *rect, f32 left, f32 top, f32 right, f32 bottom) {
    rect->left = (u16)((((s32)left) * 0x10) + 0x7000);
    rect->top = (u16)((((s32)top) * 0x10) + 0x7200);
    rect->right = (u16)((((s32)right) * 0x10) + 0x7000);
    rect->bottom = (u16)((((s32)bottom) * 0x10) + 0x7200);
}

/* Queues the text box of a view sprite: GS 12.4 screen rect from coords (0x7000/0x7200 origin), then its font and box
 * colours. */
void x3_windowBoxDraw(const WindowBoxView *sprite) {
    FontRect rect;

    windowBoxRect(&rect, sprite->coords[0], sprite->coords[1], sprite->coords[2], sprite->coords[3]);
    windowBoxQueueState(sprite->fontMask);
    x3_xglFontDrawBoxBlend(&rect, 3, sprite->boxColour, 1);
}

/* One box of the animated window at the rect (left, top, right, bottom) with the alpha, in the box colour. */
static void windowBoxAnimatedPiece(const WindowBoxView *sprite, f32 left, f32 top, f32 right, f32 bottom, s32 alpha) {
    FontRect rect;

    windowBoxRect(&rect, left, top, right, bottom);
    x3_xglFontDrawBoxBlend(&rect, 3, (sprite->boxColour & 0x00FFFFFF) | ((u32)alpha << 24), 1);
}

/* Queues the animated plain box of a window unless flags bit 0x40 is set and the progress is below 0.5. Port: the
 * original drew the box once into the work page and pasted the page one or two times with a fixed alpha, a pulse (two
 * pastes, one squeezed by the pulse and one grown by the fade offset) or an inset (one paste grown by 20). The pastes
 * of a plain box are the box drawn again at the pasted rect with the paste alpha, so the box is drawn at each rect
 * directly and the work page is left to the balloons. The stretch of the box's own edge bevel is the only change. */
void x3_windowBoxAnimatedDraw(const WindowBoxView *sprite) {
    const f32 *coords = sprite->coords;
    f32 progress = sprite->progress;
    f32 x = coords[0];
    f32 y = coords[1];
    f32 z = coords[2];
    f32 w = coords[3];

    if ((sprite->flags & 0x40) != 0 && progress < 0.5f) {
        return;
    }
    windowBoxQueueState((sprite->fontMask & 0x00FFFFFF) | 0x80000000);
    if ((sprite->flags & 0x40) == 0) {
        f32 pulse = (0.5f - __builtin_fabsf(0.5f - progress)) * (w - y);
        f32 fade;
        f32 offset;

        if (sprite->flags & 2) {
            fade = progress;
        } else {
            fade = 1.0f - progress;
        }
        offset = fade * 15.0f;
        windowBoxAnimatedPiece(sprite, x, y + pulse, z, w - pulse,
                               (s32)((f32)(sprite->fontMask >> 24) * sprite->scale * progress));
        windowBoxAnimatedPiece(sprite, x - offset, y - offset, z + offset, w + offset,
                               (s32)((f32)(sprite->fontMask >> 24) * sprite->scale * (1.0f - fade)));
    } else {
        f32 signedProgress = progress + progress - 1.0f;
        f32 margin = 20.0f;

        windowBoxAnimatedPiece(sprite, x - margin, y - margin, z + margin, w + margin,
                               (s32)((f32)(sprite->fontMask >> 24) * signedProgress * sprite->scale));
    }
}

/* Draws the full-picture black layer with the alpha in the top byte of colour. */
static void fadeLayerDraw(u32 colour) {
    X3NjBuilder builder;
    int savedAnchor = x3_frame_anchor();

    x3_frame_anchor_set(ZR_ANCHOR_FILL);
    x3_njb_init(&builder);
    x3_njb_depth_write(&builder, 0);
    x3_njb_blend_word(&builder, 0x44);
    x3_njb_begin(&builder, X3_NJB_SPRITES, 1);
    x3_njb_color(&builder, colour);
    x3_njb_vertex_held(&builder, 0x7000, 0x7200, 0xFFFFFF);
    x3_njb_vertex(&builder, 0x9000, 0x8E00, 0xFFFFFF);
    x3_njb_end(&builder);
    x3_frame_anchor_set(savedAnchor);
}

/* Draws the fade layer of the balloon batch, its colour alpha being fadeAmount * 70 in the top byte. */
void x3_fadeLayerAppend(f32 fadeAmount) {
    fadeLayerDraw((u32)(x3_njb_fixed(fadeAmount * 70.0f) << 0x18));
}

/* Draws the fade layer with the colour alpha taken from *fadeAmount (scaled by 105). */
void x3_fadeLayerPacketWrite(void *fadeAmount) {
    fadeLayerDraw((u32)(x3_njb_fixed(*(const f32 *)fadeAmount * 105.0f) << 0x18));
}

/* Prepares the font texture for upload. Returns 0 when there is no font buffer, or, while the message minigame
 * flag is set, when the second texture set (fontResourceGet) is missing, returns 1 otherwise. */
s32 x3_fontTexturePrepare(void) {
    void *texture = x3_gMenuAtlasBuffer;

    if (texture == 0) {
        return 0;
    }
    x3_xglPacketTextureTrans(texture);
    if (x3_gMessageMinigameFlag != 0) {
        texture = x3_fontResourceGet();
        if (texture == 0) {
            return 0;
        }
        x3_xglTextureTransSetUpload(texture);
    }
    return 1;
}

/* Makes the pictures of the minigame's secondary texture set (Picture.xtx) the ones that later draws find at
 * aux_page2 (1024 blocks past texture_base), leaving the menu atlas (window0.xtx) untouched at texture_base for
 * button icons and frames. */
void x3_xglTextureTransSetUpload(struct XglTextureTransSet *textureSet) {
    unsigned int offset =
        (unsigned int)(x3_gRenderStateBlock.aux_page2 - x3_gRenderStateBlock.texture_base) * WINDOW_ATLAS_BLOCKS_PER_BASE;

    x3_picture_set_uploaded_at(textureSet, offset);
}

/* The place in the atlas of the window pieces of one display mode: the texel origin of the frame and the offset of
 * its palette in blocks. */
typedef struct WindowFramePage {
    s32 originX;
    s32 originY;
    u16 clutOffset;
} WindowFramePage;

static const WindowFramePage sWindowFramePages[2] = {{0x244, 0x71, 936}, {0x5F, 0x88, 824}};

/* The tail of the balloon being drawn: built by balloonFrameDraw, read by the wedge and by the paste of the tail. */
static BalloonTailState sTailState;
/* The fixed alpha the balloon is pasted with (0 to 128), which the tail on the picture shares. */
static s32 sTailPasteAlpha = 0x80;

/* The nine-piece frame table: rows 0 and 1 hold the texel columns and rows, rows 2 and 3 the screen columns and
 * rows of the four lines that cut the frame into nine pieces. */
static s32 sBalloonFrameTable[4][4];

/* Sets the cell at [row][column] of the nine-piece frame table to cellValue. */
static void balloonFrameTableSet(s32 row, s32 column, s32 cellValue) {
    sBalloonFrameTable[row][column] = cellValue;
}

/* Returns the cell at [row][column] of the nine-piece frame table. */
static s32 balloonFrameTableGet(s32 row, s32 column) {
    return sBalloonFrameTable[row][column];
}

/* Adds delta to the four cells of one row of the nine-piece frame table. */
static void balloonFrameTableRowAdd(s32 tableRow, s32 rowDelta) {
    sBalloonFrameTable[tableRow][0] += rowDelta;
    sBalloonFrameTable[tableRow][1] += rowDelta;
    sBalloonFrameTable[tableRow][2] += rowDelta;
    sBalloonFrameTable[tableRow][3] += rowDelta;
}

/* Packs (x, y) into one GS XYZ word (12.4 fixed point with the 0x7000/0x7200 origin). */
static inline u32 windowFrameX(f32 x) {
    return (u32)(((s32)x << 4) + 0x7000) & 0xFFFF;
}

static inline u32 windowFrameY(f32 y) {
    return (u32)(((s32)y << 4) + 0x7200) & 0xFFFF;
}

/* Converts a pixel row to the GS 12.4 Y coordinate of the window boxes. */
static inline s32 gsPrimitiveY(s32 pixelY) {
    pixelY <<= 4;
    pixelY += 0x7200;
    return pixelY;
}

/* Converts a pixel column to the GS 12.4 X coordinate of the window boxes. */
static inline s32 gsPrimitiveX(s32 x) {
    x <<= 4;
    x += 0x7000;
    return x;
}

/* Clamps a coordinate to 0..0xFFFF. */
static inline s32 windowFrameClampU16(s32 coordinate) {
    s32 clamped = coordinate;
    if (clamped < 0) {
        clamped = 0;
    }
    if (clamped > 0xFFFF) {
        clamped = 0xFFFF;
    }
    return clamped;
}

/* The UV of the tail wedge: the first and last corner pair use 0x2750 or, for an edge that the result marks, 0x2830. */
static int wedgeU(s32 alternate) {
    return alternate == 0 ? 0x2750 : 0x2830;
}

/* Draws the balloon tail wedge into the open work page: the corner vertices with their UV and colour, then the clamped
 * wave-point fan that clears the part of the wedge inside the box. tex0 is the texture word of the frame pieces. */
static void balloonTailWedgeDraw(u64 tex0, u32 colour) {
    X3NjBuilder builder;
    const BalloonTailState *tail = &sTailState;
    const Corner *corner = &tail->primaryDest[0];
    u32 clampX;
    u32 clampY;

    x3_njb_init(&builder);
    x3_njb_texture_word(&builder, tex0);
    x3_njb_begin(&builder, X3_NJB_TRIANGLE_STRIP, 1);
    x3_njb_color(&builder, colour);
    x3_njb_uv(&builder, wedgeU(tail->primaryResult), 0x790);
    x3_njb_vertex_held(&builder, windowFrameX(corner[0].x), windowFrameY(corner[0].y), 0);
    x3_njb_vertex_held(&builder, windowFrameX(corner[1].x), windowFrameY(corner[1].y), 0);
    x3_njb_uv(&builder, 0x27C0, 0x790);
    x3_njb_vertex(&builder, windowFrameX(corner[2].x), windowFrameY(corner[2].y), 0);
    x3_njb_vertex(&builder, windowFrameX(corner[3].x), windowFrameY(corner[3].y), 0);
    x3_njb_uv(&builder, wedgeU(tail->secondaryResult), 0x790);
    x3_njb_vertex(&builder, windowFrameX(corner[4].x), windowFrameY(corner[4].y), 0);
    x3_njb_vertex(&builder, windowFrameX(corner[5].x), windowFrameY(corner[5].y), 0);
    x3_njb_end(&builder);
    clampX = (u32)windowFrameClampU16(gsPrimitiveX((s32)tail->sourceSnapshot.x));
    clampY = (u32)windowFrameClampU16(gsPrimitiveY((s32)tail->sourceSnapshot.y));
    x3_njb_begin(&builder, X3_NJB_TRIANGLE_FAN, 1);
    x3_njb_color(&builder, colour & 0xFFFFFF);
    x3_njb_uv(&builder, 0x27C0, 0x790);
    x3_njb_vertex_held(&builder, clampX, clampY, 0);
    x3_njb_vertex_held(&builder, windowFrameX(corner[0].x), windowFrameY(corner[0].y), 0);
    x3_njb_vertex(&builder, windowFrameX(corner[2].x), windowFrameY(corner[2].y), 0);
    x3_njb_vertex(&builder, windowFrameX(corner[4].x), windowFrameY(corner[4].y), 0);
    x3_njb_end(&builder);
}

/* Draws the nine-piece balloon frame into the open work page: sets the 4x4 table of texture coordinates for rect with
 * the page origin and the clut, draws the nine pieces, then builds the tail state of the speaker point and draws the
 * tail wedge. rect is (left, top, right, bottom) of the balloon in the page, tailPoint the speaker point or null,
 * colourBits the colour of the pieces. */
void x3_balloonFrameDraw(const f32 *rect, const f32 *tailPoint, u32 colourBits) {
    f32 width;
    f32 height;
    u16 clutBase;
    u32 clutPageOffset;
    u16 clutEnd;
    s32 column;
    s32 row;
    s32 mode;
    u64 tex0;
    u32 colour;

    mode = x3_gWindowParams[0].displayMode;
    if (mode == 0) {
        clutBase = x3_gRenderStateBlock.texture_base;
    } else {
        clutBase = x3_gRenderStateBlock.aux_page2;
    }
    width = rect[2] - rect[0];
    height = rect[3] - rect[1];
    clutBase <<= 5;
    clutPageOffset = sWindowFramePages[mode != 0].clutOffset;
    clutEnd = clutBase + clutPageOffset;
    balloonFrameTableSet(0, 0, 0);
    balloonFrameTableSet(0, 1, 16);
    balloonFrameTableSet(0, 2, 32);
    balloonFrameTableSet(0, 3, 48);
    balloonFrameTableSet(1, 0, 0);
    balloonFrameTableSet(1, 1, 16);
    balloonFrameTableSet(1, 2, 32);
    balloonFrameTableSet(1, 3, 48);
    balloonFrameTableSet(2, 0, 0);
    balloonFrameTableSet(2, 1, 16);
    balloonFrameTableSet(2, 2, (s32)(width - 16.0f));
    balloonFrameTableSet(2, 3, (s32)width);
    balloonFrameTableSet(3, 0, 0);
    balloonFrameTableSet(3, 1, 16);
    balloonFrameTableSet(3, 2, (s32)(height - 16.0f));
    balloonFrameTableSet(3, 3, (s32)height);
    balloonFrameTableRowAdd(0, sWindowFramePages[mode != 0].originX);
    balloonFrameTableRowAdd(1, sWindowFramePages[mode != 0].originY);
    balloonFrameTableRowAdd(2, (s32)rect[0]);
    balloonFrameTableRowAdd(3, (s32)rect[1]);
    tex0 = 0x29340000UL | clutBase | ((u64)(clutEnd) << 37) | 0x2000000680000000UL;
    colour = (colourBits & 0xFFFFFF) | 0x80000000;
    for (row = 0; row < 3; row++) {
        for (column = 0; column < 3; column++) {
            x3_balloonWorkSprite(tex0, balloonFrameTableGet(0, column) << 4, balloonFrameTableGet(1, row) << 4,
                                 balloonFrameTableGet(0, column + 1) << 4, balloonFrameTableGet(1, row + 1) << 4,
                                 (balloonFrameTableGet(2, column) << 4) + 0x7000,
                                 (balloonFrameTableGet(3, row) << 4) + 0x7200,
                                 (balloonFrameTableGet(2, column + 1) << 4) + 0x7000,
                                 (balloonFrameTableGet(3, row + 1) << 4) + 0x7200, colour);
        }
    }
    x3_balloonTailStateBuild(&sTailState, rect, (const Corner *)tailPoint, (s32)colourBits);
    if (sTailState.valid != 0) {
        balloonTailWedgeDraw(tex0, colour);
    }
}

/* Sets the fixed alpha (0 to 128) the balloon is pasted with. The tail on the picture is drawn with the same alpha. */
void x3_balloonTailPasteAlphaSet(s32 alpha) {
    sTailPasteAlpha = alpha;
}

/* Draws the outer part of the balloon tail on the picture: four work page points mapped to screen, then the texture,
 * colour, UV and vertices. The mapped points are vertex values, the balloon follows the anchor in the scene (wide
 * picture site). */
void x3_balloonTailPasteDraw(void) {
    X3NjBuilder builder;
    f32 topLeft[4];
    f32 bottomLeft[4];
    f32 topRight[4];
    f32 bottomRight[4];

    if (sTailState.valid != 0) {
        x3_scratchWindowLocalToScreen(topLeft, &sTailState.primarySource.x);
        x3_scratchWindowLocalToScreen(bottomLeft, &sTailState.secondarySource.x);
        x3_scratchWindowLocalToScreen(topRight, &sTailState.gateSource.x);
        x3_scratchWindowLocalToScreen(bottomRight, &sTailState.sourceSnapshot.x);
        x3_njb_init(&builder);
        x3_njb_atlas(&builder, 936);
        x3_njb_test_word(&builder, 0x3000D);
        x3_njb_blend_word(&builder, 0x64ULL | ((u64)sTailPasteAlpha << 32));
        x3_njb_depth_write(&builder, 0);
        x3_njb_begin(&builder, X3_NJB_TRIANGLE_STRIP, 1);
        x3_njb_color(&builder, (u32)sTailState.tailKind | 0x80000000);
        x3_njb_uv(&builder, wedgeU(sTailState.primaryResult), 0x790);
        x3_njb_vertex_held(&builder, (u32)x3_njb_fixed(topLeft[0]) & 0xFFFF, (u32)x3_njb_fixed(topLeft[1]) & 0xFFFF, 0);
        x3_njb_vertex_held(&builder, (u32)x3_njb_fixed(bottomRight[0]) & 0xFFFF,
                           (u32)x3_njb_fixed(bottomRight[1]) & 0xFFFF, 0);
        x3_njb_uv(&builder, 0x27C0, 0x790);
        x3_njb_vertex(&builder, (u32)x3_njb_fixed(topRight[0]) & 0xFFFF, (u32)x3_njb_fixed(topRight[1]) & 0xFFFF, 0);
        x3_njb_uv(&builder, wedgeU(sTailState.secondaryResult), 0x790);
        x3_njb_vertex_held(&builder, (u32)x3_njb_fixed(bottomRight[0]) & 0xFFFF,
                           (u32)x3_njb_fixed(bottomRight[1]) & 0xFFFF, 0);
        x3_njb_vertex(&builder, (u32)x3_njb_fixed(bottomLeft[0]) & 0xFFFF, (u32)x3_njb_fixed(bottomLeft[1]) & 0xFFFF,
                      0);
        x3_njb_end(&builder);
    }
}

/* The atlas texture of the original's window pieces at a palette offset in blocks, on the 2D state. */
static void windowAtlasTexture(unsigned int clutOffset) {
    unsigned int base = (unsigned int)x3_gRenderStateBlock.texture_base * WINDOW_ATLAS_BLOCKS_PER_BASE;

    x3_ui2d_texture(base, WINDOW_ATLAS_BUFFER_WIDTH, WINDOW_ATLAS_FORMAT, base + clutOffset, 1, 0);
}

/* A sprite vertex of the page cursor and the button pictures: GS register values and UV in sixteenths of a texel. */
static void spriteVertex(X3DrawVertex *vertex, u32 x, u32 y, u32 uv, u32 rgba) {
    vertex->x = (s32)(x & 0xFFFF);
    vertex->y = (s32)(y & 0xFFFF);
    vertex->z = 0xFFFFFF;
    vertex->rgba = rgba;
    vertex->u = (s32)(uv & 0x3FFF);
    vertex->v = (s32)((uv >> 16) & 0x3FFF);
}

/* Draws the page cursor marker at pos: two sprites of the atlas. A nonzero lowerBottomEdge lowers the bottom edge by 1
 * pixel instead of raising it by 4. The alpha test passes where alpha is not 0. */
void x3_pageCursorDraw(const f32 *pos, s32 lowerBottomEdge) {
    s32 xPixel;
    s32 yPixel;
    s32 yBottomPixel;
    X3DrawVertex vertices[4];

    yPixel = (s32)(pos[1] + 13.0f + x3_gWindowParams[0].originY);
    xPixel = (s32)(pos[0] + 4.0f + x3_gWindowParams[0].originX);
    yBottomPixel = lowerBottomEdge != 0 ? yPixel + 1 : yPixel - 4;
    windowAtlasTexture(816);
    x3_ui2d_test(1, 6, 0, 0, 0, 0, 1, 1);
    x3_ui2d_blend(0, 1, 0, 1, 0);
    spriteVertex(&vertices[0], xPixel * 16 + 0x7000, yPixel * 16 + 0x7200, 0x08700C40, 0x80808080);
    spriteVertex(&vertices[1], xPixel * 16 + 0x70B0, yPixel * 16 + 0x72B0, 0x09700D40, 0x80808080);
    spriteVertex(&vertices[2], xPixel * 16 + 0x7000, yBottomPixel * 16 + 0x7200, 0x08700B40, 0x80808080);
    spriteVertex(&vertices[3], xPixel * 16 + 0x70B0, yBottomPixel * 16 + 0x72B0, 0x09700C40, 0x80808080);
    x3_ui2d_draw(X3_DRAW_SPRITES, X3_UI2D_GOURAUD | X3_UI2D_TEXTURED | X3_UI2D_BLEND, vertices, 4);
}

/* Draws one button picture at pos. tagKind below 4 selects the short layout (a 19 pixel sprite), 4 and up the long one.
 * The caller has set the tests and the blend. */
void x3_buttonPictureDraw(const f32 *pos, s32 tagKind) {
    f32 xScreen;
    f32 yScreen;
    s32 xPixel;
    s32 yPixel;
    X3DrawVertex vertices[2];

    xScreen = pos[0] + x3_gWindowParams[0].originX;
    yScreen = pos[1] + x3_gWindowParams[0].originY;
    xPixel = (s32)xScreen;
    yPixel = (s32)yScreen;
    windowAtlasTexture(820);
    if (tagKind < 4) {
        spriteVertex(&vertices[0], xPixel * 16 + 0x7000, yPixel * 16 + 0x7200,
                     0x09600000UL | (((tagKind << 3) + tagKind) << 5), 0x80808080);
        tagKind = tagKind + 1;
        spriteVertex(&vertices[1], xPixel * 16 + 0x7130, yPixel * 16 + 0x7330,
                     0x0A900000UL | ((((tagKind << 3) + tagKind) << 5) + 16), 0x80808080);
    } else {
        tagKind = tagKind - 4;
        spriteVertex(&vertices[0], xPixel * 16 + 0x7000, yPixel * 16 + 0x7200,
                     0x09600000UL | ((((((tagKind << 1) + tagKind) << 3) - tagKind) << 4) + 1152), 0x80808080);
        tagKind = tagKind + 1;
        spriteVertex(&vertices[1], xPixel * 16 + 0x7180, yPixel * 16 + 0x7330,
                     0x0A900000UL | ((((((tagKind << 1) + tagKind) << 3) - tagKind) << 4) + 1168), 0x80808080);
    }
    x3_ui2d_draw(X3_DRAW_SPRITES, X3_UI2D_GOURAUD | X3_UI2D_TEXTURED | X3_UI2D_BLEND, vertices, 2);
}

/* Draws the name plate: a gradient band with a middle line and outer side ticks. labelBox holds the rect (left, top at
 * words 0 and 1, right, bottom at words 4 and 5). The colour pair follows gNameplateInactive. Queued by
 * stepStateDrawText through the deferred queue. */
void x3_nameplateDraw(const s32 *labelBox) {
    X3NjBuilder builder;
    s32 xLeft;
    s32 xLeftBorder;
    s32 xRight;
    s32 xRightBorder;
    s32 yTop;
    s32 yBottom;
    s32 xLeftScaled;
    s32 xRightScaled;
    s32 yMiddle;
    s32 yMiddleHigh;
    s32 yMiddleLow;
    u32 colourMidBand;
    u32 colourEdge;

    xLeftScaled = (s32)((f32)labelBox[0] + x3_gWindowParams[0].originX) << 4;
    xLeft = xLeftScaled + 0x7000;
    xRightScaled = (s32)((f32)labelBox[4] + x3_gWindowParams[0].originX) << 4;
    xRight = xRightScaled + 0x7000;
    yTop = gsPrimitiveY((s32)((f32)labelBox[1] + x3_gWindowParams[0].originY));
    yBottom = gsPrimitiveY((s32)((f32)labelBox[5] + x3_gWindowParams[0].originY));
    yMiddle = (yTop + yBottom) >> 1;
    yMiddleLow = yMiddle - 90;
    yMiddleHigh = yMiddle + 90;
    xLeftBorder = xLeftScaled + 0x7000 - 0x140;
    xRightBorder = xRightScaled + 0x7000 + 0x898;
    if (x3_gNameplateInactive == 0) {
        colourMidBand = 0xA0AA8C8C;
        colourEdge = 0x00DC0028;
    } else {
        colourMidBand = 0xA0646464;
        colourEdge = 0x00802828;
    }
    x3_njb_init(&builder);
    x3_njb_blend_word(&builder, 0x44);
    x3_njb_depth_write(&builder, 0);
    x3_njb_begin(&builder, X3_NJB_TRIANGLE_FAN, 1);
    x3_njb_color(&builder, colourMidBand);
    x3_njb_vertex_held(&builder, (u32)xLeft, (u32)yMiddle, 0xFFFFFF);
    x3_njb_vertex_held(&builder, (u32)xRight, (u32)yMiddle, 0xFFFFFF);
    x3_njb_color(&builder, colourEdge);
    x3_njb_vertex(&builder, (u32)xRight, (u32)yTop, 0xFFFFFF);
    x3_njb_vertex(&builder, (u32)xLeft, (u32)yTop, 0xFFFFFF);
    x3_njb_vertex(&builder, (u32)xLeftBorder, (u32)yMiddleLow, 0xFFFFFF);
    x3_njb_vertex(&builder, (u32)xLeftBorder, (u32)yMiddleHigh, 0xFFFFFF);
    x3_njb_vertex(&builder, (u32)xLeft, (u32)yBottom, 0xFFFFFF);
    x3_njb_vertex(&builder, (u32)xRight, (u32)yBottom, 0xFFFFFF);
    x3_njb_color(&builder, colourMidBand);
    x3_njb_vertex(&builder, (u32)xRight, (u32)yMiddle, 0xFFFFFF);
    x3_njb_end(&builder);
    x3_njb_begin(&builder, X3_NJB_TRIANGLE_FAN, 1);
    x3_njb_color(&builder, colourMidBand);
    x3_njb_vertex_held(&builder, (u32)xRight, (u32)yMiddle, 0xFFFFFF);
    x3_njb_color(&builder, colourEdge);
    x3_njb_vertex_held(&builder, (u32)xRight, (u32)yTop, 0xFFFFFF);
    x3_njb_vertex(&builder, (u32)xRightBorder, (u32)yMiddleLow, 0xFFFFFF);
    x3_njb_vertex(&builder, (u32)xRightBorder, (u32)yMiddleHigh, 0xFFFFFF);
    x3_njb_vertex(&builder, (u32)xRight, (u32)yBottom, 0xFFFFFF);
    x3_njb_end(&builder);
}

/* Switches the name plate to its grey colours (gNameplateInactive = 1): the speaker is inactive. nameplateDraw then
 * uses its second colour pair. */
void x3_nameplateSetInactive(void *unused) {
    (void)unused;
    x3_gNameplateInactive = 1;
}

/* Switches the name plate back to its normal colours (gNameplateInactive = 0). */
void x3_nameplateSetActive(void *unused) {
    (void)unused;
    x3_gNameplateInactive = 0;
}

/* Draws the bar behind the cursor row of a selection box: the rect (left, top, right, bottom in pixels) as a strip of
 * two triangles that fades from a faint top to a stronger bottom edge. Called by the font queue with its draw cursor,
 * which this drawer does not need. */
void x3_windowBoxCommandSend(FontDrawCursor *cursor, void *rectArgument) {
    const f32 *rect = rectArgument;
    X3NjBuilder builder;
    u32 left;
    u32 top;
    u32 right;
    u32 bottom;

    (void)cursor;
    left = (u32)(((s32)rect[0] << 4) + 0x7000);
    top = (u32)(((s32)rect[1] << 4) + 0x7200);
    right = (u32)(((s32)rect[2] << 4) + 0x7000);
    bottom = (u32)(((s32)rect[3] << 4) + 0x7200);
    x3_njb_init(&builder);
    x3_njb_blend_word(&builder, 0x44);
    x3_njb_depth_write(&builder, 0);
    x3_njb_begin(&builder, X3_NJB_TRIANGLE_STRIP, 1);
    x3_njb_color(&builder, 0x20A08080);
    x3_njb_vertex_held(&builder, left, top, 0xFFFFFF);
    x3_njb_vertex_held(&builder, right, top, 0xFFFFFF);
    x3_njb_vertex(&builder, left, bottom, 0xFFFFFF);
    x3_njb_color(&builder, 0x80A08080);
    x3_njb_vertex(&builder, right, bottom, 0xFFFFFF);
    x3_njb_end(&builder);
}

/* One fan of the keyword glow: the first two vertices in the colour, the rest in the faded colour. */
static void glowFan(X3NjBuilder *builder, const s32 *fanPoints, s32 held) {
    s32 index;

    x3_njb_begin(builder, X3_NJB_TRIANGLE_FAN, 1);
    x3_njb_color(builder, 0x284080FF);
    for (index = 0; index < held; index++) {
        x3_njb_vertex_held(builder, (u32)fanPoints[index * 2], (u32)fanPoints[index * 2 + 1], 0xFFFFFF);
    }
    x3_njb_color(builder, 0x4080FF);
}

/* Draws the glow behind a keyword label: an inset inner quad and four feathered outer glow bands derived from rect
 * (left, top at words 0 and 1, right, bottom at words 4 and 5, GS vertex units). Called by the font queue. */
void x3_keywordGlowSend(FontDrawCursor *cursor, void *rectArgument) {
    const s32 *rect = rectArgument;
    X3NjBuilder builder;
    s32 innerLeft = rect[0] + 60;
    s32 innerTop = rect[1] + 160;
    s32 innerRight = rect[4] - 60;
    s32 innerBottom = rect[5] - 160;
    s32 outerLeft = innerLeft - 150;
    s32 outerTop = innerTop - 150;
    s32 outerRight = innerRight + 150;
    s32 outerBottom = innerBottom + 150;
    s32 fan[4];

    (void)cursor;
    x3_njb_init(&builder);
    x3_njb_blend_word(&builder, 0x44);
    x3_njb_depth_write(&builder, 0);
    x3_njb_begin(&builder, X3_NJB_TRIANGLE_FAN, 1);
    x3_njb_color(&builder, 0x284080FF);
    x3_njb_vertex_held(&builder, (u32)innerLeft, (u32)innerTop, 0xFFFFFF);
    x3_njb_vertex_held(&builder, (u32)innerLeft, (u32)innerBottom, 0xFFFFFF);
    x3_njb_vertex(&builder, (u32)innerRight, (u32)innerBottom, 0xFFFFFF);
    x3_njb_vertex(&builder, (u32)innerRight, (u32)innerTop, 0xFFFFFF);
    x3_njb_end(&builder);

    fan[0] = innerLeft;
    fan[1] = innerTop;
    fan[2] = innerRight;
    fan[3] = innerTop;
    glowFan(&builder, fan, 2);
    x3_njb_vertex(&builder, (u32)innerLeft, (u32)outerTop, 0xFFFFFF);
    x3_njb_vertex(&builder, (u32)outerLeft, (u32)innerTop, 0xFFFFFF);
    x3_njb_vertex(&builder, (u32)outerLeft, (u32)innerBottom, 0xFFFFFF);
    x3_njb_end(&builder);

    fan[0] = innerLeft;
    fan[1] = innerBottom;
    fan[2] = innerLeft;
    fan[3] = innerTop;
    glowFan(&builder, fan, 2);
    x3_njb_vertex(&builder, (u32)outerLeft, (u32)innerBottom, 0xFFFFFF);
    x3_njb_vertex(&builder, (u32)innerLeft, (u32)outerBottom, 0xFFFFFF);
    x3_njb_vertex(&builder, (u32)innerRight, (u32)outerBottom, 0xFFFFFF);
    x3_njb_end(&builder);

    fan[0] = innerRight;
    fan[1] = innerBottom;
    fan[2] = innerLeft;
    fan[3] = innerBottom;
    glowFan(&builder, fan, 2);
    x3_njb_vertex(&builder, (u32)innerRight, (u32)outerBottom, 0xFFFFFF);
    x3_njb_vertex(&builder, (u32)outerRight, (u32)innerBottom, 0xFFFFFF);
    x3_njb_vertex(&builder, (u32)outerRight, (u32)innerTop, 0xFFFFFF);
    x3_njb_end(&builder);

    fan[0] = innerRight;
    fan[1] = innerTop;
    fan[2] = innerRight;
    fan[3] = innerBottom;
    glowFan(&builder, fan, 2);
    x3_njb_vertex(&builder, (u32)outerRight, (u32)innerTop, 0xFFFFFF);
    x3_njb_vertex(&builder, (u32)innerRight, (u32)outerTop, 0xFFFFFF);
    x3_njb_vertex(&builder, (u32)innerLeft, (u32)outerTop, 0xFFFFFF);
    x3_njb_end(&builder);
}
