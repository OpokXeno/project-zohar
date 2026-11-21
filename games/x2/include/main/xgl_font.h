#ifndef INCLUDE_MAIN_XGL_FONT_H
#define INCLUDE_MAIN_XGL_FONT_H

#include "shared.h"

#include "main/font_draw_cursor.h"
#include "main/xgl_cd.h"

/* Functions of src/main/xgl_font.c that other files call. */

void x2_xglFontFlush(void);
void x2_xglFontInitial(void);
unsigned char x2_xglFontLoad(int font_index, CdCompletionCallback *notify);
int x2_xglFontFitWords(const char *text, int *width);
void x2_xglFontDebugHex(int x, int y, unsigned int value, int digits);
void x2_xglFontDebugPrefixSet(const char *debug_prefix);
void x2_xglFontReloadTexture(FontDrawCursor *cursor, unsigned int request);

int x2_xglFontGetStringWidth(const char *text);
void x2_xglFontPrint(int x, int y, unsigned int ot, const char *text);
void x2_xglFontPrintDirectOT(int ot, const char *text);
/* One argument of a formatted print. xglFontPrintf takes an array of these: element 0 is the
 * format in `text`, the rest follow in the order of the conversions. %b, %d, %x and %c read
 * `integer`, %f reads `real`, %s reads `text`. */
typedef union FontPrintArgument {
    unsigned long long integer;
    double real;
    const char *text;
} FontPrintArgument;

void x2_xglFontPrintf(int x, int y, unsigned int ot, const FontPrintArgument *arg);
void x2_xglFontPrintDirect(const char *text);
int x2_xglFontGetSPcodeSize(int code, const unsigned char *text);
unsigned short x2_xglFontGetFlags(void);
void x2_xglFontSetFlags(int flags);
/* PORT: the debug text of the font, which the retail build masks off, for the program's debug option. */
void x2_xglFontDebugPrintEnable(int enable);
void x2_xglFontDebugPrintf(int x, int y, const char *format, ...);
/* Copies one text unit (an inline command, a control code with its arguments, or a
 * one- or two-byte character) to word, or to the word buffer when word is 0; returns
 * the text after it and stores its length in *length when given. */
const char *x2_xglFontCopyTextUnit(char *word, const char *text, int *length);

#endif /* INCLUDE_MAIN_XGL_FONT_H */
