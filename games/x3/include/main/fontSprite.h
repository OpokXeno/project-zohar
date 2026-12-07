/* header_harvest: hand-maintained (owner header of main/tu191; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_FONTSPRITE_H
#define INCLUDE_MAIN_FONTSPRITE_H

/* Cell, sprite, panel frame and rotated-square drawers of the menu atlas (main/tu191). */

#include "main/fontQueue.h"
#include "shared.h"

/* Textured quad over the rectangle pos .. pos + (offsetX, offsetY), atlas cell at u 143..159, v 32..48;
 * cornerIndex rotates the corner order. */
void x3_fontDrawRotatedSpriteU143(ScreenPoint *pos, s32 cornerIndex, s32 offsetX, s32 offsetY);

/* Draws atlas cell `cell` with its top left corner at GS position (x, y). */
void x3_fontDrawRectOfCell(u16 x, u16 y, int cell);

void x3_fontDrawRotatedSpriteU160(ScreenPoint *pos, s32 cornerIndex, s32 offsetX, s32 offsetY);
/* The same textured quad with the atlas cell at u 232..255, v 119..137. */
void x3_fontDrawRotatedSpriteU232(ScreenPoint *pos, s32 cornerIndex, s32 offsetX, s32 offsetY);

/* Draws one 16 x 16 cell of the font atlas at (x, y); cells are three per row, 16 texels apart. */
void x3_fontDrawAtlasCell(u16 x, u16 y, s32 cellIndex);
/* Draw a 16 x 16 and a 17 x 17 pixel textured sprite at GS position (x, y). */
void x3_fontDrawSprite16(u16 x, u16 y);
void x3_fontDrawSprite17(u16 x, u16 y);

/* Draws four layers of a rotated square at (x, y), one per quarter turn, of size drawSize. */
void x3_fontDrawQuarterTurnSquares(s32 x, s32 y, s32 drawSize);
/* Draws the four fixed layers at (x, y) and six layers spun by an angle that advances with every call. */
void x3_fontDrawSpinningSquares(u16 x, u16 y, u16 drawSize);

/* Draws a frame of textured panels around pos; the panel UVs are three atlas corners. */
void x3_fontDrawPanelFrame(ScreenPoint *pos, u16 offsetX, u16 offsetY);

#endif /* INCLUDE_MAIN_FONTSPRITE_H */
