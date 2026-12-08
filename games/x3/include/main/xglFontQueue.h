/* header_harvest: hand-maintained (owner header of main/tu189; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_XGLFONTQUEUE_H
#define INCLUDE_MAIN_XGLFONTQUEUE_H

/* Functions of main/tu189 used by other TUs. */

#include "shared.h"

/* Draws the 13x17 cursor sprite of the menu atlas at x + 2 * scale, y, scaled by scale. */
void x3_xglFontQueueCursorSprite(u16 x, u16 y, s32 scale);
/* Draws the level gauge at (x, y): gaugeLevel (0 to 40) sets the width of the bar, gaugeRow (0 or 1) its height
   offset. */
void x3_xglFontQueueLevelGauge(u16 x, u16 y, s32 gaugeLevel, s32 gaugeRow);
/* Upper frame cap at (x, y). */
void x3_xglFontQueueFrameCapUpper(s32 x, s32 y);
/* Lower frame cap at (x, y). */
void x3_xglFontQueueFrameCapLower(s32 x, s32 y);
/* Red bar at (x, y) for the given row count: red end blocks and gradient rectangles, and the upper frame cap. */
void x3_xglFontQueueBarRed(u16 x, u16 y, s32 barRows);
/* Blue bar: the same layout as xglFontQueueBarRed in blue, with the lower frame cap. */
void x3_xglFontQueueBarBlue(u16 x, u16 y, s32 barRows);
/* Alpha-blended shade sprite of width x height pixels at (x, y). */
void x3_xglFontQueueShadeSprite(u16 x, u16 y, u16 width, u16 height);
/* Highlight panel at (x, y): a shade and a 48x352 sprite whose colour depends on alpha and highlighted. */
void x3_xglFontQueueHighlightPanel(u16 x, u16 y, s32 highlighted, u8 alpha);

#endif /* INCLUDE_MAIN_XGLFONTQUEUE_H */
