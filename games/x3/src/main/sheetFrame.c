#include "common.h"

#include "main/padStatus.h"
#include "main/fontQueue.h"
#include "main/sheetFrame.h"
#include "main/xglFontDraw.h"
#include "main/fontSprite.h"
#include "main/menuStatusWindows.h"

/* Draws the entries of a PagedTable as a centred row of cells at (x, y), the left and right arrows beside it
   and one panel frame per entry, tinted by the entry's slot byte. */
void x3_pagedTableDrawCellRow(s32 x, s32 y, PagedTable *pagedTable) {
    ScreenPoint pos;
    u16 filledCount;
    s32 i;

    if (pagedTable == 0) {
        return;
    }
    filledCount = pagedTable->filledEntryCount;
    pos.x = CELL_GS_X(x) - filledCount * 0xF0;
    for (i = 0; i < filledCount; i++) {
        x3_xglFontSetColorScale((x3_pagedTableGetSlotByte(pagedTable, i) >> 1) + 0x40);
        x3_fontQueueColorState(0x80808080);
        x3_fontDrawRectOfCell(pos.x, CELL_GS_Y(y), (int)x3_pagedTableGetEntryAt(pagedTable, i));
        pos.x += 0x1E0;
    }
    x3_xglFontSetColorScale(x3_menuPulseMidGet() + 0x40);
    pos.x = CELL_GS_X(x - filledCount * 0xF - 0x11);
    pos.y = CELL_GS_Y(y + 7);
    x3_fontQueueColorState(0x80562E2D);
    x3_fontDrawRotatedSpriteU143(&pos, 3, 0x110, 0x110);
    pos.x = CELL_GS_X(x + filledCount * 0xF);
    x3_fontDrawRotatedSpriteU143(&pos, 1, 0x110, 0x110);
    x3_xglFontSetColorScale(0x80);
    pos.x = CELL_GS_X(x) - filledCount * 0xF0;
    pos.y = CELL_GS_Y(y);
    for (i = 0; i < filledCount; i++) {
        x3_fontQueueColorState(((unsigned long long)x3_pagedTableGetSlotByte(pagedTable, i) << 24) | 0x71802F);
        x3_fontDrawPanelFrame(&pos, 0x1E0, 0x200);
        pos.x += 0x1E0;
    }
}

/* Copies the filled entry count and the first visible entry (PagedTable.firstVisible) of a PagedTable into the sheet's
   entryCount and scrollEntry. */
void x3_tiSheetCopyFields(TiFrameSheet *destSheet, PagedTable *sourcePagedTable) {
    destSheet->entryCount = sourcePagedTable->filledEntryCount;
    destSheet->scrollEntry = sourcePagedTable->firstVisible;
}

/* Copies only the first visible entry (PagedTable.firstVisible) of a PagedTable into the sheet's scrollEntry. */
void x3_tiSheetCopyTrailingField(TiFrameSheet *destSheet, PagedTable *sourcePagedTable) {
    destSheet->scrollEntry = sourcePagedTable->firstVisible;
}

/* Sets the frame-sheet text colour and returns the left edge of text centred on centreX.
   kept: the edge is returned straight from the u16 parameter; a u16 local zero-extends the sum before xglFontTextWidth.
 */
static inline u16 sheetFrameTextLeft(u16 centreX, const char *text) {
    centreX -= x3_xglFontTextWidth(text, 0xD) * 8;
    x3_fontQueueColorState(0x80562E2D);
    return centreX;
}

/* Draws the grid of a frame sheet: per column three cells of widths cellWidthA/B/C, each a blended box with one
   separator line per row and one below the last, and the three texts on top (title at a fixed offset, the other
   two centred in their cells). */
void x3_sheetFrameDrawGrid(TiFrameSheet *sheet) {
    FontRect rect;
    s32 column;
    s32 row;
    u16 lineY;
    s32 height; /* kept: a separate height local; sheet->originY + (rows * 0x160 + 0x1F0) in one expression swaps two
                   registers */

    height = sheet->rows * 0x160 + 0x1F0;
    rect.top = sheet->originY;
    rect.right = sheet->originX;
    rect.bottom = sheet->originY + height;
    for (column = 0; column < sheet->columns; column++) {
        rect.left = rect.right;
        rect.right += sheet->cellWidthA;
        if (sheet->cellWidthA != 0) {
            x3_fontQueueColorState(0x73221E1D);
            x3_xglFontDrawBoxBlend(&rect, 2, 0x73312A29, 1);
            lineY = sheet->originY + 0xF0;
            x3_fontQueueColorState(0x73423732);
            for (row = 0; row < sheet->rows + 1; row++) {
                x3_fontQueueLine(rect.left + 0x20, lineY, rect.right - 0x20, lineY);
                lineY += 0x160;
            }
        }
        if (sheet->title != 0) {
            x3_fontQueueColorState(0x80562E2D);
            x3_xglFontDrawStringScaled(sheet->originX + 0x90, sheet->originY + 0x20, sheet->title, 0xD);
        }
        rect.left = rect.right;
        rect.right += sheet->cellWidthB;
        if (sheet->cellWidthB != 0) {
            x3_fontQueueColorState(0x73221E1D);
            x3_xglFontDrawBoxBlend(&rect, 2, 0x73312A29, 1);
            lineY = sheet->originY + 0xF0;
            x3_fontQueueColorState(0x73423732);
            for (row = 0; row < sheet->rows + 1; row++) {
                x3_fontQueueLine(rect.left + 0x20, lineY, rect.right - 0x20, lineY);
                lineY += 0x160;
            }
        }
        if (sheet->messageText != 0) {
            x3_xglFontDrawStringScaled(sheetFrameTextLeft(rect.left + (sheet->cellWidthB >> 1), sheet->messageText) - 0x10,
                                    sheet->originY + 0x20, sheet->messageText, 0xD);
        }
        rect.left = rect.right;
        rect.right += sheet->cellWidthC;
        if (sheet->cellWidthC != 0) {
            x3_fontQueueColorState(0x73221E1D);
            x3_xglFontDrawBoxBlend(&rect, 2, 0x73312A29, 1);
            lineY = sheet->originY + 0xF0;
            x3_fontQueueColorState(0x73423732);
            for (row = 0; row < sheet->rows + 1; row++) {
                x3_fontQueueLine(rect.left + 0x20, lineY, rect.right - 0x20, lineY);
                lineY += 0x160;
            }
        }
        if (sheet->textB != 0) {
            x3_xglFontDrawStringScaled(sheetFrameTextLeft(rect.left + (sheet->cellWidthC >> 1), sheet->textB) - 0x10,
                                    sheet->originY + 0x20, sheet->textB, 0xD);
        }
    }
}

/* Frame animationTick - frameBase of the sheet grid: writes its screen position to position when non-null, and returns
   0 when that frame is outside the grid (columns x rows), else 1. */
s32 x3_sheetFramePosition(ScreenPoint *position, TiFrameSheet *sheet, s32 entry) {
    s32 frame;
    s32 columns;

    frame = entry - sheet->scrollEntry;
    if ((frame < 0) || (columns = sheet->columns, ((frame < (columns * sheet->rows)) == 0))) {
        return 0;
    }
    if (position != 0) {
        position->x =
            (sheet->originX + ((frame % columns) * (sheet->cellWidthA + sheet->cellWidthB + sheet->cellWidthC)) + 0x20);
        position->y = (sheet->originY + ((frame / sheet->columns) * 0x160) + 0xF0);
    }
    return 1;
}

/* Highlights one cell: two half-width rectangles side by side, 0x170 high, each blended between
   mask and its colour without alpha (flags 0x1010, then 0x101). */
void x3_sheetFrameDrawHighlight(TiFrameSheet *sheet, s32 entry, s32 mask) {
    FontRect rect;
    u32 halfWidth;
    u32 rgb;

    /* sheetFramePosition writes x/y straight into the rectangle's left/top halfwords (same layout).
       The plain form, a local ScreenPoint copied into rect.left/top, adds a stack slot and two stores
       (frame 0x30 -> 0x40) and misses. */
    if (x3_sheetFramePosition((ScreenPoint *)&rect, sheet, entry) != 0) {
        rgb = mask & COLOUR_RGB_MASK;
        halfWidth = (u16)((sheet->cellWidthC + (sheet->cellWidthA + sheet->cellWidthB)) - 0x40) >> 1;
        rect.right = rect.left + halfWidth;
        rect.bottom = rect.top + 0x170;
        x3_fontQueueRectTwoColors(&rect, mask, rgb, 0x1010);
        rect.left = rect.right;
        rect.right += halfWidth;
        x3_fontQueueRectTwoColors(&rect, mask, rgb, 0x101);
    }
}

s32 x3_xglFontSetColor();
s32 x3_xglFontPrintScaleEscape();
s32 x3_xglFontPrintShadowEffect();
s32 x3_xglFontPrintTitle();

/* Prints text at the frame's position, with the low three bytes of color as its red, green and blue;
   nothing is drawn when text is null or the frame is outside the grid. */
void x3_sheetFrameDrawText(TiFrameSheet *sheet, s32 entry, u32 color, const char *text) {
    ScreenPoint pos;
    s32 offsetX;
    u32 packedColor;

    packedColor = color;
    if ((text != 0) && (x3_sheetFramePosition(&pos, sheet, entry) != 0)) {
        x3_xglFontPrintTitle();
        x3_xglFontPrintScaleEscape(0xF);
        x3_xglFontPrintShadowEffect(0, 0, 0);
        x3_xglFontSetColor(packedColor & 0xFF, (packedColor >> 8) & 0xFF, (packedColor >> 0x10) & 0xFF);
        offsetX = pos.x - 0x6FF8;
        x3_xglFontPrintIndexed((offsetX >> 4) + 7, (pos.y - 0x71F8) >> 4, text);
    }
}

s32 x3_xglFontDrawDigitsLower();

/* Draws displayValue's low digits in the frame's value column valueColumn, after setting the colour mask. */
void x3_sheetFrameDrawValue(TiFrameSheet *sheet, s32 entry, s32 mask, s32 displayValue) {
    ScreenPoint pos;
    s32 middleCellWidth;
    int shift;

    if (x3_sheetFramePosition(&pos, sheet, entry) != 0) {
        x3_fontQueueColorState(mask);
        middleCellWidth = sheet->cellWidthB;
        shift = 1;
        x3_xglFontDrawDigitsLower(
            (((pos.x + ((sheet->valueColumn) * 0x50)) + (sheet->cellWidthA + (middleCellWidth >> shift))) - 0x40) &
                0xFFFF,
            (pos.y + 0x20) & 0xFFFF, displayValue, 0x10);
    }
}

/* Same shape as sheetFrameDrawValue, but reads the second value column (+0x0F)
 * instead of the first (+0x0E), and splits the middle widths differently. The shift count is a
 * variable as in sheetFrameDrawValue (the original shifts with srl). */
void x3_sheetFrameDrawValueB(TiFrameSheet *sheet, s32 entry, s32 mask, s32 displayValue) {
    ScreenPoint pos;
    s32 middleCellWidth;
    s32 widthSum;
    int shift;

    if (x3_sheetFramePosition(&pos, sheet, entry) != 0) {
        x3_fontQueueColorState(mask);
        widthSum = sheet->cellWidthB + sheet->cellWidthA;
        middleCellWidth = sheet->cellWidthC;
        shift = 1;
        x3_xglFontDrawDigitsLower(
            (((pos.x + (sheet->valueColumnB * 0x50)) + widthSum) + (middleCellWidth >> shift) - 0x40) & 0xFFFF,
            (pos.y + 0x20) & 0xFFFF, displayValue, 0x10);
    }
}

/* Frame box of the whole sheet: from originX past the grid's columns to 0x100 further right, and rows * 0x160 + 0x1F0
   high; the rectangle is laid out by scrollBarDraw with entryCount, rows and frameBase. */
void x3_sheetFrameDrawBox(TiFrameSheet *sheet) {
    FontRect box;
    s8 rows;
    u16 top;
    s32 left;
    s32 yOffset;
    s16 scrollEntry;

    rows = sheet->rows;
    top = sheet->originY;
    left = sheet->originX + ((sheet->cellWidthA + sheet->cellWidthB + sheet->cellWidthC) * sheet->columns);
    box.right = left + 0x100;
    yOffset = (rows * 0x160) + 0x1F0;
    box.bottom = top + yOffset;
    scrollEntry = sheet->scrollEntry;
    box.left = left;
    box.top = top;
    x3_scrollBarDraw(&box, sheet->entryCount, rows, scrollEntry);
}

/* Draws the label column left of the grid (originX - 0x100 .. originX - 0x50): a blended box,
   one separator line above each row and one below the last, then a sprite over the column. */
void x3_sheetFrameDrawLabelColumn(TiFrameSheet *sheet) {
    FontRect rect;
    s8 rows;
    u16 originX;
    u16 top;
    u16 left;
    u16 right;
    s32 yOffset;
    s32 row;
    s32 lineY;

    rows = sheet->rows;
    originX = sheet->originX;
    top = sheet->originY;
    left = originX - 0x100;
    right = originX - 0x50;
    rect.top = top;
    rect.right = right;
    yOffset = rows * 0x160 + 0x1F0;
    rect.left = left;
    rect.bottom = top + yOffset;
    x3_fontQueueColorState(0x73221E1D);
    x3_xglFontDrawBoxBlend(&rect, 2, 0x73312A29, 1);
    lineY = sheet->originY + 0xF0;
    x3_fontQueueColorState(0x73423732);
    for (row = 0; row < sheet->rows + 1; row++) {
        x3_fontQueueLine(rect.left + 0x20, lineY, rect.right - 0x20, lineY);
        lineY += 0x160;
    }
    x3_fontQueueColorState(0x80000000);
    x3_fontQueueSprite(sheet->originX - 0x50, sheet->originY, sheet->originX, rect.bottom);
}

s32 x3_xglFontQueueHighlightPanel();

/* Draws the highlight panel at the left edge of the frame's row, 0x40 left of originX and 0x20 below the frame's y. */
void x3_sheetFrameDrawMarker(TiFrameSheet *sheet, s32 entry) {
    ScreenPoint pos;

    if (x3_sheetFramePosition(&pos, sheet, entry) != 0) {
        /* The x offset stays + 0xFFC0: written as - 0x40 the code changes. */
        x3_xglFontQueueHighlightPanel((sheet->originX + 0xFFC0) & 0xFFFF, (pos.y + 0x20) & 0xFFFF, 0, 0x80);
    }
}
