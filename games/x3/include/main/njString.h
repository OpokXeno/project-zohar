/* header_harvest: hand-maintained (owner header of main/tu393 njString.c; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_NJSTRING_H
#define INCLUDE_MAIN_NJSTRING_H

typedef signed char s8;
typedef int s32;
typedef float f32;
/* A FONT_OP_SCALE code: opcode, x scale, y scale (16 is 1.0) and a terminator. */
typedef struct NjStringScaleCode {
    unsigned char bytes[4];
} NjStringScaleCode;
typedef unsigned char u8;
typedef short s16;
typedef unsigned int u32;
typedef unsigned long long u64;

/* Button icons a string can show: the SCE pad button bits shifted right by 8, and the element attributes. */
#define NJ_STRING_ICON_L2 0x01
#define NJ_STRING_ICON_R2 0x02
#define NJ_STRING_ICON_L1 0x04
#define NJ_STRING_ICON_R1 0x08
#define NJ_STRING_ICON_TRIANGLE 0x10
#define NJ_STRING_ICON_CIRCLE 0x20
#define NJ_STRING_ICON_CROSS 0x40
#define NJ_STRING_ICON_SQUARE 0x80
#define NJ_STRING_ICON_ATTRIBUTE(n) (0x10000 + (n))

#define NJ_STRING_MAX_ICONS 16

/* styleFlags bit: njStringSetText lays the text out at once, which counts its lines and places its icons. */
#define NJ_STRING_STYLE_LAYOUT_ON_SET 0x20
/* styleFlags bit: two-byte text stays in the proportional style (no fixed-pitch style code). */
#define NJ_STRING_STYLE_PROPORTIONAL_ONLY 0x800
/* styleFlags bit: <size..> tags are skipped. */
#define NJ_STRING_STYLE_NO_ZOOM 0x1000

/* A button icon the layout left room for; the caller draws it over that blank. */
typedef struct NjStringIcon {
    s32 x;      /* 0x00 pen x of the blank, from the string's x */
    s32 button; /* 0x04 NJ_STRING_ICON_* */
    s8 line;    /* 0x08 line index */
} NjStringIcon;

/* The string record the njString setters write. The objects that hold one (the plane hosts, the HUD slots and the
 * database panels) keep it as a member and reach it with this type. The text pointers are real pointers, so the record
 * is larger than the original's 0x108 bytes. */
typedef struct NjString {
    f32 x;                   /* 0x00 */
    f32 y;                   /* 0x04 */
    f32 red;                 /* 0x08 */
    f32 green;               /* 0x0C */
    f32 blue;                /* 0x10 */
    f32 alpha;               /* 0x14 */
    s32 styleFlags;          /* 0x18 NJ_STRING_STYLE_* */
    union {
        unsigned char *text; /* 0x1C window API: markup text, see njStringLayoutText */
        u32 depth;           /* 0x1C line API: the depth of the text, default 0x00FFFFF0 */
    };
    s32 lineStep;            /* 0x20 line API: pixels between two lines, default 24 */
    s32 layoutCount;         /* 0x24 width of the widest line of the last line layout */
    const unsigned char *lineText; /* 0x28 line API: the markup text (set by njStringSetLineText) */
    const unsigned char *nextText; /* 0x2C text after the last line break njStringLayoutLine laid out */
    f32 originX;             /* 0x30 pen origin of the last draw */
    f32 originY;             /* 0x34 */
    struct NjStringIcon icons[NJ_STRING_MAX_ICONS]; /* 0x38 */
    s8 iconCount;                                   /* 0xF8 */
    u8 zoomX;                                       /* 0xF9 default "$zoom" x, two decimal digits */
    u8 zoomY;                                       /* 0xFA default "$zoom" y */
    u8 lineCount;                                   /* 0xFB lines in the text at lineText */
    s32 wordFC;           /* 0xFC set by njStringSetWordFC, cleared by njStringResetWindow, never read by njString.c */
    s16 visibleLineSpan;  /* 0x100 lines shown after firstVisibleLine */
    s16 currentLine;      /* 0x102 line being laid out; the line count after a layout */
    s16 firstVisibleLine; /* 0x104 window API: first line shown */
    s16 layoutFirstVisibleLine; /* 0x106 firstVisibleLine the layout was last built for; 255 = never laid out */
} NjString;

void x3_njStringReset(NjString *string);
void x3_njStringSetLineText(NjString *string, const char *text);
void x3_njStringSetPosition(NjString *string, f32 x, f32 y);
void x3_njStringSetZoom(NjString *string, s8 zoomX, s8 zoomY);
void x3_njStringSetDepth(NjString *string, u32 depth);
void x3_njStringSetWord20(NjString *string, s32 value);
void x3_njStringSetColor(NjString *string, s32 red, s32 green, s32 blue);
void x3_njStringSetAlpha(NjString *string, s32 alpha);
void x3_njStringSetFlags(NjString *string, s32 styleFlags);
s32 x3_njStringTextTooWide(const char *text, s32 maxWidth, s32 scale);
void x3_njStringSetText(NjString *string, unsigned char *text);
void x3_njStringSetPositionB(NjString *string, f32 x, f32 y);
void x3_njStringSetZoomB(NjString *string, s8 zoomX, s8 zoomY);
void x3_njStringSetColorB(NjString *string, s32 red, s32 green, s32 blue);
void x3_njStringSetAlphaB(NjString *string, s32 alpha);
void x3_njStringSetFlagsB(NjString *string, s32 styleFlags);
void x3_njStringSetFirstVisibleLine(NjString *string, s32 line);
void x3_njStringSetVisibleLineSpan(NjString *string, s32 span);
void x3_njStringSetWordFC(NjString *string, s32 value);
void x3_njStringLayoutText(NjString *string, char *display);
/* Lays out every line of the string and returns the width of the widest. */
s32 x3_njStringLayoutAll(NjString *string);
s32 x3_njStringLayoutCount(const char *text, s32 x, s32 y);
void x3_njStringDraw(NjString *string);
void x3_njStringSetTint(NjString *string, u64 rgba);

#endif
