#include "common.h"
#include "gs.h"
#include "main/gr_screen.h"
#include "main/xgl_packet_scratch.h"
#include "main/talk_script.h"
#include "main/msg_window_layout.h"
#include "main/msg_slot_core.h"
#include "main/text_tag.h"
#include "main/xgl_cd.h"
#include "main/xgl_packet.h"
#include "main/gs_make_frame.h"
#include "main/res_get_path.h"


#define TEXT_TAG_CLEAR_COUNT 6 /* entries cleared by textTagTableClear */
#define GLYPH_KIND_MAX 5       /* glyph kinds run 1..5 */
#define GLYPH_Y_OFFSET 10      /* glyphs are drawn this far below the tag y */
#define GLYPH_ICON_LEFT_KIND 1 /* the two list icons of msgWindowDrawListIcons */
#define GLYPH_ICON_RIGHT_KIND 4
#define GLYPH_ICON_LEFT_X 0xA7
#define GLYPH_ICON_RIGHT_X 0x10B
#define GLYPH_ICON_Y 0x152
#define RGBAQ_GRAY 0x80808080     /* RGBAQ with every channel 0x80 */
#define RGBAQ_GRAY_DIM 0x80404040 /* the dimmed icon: colour channels 0x40 */
#define FRAME_SCISSOR_TOP_INSET                                                                                        \
    0x21 /* the text window scissor starts this far below the slot y (as talkBoxScissorCallback in msg_text_draw.c) */
#define FRAME_SCISSOR_BOTTOM_INSET 0x20
#define FRAME_SCISSOR_WINDOW_RIGHT 0x200 /* right edge of the window scissor, one pixel wider than the screen scissor  \
                                          */
#define FRAME_SPRITE_PRIM 0x15E          /* PRIM: sprite (6), IIP, TME, ABE and FST bits */
#define FRAME_ZBUF_VALUE                                                                                               \
    0x131000000ULL                 /* ZBUF_1: ZMSK 1, 24-bit format 1; the original constant also has bits 28-29 set */
#define FRAME_FRAME_BUFFER_WIDTH 8 /* FRAME_1 FBW in 64-pixel units */
#define BOTAN_TEXTURE_WIDTH 16     /* TEX0 TBW of the botan.xtx texture */
#define BOTAN_TEXTURE_CLUT_OFFSET 0x10 /* CLUT sits this many words after the botan.xtx texture */

/*
 * One entry of the 20-entry text tag table. `kind` is the glyph index (1..5) drawn by
 * textTagDrawGlyph; 0 marks a free entry. The activity test textTagIsActive treats key as the
 * start of a string and position as a text position in it; x and y are the glyph position.
 */
struct TextTag {
    const char *key;
    const char *position;
    int x;
    int y;
    int kind;
};

extern struct TextTag x2_textTagTable[];

/* Sign of a cursor step: 1, -1 or 0. msgWindowStepCursorSkipEmpty (main/msg_window_update.c)
 * adds it to the list cursor. */
int x2_msgWindowStepDirection(int step) {
    if (step > 0) {
        return 1;
    }
    if (step < 0) {
        return -1;
    }
    return 0;
}

/* Clears the first TEXT_TAG_CLEAR_COUNT tag entries. */
void x2_textTagTableClear(void) {
    memset(x2_textTagTable, 0, TEXT_TAG_CLEAR_COUNT * sizeof(struct TextTag));
}

extern void *x2_msgBotanHandle;

/* Loads omiya\botan.xtx into the handle msgBotanHandle and waits for the load. */
void x2_msgWindowLoadBotanXtx(void) {
    x2_GameResLoadName("omiya\\botan.xtx", &x2_msgBotanHandle, 0, 0);
    while (x2_xglCdServiceIfPending() != 0) {
    }
}

/* Releases the botan.xtx handle. */
void x2_msgWindowUnloadBotanXtx(void) {
    x2_GameResBlockFreeByBuffer(x2_msgBotanHandle);
    x2_msgBotanHandle = 0;
}

void x2_grSetupFrameState(MsgSlot *slot);
void x2_textTagDrawGlyph(int, int, int);
void x2_grFlushQuadBatch(void);
int x2_textTagIsActive(struct TextTag *tag, const char *pos);

/*
 * Frame draw: finds the first tag that textTagIsActive reports active, sets up the frame
 * state from `info` (grSetupFrameState), draws every active tag with textTagDrawGlyph, and ends
 * the packet with grFlushQuadBatch. Does nothing when no tag is active.
 */
void x2_textTagDrawActive(const char *text, int yOffset, MsgSlot *slot) {
    int index;
    struct TextTag *tag;

    for (index = 0, tag = x2_textTagTable; index < TEXT_TAG_COUNT; index++) {
        if (x2_textTagIsActive(tag++, text)) {
            break;
        }
    }
    if (index == TEXT_TAG_COUNT) {
        return;
    }
    x2_xglPacketTextureTrans(x2_msgBotanHandle);
    x2_grSetupFrameState(slot);
    for (index = 0; index < TEXT_TAG_COUNT; index++) {
        tag = &x2_textTagTable[index];
        if (x2_textTagIsActive(tag, text)) {
            x2_textTagDrawGlyph(tag->x, tag->y - yOffset, tag->kind);
        }
    }
    x2_grFlushQuadBatch();
}


/*
 * Activity test for one tag entry: true when the tag is in use, pos lies inside the tag's
 * string (from key up to its terminating NUL) and pos is past position.
 */
int x2_textTagIsActive(struct TextTag *tag, const char *pos) {
    if (tag->kind == 0) {
        return 0;
    }
    if (pos < tag->key || strchr(tag->key, '\0') < pos) {
        return 0;
    }
    return tag->position < pos;
}

/* GS state shared by both frame setups: blend and test registers, frame buffer, botan.xtx texture, sprite PRIM and
 * white RGBAQ. */
#define GRSETUP_COMMON_STATE()                                                                                         \
    {                                                                                                                  \
        x2_xglPacketScratchAddQuad(GS_COLCLAMP, 1);                                                                       \
        x2_xglPacketScratchAddQuad(GS_CLAMP_1, 0);                                                                        \
        x2_xglPacketScratchAddQuad(GS_ZBUF_1, FRAME_ZBUF_VALUE);                                                          \
        x2_xglPacketScratchAddQuad(GS_TEX1_1, 0);                                                                         \
        x2_xglPacketScratchAddQuad(GS_TEST_1, 0);                                                                         \
        x2_xglPacketScratchAddQuad(GS_TEXA, 0);                                                                           \
        x2_xglPacketScratchAddQuad(GS_ALPHA_1, x2_gsMakeAlpha(0));                                                           \
        x2_xglPacketScratchAddQuad(GS_FRAME_1,                                                                            \
                                GS_SET_FRAME(x2_sRender.display_buffer_base, FRAME_FRAME_BUFFER_WIDTH, GS_PSMCT32, 0));   \
        x2_xglPacketScratchAddQuad(                                                                                       \
            GS_TEX0_1, GS_SET_TEX0(x2_sRender.vram.texture_base << 5, BOTAN_TEXTURE_WIDTH, GS_PSMT8, 6, 6, 1, 0,          \
                                   (x2_sRender.vram.texture_base << 5) + BOTAN_TEXTURE_CLUT_OFFSET, 0, 0, 0, 1));         \
        x2_xglPacketScratchAddQuad(GS_PRIM, FRAME_SPRITE_PRIM);                                                           \
        x2_xglPacketScratchAddQuad(GS_RGBAQ, RGBAQ_GRAY);                                                                 \
    }

/* Frame state for a window described by info: GS registers set from info and sRender. */
void x2_grSetupFrameState(MsgSlot *slot) {
    int top = slot->y;
    int bottom = slot->y + slot->extent_y;

    x2_xglPacketScratchBegin();
    x2_xglPacketScratchAddQuad(GIF_AD, TALK_GIF_TAG_AD_EOP);
    x2_xglPacketScratchAddQuad(GS_TEXFLUSH, 0);
    x2_xglPacketScratchAddQuad(GS_PABE, 0);
    x2_xglPacketScratchAddQuad(GS_SCISSOR_1, GS_SET_SCISSOR(0, FRAME_SCISSOR_WINDOW_RIGHT, top + FRAME_SCISSOR_TOP_INSET,
                                                         bottom - FRAME_SCISSOR_BOTTOM_INSET));
    GRSETUP_COMMON_STATE();
}

/* Frame state with the scissor covering the full 512 pixels, from sRender. */
void x2_grSetupFullFrameState(void) {
    x2_xglPacketScratchBegin();
    x2_xglPacketScratchAddQuad(GIF_AD, TALK_GIF_TAG_AD_EOP);
    x2_xglPacketScratchAddQuad(GS_TEXFLUSH, 0);
    x2_xglPacketScratchAddQuad(GS_PABE, 0);
    x2_xglPacketScratchAddQuad(GS_SCISSOR_1, GS_SET_SCISSOR(0, TALK_SCREEN_RIGHT, 0, TALK_SCREEN_BOTTOM));
    GRSETUP_COMMON_STATE();
}

/* Writes the RGBAQ register (GS_RGBAQ) with a packed colour for the next vertices. */
void x2_grSetRgbaq(int value) {
    x2_xglPacketScratchAddQuad(GS_RGBAQ, value);
}

/* Draws the glyph of kind 1..5 (glyph rectangles in textTagGlyphRects) at x and y + 10. */
/* Screen to GS primitive coordinates: 12.4 fixed point around the 2048 centre. */
#define GLYPH_GS_ORIGIN_X 1792.0f      /* GS primitive origin 2048 minus half the 512 pixel screen width */
#define GLYPH_GS_ORIGIN_Y 1824.0f      /* 2048 minus half the 448 pixel screen height */
#define GLYPH_GS_Z ((u64)0x8000 << 17) /* XYZ z field (bit 32) set to 1 */
#define GLYPH_GS_X(x) ((int)(((float)(x) + GLYPH_GS_ORIGIN_X) * 16.0f))
#define GLYPH_GS_Y(y) ((int)(((float)(y) + GLYPH_GS_ORIGIN_Y) * 16.0f))

/* Texture rectangle of a glyph in textTagGlyphRects: top, left, right and bottom in texels. */
#define GLYPH_TOP 0
#define GLYPH_LEFT 1
#define GLYPH_RIGHT 2
#define GLYPH_BOTTOM 3
extern long long x2_textTagGlyphRects[][4];

void x2_textTagDrawGlyph(int x, int y, int kind) {
    long long *rect = x2_textTagGlyphRects[kind];

    if (kind > 0) {
        if (kind <= GLYPH_KIND_MAX) {
            struct {
                long long top;
                long long left;
                long long right;
                long long bottom;
            } screen;

            screen.left = x;
            screen.top = y + GLYPH_Y_OFFSET;
            screen.right = screen.left + (rect[GLYPH_RIGHT] - rect[GLYPH_LEFT]);
            screen.bottom = screen.top + (rect[GLYPH_BOTTOM] - rect[GLYPH_TOP]);
            x2_xglPacketScratchAddQuad(GS_UV, (rect[GLYPH_LEFT] << 4) | (rect[GLYPH_TOP] << 20));
            x2_xglPacketScratchAddQuad(GS_XYZ3,
                                    GLYPH_GS_X(screen.left) | ((long long)GLYPH_GS_Y(screen.top) << 16) | GLYPH_GS_Z);
            x2_xglPacketScratchAddQuad(GS_UV, (rect[GLYPH_RIGHT] << 4) | (rect[GLYPH_BOTTOM] << 20));
            x2_xglPacketScratchAddQuad(GS_XYZF2, GLYPH_GS_X(screen.right) | ((long long)GLYPH_GS_Y(screen.bottom) << 16) |
                                                  GLYPH_GS_Z);
        }
    }
}

/* Ends the packet: sets the scissor, patches the tag count and sends the batch. */
void x2_grFlushQuadBatch(void) {
    x2_xglPacketScratchAddQuad(GS_TEXFLUSH, 0);
    x2_xglPacketScratchAddQuad(GS_SCISSOR_1, GS_SET_SCISSOR(0, TALK_SCREEN_RIGHT, 0, TALK_SCREEN_BOTTOM));
    x2_xglPacketScratchPatchTag();
    x2_xglPacketScratchAddDirect();
}

struct TextTag *x2_textTagFindFree(void);

/* Adds a tag in the first free entry; a zero kind leaves the table unchanged. */
void x2_textTagAdd(const char *key, const char *position, int x, int y, int kind) {
    struct TextTag *record;

    record = x2_textTagFindFree();
    if (kind != 0) {
        record->key = key;
        record->position = position;
        record->kind = kind;
        record->x = x;
        record->y = y;
    }
}

/* First free tag entry (kind 0), or NULL when the table is full. */
struct TextTag *x2_textTagFindFree(void) {
    int index;

    for (index = 0; index < TEXT_TAG_COUNT; index++) {
        if (x2_textTagTable[index].kind == 0) {
            return &x2_textTagTable[index];
        }
    }
    return 0;
}

/* Clears every in-use tag whose key matches. */
void x2_textTagRemoveKey(const char *key) {
    int index;

    for (index = 0; index < TEXT_TAG_COUNT; index++) {
        if (x2_textTagTable[index].kind != 0 && x2_textTagTable[index].key == key) {
            memset(&x2_textTagTable[index], 0, sizeof(struct TextTag));
        }
    }
}

/* Names of the tag glyphs, indexed by glyph kind (1..5). */
extern char *x2_textTagGlyphNames[];

/* Returns text advanced past the name of tag glyph index (1..5); other indices leave text unchanged. */
const char *x2_textSkipGlyphName(const char *text, int index) {
    if (index <= 0) {
        return text;
    }
    if (index > GLYPH_KIND_MAX) {
        return text;
    }
    return text + strlen(x2_textTagGlyphNames[index]);
}

/* Returns 1 when text starts with the name of tag glyph index, else 0. */
int x2_textStartsWithGlyphName(const char *text, int index) {
    char *name = x2_textTagGlyphNames[index];

    while (*name != 0) {
        char c = *name;
        char t = *text++;

        if (t != c) {
            return 0;
        }
        if (t == 0) {
            return 0;
        }
        name++;
    }
    return 1;
}

void x2_grSetupFullFrameState(void);

/*
 * Draws the two list icons (kinds 1 and 4) at x GLYPH_ICON_LEFT_X and GLYPH_ICON_RIGHT_X, y GLYPH_ICON_Y, called from
 * msgWindowDraw in the list branch: bright when the list has items (u.list.item_count), dim otherwise.
 */
void x2_msgWindowDrawListIcons(MsgSlot *window) {
    x2_xglPacketTextureTrans(x2_msgBotanHandle);
    x2_grSetupFullFrameState();
    if (window->u.list.item_count != 0) {
        x2_grSetRgbaq(RGBAQ_GRAY);
    } else {
        x2_grSetRgbaq(RGBAQ_GRAY_DIM);
    }
    x2_textTagDrawGlyph(GLYPH_ICON_LEFT_X, GLYPH_ICON_Y, GLYPH_ICON_LEFT_KIND);
    x2_grSetRgbaq(RGBAQ_GRAY);
    x2_textTagDrawGlyph(GLYPH_ICON_RIGHT_X, GLYPH_ICON_Y, GLYPH_ICON_RIGHT_KIND);
    x2_grFlushQuadBatch();
}

struct TextTag x2_textTagTable[TEXT_TAG_COUNT] = {0};

extern char x2_textTagGlyphNameR3[];
extern char x2_textTagGlyphNameCross[];
extern char x2_textTagGlyphNameTriangle[];
extern char x2_textTagGlyphNameSquare[];
extern char x2_textTagGlyphNameCircle[];
extern char x2_textTagGlyphNameNone[];

char *x2_textTagGlyphNames[] = {x2_textTagGlyphNameNone,     x2_textTagGlyphNameCircle, x2_textTagGlyphNameSquare,
                             x2_textTagGlyphNameTriangle, x2_textTagGlyphNameCross,  x2_textTagGlyphNameR3};

long long x2_textTagGlyphRects[6][4] = {
    {0, 0, 64, 35}, {0, 0, 19, 18}, {0, 18, 37, 19}, {17, 0, 19, 35}, {17, 18, 37, 35}, {0, 36, 65, 18},
};

void *x2_msgBotanHandle = 0;
char x2_textTagGlyphNameR3[8] = "<R3>";
/* JP: <×>
 * EN: <X> (the cross button glyph) */
char x2_textTagGlyphNameCross[8] = "<\xa1\xdf>";
/* JP: <△>
 * EN: <Triangle> (the triangle button glyph) */
char x2_textTagGlyphNameTriangle[8] = "<\xa2\xa4>";
/* JP: <□>
 * EN: <Square> (the square button glyph) */
char x2_textTagGlyphNameSquare[8] = "<\xa2\xa2>";
/* JP: <○>
 * EN: <Circle> (the circle button glyph) */
char x2_textTagGlyphNameCircle[8] = "<\xa1\xfb>";
char x2_textTagGlyphNameNone[8] = "";
