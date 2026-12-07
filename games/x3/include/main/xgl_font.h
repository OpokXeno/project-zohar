/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_XGL_FONT_H
#define INCLUDE_MAIN_XGL_FONT_H

#include "shared.h"
#include "main/xgl_cd.h"
#include "zohar/zr.h"

struct XglPacket;

/* The font's draw cursor, set up by xglFontFlush. A draw callback of a text (control code 23) receives it. */
typedef struct FontDrawCursor {
    /* The original's packet list, always null: kept for the callbacks that take it. A callback draws into the frame
     * being built (x3_frame_current) through the 2D state (x3_ui2d.h). */
    struct XglPacket *packet;
    short origin_x;
    unsigned char unmodeled_06[2];
    unsigned short x;
    unsigned short y;
    int depth;
    unsigned short offset_x;
    unsigned short offset_y;
    unsigned char red;
    unsigned char green;
    unsigned char blue;
    unsigned char unmodeled_17;
    unsigned char drawFlags;
    unsigned char effect;
    unsigned char attributes;
    unsigned char draw_state_high;
    unsigned char unmodeled_1c[4];
    signed char effect_x;
    signed char effect_y;
    unsigned char unmodeled_22[2];
    unsigned char effect_red;
    unsigned char effect_green;
    unsigned char effect_blue;
    unsigned char effect_alpha;
    /* The blend: the A, B, C, D selectors (two bits each) and the fixed value. */
    unsigned char alpha_abcd;
    unsigned char alpha_fix;
    unsigned char alpha;
    unsigned char unmodeled_2b;
    unsigned short scale_x;
    unsigned short scale_y;
} FontDrawCursor;

/* A draw callback queued with xglFontPrintExtFunc: called with the draw cursor and the argument queued with it. */
typedef void (*FontExtFunc)(FontDrawCursor *cursor, void *argument);
/* A draw callback named inside a text by control code 23: called with the draw cursor and the 32-bit argument that
 * follows its number in the text. */
typedef void (*FontExtCodeFunc)(FontDrawCursor *cursor, unsigned int argument);

/* Control code 23 in a text is followed by seven bytes, high byte first: three that name a callback and four of
 * argument. The original stored the callback's address in the three bytes. The port stores the number this returns:
 * code that writes code 23 into a text registers its callback once and writes the number. Returns 1 or more, the same
 * number for a function registered before, or 0 when the table is full. */
#define FONT_EXT_CODE_FUNCTIONS 32
int x3_xglFontRegisterExtFunc(FontExtCodeFunc function);
/* Queues a call of function(cursor, argument) in the text queue (the order argument is not used in this game). */
void x3_xglFontPrintExtFunc(int ot, FontExtFunc function, void *argument);

/* One argument of a formatted print. xglFontPrintf takes an array of these: element 0 is the format in text, the rest
 * follow in the order of the conversions. %b, %d, %x and %c read integer, %f reads real, %s reads text. */
typedef union FontPrintArgument {
    unsigned long long integer;
    double real;
    const char *text;
} FontPrintArgument;

/* The two-byte EUC code of a single-byte character (xgl_font.c). */
unsigned short x3_xglFontCharToEuc(signed char character);
/* Selects a font and reads its texture; returns the previous selection. */
unsigned char x3_xglFontLoad(int fontIndex, CdCompletionCallback *notify);
/* Font setup at start-up. */
void x3_xglFontInitial(void);
/* Printf of the debug font at screen position x, y. */
void x3_xglFontDebugPrintf(int x, int y, const char *format, ...);
/* The text printed in front of every debug line (an include of it is queued), or null for none. */
void x3_xglFontDebugPrefixSet(const char *prefix);
void x3_xglFontPrintf(int x, int y, unsigned int depth, const FontPrintArgument *arguments);
void x3_xglFontPrint(int x, int y, unsigned int depth, const char *text);
void x3_xglFontPrintDirect(const char *text);
int x3_xglFontGetSPcodeSize(int opcode, const unsigned char *text);
int x3_xglFontGetStringWidth(const char *text);
int x3_xglFontGetStringWidth2(const char *text, int delimiter);
const char *x3_xglFontCopyTextUnit(char *textUnitBuffer, const char *text, int *length);
int x3_xglFontGetGlyphIndex(unsigned char eucRow, unsigned char eucColumn);
/* Sets the four colours of the four palettes of the glyphs (colour index 0 to 3 of each two-bit level). */
void x3_xglFontSetColorPatterns(const unsigned int *colors);

void x3_xglFontFlush(void);

/* Bit of the font state flags (xglFontGetFlags): the debug print is on. */
#define FONT_STATE_DEBUG_PRINT 2
unsigned short x3_xglFontGetFlags(void);
void x3_xglFontSetFlags(int fontFlags);

#endif /* INCLUDE_MAIN_XGL_FONT_H */
