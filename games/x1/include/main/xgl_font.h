#ifndef INCLUDE_MAIN_XGL_FONT_H
#define INCLUDE_MAIN_XGL_FONT_H

#include "shared.h"
#include "zohar/zr.h"

/* DrawCredit (src/main/game_pause_disp.c) writes this 128-byte direct-data
 * payload into the work area. */
typedef struct PauseCreditData {
    unsigned int initial_words[4];
    unsigned long long wide_words[3];
    unsigned char unmodeled_28[8];
    int body_words[20];
} PauseCreditData;

/* The two packets DrawUmnInterface2 (umn_interface2.c) builds in the work
 * area. The setup packet is sent before the geometry packet overwrites it. */
typedef struct UmnIf2AdCommand {
    u64 value;
    u64 register_address;
} UmnIf2AdCommand;

typedef struct UmnIf2SetupPacket {
    u64 tag;
    u64 registers;
    UmnIf2AdCommand texture_flush;
    UmnIf2AdCommand alpha;
    UmnIf2AdCommand texture;
    UmnIf2AdCommand test;
} UmnIf2SetupPacket;

/* GIF PACKED mode expands each register into four 32-bit lanes. The tag's
 * 0x531 list repeats RGBAQ, UV and XYZ2 for each of the six vertices. */
typedef struct UmnIf2PackedRegister {
    u32 lane[4];
} UmnIf2PackedRegister;

typedef struct UmnIf2GeometryPacket {
    u32 tag_low;
    u32 tag_high;
    u32 registers_low;
    u32 registers_high;
    UmnIf2PackedRegister payload[18];
} UmnIf2GeometryPacket;

/*
 * A work area that comes with the draw cursor. In the original it was the rest of a 16 KiB
 * area of fast memory after the cursor, where the draw callbacks built their hardware
 * packets. The views below belong to callbacks that are not ported yet. A ported callback
 * draws into cursor->frame and needs none of them.
 */
typedef union FontDrawWork {
    PauseCreditData credit_data;
    UmnIf2SetupPacket umn_setup;
    UmnIf2GeometryPacket umn_geometry;
    u64 qwords[(0x4000 - 0x30) / sizeof(u64)];
    int words[(0x4000 - 0x30) / sizeof(int)];
} FontDrawWork;

/*
 * The font renderer's draw cursor: where the next glyph goes and how it is drawn.
 * xglFontFlush resets it and xglFontFlushCore passes it to the draw callbacks and to
 * xglFontReloadTexture. The original kept it at the base of the fast memory area and its
 * first member was the hardware packet under construction. Here the first member is the
 * frame of the render services that the glyphs are drawn into, and a callback draws its own
 * primitives into the same frame.
 *
 * x and y are in pixels of the 512 by 448 picture. offset_x and offset_y hold what the
 * original added to reach the hardware's drawing space (the origin of the picture in it).
 * The font module keeps them for the clip test of the original and takes them out again
 * before it draws: coordinates given to the render services have no such offset.
 */
typedef struct FontDrawCursor {
    ZrFrame *frame;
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
    unsigned char flags;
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
    unsigned char unmodeled_27;
    unsigned char primitive_flags;
    unsigned char primitive_mode;
    unsigned char alpha;
    unsigned char unmodeled_2b;
    unsigned short scale_x;
    unsigned short scale_y;
    FontDrawWork work;
} FontDrawCursor;

/* A queued draw callback: called with the draw cursor and the argument queued with it. */
typedef void (*FontExtFunc)(FontDrawCursor *x1_cursor, void *argument);
/* A draw callback named inside a text by control code 23: called with the draw cursor and
 * the 32-bit argument that follows its index in the text. */
typedef void (*FontExtCodeFunc)(FontDrawCursor *x1_cursor, unsigned int argument);

/*
 * Control code 23 in a text is followed by seven bytes, high byte first: three that name a
 * callback and four of argument. The original stored the callback's address in the three
 * bytes. The port stores an index into a table of registered callbacks. Code that writes
 * code 23 into a text itself registers its callback once and writes the index it got.
 * Returns the index (1 or more), the same for a function registered before, or 0 when the
 * table is full.
 */
#define FONT_EXT_CODE_FUNCTIONS 32
int x1_xglFontRegisterExtFunc(FontExtCodeFunc function);
/* Nonzero when the glyph at row and column of the font sheet is proportional. */
int x1_xglFontCheckProportional(unsigned char row, int column);

/* Queues a call of function(cursor, argument) in ordering bucket and depth `ot`. The function
 * needs no registration: the call is kept beside the queue and the text names its place. */
void x1_xglFontPrintExtFunc(int ot, FontExtFunc function, void *argument);
/* For a draw callback, after it changed the draw state of cursor->frame: puts the font's
 * state back, with the defaults a flush starts with. The low two bits of flags asked the
 * original for an upload of the glyph sheets (1) or of the window texture (2) into the
 * texture memory they shared. Images do not share memory, so the bits have no effect. */
void x1_xglFontReloadTexture(FontDrawCursor *x1_cursor, int flags);

/* One argument of a formatted print. xglFontPrintf takes an array of these: element 0 is the
 * format in `text`, the rest follow in the order of the conversions. %b, %d, %x and %c read
 * `integer`, %f reads `real`, %s reads `text`. */
typedef union FontPrintArgument {
    unsigned long long integer;
    double real;
    const char *text;
} FontPrintArgument;

extern void x1_xglFontPrint(int x, int y, int color, const char *text);
extern void x1_xglFontPrintDirectOT(int ot, const char *text);
extern void x1_xglFontPrintf(int x, int y, unsigned int color, void *arg);
extern void x1_xglFontDebugPrintf(int x, int y, const char *format, ...);
/* Prints the low digits of value as hexadecimal debug text (the digit count, 0 prints nothing). */
void x1_xglFontDebugHex(int x, int y, unsigned int value, int digits);

unsigned int x1_xglFontAscii2Euc(signed char character, signed char **text);

/* Functions and data used by other translation units. */
int x1_xglFontGetStringWidth(const char *text);
/* PORT: how much wider a line of a message window is shown than written, for the button
 * symbols chosen (x1_buttons.h). 0 with the console's set. */
int x1_xglFontButtonsWidthChange(const char *text);
int x1_xglFontGetSPcodeSize(int code, const unsigned char *text);
unsigned short x1_xglFontGetFlags(void);
void x1_xglFontPrintDirect(const char *text);
void x1_xglFontSetFlags(int flags);
/* Switches the debug text (xglFontDebugPrintf, xglFontDebugHex) on or off. The retail build
 * always has it off. The program's debug option (debug=1, x1_debug_tools.h) and the test=
 * argument (x1_boot.h) switch it on. */
void x1_xglFontDebugPrintEnable(int enable);
unsigned int x1_xglFontGetProportionalSize(int code);
extern int x1_xglFontGetStringWidth2(const char *text, int);
void x1_xglFontFlush(void);
/* The code of a logic frame has printed what it prints: the queue as it stands is kept and
 * drawn again on the frames that start no logic frame. For loops that advance by pieces. */
void x1_xglFontTickEnd(void);
int x1_xglFontQueueMuted(void);
void x1_xglFontInitial(void);
void x1_xglFontDebugMode(int mode);
void *x1_xglFontGetLoadAddress(void);

#endif /* INCLUDE_MAIN_XGL_FONT_H */
