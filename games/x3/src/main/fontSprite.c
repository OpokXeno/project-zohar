#include "common.h"
#include "main/fontQueue.h"
#include "main/fontSprite.h"
#include "main/xglFontDraw.h"
#include "x3_ui2d.h"

/* Cells, quads and frames of the menu atlas. The original wrote the palette, clamp and vertex registers into the
 * direct queue with the atlas bound before (xglFontBindAtlas); the port draws through xglFontAtlasDraw. Vertices are
 * register values (sixteenths of a pixel with the drawing origin, texels in sixteenths). */

s32 x3_xglFontGetDepthIndex(void);

/* Draws one 16 x 16 cell of the font atlas at (x, y); cells are three per row, 16 texels apart. */
void x3_fontDrawAtlasCell(u16 x, u16 y, s32 cellIndex) {
    X3DrawVertex corners[2];
    s32 atlasU;
    s32 atlasV;
    s32 cu;
    s32 cv;

    atlasU = cellIndex % 3 * 16 + 180;
    atlasV = cellIndex / 3 * 16 + 87;
    cu = atlasU;
    cv = atlasV;
    atlasU <<= 4;
    atlasV <<= 4;
    x3_ui2d_vertex(&corners[0], x, y, (u32)x3_xglFontGetDepthIndex(), atlasU, atlasV);
    atlasU += 256;
    atlasV += 256;
    x3_ui2d_vertex(&corners[1], x + 256, y + 256, (u32)x3_xglFontGetDepthIndex(), atlasU, atlasV);
    x3_xglFontAtlasDraw(0x338, X3_DRAW_SPRITES, X3_UI2D_BLEND, cu, cu + 15, cv, cv + 15, corners, 2);
}

/* A blended, shaded quad (a fan of four corners) of the atlas over the rectangle pos .. pos + (offsetX, offsetY): the
 * four texel corners uv[] go to the rectangle's corners from the one cornerIndex names on, clockwise. */
static void rotatedQuad(ScreenPoint *pos, s32 cornerIndex, s32 offsetX, s32 offsetY, unsigned int clutOffset, int cu0,
                        int cu1, int cv0, int cv1, const int uv[4][2]) {
    X3DrawVertex quad[4];
    ScreenPoint corners[2];
    static const u8 cornerColumn[] = {0, 1, 1, 0};
    static const u8 cornerRow[] = {0, 0, 1, 1};
    int i;

    corners[0].x = pos->x;
    corners[0].y = pos->y;
    corners[1].x = pos->x + offsetX;
    corners[1].y = pos->y + offsetY;
    for (i = 0; i < 4; i++) {
        x3_ui2d_vertex(&quad[i], corners[cornerColumn[cornerIndex]].x, corners[cornerRow[cornerIndex]].y,
                       (u32)x3_xglFontGetDepthIndex(), uv[i][0], uv[i][1]);
        cornerIndex = (cornerIndex + 1) & 3;
    }
    x3_xglFontAtlasDraw(clutOffset, X3_DRAW_TRIANGLE_FAN, X3_UI2D_BLEND | X3_UI2D_GOURAUD, cu0, cu1, cv0, cv1, quad, 4);
}

/* Textured quad over the rectangle pos .. pos + (offsetX, offsetY), atlas cell at u 143..159, v 32..48;
 * cornerIndex rotates the corner order. */
void x3_fontDrawRotatedSpriteU143(ScreenPoint *pos, s32 cornerIndex, s32 offsetX, s32 offsetY) {
    static const int uv[4][2] = {{0x8F0, 0x200}, {0xA00, 0x200}, {0xA00, 0x310}, {0x8F0, 0x310}};

    rotatedQuad(pos, (cornerIndex + 1) & 3, offsetX, offsetY, 780, 143, 159, 32, 48, uv);
}

/* Textured quad like fontDrawRotatedSpriteU143 with the atlas cell at u 160..172, v 32..48. */
void x3_fontDrawRotatedSpriteU160(ScreenPoint *pos, s32 cornerIndex, s32 offsetX, s32 offsetY) {
    static const int uv[4][2] = {{0xA00, 0x200}, {0xAD0, 0x200}, {0xAD0, 0x310}, {0xA00, 0x310}};

    rotatedQuad(pos, cornerIndex & 3, offsetX, offsetY, 780, 160, 172, 32, 48, uv);
}

/* Textured quad like fontDrawRotatedSpriteU143 with the atlas cell at u 232..255, v 119..137. */
void x3_fontDrawRotatedSpriteU232(ScreenPoint *pos, s32 cornerIndex, s32 offsetX, s32 offsetY) {
    static const int uv[4][2] = {{0xE80, 0x770}, {0x1000, 0x770}, {0x1000, 0x8A0}, {0xE80, 0x8A0}};

    rotatedQuad(pos, (cornerIndex + 3) & 3, offsetX, offsetY, 816, 232, 255, 119, 137, uv);
}

/* Draws the rectangle rect as a textured font cell: cells are six per row, 30 texels wide (16 for cell 16). */
void x3_fontDrawRectCell(FontRect *rect, s32 cell) {
    X3DrawVertex corners[2];
    s32 atlasU;
    s32 atlasV;
    s32 width;
    s32 height;

    atlasU = cell % 6 * 30;
    atlasV = cell / 6 * 32 + 54;
    width = cell == 16 ? 16 : 30;
    height = (cell >= 12 && cell <= 16) ? 21 : 32;
    x3_ui2d_vertex(&corners[0], rect->left, rect->top, (u32)x3_xglFontGetDepthIndex(), atlasU << 4, atlasV << 4);
    x3_ui2d_vertex(&corners[1], rect->right, rect->bottom, (u32)x3_xglFontGetDepthIndex(), (atlasU + width) << 4,
                   (atlasV + height) << 4);
    x3_xglFontAtlasDraw(0x31C, X3_DRAW_SPRITES, X3_UI2D_BLEND, atlasU, atlasU + width - 1, atlasV, atlasV + height - 1,
                        corners, 2);
}

/* Builds the rectangle of font cell `cell` at (x, y) and draws it with fontDrawRectCell. */
void x3_fontDrawRectOfCell(u16 x, u16 y, int cell) {
    FontRect rect;

    rect.left = x;
    rect.top = y;
    if (cell == 16) {
        rect.right = x + 256;
    } else {
        rect.right = x + 480;
    }
    if (cell - 12 < 5u) {
        rect.bottom = y + 336;
    } else {
        rect.bottom = y + 512;
    }
    x3_fontDrawRectCell(&rect, cell);
}

/* Draws a 16 x 16 pixel textured sprite at (x, y); coordinates are 12.4 fixed point (256 = 16 pixels). */
void x3_fontDrawSprite16(u16 x, u16 y) {
    X3DrawVertex corners[2];

    x3_ui2d_vertex(&corners[0], x, y, (u32)x3_xglFontGetDepthIndex(), 0xD40, 0x870);
    x3_ui2d_vertex(&corners[1], x + 256, y + 256, (u32)x3_xglFontGetDepthIndex(), 0xE40, 0x970);
    x3_xglFontAtlasDraw(816, X3_DRAW_SPRITES, X3_UI2D_BLEND, 212, 227, 135, 150, corners, 2);
}

/* Draws a 17 x 17 pixel textured sprite at (x, y) from another atlas cell (272 = 17 pixels). */
void x3_fontDrawSprite17(u16 x, u16 y) {
    X3DrawVertex corners[2];

    x3_ui2d_vertex(&corners[0], x, y, (u32)x3_xglFontGetDepthIndex(), 0x2D70, 0x9A0);
    x3_ui2d_vertex(&corners[1], x + 272, y + 272, (u32)x3_xglFontGetDepthIndex(), 0x2E80, 0xAB0);
    x3_xglFontAtlasDraw(908, X3_DRAW_SPRITES, X3_UI2D_BLEND, 727, 743, 154, 170, corners, 2);
}

/* The panel frame's texels: the corner piece and the edge column, in sixteenths. */
#define PANEL_UV_TOP_LEFT 0xB40, 0x770
#define PANEL_UV_TOP_RIGHT 0xC40, 0x770
#define PANEL_UV_BOTTOM_RIGHT 0xC40, 0x870
#define PANEL_UV_BOTTOM_LEFT 0xB40, 0x870

/* One piece of the panel frame: a shaded fan of four corners or a sprite of two, all with the same palette and region
 * clamp. */
static void panelPiece(int kind, const X3DrawVertex *vertices, int count) {
    x3_xglFontAtlasDraw(816, kind, X3_UI2D_BLEND | (kind == X3_DRAW_TRIANGLE_FAN ? X3_UI2D_GOURAUD : 0), 180, 195, 119,
                        134, vertices, count);
}

/* Draws a frame of textured panels around pos: a 16 x 16 corner piece at each corner (turned for each) and a stretched
 * edge between each two, the texels from one corner piece of the atlas. */
void x3_fontDrawPanelFrame(ScreenPoint *pos, u16 offsetX, u16 offsetY) {
    X3DrawVertex v[4];
    FontRect rect;
    u32 z = (u32)x3_xglFontGetDepthIndex();

    rect.left = pos->x - 112;
    rect.top = pos->y - 144;
    rect.right = rect.left + 256;
    rect.bottom = rect.top + 256;
    x3_ui2d_vertex(&v[0], rect.left, rect.top, z, PANEL_UV_TOP_LEFT);
    x3_ui2d_vertex(&v[1], rect.right, rect.top, z, PANEL_UV_TOP_RIGHT);
    x3_ui2d_vertex(&v[2], rect.right, rect.bottom, z, PANEL_UV_BOTTOM_RIGHT);
    x3_ui2d_vertex(&v[3], rect.left, rect.bottom, z, PANEL_UV_BOTTOM_LEFT);
    panelPiece(X3_DRAW_TRIANGLE_FAN, v, 4);
    rect.left = rect.right;
    rect.right = offsetX + pos->x - 144;
    x3_ui2d_vertex(&v[0], rect.left, rect.top, z, 0xC30, 0x770);
    x3_ui2d_vertex(&v[1], rect.right, rect.bottom, z, PANEL_UV_BOTTOM_RIGHT);
    panelPiece(X3_DRAW_SPRITES, v, 2);
    rect.left = rect.right;
    rect.right = rect.left + 256;
    x3_ui2d_vertex(&v[0], rect.right, rect.top, z, PANEL_UV_TOP_LEFT);
    x3_ui2d_vertex(&v[1], rect.left, rect.top, z, PANEL_UV_TOP_RIGHT);
    x3_ui2d_vertex(&v[2], rect.left, rect.bottom, z, PANEL_UV_BOTTOM_RIGHT);
    x3_ui2d_vertex(&v[3], rect.right, rect.bottom, z, PANEL_UV_BOTTOM_LEFT);
    panelPiece(X3_DRAW_TRIANGLE_FAN, v, 4);
    rect.top = rect.bottom;
    rect.bottom = offsetY + pos->y - 112;
    x3_ui2d_vertex(&v[0], rect.right, rect.top, z, 0xB40, 0x860);
    x3_ui2d_vertex(&v[1], rect.left, rect.bottom, z, 0xC40, 0x860);
    panelPiece(X3_DRAW_SPRITES, v, 2);
    rect.top = rect.bottom;
    rect.bottom = rect.bottom + 256;
    x3_ui2d_vertex(&v[0], rect.right, rect.bottom, z, PANEL_UV_TOP_LEFT);
    x3_ui2d_vertex(&v[1], rect.left, rect.bottom, z, PANEL_UV_TOP_RIGHT);
    x3_ui2d_vertex(&v[2], rect.left, rect.top, z, PANEL_UV_BOTTOM_RIGHT);
    x3_ui2d_vertex(&v[3], rect.right, rect.top, z, PANEL_UV_BOTTOM_LEFT);
    panelPiece(X3_DRAW_TRIANGLE_FAN, v, 4);
    rect.right = rect.left;
    rect.left = pos->x + 144;
    x3_ui2d_vertex(&v[0], rect.right, rect.bottom, z, 0xC30, 0x770);
    x3_ui2d_vertex(&v[1], rect.left, rect.top, z, PANEL_UV_BOTTOM_RIGHT);
    panelPiece(X3_DRAW_SPRITES, v, 2);
    rect.right = rect.left;
    rect.left = pos->x - 112;
    x3_ui2d_vertex(&v[0], rect.left, rect.bottom, z, PANEL_UV_TOP_LEFT);
    x3_ui2d_vertex(&v[1], rect.right, rect.bottom, z, PANEL_UV_TOP_RIGHT);
    x3_ui2d_vertex(&v[2], rect.right, rect.top, z, PANEL_UV_BOTTOM_RIGHT);
    x3_ui2d_vertex(&v[3], rect.left, rect.top, z, PANEL_UV_BOTTOM_LEFT);
    panelPiece(X3_DRAW_TRIANGLE_FAN, v, 4);
    rect.bottom = rect.top;
    rect.top = pos->y + 112;
    x3_ui2d_vertex(&v[0], rect.left, rect.top, z, 0xB40, 0x860);
    x3_ui2d_vertex(&v[1], rect.right, rect.bottom, z, 0xC40, 0x860);
    panelPiece(X3_DRAW_SPRITES, v, 2);
}

float x3_xglSin(float angle);
float x3_xglCos(float angle);

void x3_drawRotatedSquare(u16 *origin, u16 drawSize, int tileColumn, f32 angle);

/* Draws a textured square of drawSize units at origin, rotated by angle; tileColumn picks the atlas column
 * and tileColumn >= 3 mirrors the corner order. */
void x3_drawRotatedSquare(u16 *origin, u16 drawSize, int tileColumn, f32 angle) {
    ScreenPoint corner[4];
    X3DrawVertex quad[4];
    int i;
    int tileU;
    f32 x;
    f32 y;
    u32 z;

    corner[0].x = 0;
    corner[0].y = 0;
    corner[2].x = drawSize;
    corner[2].y = drawSize;
    if (tileColumn >= 3) {
        tileColumn = 2;
        corner[1].x = drawSize;
        corner[1].y = 0;
        corner[3].x = 0;
        corner[3].y = drawSize;
    } else {
        corner[1].x = 0;
        corner[1].y = drawSize;
        corner[3].y = 0;
        corner[3].x = drawSize;
    }
    tileU = tileColumn * 40 + 0x284;

    for (i = 0; i < 4; i++) {
        x = corner[i].x;
        y = corner[i].y;
        corner[i].x = origin[0] + (s32)(x3_xglCos(angle) * x - x3_xglSin(angle) * y);
        corner[i].y = origin[1] + (s32)(x3_xglSin(angle) * x + x3_xglCos(angle) * y);
    }
    z = (u32)x3_xglFontGetDepthIndex();
    x3_ui2d_vertex(&quad[0], corner[0].x, corner[0].y, z, (tileU << 4) + 0x280, 0x990);
    x3_ui2d_vertex(&quad[1], corner[1].x, corner[1].y, z, tileU << 4, 0x990);
    x3_ui2d_vertex(&quad[2], corner[2].x, corner[2].y, z, tileU << 4, 0x710);
    x3_ui2d_vertex(&quad[3], corner[3].x, corner[3].y, z, (tileU << 4) + 0x280, 0x710);
    x3_xglFontAtlasDraw(904, X3_DRAW_TRIANGLE_FAN, X3_UI2D_BLEND | X3_UI2D_GOURAUD, tileU, tileU + 0x27, 0x71, 0x98,
                        quad, 4);
}

typedef short s16;

/* Two 16-bit screen coordinates passed to drawRotatedSquare as a pair. */
typedef struct ShortPoint {
    s16 x; /* 0x0 */
    s16 y; /* 0x2 */
} ShortPoint;

/* Draws four layers of drawRotatedSquare at (x, y), one per quarter turn, using the low 16 bits of drawSize as the
 * size. */
void x3_fontDrawQuarterTurnSquares(s32 x, s32 y, s32 drawSize) {
    ShortPoint point;
    s32 drawSizeU16;

    drawSizeU16 = drawSize & 0xFFFF;
    point.x = x;
    point.y = y;
    x3_drawRotatedSquare(&point.x, drawSizeU16, 0, 0.0f);
    x3_drawRotatedSquare(&point.x, drawSizeU16, 0, 1.5707964f);
    x3_drawRotatedSquare(&point.x, drawSizeU16, 0, 3.14159265f);
    x3_drawRotatedSquare(&point.x, drawSizeU16, 0, 4.712389f);
}

extern f32 x3_gSquareSpinAngle;

/* Advances the spin angle gSquareSpinAngle by 1/256 of a turn (wrapping at 2 pi), draws the four fixed layers
 * at (x, y) and six layers spun by the angle. */
void x3_fontDrawSpinningSquares(u16 x, u16 y, u16 drawSize) {
    ShortPoint point;
    f32 halfTurn;

    x3_gSquareSpinAngle += 0.024543693f;
    if (x3_gSquareSpinAngle > 6.2831855f) {
        x3_gSquareSpinAngle -= 6.2831855f;
    }
    x3_fontDrawQuarterTurnSquares(x, y, drawSize);
    point.x = x;
    point.y = y;
    x3_drawRotatedSquare(&point.x, drawSize, 1, x3_gSquareSpinAngle);
    halfTurn = 3.14159265f;
    x3_drawRotatedSquare(&point.x, drawSize, 1, x3_gSquareSpinAngle + halfTurn);
    x3_drawRotatedSquare(&point.x, drawSize, 3, -x3_gSquareSpinAngle);
    x3_drawRotatedSquare(&point.x, drawSize, 3, -(x3_gSquareSpinAngle + halfTurn));
    x3_drawRotatedSquare(&point.x, drawSize, 2, -(x3_gSquareSpinAngle + 1.5707964f));
    x3_drawRotatedSquare(&point.x, drawSize, 2, -(x3_gSquareSpinAngle + 4.712389f));
}

f32 x3_gSquareSpinAngle = 0.0f;
