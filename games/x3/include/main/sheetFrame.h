/* header_harvest: hand-maintained (owner header of main/tu172; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_SHEETFRAME_H
#define INCLUDE_MAIN_SHEETFRAME_H

#include "main/pagedTable.h"
/* Types owned by main/tu173 and shared with other TUs. */

#include "main/fontQueue.h"
#include "shared.h"

/* Frame sheet header: a grid of frames drawn from a sheet's origin, with per-column cell widths. */
typedef struct TiFrameSheet {
    const char *title; /* +0x00 */
    /* +0x04: the message drawn in the sheet. The s32 view is for a reader that copies the field as an integer;
       with the pointer member alone that copy does not match. */
    union {
        const char *messageText;
        s32 messageValue;
    };
    const char *textB;   /* +0x08 */
    signed char columns; /* +0x0C */
    signed char rows;    /* +0x0D */
    u8 valueColumn;      /* +0x0E: scales the x offset by 0x50 */
    u8 valueColumnB;     /* +0x0F: second value column, scales the x offset by 0x50 */
    u16 originX;         /* +0x10 */
    u16 originY;         /* +0x12 */
    u16 cellWidthA;      /* +0x14 */
    u16 cellWidthB;      /* +0x16 */
    u16 cellWidthC;      /* +0x18 */
    s16 entryCount;      /* +0x1A: the number of entries */
    s16 scrollEntry;     /* +0x1C: the first visible entry */
} TiFrameSheet;

/* Writes the position of entry `entry - scrollEntry` to position (when non-null); returns 0 when that entry is
   outside the grid. */
s32 x3_sheetFramePosition(ScreenPoint *position, TiFrameSheet *sheet, s32 entry);
/* The colour bytes of a 0xAABBGGRR mask, without its alpha byte. */
#define COLOUR_RGB_MASK 0xFFFFFF

void x3_sheetFrameDrawHighlight(TiFrameSheet *sheet, s32 entry, s32 mask);
void x3_sheetFrameDrawText(TiFrameSheet *sheet, s32 entry, u32 color, const char *text);
void x3_sheetFrameDrawValue(TiFrameSheet *sheet, s32 entry, s32 mask, s32 displayValue);
void x3_sheetFrameDrawValueB(TiFrameSheet *sheet, s32 entry, s32 mask, s32 displayValue);
void x3_sheetFrameDrawBox(TiFrameSheet *sheet);
void x3_sheetFrameDrawLabelColumn(TiFrameSheet *sheet);
void x3_sheetFrameDrawMarker(TiFrameSheet *sheet, s32 entry);

/* Functions of main/tu172 used by other TUs. */

/* Draws the entries of a PagedTable as a centred row of cells at (x, y) with the arrows and panel frames. */
void x3_pagedTableDrawCellRow(s32 x, s32 y, PagedTable *table);
void x3_tiSheetCopyFields(TiFrameSheet *destSheet, PagedTable *sourceTable);
void x3_tiSheetCopyTrailingField(TiFrameSheet *destSheet, PagedTable *sourceTable);
/* Draws the grid of a frame sheet: the boxes of its cells, the separator lines and the texts of each column. */
void x3_sheetFrameDrawGrid(TiFrameSheet *sheet);

#endif /* INCLUDE_MAIN_SHEETFRAME_H */
