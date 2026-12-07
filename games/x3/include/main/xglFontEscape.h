/* header_harvest: hand-maintained (owner header of main/tu161; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_XGLFONTESCAPE_H
#define INCLUDE_MAIN_XGLFONTESCAPE_H

/* Functions of main/tu161 used by other TUs. */

#include "shared.h"

/* Halves two packed RGBA32 colours and adds them per channel (alpha included). */
u32 x3_colorBlendAverage(u32 colorA, u32 colorB);

/* Each of these writes one font escape into the text buffer and prints it at the origin: the text colour, the SCALE
   escape 0x12 with a byte in both operands, the shadow effect with its colour (the Byte form is the outline effect with
   its offset), and the BLEND command 0xF (alpha scaled by the alpha scale). */
void x3_xglFontSetColor(int red, int green, int blue);
void x3_xglFontPrintScaleEscape(int escapeArgument);
void x3_xglFontPrintShadowEffect(int red, int green, int blue);
void x3_xglFontPrintOutlineEffect(int red, int green, int blue, int outlineOffset);
void x3_xglFontPrintAlphaCommand(int alphaMode, int alphaIndex, int alpha);
/* Prints the title command bytes at the origin. */
void x3_xglFontPrintTitle(void);

/* Multiplies the low bytes of sourceChannel and scaleByte, divides by 128 and saturates the result to a byte. */
int x3_colorModulateByte(int sourceChannel, int scaleByte);

#endif /* INCLUDE_MAIN_XGLFONTESCAPE_H */
