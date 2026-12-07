/* header_harvest: hand-maintained (owner header of main/tu174; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_HELPLINE_H
#define INCLUDE_MAIN_HELPLINE_H

/* Functions of main/tu174 used by other TUs. */

#include "shared.h"

/* The pending button picture, asked for by a "%button<digit>" of a text (xglFontQueueButtonGlyph in fontQueue.c) and
   drawn, then cleared, by the help line or the title text: the request flag, the button kind, the shade (alpha) and
   the cell position. */
extern u8 x3_gPendingGlyphRequest;
extern u8 x3_gPendingGlyphButton;
extern u8 x3_gPendingGlyphShade;
extern u16 x3_gPendingGlyphX;
extern u16 x3_gPendingGlyphY;

/* Clears the help line state: no text, draw limit and offsets zero, no pending glyph. */
void x3_helpLineReset(void);
/* Sets the text the help line shows (0 = none) and measures its lines and width. */
void x3_helpLineSetText(const char *newSheetIndex);
/* Per-frame tick of the help line: grows the draw limit, pans a scrolling text and eases its offset. */
void x3_helpLineUpdate(void);
/* Draws the help line at screen row position (twice, side by side, while it scrolls). */
void x3_helpLineDrawRow(s32 position);
/* The help line text set by helpLineSetText. */
const char *x3_helpLineGetText(void);

#endif /* INCLUDE_MAIN_HELPLINE_H */
