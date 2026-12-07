/* header_harvest: hand-maintained (owner header of main/tu190; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_PORTRAITCELL_H
#define INCLUDE_MAIN_PORTRAITCELL_H

/* The portrait cell drawers of the menu atlas (character faces); "glyph" in their names means a portrait cell. */

#include "main/fontQueue.h"
#include "shared.h"

/* Draws the full 64-row portrait of a character number at drawTarget. */
void x3_portraitDrawFull(ScreenPoint *drawTarget, s32 glyphCode);
/* The same as a 48-row crop that starts 8 rows below the top of the picture. */
void x3_portraitDrawCrop48(ScreenPoint *drawTarget, s32 glyphCode);
/* The same as a 43-row crop that starts 10 or 8 rows below the top of the picture. */
void x3_portraitDrawCrop43(ScreenPoint *drawTarget, s32 glyphCode);
/* Draws one 32-row half of a portrait cell for pair number pairNumber (1-based, 0 = none): the top half for an odd
   number, the bottom half for an even one. */
void x3_portraitDrawPairHalf(ScreenPoint *drawTarget, s32 pairNumber);

#endif /* INCLUDE_MAIN_PORTRAITCELL_H */
