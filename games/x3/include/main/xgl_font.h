/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_XGL_FONT_H
#define INCLUDE_MAIN_XGL_FONT_H

#include "shared.h"
#include "main/xgl_cd.h"

struct XglPacket;

/* Packet that FONT_OP_EFFECT_PACKET builds in the cursor's effect area: an A+D GIF tag and one
 * register write. */
struct FontEffectScratchPacket {
    u64 vif_tag;
    u64 vif_count;
    u64 effect_state;
    u64 payload_count;
};

/* One corner of the mark sprite: texture u/v, two unused words, x, y and z. */
struct FontMarkCorner {
    unsigned int texture_u_or_x;
    unsigned int texture_v_or_y;
    unsigned int backup_x;
    unsigned int backup_y;
    unsigned int x;
    unsigned int y;
    unsigned int depth;
    unsigned int depth_upper;
};

/* The GIF packet a mark is drawn with, in the scratchpad at +0x100 (the draw cursor's effect area). */
struct FontMarkPacket {
    unsigned int tag_low;
    unsigned int tag_high;
    unsigned int registers_low;
    unsigned int registers_high;
    unsigned long long texture;
    unsigned char unmodeled_18[8];
    unsigned int red;
    unsigned int green;
    unsigned int blue;
    unsigned int alpha;
    struct FontMarkCorner corners[4];
};

/* One corner of the glyph packet: UV (corner 2's u, v and backup words keep the plain sprite's corners while
 * the effects are drawn) and XYZF2. */
typedef struct FontGlyphCorner {
    int texture_u_or_x;
    int texture_v_or_y;
    int backup_x;
    int backup_y;
    int x;
    int y;
    int depth;
    int depth_upper;
} FontGlyphCorner;

/* The GIF packet a glyph is drawn with, in the scratchpad behind the draw cursor: the tag, TEXFLUSH (A+D),
 * TEX0, RGBAQ and the corners (two for the sprite, four for the slanted strip). */
typedef struct FontGlyphPacket {
    unsigned int tag[4];
    u64 flush_data;
    u64 flush_register;
    u64 texture;
    u64 unmodeled_28;
    unsigned int red;
    unsigned int green;
    unsigned int blue;
    unsigned int alpha;
    FontGlyphCorner corners[4];
} FontGlyphPacket;

typedef struct FontDrawCursor {
    struct XglPacket *packet; /* +0x00 */
    short origin_x;           /* +0x04 */
    unsigned char unmodeled_06[2];
    unsigned short x;        /* +0x08 */
    unsigned short y;        /* +0x0A */
    int depth;               /* +0x0C */
    unsigned short offset_x; /* +0x10 */
    unsigned short offset_y; /* +0x12 */
    unsigned char red;       /* +0x14 */
    unsigned char green;     /* +0x15 */
    unsigned char blue;      /* +0x16 */
    unsigned char unmodeled_17;
    unsigned char drawFlags;       /* +0x18 */
    unsigned char effect;          /* +0x19 */
    unsigned char attributes;      /* +0x1A */
    unsigned char draw_state_high; /* +0x1B */
    unsigned char unmodeled_1c[4];
    signed char effect_x; /* +0x20 */
    signed char effect_y; /* +0x21 */
    unsigned char unmodeled_22[2];
    unsigned char effect_red;   /* +0x24 */
    unsigned char effect_green; /* +0x25 */
    unsigned char effect_blue;  /* +0x26 */
    unsigned char effect_alpha; /* +0x27 */
    /* The GS ALPHA_1 value: the A/B/C/D selectors and FIX. */
    unsigned char alpha_abcd; /* +0x28 */
    unsigned char alpha_fix;  /* +0x29 */
    unsigned char alpha;      /* +0x2A */
    unsigned char unmodeled_2b;
    unsigned short scale_x; /* +0x2C */
    unsigned short scale_y; /* +0x2E */
    union {
        struct FontEffectScratchPacket effect_packet;
        u64 qwords[(0x4000 - 0x30) / sizeof(u64)];
        struct {
            unsigned char unmodeled_30[0x100 - 0x30];
            struct FontMarkPacket sprite;
        } mark;
        struct {
            unsigned char unmodeled_30[0x100 - 0x30];
            FontGlyphPacket sprite;
        } glyph;
    } effectArea; /* +0x30 */
} FontDrawCursor;

/* The two-byte EUC code of a single-byte character (xgl_font.c). */
unsigned short x3_xglFontCharToEuc(signed char character);
/* Selects a font and reads its texture; returns the previous selection (XS2 xglFontLoad). */
unsigned char x3_xglFontLoad(int fontIndex, CdCompletionCallback *notify);
/* Font setup at start-up (XS2 xglFontInitial). */
void x3_xglFontInitial(void);
/* Printf of the debug font at screen position x, y. */
void x3_xglFontDebugPrintf(int x, int y, const char *format, ...);

void x3_xglFontFlush(void);

/* Bit of the font state flags (xglFontGetFlags): the debug print is on. */
#define FONT_STATE_DEBUG_PRINT 2
unsigned short x3_xglFontGetFlags(void);

#endif /* INCLUDE_MAIN_XGL_FONT_H */
