#include "common.h"
#include "main/xglFontQueue.h"

#include "main/fontQueue.h"
#include "main/xglFontDraw.h"
#include "x3_ui2d.h"

/* Gauges, bars and frame caps cut from the menu atlas. The original wrote the palette, clamp and vertex registers into
 * the direct queue with the atlas bound before (xglFontBindAtlas); the port draws through xglFontAtlasDraw. */

s32 x3_xglFontGetDepthIndex(void);
void x3_fontQueueAlphaBlend(int alphaBlendMode);

/* A blended sprite of the atlas: texels (u0, v0) to (u1, v1) at (x0, y0) to (x1, y1). */
static void atlasSprite(unsigned int clutOffset, int cu0, int cu1, int cv0, int cv1, int u0, int v0, u32 x0, u32 y0,
                        int u1, int v1, u32 x1, u32 y1, s32 depth) {
    X3DrawVertex corners[2];

    x3_ui2d_vertex(&corners[0], x0, y0, (u32)depth, u0, v0);
    x3_ui2d_vertex(&corners[1], x1, y1, (u32)depth, u1, v1);
    x3_xglFontAtlasDraw(clutOffset, X3_DRAW_SPRITES, X3_UI2D_BLEND, cu0, cu1, cv0, cv1, corners, 2);
}

/* Draws the 13x17 cursor sprite of the menu atlas (a digit-sized cell) at x + 2 * scale, y, scaled by scale. */
void x3_xglFontQueueCursorSprite(u16 x, u16 y, s32 scale) {
    s32 screenX;
    s32 screenY;
    s32 spriteWidth;
    s32 spriteHeight;

    screenX = (x + scale * 2) & 0xFFFF;
    screenY = y;
    spriteWidth = scale * 13;
    spriteHeight = scale * 17;
    atlasSprite(0x30C, 130, 142, 32, 48, 0x820, 0x200, screenX, screenY, 0x8F0, 0x310, screenX + spriteWidth,
                screenY + spriteHeight, x3_xglFontGetDepthIndex());
}

/* Draws the level gauge: a clamped level (0-40) sets the width of the bar, row (0 or 1) picks its height offset. The
 * empty gauge first, then the filled part one depth step nearer. */
void x3_xglFontQueueLevelGauge(u16 x, u16 y, s32 gaugeLevel, s32 gaugeRow) {
    if (gaugeLevel < 0) {
        gaugeLevel = 0;
    } else if (gaugeLevel > 40) {
        gaugeLevel = 40;
    }
    gaugeLevel = (gaugeLevel + 3) << 4;
    gaugeRow = (gaugeRow & 1) * 11 + 11;
    atlasSprite(808, 180, 225, 54, 64, 0xB40, 0x360, x, y, 0xE20, 0x410, x + 736, y + 176, x3_xglFontGetDepthIndex());
    atlasSprite(808, 180, 180 + (gaugeLevel >> 4) - 1, gaugeRow + 54, gaugeRow + 64, 0xB40, (gaugeRow << 4) + 0x360, x,
                y, 0xB40 + gaugeLevel, (gaugeRow << 4) + 0x410, x + gaugeLevel, y + 176,
                x3_xglFontGetDepthIndex() + 1);
}

/* A frame cap at (x, y): a blended, shaded fan of four corners of the atlas strip from texel row v0 to v1 (sixteenths),
 * the region clamp rows cv0 to cv1. */
static void frameCap(s32 x, s32 y, int v0, int v1, int cv0, int cv1) {
    X3DrawVertex corners[4];
    u16 spriteX;
    u16 spriteY;
    u16 rightX;
    u16 bottomY;
    s32 depth;

    spriteX = x & 0xFFFF;
    spriteY = y & 0xFFFF;
    rightX = spriteX + 176;
    bottomY = spriteY + 1328;
    depth = x3_xglFontGetDepthIndex();
    x3_ui2d_vertex(&corners[0], rightX, spriteY, (u32)depth, 0xAD0, v0);
    x3_ui2d_vertex(&corners[1], rightX, bottomY, (u32)depth, 0x1000, v0);
    x3_ui2d_vertex(&corners[2], spriteX, bottomY, (u32)depth, 0x1000, v1);
    x3_ui2d_vertex(&corners[3], spriteX, spriteY, (u32)depth, 0xAD0, v1);
    x3_xglFontAtlasDraw(792, X3_DRAW_TRIANGLE_FAN, X3_UI2D_BLEND | X3_UI2D_GOURAUD, 173, 255, cv0, cv1, corners, 4);
}

/* Upper frame cap at (x, y): the atlas strip of texel rows 0x200-0x2B0, turned a quarter (its u runs down the cap). */
void x3_xglFontQueueFrameCapUpper(s32 x, s32 y) {
    frameCap(x, y, 0x200, 0x2B0, 32, 42);
}

/* Lower frame cap at (x, y): the same from the strip rows 0x2B0-0x360. */
void x3_xglFontQueueFrameCapLower(s32 x, s32 y) {
    frameCap(x, y, 0x2B0, 0x360, 43, 53);
}

/* Red bar at (x, y), barRows rows tall: red end blocks and gradient rectangles over the 64-wide column, then the upper
 * frame cap (xglFontQueueFrameCapUpper) at the middle. */
void x3_xglFontQueueBarRed(u16 x, u16 y, s32 barRows) {
    FontRect rect;
    s32 halfRows;
    s32 extraRows;
    u16 bottomY;

    halfRows = barRows >> 1;
    extraRows = halfRows - 53;
    bottomY = (y + (barRows << 4)) & 0xFFFF;
    rect.left = x + 112;
    rect.right = x + 176;
    x3_fontQueueColorState((s32)0x804A4AE1u);
    if (extraRows > 0) {
        x3_fontQueueSprite(rect.left, y, rect.right, (y + (extraRows << 4)) & 0xFFFF);
        x3_fontQueueSprite(rect.left, (bottomY - (extraRows << 4)) & 0xFFFF, rect.right, bottomY);
    }
    rect.top = y + (extraRows << 4);
    rect.bottom = y + (halfRows << 4);
    x3_fontQueueRectTwoColors(&rect, 0x804A4AE1u, 0x004A4AE1u, 0x11);
    rect.top = bottomY - (halfRows << 4);
    rect.bottom = bottomY - (extraRows << 4);
    x3_fontQueueRectTwoColors(&rect, 0x804A4AE1u, 0x004A4AE1u, 0x1100);
    x3_fontQueueColorState((s32)0x80808080u);
    x3_xglFontQueueFrameCapUpper(x, (y + (((barRows - 83) >> 1) << 4)) & 0xFFFF);
}

/* Blue bar: the same layout as xglFontQueueBarRed in blue, with the lower frame cap (xglFontQueueFrameCapLower). */
void x3_xglFontQueueBarBlue(u16 x, u16 y, s32 barRows) {
    FontRect rect;
    s32 halfRows;
    s32 extraRows;
    u16 bottomY;

    halfRows = barRows >> 1;
    extraRows = halfRows - 53;
    bottomY = (y + (barRows << 4)) & 0xFFFF;
    rect.left = x + 112;
    rect.right = x + 176;
    x3_fontQueueColorState((s32)0x80C36866u);
    if (extraRows > 0) {
        x3_fontQueueSprite(rect.left, y, rect.right, (y + (extraRows << 4)) & 0xFFFF);
        x3_fontQueueSprite(rect.left, (bottomY - (extraRows << 4)) & 0xFFFF, rect.right, bottomY);
    }
    rect.top = y + (extraRows << 4);
    rect.bottom = y + (halfRows << 4);
    x3_fontQueueRectTwoColors(&rect, 0x80C36866u, 0x00C36866u, 0x11);
    rect.top = bottomY - (halfRows << 4);
    rect.bottom = bottomY - (extraRows << 4);
    x3_fontQueueRectTwoColors(&rect, 0x80C36866u, 0x00C36866u, 0x1100);
    x3_fontQueueColorState((s32)0x80808080u);
    x3_xglFontQueueFrameCapLower(x, (y + (((barRows - 83) >> 1) << 4)) & 0xFFFF);
}

/* Alpha-blended shade sprite of width x height pixels at (x, y), with the additive blend. */
void x3_xglFontQueueShadeSprite(u16 x, u16 y, u16 width, u16 height) {
    x3_fontQueueAlphaBlend(1);
    atlasSprite(812, 226, 255, 54, 85, 0xE20, 0x360, x, y, 0x1000, 0x560, x + width, y + height,
                x3_xglFontGetDepthIndex());
    x3_fontQueueAlphaBlend(0);
}

/* Highlight panel at (x, y): a shade (xglFontQueueShadeSprite) and a 48x352 sprite whose colour depends on alpha and
 * highlighted. */
void x3_xglFontQueueHighlightPanel(u16 x, u16 y, s32 highlighted, u8 alpha) {
    s32 highlightIndex;

    highlightIndex = highlighted != 0 ? 3 : 0;
    if (highlightIndex != 0) {
        x3_fontQueueColorState((s32)((u32)((alpha >> 3) + (alpha >> 4)) << 24 | 0x00EA0A83));
        x3_xglFontQueueShadeSprite(x - 112, y - 176, 256, 656);
    } else {
        x3_fontQueueColorState((s32)((u32)((alpha >> 3) + (alpha >> 4)) << 24 | 0x006E7E51));
        x3_xglFontQueueShadeSprite(x - 112, y - 176, 256, 656);
    }
    x3_fontQueueColorState((s32)((u32)alpha << 24 | 0x00808080));
    atlasSprite(828, highlightIndex + 228, highlightIndex + 230, 87, 108, (highlightIndex << 4) + 0xE40, 0x570, x, y,
                (highlightIndex << 4) + 0xE70, 0x6D0, x + 48, y + 352, x3_xglFontGetDepthIndex() + 1);
}
