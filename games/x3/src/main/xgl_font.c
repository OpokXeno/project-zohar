#include "common.h"
#include "shared.h"
#include "main/xgl_font.h"
#include "main/xgl_cd.h"
#include "main/xglDebugFile.h"

int x3_xglFontGetStringWidth(const char *text);
int x3_xglFontGetSPcodeSize(int opcode, const unsigned char *text);
const char *x3_xglFontCopyTextUnit(char *textUnitBuffer, const char *text, int *length);

#define GS_ALPHA_1 0x42
/* GIFtag register descriptor of an A+D (address plus data) register. */
#define GIF_AD 0x0E
#include "main/Packet.h"
#include "main/xgl_font_codes.h"
#include "gs.h"

void sceVif1PkAddDirectDataN(XglPacket *packet, const void *data, unsigned int qwc);
void *sceVif1PkReserve(XglPacket *packet, unsigned int words);

/* FontState.text_mode bits, set by the $prop and $han inline commands. */
#define FONT_MODE_PROP 1
#define FONT_MODE_HAN 2
/* Glyph indices below this have proportional bounds; others advance a fixed FONT_GLYPH_ADVANCE. */
#define FONT_PROPORTIONAL_GLYPHS 0x180
#define FONT_GLYPH_ADVANCE 19
/* EUC-JP code points and rows. */
#define FONT_JIS_ROW_SIZE 94
#define EUC_FIRST 0xa1
#define EUC_ROW_SYMBOLS 0xa1
#define EUC_ROW_ALNUM 0xa3
#define EUC_ROW_HIRAGANA 0xa4
#define EUC_ROW_KATAKANA 0xa5
#define EUC_ROW_GREEK 0xa6
#define EUC_ROW_CYRILLIC 0xa7
#define EUC_ROW_BOX_DRAWING 0xa8
#define EUC_ROW_HALF_WIDTH 0xa9
#define EUC_ROW_NEC_SPECIAL 0xad
#define EUC_ROW_SYMBOLS_2 0xa2
#define EUC_ROW_KANJI_LEVEL1 0xb0
#define EUC_ROW_KANJI_LEVEL2 0xd0
#define EUC_SPACE 0xa1a1

struct FontImage {
    unsigned char kanji_texture_0[0x3c020];
    unsigned char kanji_texture_1[0x3c020];
    unsigned short proportional_widths[256];
};

extern unsigned char x3_spcode_0[32];
int x3_xglFontGetStringWidth2(const char *text, int delimiter);
int x3_xglFontGetGlyphWidth(int glyph, int *leftBound);
/* Defined here, not with the data above: moving it before the functions that use it changes the original code or data
 * order. */

/*
 * The FontState fields from offset 4 on, read through the scaffold symbol fontStateFromWindow (FS + 4),
 * up to the queue write cursor that sits just below the print-queue slot array. The queue
 * functions write their command bytes through queue_cursor; buffer_reset points it
 * at the end of the slot array, where the first record goes.
 */
struct FontStateFromWindow {
    void *window_image;
    unsigned short fontFlags;
    unsigned char font_selection;
    unsigned char debug_mode;
    unsigned short line_height;
    unsigned short character_spacing;
    unsigned char default_width;
    unsigned char text_mode;
    unsigned char proportional_mode;
    unsigned char horizontal_shift;
    int stored_value;
    /* "$rubyb;" marks where the base text of a ruby annotation starts. */
    const unsigned char *ruby_base;
    /* From the end of the annotation back to the end of its base text; set by "$rubys;". */
    unsigned short ruby_advance;
    /* How far the annotation is raised above the line, besides half its glyph height ("$rubyy"). */
    unsigned short ruby_offset_y;
    /* The default glyph scale in 1/16 units (FONT_SCALE_ONE each); xglFontSetTextureFilter tests both bytes at once. */
    union {
        unsigned short default_scale;
        struct {
            signed char compact_width;
            signed char compact_height;
        };
    };
    unsigned char unmodeled_1e[6];
    /* Scratch copy of one word while xglFontFitWords measures a line. */
    char word_buffer[0x100];
    unsigned char *queue_cursor;
};

extern struct FontStateFromWindow fontStateFromWindow;
int x3_xglFontIsTextureGlyphCode(unsigned char eucRow, unsigned char eucColumn);

#define FONT_CURSOR_PROPORTIONAL 2
#define FONT_CURSOR_WIDE_ASCII 4
/* Second half-width mode of the $han inline command ("n2"). Set and cleared by xglFontCmdHan, never read. */
#define FONT_CURSOR_WIDE_ALL 8
/* Set by "$rubys;" while the annotation is drawn in the compact size. */
#define FONT_CURSOR_COMPACT 1
/* Set between "$rubyb;" and "$rubye;": the base text of a ruby annotation was marked. */
#define FONT_CURSOR_RUBY 0x10
/* The annotation is raised by ruby_offset_y plus this many sixteenths of its compact glyph height (XS2: 8). */
#define FONT_RUBY_RAISE_SIXTEENTHS 12

/* One A+D register write after the GIF tag xglFontAllocGifPacket writes. */
struct FontAlphaWrite {
    unsigned int alpha_abcd;
    unsigned int alpha_fix;
    unsigned int register_address;
    unsigned int register_address_high;
};

#define FONT_SCALE_ONE 16
#define FONT_SCALE_PAIR_ONE ((FONT_SCALE_ONE << 16) | FONT_SCALE_ONE)
#define FONT_DEFAULT_SCALE_ONE ((FONT_SCALE_ONE << 8) | FONT_SCALE_ONE)

/* The two texture-filter packets: 1:1 glyphs and scaled glyphs. */
extern unsigned int nearest_5[8];
extern unsigned int biliner_6[8];
void x3_xglFontSetTextureFilter(FontDrawCursor *cursor, int useCursorScale);
/* Advance of each printable ASCII character (32..127) in the debug font. */
extern int fontAsciiWidthTable[];
int x3_xglFontParseNumber(const char **cursor, int *parsedNumber);
unsigned int xglFontGetDebugCell(unsigned char eucRow, unsigned char eucColumn);
int x3_xglFontGetGlyphIndex(unsigned char eucRow, unsigned char eucColumn);
/* Reads a hex number up to ';' or ',' and moves the text cursor past the delimiter; returns 0 on any other character.
 */
int x3_xglFontParseHex(const char **cursor, int *parsedNumber);

/* Texture coordinate / size / draw-flag arguments of xglFontFlushSub. */
#define FONT_ASCII_V_LOW 0x2f00
#define FONT_ASCII_V_HIGH 0x2f80
#define FONT_SYMBOL_V 0x2e80

typedef int (*FontInlineHandler)(FontDrawCursor *cursor, const char **text);

/* One entry of the inline "$name" command table; the table ends with a null name. */
struct FontInlineCommand {
    const char *name;
    FontInlineHandler parseArguments;
};

/* ax ay az rx ry init save load col bg shadow alpha zoom xx ruby prop han mark */
extern struct FontInlineCommand x3_fontInlineCommands[];
/* "[*error*:%c%c%c%c]\n" */
/* Two-byte code pairs, terminated by a 0 first byte. */
extern unsigned char fontPairGlyphCodes[];
int x3_xglFontFindPairGlyph(unsigned char eucRow, unsigned char eucColumn);

/* Glyph index of codes the font does not have (also xglFontFindPairGlyph's miss). */
#define FONT_GLYPH_NONE 0x7F
/* The level-1 kanji glyphs follow the 0x400 symbol and kana glyphs. */
#define FONT_GLYPH_KANJI_BASE 0x400
/* Set above the 12-bit glyph index on some symbol glyphs; xglFontGetProportionalSize masks it off. */
#define FONT_GLYPH_SYMBOL_FLAG 0x1000
/* The symbol-row columns whose glyphs carry FONT_GLYPH_SYMBOL_FLAG: 0xB9, 0xBC and all from 0xF9 on. */
#define EUC_SYMBOL_FLAGGED_A 0xb9
#define EUC_SYMBOL_FLAGGED_B 0xbc
#define EUC_SYMBOL_FLAGGED_FROM 0xf9

int x3_xglFontInlineCommand(FontDrawCursor *cursor, const char **text);
/* The kana cell codes of the debug font, one per EUC column (copied to the stack before use). */
extern const unsigned char kanaFontCodeTable[104];

/* The glyph rows of the debug font texture: V of a glyph cell is its row << 23. */
#define FONT_GLYPH_ROW(row) ((unsigned int)(row) << 23)
/* The blank cell: last row of the high ASCII block. */
#define FONT_GLYPH_BLANK (FONT_GLYPH_ROW(0x3F) + FONT_ASCII_V_HIGH)
/* xglFontGetProportionalSize's packed result: the glyph's left texel bound in
 * the low byte, its right bound in the high byte (the caller draws right - left
 * texels from left on). */
#define FONT_BOUNDS(left, right) (((right) << 8) | (left))
/* The fixed bounds while proportional_mode is set (XS1 computes a pair here). */
#define FONT_FIXED_BOUNDS FONT_BOUNDS(6, 15)

int x3_xglFontGetProportionalSize(int glyphCode);
/* ASCII character to EUC-JP code, indexed by the raw character; a control character becomes a full-width space. */
extern unsigned short x3_asciiEucTable[];
extern unsigned short x3_asciiEucTable[128];
extern int fontAsciiWidthTable[98];
extern struct FontInlineCommand x3_fontInlineCommands[20];

/* Converts an ASCII character to its EUC-JP code through asciiEucTable; control characters become EUC_SPACE. */
unsigned short x3_xglFontCharToEuc(signed char character) {
    if (character < 0x20) {
        return EUC_SPACE;
    }
    return x3_asciiEucTable[character];
}

/* Two byte-pair tables of (high, low) codes, zero-terminated; xglFontPairTableSelect selects the first one when set. */
extern unsigned char x3_xglFontPairTableFlagged[];
extern unsigned char x3_xglFontPairTablePlain[];
extern unsigned char xglFontPairTableSelect[];

/* Index of the first pair equal to (high, low) plus this base; FONT_GLYPH_NONE when no pair matches. */
#define FONT_PAIR_GLYPH_BASE 3989

/* Looks up the (eucRow, eucColumn) pair in the selected pair table; returns its glyph index or FONT_GLYPH_NONE. */
int x3_xglFontFindPairGlyph(unsigned char eucRow, unsigned char eucColumn) {
    const unsigned char *pairCursor;
    int pairMatchIndex;

    if (xglFontPairTableSelect[0] == 0) {
        pairCursor = x3_xglFontPairTablePlain;
    } else {
        pairCursor = x3_xglFontPairTableFlagged;
    }
    for (pairMatchIndex = 0; pairCursor[0] != 0; pairMatchIndex++, pairCursor += 2) {
        if (eucRow == pairCursor[0] && eucColumn == pairCursor[1]) {
            return pairMatchIndex + FONT_PAIR_GLYPH_BASE;
        }
    }
    return FONT_GLYPH_NONE;
}

/* Maps a glyph code to its proportional glyph index, following the cases of its switch. */
int x3_xglFontGetProportionalSize(int glyphCode) {
    if (glyphCode >= 192 && glyphCode < 384) {
        return glyphCode;
    }
    switch (glyphCode & 0xfff) {
    case 0: return 0;
    case 5: return 382;
    case 27:
    case 60: return 381;
    case 128:
    case 129:
    case 130:
    case 131:
    case 132:
    case 133:
    case 134:
    case 135:
    case 136:
    case 137:
    case 138:
    case 139:
    case 140: return glyphCode + 147;
    default: return 383;
    }
}

/* True when the EUC-JP pair is drawn from the texture font (the rows and symbols its tests list); a zero column never
 * is. */
int x3_xglFontIsTextureGlyphCode(unsigned char eucRow, unsigned char eucColumn) {
    if (eucColumn == 0) {
        return 0;
    }
    if (eucRow == 164 || eucRow == 166) {
        return 1;
    }
    if (eucRow == 161 &&
        (eucColumn == 189 || eucColumn == 218 || eucColumn == 219 || eucColumn == 223 || eucColumn == 238 ||
         eucColumn == 249 || eucColumn == 250 || eucColumn == 251 || eucColumn == 252)) {
        return 1;
    }
    if (eucRow == 162 && ((unsigned char)(eucColumn + 94) < 5 || eucColumn == 170 || eucColumn == 171 ||
                          eucColumn == 172 || eucColumn == 173 || eucColumn == 246)) {
        return 1;
    }
    if (eucRow == 163 && eucColumn >= 176 && eucColumn < 186) {
        return 1;
    }
    if (eucRow == 173 && (unsigned char)(eucColumn + 75) < 3) {
        return 1;
    }
    return 0;
}

struct FontStateQueue {
    unsigned char *texture_buffer;
    unsigned short fontFlags;
    unsigned char font_selection;
    unsigned char unmodeled_07;
    /* Glyph images uploaded since the font packet was built (the glyph draw counts them). */
    unsigned short glyph_upload_count;
    unsigned char unmodeled_0a[2];
    unsigned char default_width;
    /* Added to each glyph advance; "$xx7,N;". */
    signed char character_spacing;
    /* FONT_CONFIG_WRAP_WIDTH: a space starts a new line when the next word would end past it (0: no wrap). */
    unsigned short wrap_width;
    /* FONT_CONFIG_DEFAULT_WIDTH, "$xx1,N;". */
    unsigned char glyph_default_width;
    /* FONT_MODE_* bits, set by $prop/$han and the ruby annotation. */
    unsigned char text_mode;
    /* FONT_CONFIG_PROPORTIONAL_MODE, "$xx3,N;". */
    unsigned char proportional_mode;
    /* Slant of the glyphs in pixels: the glyph draw shifts the top corners right by it (X2 horizontal_shift). */
    unsigned char horizontal_shift;
    /* Set: the glyphs are depth tested (TEST_1 GEQUAL) and do not write Z. */
    unsigned char depth_test;
    unsigned char unmodeled_15[7];
    /* Text address of the include command that prefixes each debug line; 0 when none is set. */
    unsigned int debug_prefix;
    /* "$rubyb;" marks where the base text of a ruby annotation starts. */
    const unsigned char *ruby_base;
    /* From the end of the annotation back to the end of its base text; set by "$rubys;". */
    unsigned short ruby_advance;
    unsigned short ruby_offset_y;
    union {
        unsigned short default_scale;
        struct {
            signed char compact_width;
            signed char compact_height;
        };
    };
    unsigned char unmodeled_2a[6];
    unsigned char word_buffer[256];
    unsigned char *queue_cursor;
    /* The queued text the inline commands are parsed from; queue_cursor runs through it. */
    unsigned char queue[0x244C];
};

static struct FontStateQueue xglFontState;
void sceVif1PkRef();

/* The 1-bit glyph plane behind the font texture: 0x800 bytes at texture_buffer + 0x78400, eight pixels
 * per byte, expanded through fontNibbleMasks (four pixels per nibble, 0xFF per set bit) into
 * fontExpandedPlane and sent to the GS after the setup packet fontPlaneUploadSetup. */
#define FONT_PLANE_OFFSET 0x78400
#define FONT_PLANE_BYTES 0x800
#define FONT_PLANE_QUADWORDS 0x400
#define FONT_PLANE_SETUP_QUADWORDS 7
#define VIF_DIRECT_FONT_PLANE 0x51000400 /* VIF DIRECT, 0x400 quadwords */

extern u32 x3_fontNibbleMasks[18];
static u32 fontExpandedPlane[FONT_PLANE_BYTES * 2];
extern unsigned char x3_fontPlaneUploadSetup[];
XglPacket *x3_xglPacketGetCurrent(void);

/*
 * Expands the 1-bit font plane of the texture (0x800 bytes, eight pixels per byte) into fontExpandedPlane
 * through fontNibbleMasks, then queues the GS upload: the setup packet and the 0x400-quadword plane.
 */
void x3_xglFontUploadPlane(void) {
    unsigned char *planeSource;
    u32 *plane;
    u32 *planeOut;
    int i;
    XglPacket *packet;

    planeSource = xglFontState.texture_buffer + FONT_PLANE_OFFSET;
    plane = fontExpandedPlane;
    planeOut = plane;
    for (i = 0; i < FONT_PLANE_BYTES; i++) {
        unsigned char bits;
        u32 highNibbleMask;
        u32 lowNibbleMask;

        bits = *planeSource++;
        highNibbleMask = x3_fontNibbleMasks[bits >> 4];
        lowNibbleMask = x3_fontNibbleMasks[bits & 0xF];
        planeOut[0] = highNibbleMask;
        planeOut[1] = lowNibbleMask;
        planeOut += 2;
    }
    packet = x3_xglPacketGetCurrent();
    sceVif1PkRef(packet, x3_fontPlaneUploadSetup, FONT_PLANE_SETUP_QUADWORDS, 0, 0, 0);
    sceVif1PkRef(packet, plane, FONT_PLANE_QUADWORDS, 0, VIF_DIRECT_FONT_PLANE, 0);
}

/*
 * Reserves count A+D writes in the cursor's packet and writes their GIF tag: NLOOP = count with
 * the EOP bit 0x8000, one register (NREG = 1 in the upper word) and the register list GIF_AD.
 * Returns the address 16 bytes in.
 */
void *x3_xglFontAllocGifPacket(FontDrawCursor *cursor, int adWriteCount) {
    unsigned int *packet;

    packet = sceVif1PkReserve(cursor->packet, adWriteCount * 4 + 4);
    packet[0] = adWriteCount + 0x8000;
    packet[1] = 0x10000000;
    packet[2] = GIF_AD;
    return packet + 4;
}

#define GIF_TAG_NREG_1 0x1000000000000000ULL
/* The font's Z test when xglFontState.depth_test is set, else always. */
#define FONT_ZTST_GEQUAL 2
#define FONT_ZTST_ALWAYS 1
/* The alpha test of the plain effects: pass where alpha is not equal to 0. */
#define FONT_ATST_NOTEQUAL 6

/* Queues the font's depth state as two A+D writes (ZBUF_1, TEST_1) from the 16-byte aligned
 * start of the cursor's effect area: Z24 at page 0, written only without the depth test; the
 * Z test from the depth-test flag, and the alpha test for effects 0 and 2..4. */
void x3_xglFontQueueEffectTest(FontDrawCursor *cursor) {
    u64 *packet;
    int ztst;

    packet = (u64 *)(((unsigned int)cursor->effectArea.qwords + 0xF) & ~0xF);
    ztst = xglFontState.depth_test != 0 ? FONT_ZTST_GEQUAL : FONT_ZTST_ALWAYS;
    packet[0] = GIF_TAG_NREG_1 | GIF_TAG_EOP | 2;
    packet[1] = GIF_AD;
    packet[2] = GS_SET_ZBUF(0, GS_PSMZ24, xglFontState.depth_test ^ 1);
    packet[3] = GS_ZBUF_1;
    packet[5] = GS_TEST_1;
    switch (cursor->effect) {
    case 0:
    case 2:
    case 3:
    case 4: packet[4] = GS_SET_TEST(1, FONT_ATST_NOTEQUAL, 0, 0, 0, 0, 1, ztst); break;
    /* case 1 is its own test in the original's decision tree, with the default's code */
    case 1:
    default: packet[4] = GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, ztst); break;
    }
    sceVif1PkAddDirectDataN(cursor->packet, packet, 3);
}

/* The two texture-filter packets: 1:1 glyphs and scaled glyphs. */
extern unsigned int x3_gFontFilterNearestPacket[8];
extern unsigned int x3_gFontFilterBilinearPacket[8];

/*
 * Queues the 1:1 or the scaled texture-filter packet. The scale is the default scale when useCursorScale is 0,
 * else the cursor scale; with the filter bit 0x10 of fontFlags clear the 1:1 packet is always used.
 */
void x3_xglFontSetTextureFilter(FontDrawCursor *cursor, int useCursorScale) {
    int scaled;

    if (useCursorScale == 0) {
        scaled = xglFontState.default_scale != FONT_DEFAULT_SCALE_ONE;
    } else {
        scaled = *(unsigned int *)&cursor->scale_x != FONT_SCALE_PAIR_ONE;
    }
    if (!(xglFontState.fontFlags & 0x10)) {
        scaled = 0;
    }
    if (!scaled) {
        sceVif1PkAddDirectDataN(cursor->packet, x3_gFontFilterNearestPacket, 2);
    } else {
        sceVif1PkAddDirectDataN(cursor->packet, x3_gFontFilterBilinearPacket, 2);
    }
}

/* Flags of a position command: which of x, y and depth follow. */
#define FONT_POS_SET_X 0x01
#define FONT_POS_SET_Y 0x02
#define FONT_POS_SET_DEPTH 0x04

struct FontPositionCommand {
    unsigned char opcode;
    unsigned char presentFlags;
    unsigned char x_high;
    unsigned char x_low;
    unsigned char y_high;
    unsigned char y_low;
    unsigned char depth_high;
    unsigned char depth_middle;
    unsigned char depth_low;
};

/* Appends a 9-byte FONT_OP_POSITION command (x, y and depth) to the queue. */
void x3_xglFontAppendPosition(int x, int y, int depth) {
    struct FontPositionCommand *command = (struct FontPositionCommand *)xglFontState.queue_cursor;

    command->opcode = FONT_OP_POSITION;
    command->presentFlags = FONT_POS_SET_X | FONT_POS_SET_Y | FONT_POS_SET_DEPTH;
    command->x_high = x >> 8;
    command->x_low = x;
    command->y_high = y >> 8;
    command->y_low = y;
    command->depth_high = depth >> 16;
    command->depth_middle = depth >> 8;
    command->depth_low = depth;
    xglFontState.queue_cursor += sizeof(*command);
}

/*
 * Size in bytes of the control code opcode whose text follows: from spcode_0, with the POSITION code sized by
 * its parameter mask and the CONFIG code by its length byte.
 */
int x3_xglFontGetSPcodeSize(int opcode, const unsigned char *text) {
    unsigned char commandSize;

    opcode &= 0xff;
    commandSize = x3_spcode_0[opcode];

    if (commandSize == 255) {
        switch (opcode) {
        case FONT_OP_POSITION: {
            unsigned char parameter_sizes[8] = {2, 2, 3, 2, 2, 0, 0, 0};
            unsigned char parameterMask = text[1];
            int bit;

            commandSize = 1;
            for (bit = 0; bit < 8; bit++) {
                if (parameterMask & 1) {
                    commandSize += parameter_sizes[bit];
                }
                parameterMask >>= 1;
            }
            break;
        }
        case FONT_OP_CONFIG: commandSize = text[1] + 1; break;
        }
    }

    return commandSize;
}

#define FONT_NUMERIC_FLOAT 0xff

struct FontNumericCommand {
    unsigned char opcode;
    unsigned char radix;
    unsigned char digits_minus_one;
    unsigned char numberTopByte;
    unsigned char numberSecondByte;
    unsigned char numberThirdByte;
    unsigned char numberLowByte;
};

float dptofp(unsigned long long value);

/*
 * Expands the printf-style queue record: %b/%d/%x numbers, %f floats, %s strings and %c characters become
 * FONT_OP_NUMBER or raw queue bytes; %$ and %% are literal. Other control codes copy their parameter bytes.
 */
void x3_xglFontPrintSub(void *argumentList) {
    unsigned long long *argumentWords = argumentList;
    const char *text = (const char *)(int)argumentWords[0];
    unsigned char currentByte = *text;

    argumentWords++;
    for (;;) {
        unsigned int character;

        if (*text == 0) {
            break;
        }
        character = *text & 0xff;

        if (character < 32) {
            int copyRemaining = x3_xglFontGetSPcodeSize(character, (const unsigned char *)text);

            for (; copyRemaining >= 0; copyRemaining--) {
                *fontStateFromWindow.queue_cursor++ = *text++;
            }
        } else if (character == '%') {
            int fieldWidth = 0;
            unsigned int radix;

            text++;
            for (;;) {
                character = (unsigned char)*text++;

                switch (character) {
                case '0':
                case '1':
                case '2':
                case '3':
                case '4':
                case '5':
                case '6':
                case '7':
                case '8':
                case '9': fieldWidth = fieldWidth * 10 + (character - '0'); continue;
                case 'b': radix = 2; goto numeric_tail;
                case 'd': radix = 10; goto numeric_tail;
                case 'x':
                    radix = 16;
                numeric_tail: {
                    unsigned long long numberValue = (unsigned int)argumentWords[0];
                    struct FontNumericCommand *command = (struct FontNumericCommand *)xglFontState.queue_cursor;

                    argumentWords++;
                    if (fieldWidth == 0) {
                        fieldWidth = 1;
                    }
                    command->opcode = FONT_OP_NUMBER;
                    command->radix = radix;
                    command->digits_minus_one = fieldWidth - 1;
                    command->numberTopByte = numberValue >> 24;
                    command->numberSecondByte = numberValue >> 16;
                    command->numberThirdByte = numberValue >> 8;
                    command->numberLowByte = numberValue;
                    xglFontState.queue_cursor += sizeof(*command);
                } break;
                case 'f': {
                    float realValue = dptofp(argumentWords[0]);
                    unsigned int bits = *(unsigned int *)&realValue;
                    struct FontNumericCommand *command = (struct FontNumericCommand *)xglFontState.queue_cursor;

                    argumentWords++;
                    command->opcode = FONT_OP_NUMBER;
                    command->radix = FONT_NUMERIC_FLOAT;
                    command->digits_minus_one = 0xff;
                    command->numberTopByte = bits >> 24;
                    command->numberSecondByte = bits >> 16;
                    command->numberThirdByte = bits >> 8;
                    command->numberLowByte = bits;
                    xglFontState.queue_cursor += sizeof(*command);
                } break;
                case 's': {
                    const unsigned char *stringArg = (const unsigned char *)(int)argumentWords[0];
                    int stringChar;

                    argumentWords++;
                    while ((stringChar = *stringArg) != 0) {
                        *fontStateFromWindow.queue_cursor++ = *stringArg++;
                    }
                    break;
                }
                case 'c':
                    character = (unsigned char)argumentWords[0];
                    argumentWords++;
                    /* fall through */
                case '$':
                case '%': *xglFontState.queue_cursor++ = character; break;
                default: break;
                }
                break;
            }
        } else {
            text++;
            *xglFontState.queue_cursor++ = currentByte;
        }
        currentByte = *text;
    }
    *xglFontState.queue_cursor++ = 0;
}

/* Queues a plain string, copying each control code with its parameter bytes; the queue ends with a 0 byte. */
void x3_xglFontPrintDirectCore(const char *text) {
    while (*text != 0) {
        unsigned char character = *text;

        if (character < 32) {
            int commandBytes = x3_xglFontGetSPcodeSize(character, (const unsigned char *)text);

            while (commandBytes > 0) {
                *xglFontState.queue_cursor++ = *text++;
                commandBytes--;
            }
        }
        *xglFontState.queue_cursor++ = *text++;
    }
    *xglFontState.queue_cursor++ = 0;
}

void x3_xglFontPrintSub(void *argumentList);

/* Positions the text at (x, y) at the given depth (Z), then queues its printf-style arguments. */
void x3_xglFontPrintf(int x, int y, unsigned int depth, void *argumentList) {
    x3_xglFontAppendPosition(x, y, depth);
    x3_xglFontPrintSub(argumentList);
}

void x3_xglFontPrintDirectCore(const char *text);

/* Positions the plain text at (x, y) at the given depth (Z) and queues it. The third parameter is a depth, not a
 * colour. */
void x3_xglFontPrint(int x, int y, unsigned int depth, const char *text) {
    x3_xglFontAppendPosition(x, y, depth);
    x3_xglFontPrintDirectCore(text);
}

/* Queues a plain text string at the current position. */
void x3_xglFontPrintDirect(const char *text) {
    x3_xglFontPrintDirectCore(text);
}

/* A FONT_OP_CALLBACK command: a 24-bit function address and a 32-bit argument, big-endian, then the
 * terminator byte that closes the queue (X2 FontExtRecord). */
struct FontCallbackRecord {
    unsigned char opcode;
    unsigned char function_high;
    unsigned char function_middle;
    unsigned char function_low;
    unsigned char argument_high;
    unsigned char argument_mid_high;
    unsigned char argument_mid_low;
    unsigned char argument_low;
    unsigned char terminator;
};

/* Queues a call of function(argument) (X2 xglFontPrintExtFunc; this build ignores the OT argument). */
void x3_xglFontPrintExtFunc(int ot, void *function, void *argument) {
    struct FontCallbackRecord *record;
    unsigned int function_address = (unsigned int)function;
    unsigned int argument_word = (unsigned int)argument;

    record = (struct FontCallbackRecord *)xglFontState.queue_cursor;
    record->opcode = FONT_OP_CALLBACK;
    record->function_high = function_address >> 16;
    record->function_middle = function_address >> 8;
    record->function_low = function_address;
    record->argument_high = argument_word >> 24;
    record->argument_mid_high = argument_word >> 16;
    record->argument_mid_low = argument_word >> 8;
    record->argument_low = argument_word;
    record->terminator = 0;
    xglFontState.queue_cursor += sizeof(*record);
}

/* Stores the value in the font window view (fontStateFromWindow.stored_value). */
void x3_xglFontDebugPrefixSet(int stored_value) {
    fontStateFromWindow.stored_value = stored_value;
}

/* The EE va_start spelling of the variadic debug print (as in the other variadic definitions of this tree). */


/*
 * Debug print: does nothing unless fontFlags bit 0x2 is set. Copies the format and up to 30 variadic
 * words into a local argument list, queues it at (x, y) with an INCLUDE of the debug prefix (or a RESET)
 * and prints it through xglFontPrintSub.
 */
void x3_xglFontDebugPrintf(int x, int y, const char *format, ...) {
    unsigned long long arguments[32];
    va_list vaList;
    unsigned long long *varArgs;
    unsigned long long *output;
    int remainingArgs;

    if (!(xglFontState.fontFlags & 0x2)) {
        return;
    }
    xglFontState.fontFlags |= 0x80;
    output = arguments + 1;
    arguments[0] = (unsigned int)format;
    va_start(vaList, format);
    varArgs = (unsigned long long *)vaList;
    remainingArgs = 30;
    do {
        unsigned long long *argumentPointer = varArgs++;
        unsigned long long argumentWord = *argumentPointer;

        remainingArgs--;
        *output = argumentWord;
        output++;
    } while (remainingArgs >= 0);
    x3_xglFontAppendPosition(x << 1, y << 1, -1);
    if (xglFontState.debug_prefix != 0) {
        unsigned int prefix = xglFontState.debug_prefix;
        unsigned char *command = xglFontState.queue_cursor;

        command[0] = FONT_OP_INCLUDE;
        command[1] = prefix >> 24;
        command[2] = prefix >> 16;
        command[3] = prefix >> 8;
        command[4] = prefix;
        xglFontState.queue_cursor += 5;
    } else {
        *xglFontState.queue_cursor++ = FONT_OP_RESET;
    }
    x3_xglFontPrintSub(arguments);
}

/* Advance of an ASCII glyph drawn with the narrow font, before the glyph scale. */
#define FONT_ASCII_ADVANCE 16

/*
 * Width of `text` in pixels up to its end or, when `delimiter` is set, up to the next space after the
 * first character. Inline "$...;" commands and control codes update the text mode, the glyph scale and
 * the character spacing on the way, as the drawing code would.
 */
int x3_xglFontGetStringWidth2(const char *text, int delimiter) {
    int compact = 0;
    int width = 0;
    int scale = FONT_SCALE_ONE;
    int first = 1;
    unsigned char high;

    while (*text != 0 && (high = *text, !(!first && delimiter != 0 && high == ' '))) {
        if (high == '$') {
            if (text[1] == 'p' && text[2] == 'r' && text[3] == 'o' && text[4] == 'p') {
                xglFontState.text_mode &= ~FONT_MODE_PROP;
                xglFontState.text_mode |= text[5] & FONT_MODE_PROP;
            } else if (text[1] == 'h' && text[2] == 'a' && text[3] == 'n') {
                xglFontState.text_mode &= ~FONT_MODE_HAN;
                xglFontState.text_mode |= (text[4] & 1) << 1;
            } else if (text[1] == 'x' && text[2] == 'x') {
                if (text[3] == '1' && text[4] == ',') {
                    const char *number = text + 5;
                    int value;

                    x3_xglFontParseNumber(&number, &value);
                    xglFontState.glyph_default_width = value;
                }
                if (text[3] == '3' && text[4] == ',') {
                    const char *number = text + 5;
                    int value;

                    x3_xglFontParseNumber(&number, &value);
                    xglFontState.proportional_mode = value;
                }
                if (text[3] == '7' && text[4] == ',') {
                    const char *number = text + 5;
                    int value;

                    x3_xglFontParseNumber(&number, &value);
                    xglFontState.character_spacing = value;
                }
            } else if (text[1] == 'r' && text[2] == 'u' && text[3] == 'b' && text[4] == 'y' && text[5] == 's' &&
                       text[6] == ';') {
                const unsigned char *scan = (const unsigned char *)text + 7;

                while (*scan != 0) {
                    if (scan[0] == '$' && scan[1] == 'r' && scan[2] == 'u' && scan[3] == 'b' && scan[4] == 'y' &&
                        scan[5] == 'e' && scan[6] == ';') {
                        text = (const char *)scan;
                        break;
                    }
                    if (*scan < 0x20) {
                        scan += x3_xglFontGetSPcodeSize(*scan, scan + 1);
                    }
                    scan++;
                }
            } else if (text[1] == 'z' && text[2] == 'o' && text[3] == 'o' && text[4] == 'm') {
                const char *number = text + 5;
                int value;

                x3_xglFontParseNumber(&number, &value);
                scale = value;
            }
            do {
                high = *text++;
            } while (high != ';');
        } else if (high < 0x20) {
            switch (high) {
            case FONT_OP_SCALE: scale = text[1]; break;
            case FONT_OP_CONFIG:
                switch (text[2]) {
                case FONT_CONFIG_DEFAULT_WIDTH: xglFontState.glyph_default_width = text[3]; break;
                case FONT_CONFIG_PROPORTIONAL_MODE: xglFontState.proportional_mode = text[3]; break;
                }
                break;
            case FONT_OP_COMPACT: compact = text[1]; break;
            case FONT_OP_STYLE: xglFontState.text_mode = text[1]; break;
            }
            text += x3_xglFontGetSPcodeSize(high, (const unsigned char *)text) + 1;
        } else {
            unsigned char low;
            /* The glyph index, then its advance. */
            int glyph;

            if (high < 0xa0) {
                if ((signed char)high >= 0) {
                    if (!(xglFontState.text_mode & FONT_MODE_HAN)) {
                        text++;
                        width += (FONT_ASCII_ADVANCE * scale) >> 4;
                        first = 0;
                        continue;
                    }
                }
            }
            if ((signed char)high >= 0) {
                unsigned short code = x3_xglFontCharToEuc(high);

                text++;
                low = code;
                high = code >> 8;
            } else {
                low = text[1];
                if (x3_xglFontIsTextureGlyphCode(high, low)) {
                    text += 2;
                } else {
                    text++;
                    low = high + 0x80;
                    high = EUC_ROW_HALF_WIDTH;
                }
            }
            glyph = x3_xglFontGetGlyphIndex(high, low);
            if (compact) {
                glyph = x3_xglFontGetGlyphWidth(x3_xglFontGetProportionalSize(glyph), 0);
            } else if ((xglFontState.text_mode & FONT_MODE_PROP) && glyph < FONT_PROPORTIONAL_GLYPHS) {
                glyph = x3_xglFontGetGlyphWidth(glyph, 0);
            } else {
                glyph = FONT_GLYPH_ADVANCE;
            }
            width += ((glyph + xglFontState.character_spacing) * scale) >> 4;
        }
        first = 0;
    }
    return width;
}

/* Width in pixels of the whole string (xglFontGetStringWidth2 with no delimiter). */
int x3_xglFontGetStringWidth(const char *text) {
    return x3_xglFontGetStringWidth2(text, 0);
}

/*
 * Copies the next unit of `text` into `word` (the font state's word buffer when null): any control
 * codes with their parameters and "$...;" commands (a "$rubys;" block up to its "$rubye"), then one
 * character of one or two bytes. Stores the bytes taken in *length (if given) and returns the text
 * after them.
 */
const char *x3_xglFontCopyTextUnit(char *textUnitBuffer, const char *text, int *length) {
    const unsigned char *cursor = (const unsigned char *)text;
    unsigned char eucRow;

    if (textUnitBuffer == 0) {
        textUnitBuffer = fontStateFromWindow.word_buffer;
    }
    while (*cursor != 0) {
        if (*cursor == '$') {
            if (cursor[1] == 'r' && cursor[2] == 'u' && cursor[3] == 'b' && cursor[4] == 'y' && cursor[5] == 's' &&
                cursor[6] == ';') {
                const unsigned char *scan = cursor + 7;

                while (*scan != 0) {
                    if (scan[0] == '$' && scan[1] == 'r' && scan[2] == 'u' && scan[3] == 'b' && scan[4] == 'y' &&
                        scan[5] == 'e' && scan[6] == ';') {
                        cursor = scan;
                        break;
                    }
                    if (*scan < 0x20) {
                        scan += x3_xglFontGetSPcodeSize(*scan, scan + 1);
                    }
                    scan++;
                }
            }
            while (*cursor != ';') {
                *textUnitBuffer++ = *cursor++;
            }
        } else if (*cursor < 0x20) {
            int remaining = x3_xglFontGetSPcodeSize(*cursor, cursor);

            while (remaining >= 0) {
                *textUnitBuffer++ = *cursor++;
                remaining--;
            }
        } else {
            int wide;

            eucRow = *cursor;
            wide = x3_xglFontIsTextureGlyphCode(eucRow, cursor[1]);
            *textUnitBuffer = eucRow;
            if (wide) {
                textUnitBuffer[1] = cursor[1];
                cursor += 2;
            } else {
                cursor++;
            }
            break;
        }
    }
    if (length != 0) {
        *length = (const char *)cursor - text;
    }
    return (const char *)cursor;
}

/*
 * Adds whole text units (xglFontCopyTextUnit) from text while their total width stays within *width;
 * stores the width used in *width and returns the number of bytes taken. No code of the game calls it.
 */
int x3_xglFontFitWords(const char *text, int *width) {
    const char *cursor = text;
    int totalWidth = 0;

    while (*cursor != 0) {
        int length;
        const char *nextCursor = x3_xglFontCopyTextUnit(xglFontState.word_buffer, cursor, &length);

        xglFontState.word_buffer[length] = 0;
        totalWidth += x3_xglFontGetStringWidth2(xglFontState.word_buffer, 0);
        if (*width < totalWidth) {
            break;
        }
        cursor = nextCursor;
    }
    *width = totalWidth;
    return cursor - text;
}

/*
 * Reads a hex number up to ';' or ',' and moves the text cursor past the delimiter; returns 0 on any
 * other character.
 */
int x3_xglFontParseHex(const char **cursor, int *parsedNumber) {
    const char *text = *cursor;
    unsigned int hexValue = 0;
    unsigned char ch = *text++;

    while (ch != ';' && ch != ',') {
        hexValue = (hexValue << 4) + ch;
        switch (ch) {
        case '0':
        case '1':
        case '2':
        case '3':
        case '4':
        case '5':
        case '6':
        case '7':
        case '8':
        case '9': hexValue -= '0'; break;
        case 'A':
        case 'B':
        case 'C':
        case 'D':
        case 'E':
        case 'F':
            hexValue += 'a' - 'A';
            /* fall through */
        case 'a':
        case 'b':
        case 'c':
        case 'd':
        case 'e':
        case 'f': hexValue -= 'a' - 10; break;
        default: return 0;
        }
        ch = *text++;
    }
    *parsedNumber = hexValue;
    *cursor = text;
    return 1;
}

/*
 * Reads a number up to ';' or ',' and moves the text cursor past the delimiter: an optional sign, then
 * decimal digits or "0x" and a hex number (xglFontParseHex). Returns 0 on any other character.
 */
int x3_xglFontParseNumber(const char **cursor, int *parsedNumber) {
    const unsigned char *text = (const unsigned char *)*cursor;
    int sign = 1;
    int magnitude = 0;
    unsigned char ch;

    switch (text[0]) {
    case '-':
        sign = -1;
        /* fall through */
    case '+': text++; break;
    case '0':
    case '1':
    case '2':
    case '3':
    case '4':
    case '5':
    case '6':
    case '7':
    case '8':
    case '9': break;
    default: return 0;
    }
    if (text[0] == '0' && text[1] == 'x') {
        *cursor = text + 2;
        if (!x3_xglFontParseHex(cursor, &magnitude)) {
            return 0;
        }
        *parsedNumber = sign * magnitude;
        return 1;
    }
    ch = *text++;
    while (ch != ';' && ch != ',') {
        if ((unsigned char)(ch - '0') >= 10) {
            return 0;
        }
        magnitude = magnitude * 10 + ch - '0';
        ch = *text++;
    }
    *cursor = text;
    *parsedNumber = sign * magnitude;
    return 1;
}

/* Inline position command: the letter before the number picks x (also the line origin), y or depth. */
int x3_xglFontCmdAx(FontDrawCursor *cursor, const char **text) {
    const char *parseCursor = *text;
    unsigned char axis = parseCursor[-1];
    int axisPosition;

    if (!x3_xglFontParseNumber(&parseCursor, &axisPosition)) {
        return 0;
    }
    switch (axis) {
    case 'x':
        cursor->x = axisPosition;
        cursor->origin_x = axisPosition;
        break;
    case 'y': cursor->y = axisPosition; break;
    case 'z': cursor->depth = axisPosition; break;
    default: return 0;
    }
    *text = parseCursor;
    return 1;
}

/* Inline move command: adds the number to x or y, picked by the letter before it. */
int x3_xglFontCmdRx(FontDrawCursor *cursor, const char **text) {
    const char *parseCursor = *text;
    unsigned char axis = parseCursor[-1];
    int axisDelta;

    if (!x3_xglFontParseNumber(&parseCursor, &axisDelta)) {
        return 0;
    }
    switch (axis) {
    case 'x': cursor->x += axisDelta; break;
    case 'y': cursor->y += axisDelta; break;
    default: return 0;
    }
    *text = parseCursor;
    return 1;
}

#define FONT_COLOR_NEUTRAL 0x80
#define FONT_ALPHA_NEUTRAL 0x80
#define FONT_EFFECT_PLAIN 1

extern unsigned int x3_xglFontResetPacket[];

/*
 * Inline reset command ($init;, $save; and $load;): restores the default colour, effect, alpha, scale and
 * text state, queues the reset packet xglFontResetPacket and skips the command letter.
 */
int x3_xglFontCmdInit(FontDrawCursor *cursor, const char **text) {
    cursor->blue = FONT_COLOR_NEUTRAL;
    cursor->drawFlags &= 0xF8;
    cursor->green = FONT_COLOR_NEUTRAL;
    cursor->red = FONT_COLOR_NEUTRAL;
    cursor->alpha = FONT_ALPHA_NEUTRAL;
    cursor->effect = FONT_EFFECT_PLAIN;
    cursor->effect_x = 1;
    cursor->effect_y = 1;
    cursor->scale_x = FONT_SCALE_ONE;
    cursor->scale_y = FONT_SCALE_ONE;
    cursor->effect_red = 0;
    cursor->effect_green = 0;
    cursor->effect_blue = 0;
    cursor->effect_alpha = 0;
    cursor->alpha_abcd = 0;
    cursor->alpha_fix = 0;
    sceVif1PkAddDirectDataN(cursor->packet, x3_xglFontResetPacket, 4);
    xglFontState.default_width = 24;
    xglFontState.depth_test = 1;
    xglFontState.compact_width = FONT_SCALE_ONE;
    xglFontState.compact_height = FONT_SCALE_ONE;
    xglFontState.glyph_default_width = 4;
    xglFontState.character_spacing = 0;
    xglFontState.proportional_mode = 0;
    xglFontState.horizontal_shift = 0;
    (*text)++;
    xglFontState.ruby_offset_y = 2;
    xglFontState.wrap_width = 0;
    return 1;
}

/* Inline colour command "col": reads a 0xBBGGRR value after the text cursor into the draw colour. */
int x3_xglFontCmdCol(FontDrawCursor *cursor, const char **text) {
    const char *parseCursor = *text;
    const char *textAfterColor;
    int packedColor;

    if (!x3_xglFontParseHex(&parseCursor, &packedColor)) {
        return 0;
    }
    textAfterColor = parseCursor;
    cursor->blue = (unsigned int)packedColor >> 16;
    cursor->green = (unsigned int)packedColor >> 8;
    cursor->red = packedColor;
    *text = textAfterColor;
    return 1;
}

/* Inline background command: "N;" with N = 0..3 selects the glyph effect; xglFontQueueEffectTest sends its
 * TEST_1 setting. */
int x3_xglFontCmdBg(FontDrawCursor *cursor, const char **text) {
    const unsigned char *next = (const unsigned char *)*text;
    int digit;

    if (next[1] == ';') {
        digit = next[0];
        if (digit < '4') {
            if (digit >= '0') {
                *text = (const char *)(next + 2);
                cursor->effect = next[0] - '0';
                x3_xglFontQueueEffectTest(cursor);
                return 1;
            }
        }
    }
    return 0;
}

/* Inline shadow command: reads an x offset, a y offset and a hex colour, then sets the effect offsets and colour bytes.
 */
int x3_xglFontCmdShadow(FontDrawCursor *cursor, const char **text) {
    struct {
        const char *parseCursor;
        int x;
        int y;
        int color;
    } shadowParse;

    shadowParse.parseCursor = *text;
    if (!x3_xglFontParseNumber(&shadowParse.parseCursor, &shadowParse.x)) {
        return 0;
    }
    if (!x3_xglFontParseNumber(&shadowParse.parseCursor, &shadowParse.y)) {
        return 0;
    }
    if (!x3_xglFontParseHex(&shadowParse.parseCursor, &shadowParse.color)) {
        return 0;
    }
    cursor->effect_x = shadowParse.x;
    cursor->effect_y = shadowParse.y;
    cursor->effect_red = shadowParse.color;
    cursor->effect_green = (unsigned int)shadowParse.color >> 8;
    cursor->effect_blue = (unsigned int)shadowParse.color >> 16;
    cursor->effect_alpha = (unsigned int)shadowParse.color >> 24;
    *text = shadowParse.parseCursor;
    return 1;
}

/*
 * Inline blend command: six numbers A, B, C, D (2 bits each of ALPHA_1), the mode byte and the
 * alpha value; writes ALPHA_1 at once.
 */
int x3_xglFontCmdAlpha(FontDrawCursor *cursor, const char **text) {
    int alphaParameters[6];
    const char *parseCursor = *text;
    int alphaIndex;
    struct FontAlphaWrite *packet;

    for (alphaIndex = 0; alphaIndex < 6; alphaIndex++) {
        if (!x3_xglFontParseNumber(&parseCursor, &alphaParameters[alphaIndex])) {
            return 0;
        }
    }
    *text = parseCursor;
    cursor->alpha_abcd =
        alphaParameters[0] + (alphaParameters[1] << 2) + (alphaParameters[2] << 4) + (alphaParameters[3] << 6);
    cursor->alpha_fix = alphaParameters[4];
    cursor->alpha = alphaParameters[5];
    packet = x3_xglFontAllocGifPacket(cursor, 1);
    packet->alpha_abcd = cursor->alpha_abcd;
    packet->alpha_fix = cursor->alpha_fix;
    packet->register_address = GS_ALPHA_1;
    return 1;
}

/*
 * Inline zoom command: "x;" or "x,y;" sets the glyph scale (1/16 units) and picks the texture filter.
 * The parse cursor and the parsed values are one local record: the parsers take their addresses, and
 * only as members of one object do the reloads after the calls match the original.
 */
int x3_xglFontCmdZoom(FontDrawCursor *cursor, const char **text) {
    struct {
        const char *parseCursor;
        int scale_x;
        int scale_y;
    } zoomParse;

    zoomParse.parseCursor = *text;
    if (!x3_xglFontParseNumber(&zoomParse.parseCursor, &zoomParse.scale_x)) {
        return 0;
    }
    if (((const unsigned char *)zoomParse.parseCursor)[-1] == ';') {
        zoomParse.scale_y = zoomParse.scale_x;
    } else if (!x3_xglFontParseNumber(&zoomParse.parseCursor, &zoomParse.scale_y)) {
        return 0;
    }
    *text = zoomParse.parseCursor;
    cursor->scale_x = zoomParse.scale_x;
    cursor->scale_y = zoomParse.scale_y;
    x3_xglFontSetTextureFilter(cursor, 1);
    return 1;
}

/* Splat labels of the FontState bytes the $xx inline command writes; each is its own object in the original. */
extern unsigned char xglFontStateDebugMode[];
extern unsigned short gFontXxWord[];
extern unsigned char gFontStateModeByte[];
extern unsigned char gFontStateSelectByte[];
extern unsigned char gFontStateOverrideByte[];
extern unsigned char gFontStatePackedDoubleword[];
int x3_xglSRand(void);

/* One A+D register write of the clamp packet: a 64-bit value, then the register address. */
struct FontGsRegisterWrite {
    unsigned long long data;
    unsigned int register_address;
    unsigned int register_address_high;
};

/*
 * Inline $xx; command: the first number selects the target (0 window view byte, 1..4 and 6 state bytes,
 * 5 the GS clamp register written as an A+D packet, 7 the debug mode byte). Returns 0 on a parse failure.
 */
int x3_xglFontCmdXx(FontDrawCursor *cursor, const char **text) {
    const char *parseCursor = *text;
    int xxValue;

    if (!x3_xglFontParseNumber(&parseCursor, &xxValue)) {
        return 0;
    }
    switch (xxValue) {
    case 0:
        if (!x3_xglFontParseNumber(&parseCursor, &xxValue)) {
            return 0;
        }
        *(unsigned char *)&fontStateFromWindow = xxValue;
        break;
    case 1:
        if (!x3_xglFontParseNumber(&parseCursor, &xxValue)) {
            return 0;
        }
        gFontStateModeByte[0] = xxValue;
        break;
    case 2:
        if (!x3_xglFontParseNumber(&parseCursor, &xxValue)) {
            return 0;
        }
        gFontXxWord[0] = xxValue;
        break;
    case 3:
        if (!x3_xglFontParseNumber(&parseCursor, &xxValue)) {
            return 0;
        }
        gFontStateSelectByte[0] = xxValue;
        break;
    case 4:
        if (!x3_xglFontParseNumber(&parseCursor, &xxValue)) {
            return 0;
        }
        gFontStateOverrideByte[0] = xxValue;
        break;
    case 5: {
        int horizontal_repeat;
        int vertical_repeat;
        struct FontGsRegisterWrite *clamp;
        long long horizontal_mode;
        unsigned short horizontal_mask;
        unsigned short horizontal_random;
        long long vertical_mode;
        unsigned short vertical_mask;
        unsigned short vertical_random;

        if (!x3_xglFontParseNumber(&parseCursor, &horizontal_repeat)) {
            return 0;
        }
        if ((unsigned char)parseCursor[-1] == ';') {
            vertical_repeat = horizontal_repeat;
        } else if (!x3_xglFontParseNumber(&parseCursor, &vertical_repeat)) {
            return 0;
        }
        clamp = x3_xglFontAllocGifPacket(cursor, 1);
        clamp->register_address = GS_CLAMP_1;
        horizontal_mode = 1;
        horizontal_random = 0;
        horizontal_mask = 0;
        if (horizontal_repeat != 0) {
            horizontal_mode = 3;
            horizontal_mask = horizontal_repeat ^ 0x3FF;
            if (horizontal_repeat & 0x80) {
                horizontal_random = horizontal_repeat & x3_xglSRand();
            }
        }
        vertical_mode = 1;
        vertical_random = 0;
        vertical_mask = 0;
        if (vertical_repeat != 0) {
            vertical_mode = 3;
            vertical_mask = vertical_repeat ^ 0x3FF;
            if (vertical_repeat & 0x80) {
                vertical_random = vertical_repeat & x3_xglSRand();
            }
        }
        clamp->data = horizontal_mode | (vertical_mode << 2) | ((long long)horizontal_mask << 4) |
                      ((long long)horizontal_random << 14) | ((long long)vertical_mask << 24) |
                      ((long long)vertical_random << 34);
        break;
    }
    case 6:
        if (!x3_xglFontParseNumber(&parseCursor, &xxValue)) {
            return 0;
        }
        gFontStatePackedDoubleword[0] = xxValue;
        break;
    case 7:
        if (!x3_xglFontParseNumber(&parseCursor, &xxValue)) {
            return 0;
        }
        xglFontStateDebugMode[0] = xxValue;
        break;
    default: return 0;
    }
    *text = parseCursor;
    return 1;
}

/*
 * Inline ruby commands: $rubyb; marks the base text, $rubys; lays the annotation out above it (compact text,
 * advance and width from both widths), $rubye; restores the cursor, $rubyz and $rubyy set the compact size and
 * the raise. Returns 0 on a bad command.
 */
int x3_xglFontCmdRuby(FontDrawCursor *cursor, const char **text) {
    const unsigned char *next;
    /* kept: the address of next is taken for the first parser call; it fixes the memory accesses and reloads. */
    const char **parse = (const char **)&next;
    unsigned char flags;
    int width;
    int height;
    int offset;

    next = (const unsigned char *)*text;
    flags = cursor->drawFlags;
    next += 2;
    switch (next[-2]) {
    case 's':
        if (next[-1] != ';') {
            return 0;
        }
        if (flags & FONT_CURSOR_RUBY) {
            const unsigned char *base;
            unsigned char *word;
            const unsigned char *source;
            unsigned char *out;
            unsigned char c;
            int rise;
            int mode;
            int base_width;
            int ruby_width;

            rise = xglFontState.ruby_offset_y + ((xglFontState.compact_height * FONT_RUBY_RAISE_SIXTEENTHS) >> 4);
            cursor->y -= rise;
            mode = 0;
            if (cursor->drawFlags & FONT_CURSOR_PROPORTIONAL) {
                mode = FONT_MODE_PROP;
            }
            if (cursor->drawFlags & FONT_CURSOR_WIDE_ASCII) {
                mode |= FONT_MODE_HAN;
            }
            xglFontState.text_mode = mode;
            base = xglFontState.ruby_base;
            word = xglFontState.word_buffer;
            while (base < next - 7) {
                *word++ = *base++;
            }
            *word = 0;
            base_width = x3_xglFontGetStringWidth2((const char *)xglFontState.word_buffer, 0);
            out = xglFontState.word_buffer;
            out[0] = FONT_OP_COMPACT;
            out[1] = 1;
            out += 2;
            source = next;
            while (*source != 0) {
                if (*source == '$') {
                    if (source[1] == 'r' && source[2] == 'u' && source[3] == 'b' && source[4] == 'y' &&
                        source[5] == 'e' && source[6] == ';') {
                        break;
                    }
                    while (*source != ';') {
                        *out++ = *source++;
                    }
                } else if (*source < 0x20) {
                    int commandBytes = x3_xglFontGetSPcodeSize(*source, source);

                    for (; commandBytes >= 0; commandBytes--) {
                        *out++ = *source++;
                    }
                } else {
                    if (*source < 0xA0) {
                        *out++ = *source++;
                    } else {
                        out[0] = source[0];
                        out[1] = source[1];
                        out += 2;
                        source += 2;
                    }
                }
            }
            *out = 0;
            ruby_width = x3_xglFontGetStringWidth2((const char *)xglFontState.word_buffer, 0);
            xglFontState.ruby_advance = base_width / 2 - ruby_width / 2;
            cursor->x += -(base_width / 2) - ruby_width / 2;
        }
        x3_xglFontSetTextureFilter(cursor, 0);
        flags |= FONT_CURSOR_COMPACT;
        break;
    case 'e':
        if (next[-1] != ';') {
            return 0;
        }
        if (flags & FONT_CURSOR_RUBY) {
            int rise = xglFontState.ruby_offset_y + ((xglFontState.compact_height * FONT_RUBY_RAISE_SIXTEENTHS) >> 4);

            cursor->y += rise;
            cursor->x += xglFontState.ruby_advance;
        }
        x3_xglFontSetTextureFilter(cursor, 1);
        flags &= ~(FONT_CURSOR_RUBY | FONT_CURSOR_COMPACT);
        break;
    case 'b':
        if (next[-1] != ';') {
            return 0;
        }
        flags |= FONT_CURSOR_RUBY;
        xglFontState.ruby_base = next;
        break;
    case 'z':
        next--;
        if (x3_xglFontParseNumber(parse, &width)) {
            if (next[-1] == ';') {
                height = width;
            } else if (!x3_xglFontParseNumber((const char **)&next, &height)) {
                break;
            }
            xglFontState.compact_width = width;
            xglFontState.compact_height = height;
        }
        break;
    case 'y':
        next--;
        if (x3_xglFontParseNumber((const char **)&next, &offset)) {
            xglFontState.ruby_offset_y = offset;
        }
        break;
    default: return 0;
    }
    cursor->drawFlags = flags;
    *text = (const char *)next;
    return 1;
}

/*
 * Inline width command: "n0;" / "n1;" / "n2;" pick the half-width mode, "p0;" / "p1;" proportional
 * spacing; the letter stands in front of the text cursor.
 */
int x3_xglFontCmdHan(FontDrawCursor *cursor, const char **text) {
    const unsigned char *parseCursor = (const unsigned char *)*text;
    unsigned char drawFlags = cursor->drawFlags;

    if (parseCursor[1] != ';') {
        return 0;
    }
    switch (parseCursor[-1]) {
    case 'p':
        drawFlags &= ~FONT_CURSOR_PROPORTIONAL;
        switch (parseCursor[0]) {
        case '0': break;
        case '1': drawFlags |= FONT_CURSOR_PROPORTIONAL; break;
        default: return 0;
        }
        break;
    case 'n':
        drawFlags &= ~(FONT_CURSOR_WIDE_ASCII | FONT_CURSOR_WIDE_ALL);
        switch (parseCursor[0]) {
        case '0': break;
        case '1': drawFlags |= FONT_CURSOR_WIDE_ASCII; break;
        case '2': drawFlags |= FONT_CURSOR_WIDE_ALL; break;
        default: return 0;
        }
        break;
    default: return 0;
    }
    cursor->drawFlags = drawFlags;
    *text = parseCursor + 2;
    return 1;
}

void x3_xglFontFlushSubMark(int markIndex);

/* Inline "$mark;" command: a hex index is parsed from the text and drawn through xglFontFlushSubMark. */
int x3_xglFontCmdMark(FontDrawCursor *cursor, const char **text) {
    const char *position = *text;
    int markIndex;

    if (!x3_xglFontParseHex(&position, &markIndex)) {
        return 0;
    }
    x3_xglFontFlushSubMark(markIndex);
    *text = position;
    return 1;
}

/*
 * Runs the inline command after the '$' at *text: the first table name that is a prefix of the text
 * wins, its handler parses the arguments. Unknown names are reported with their first four characters.
 */
int x3_xglFontInlineCommand(FontDrawCursor *cursor, const char **text) {
    const char *parseCursor = *text + 1;
    struct FontInlineCommand *command = x3_fontInlineCommands;
    FontInlineHandler commandParser = 0;
    while (command->name != 0) {
        const char *name = command->name;
        const char *scan = parseCursor;

        while (*name == *scan) {
            name++;
            scan++;
        }
        if (*name == 0) {
            parseCursor = scan;
            commandParser = command->parseArguments;
            break;
        }
        command++;
    }
    if (commandParser != 0) {
        if (commandParser(cursor, &parseCursor)) {
            *text = parseCursor;
            return 1;
        }
    } else {
        printf("[*error*:%c%c%c%c]\n", (unsigned char)parseCursor[0], (unsigned char)parseCursor[1],
               (unsigned char)parseCursor[2], (unsigned char)parseCursor[3]);
    }
    return 0;
}

/* Empties the queue: text mode 0, queue cursor back at the start of the queue, no debug prefix. */
void x3_xglFontBufferReset(void) {
    xglFontState.text_mode = 0;
    xglFontState.queue_cursor = xglFontState.queue;
    xglFontState.debug_prefix = 0;
}

/* GIF tag: EOP, one loop; PRE with a blended, textured sprite (PRIM 0x156) or strip, and the registers
 * A+D, TEX0, RGBAQ, then UV / XYZF2 pairs. Without TEXFLUSH the first register is NOP (0xF). */
#define FONT_GLYPH_TAG_LOW (GIF_TAG_EOP | 1)
#define FONT_GLYPH_SPRITE_TAG_HIGH 0x70AB4000
#define FONT_GLYPH_STRIP_TAG_HIGH 0xB0AA4000
#define FONT_GLYPH_OPAQUE_TAG_HIGH 0x708B4000 /* the sprite without alpha blending */
#define FONT_GLYPH_REGISTERS_LOW 0x3535316E
#define FONT_GLYPH_REGISTERS_LOW_NO_FLUSH 0x3535316F
#define FONT_GLYPH_REGISTERS_HIGH 0x535
#define FONT_GLYPH_SPRITE_QWORDS 8
#define FONT_GLYPH_STRIP_QWORDS 12
#define GS_TEXFLUSH 0x3F
/* TEX0 of the uploaded glyph (8-bit PSMT8 texture at 0x3FE0); the glyph code's CLUT bits pick the CLUT from 0x3FC0. */
#define FONT_GLYPH_TEX0 0x2000000599307FE0ULL
#define FONT_GLYPH_CBP 0x3FC0
#define FONT_GLYPH_CLUT_MASK 0xC00
/* The CLUT bits of the code select a CLUT 4 pages apart; CBP sits at bit 37 of TEX0. */
#define FONT_GLYPH_CLUT_SHIFT 8
#define GS_TEX0_CBP_SHIFT 37
#define FONT_GLYPH_INDEX_MASK 0x3FF
/* A glyph image is 30 quadwords; the upload packet (BITBLTBUF, TRXPOS, TRXREG, TRXDIR, IMAGE tag) is 7. */
#define FONT_GLYPH_IMAGE_BYTES 0x1E0
#define FONT_GLYPH_IMAGE_QUADWORDS 0x1E
#define FONT_GLYPH_UPLOAD_SETUP_QUADWORDS 7
#define VIF_DIRECT_FONT_GLYPH (0x51000000 | FONT_GLYPH_IMAGE_QUADWORDS)
/* The widest glyph texture span (texels) and the clip limit of the 12.4 corner positions. */
#define FONT_GLYPH_TEXTURE_SPAN_MAX 0x140
#define FONT_GLYPH_CLIP_LIMIT 0xF000
/* The corners sit half a pixel up and left of the cursor (12.4 fixed point). */
#define FONT_GLYPH_LEFT_BIAS 8
#define FONT_GLYPH_TOP_BIAS 9
#define FONT_EFFECT_SHADOW 2
#define FONT_EFFECT_OUTLINE 3
#define FONT_EFFECT_BOLD 4

extern unsigned char x3_fontGlyphUploadSetup[];
/* The effect offsets (x, y pairs in effect units, ended by 0, 0): shadow, outline, bold. */
extern signed char x3_fontEffectShadowOffsets[];
extern signed char x3_fontEffectOutlineOffsets[];
extern signed char x3_fontEffectBoldOffsets[];
void sceVif1PkCnt(XglPacket *packet, unsigned int count);
void sceVif1PkOpenDirectHLCode(XglPacket *packet, unsigned int count);
void sceVif1PkCloseDirectHLCode(XglPacket *packet);

/* Draws one glyph at the draw cursor: uploads its image (index and CLUT from code) and sends a textured sprite
 * (a slanted strip with the horizontal shift) of size texels from (textureU, 0) to (textureU + size, height),
 * then the shadow, outline or bold copies of the cursor's effect. The cursor advances by the drawn width. */
void x3_xglFontFlushSub(int code, int textureU, int size, int height) {
    FontDrawCursor *cursor = (FontDrawCursor *)0x70000000;
    FontGlyphPacket *sprite = &((FontDrawCursor *)0x70000000)->effectArea.glyph.sprite;
    unsigned int *directState;
    unsigned char *glyph;
    signed char *offset;
    int drawWidth;
    int drawHeight;
    int effectX;
    int effectY;
    unsigned int left;
    unsigned int top;
    int shiftedLeft;
    int depth;

    if (cursor->packet->directCode != 0) {
        directState = cursor->packet->directState;
        if (directState != 0) {
            sceVif1PkCloseDirectHLCode(cursor->packet);
            if (directState[0] == 0x51000000) {
                cursor->packet->write_cursor -= 4;
            }
        }
    }
    /* kept: the original clamps size itself to the texture span and keeps the unclamped copy in drawWidth;
     * a separate span variable allocates the registers the other way round. */
    drawWidth = size;
    size = size > FONT_GLYPH_TEXTURE_SPAN_MAX ? FONT_GLYPH_TEXTURE_SPAN_MAX : size;
    drawWidth = (drawWidth * (short)cursor->scale_x) >> 4;
    left = (((short)cursor->offset_x + (short)cursor->x) << 4) - FONT_GLYPH_LEFT_BIAS;
    top = (((short)cursor->offset_y + (short)cursor->y) << 4) - FONT_GLYPH_TOP_BIAS;
    effectX = cursor->effect_x * (short)cursor->scale_x;
    effectY = cursor->effect_y * (short)cursor->scale_y;
    drawHeight = (height * (short)cursor->scale_y) >> 4;
    cursor->x += (drawWidth + xglFontState.character_spacing * (short)cursor->scale_x) >> 4;
    if (left > FONT_GLYPH_CLIP_LIMIT || top > FONT_GLYPH_CLIP_LIMIT) {
        return;
    }
    xglFontState.glyph_upload_count++;
    glyph = xglFontState.texture_buffer + (code & FONT_GLYPH_INDEX_MASK) * FONT_GLYPH_IMAGE_BYTES;
    sceVif1PkRef(cursor->packet, x3_fontGlyphUploadSetup, FONT_GLYPH_UPLOAD_SETUP_QUADWORDS, 0, 0, 0);
    sceVif1PkRef(cursor->packet, glyph, FONT_GLYPH_IMAGE_QUADWORDS, 0, VIF_DIRECT_FONT_GLYPH, 0);
    sceVif1PkCnt(cursor->packet, 0);
    sceVif1PkOpenDirectHLCode(cursor->packet, 0);
    /* kept: the first block writes through its own short-lived pointer (a base register); sprite lives across
     * the calls below and becomes absolute stores, as in the original. */
    {
        FontGlyphPacket *head = &((FontDrawCursor *)0x70000000)->effectArea.glyph.sprite;

        head->tag[0] = FONT_GLYPH_TAG_LOW;
        head->tag[1] = FONT_GLYPH_SPRITE_TAG_HIGH;
        head->tag[2] = FONT_GLYPH_REGISTERS_LOW;
        head->tag[3] = FONT_GLYPH_REGISTERS_HIGH;
        head->flush_register = GS_TEXFLUSH;
        head->texture =
            FONT_GLYPH_TEX0 |
            ((u64)(((code & FONT_GLYPH_CLUT_MASK) >> FONT_GLYPH_CLUT_SHIFT) + FONT_GLYPH_CBP) << GS_TEX0_CBP_SHIFT);
        head->red = cursor->red;
        head->green = cursor->green;
        head->blue = cursor->blue;
        head->alpha = cursor->alpha;
        head->corners[0].texture_u_or_x = textureU;
        head->corners[0].texture_v_or_y = 0;
        shiftedLeft = left + (xglFontState.horizontal_shift << 4);
        head->corners[0].x = shiftedLeft;
        head->corners[0].y = top;
        depth = cursor->depth;
        head->corners[0].depth = depth;
        head->corners[0].depth_upper = 0;
    }
    if (xglFontState.horizontal_shift != 0) {
        sprite->tag[1] = FONT_GLYPH_STRIP_TAG_HIGH;
        sprite->corners[1].texture_u_or_x = textureU + size;
        sprite->corners[1].texture_v_or_y = 0;
        sprite->corners[1].x = shiftedLeft + drawWidth;
        sprite->corners[1].y = top;
        sprite->corners[1].depth = depth;
        sprite->corners[1].depth_upper = 0;
        sprite->corners[2].texture_u_or_x = textureU;
        sprite->corners[2].texture_v_or_y = height;
        sprite->corners[2].x = left;
        sprite->corners[2].y = top + drawHeight;
        sprite->corners[2].depth = depth;
        sprite->corners[2].depth_upper = 0;
        sprite->corners[3].texture_u_or_x = textureU + size;
        sprite->corners[3].texture_v_or_y = height;
        sprite->corners[3].x = left + drawWidth;
        sprite->corners[3].y = top + drawHeight;
        sprite->corners[3].depth = depth;
        sprite->corners[3].depth_upper = 0;
        sceVif1PkAddDirectDataN(cursor->packet, sprite, FONT_GLYPH_STRIP_QWORDS);
        return;
    }
    sprite->corners[1].texture_u_or_x = textureU + size;
    sprite->corners[1].texture_v_or_y = height;
    sprite->corners[1].x = left + drawWidth;
    sprite->corners[1].y = top + drawHeight;
    sprite->corners[1].depth = depth;
    sprite->corners[1].depth_upper = 0;
    sceVif1PkAddDirectDataN(cursor->packet, sprite, FONT_GLYPH_SPRITE_QWORDS);
    if (cursor->effect < FONT_EFFECT_SHADOW) {
        return;
    }
    if (cursor->effect == FONT_EFFECT_BOLD) {
        offset = x3_fontEffectBoldOffsets;
    } else {
        sprite->red = cursor->effect_red;
        sprite->green = cursor->effect_green;
        sprite->blue = cursor->effect_blue;
        if (cursor->effect == FONT_EFFECT_SHADOW) {
            offset = x3_fontEffectShadowOffsets;
        } else {
            offset = x3_fontEffectOutlineOffsets;
        }
        if (cursor->effect_alpha == 1) {
            sprite->tag[1] = FONT_GLYPH_OPAQUE_TAG_HIGH;
        }
    }
    sprite->tag[2] = FONT_GLYPH_REGISTERS_LOW_NO_FLUSH;
    sprite->corners[0].depth--;
    sprite->corners[1].depth--;
    sprite->corners[2].texture_u_or_x = sprite->corners[0].x;
    sprite->corners[2].texture_v_or_y = sprite->corners[0].y;
    sprite->corners[2].backup_x = sprite->corners[1].x;
    sprite->corners[2].backup_y = sprite->corners[1].y;
    for (; offset[0] != 0 || offset[1] != 0; offset += 2) {
        int offsetX = offset[0] * effectX;
        int offsetY = offset[1] * effectY;

        sprite->corners[0].x = sprite->corners[2].texture_u_or_x + offsetX;
        sprite->corners[0].y = sprite->corners[2].texture_v_or_y + offsetY;
        sprite->corners[1].x = sprite->corners[2].backup_x + offsetX;
        sprite->corners[1].y = sprite->corners[2].backup_y + offsetY;
        sceVif1PkAddDirectDataN(cursor->packet, sprite, FONT_GLYPH_SPRITE_QWORDS);
    }
}

/* The mark sprite: one textured sprite (GIF tag NLOOP 1, EOP, PRE with PRIM 0x116, six
 * registers TEX0, RGBAQ, UV, XYZ2, UV, XYZ2) from the mark texture (TEX0 word). */
#define FONT_MARK_TAG_LOW 0x8001
#define FONT_MARK_TAG_HIGH 0x608B4000
#define FONT_MARK_REGISTERS 0x535316
#define FONT_MARK_TEX0 0x2007F80665B20000ULL
/* Marks are 64 to a texture row pair: column (code & 0x3F) * 128 texels, row (code & 0xC0) * 2. */
#define FONT_MARK_COLUMN_MASK 0x3F
#define FONT_MARK_ROW_MASK 0xC0
#define FONT_MARK_HEIGHT 0x80
#define FONT_MARK_QWORDS 7

/* Draws mark `code` (width texels wide, 128 high) at the scratchpad draw cursor, scaled by its
 * scale, and moves the cursor on by the drawn width. */
void x3_xglFontDrawMark(int code, int width) {
    FontDrawCursor *cursor = (FontDrawCursor *)0x70000000;
    struct FontMarkPacket *sprite = &cursor->effectArea.mark.sprite;
    unsigned int left = (((short)cursor->offset_x + (short)cursor->x) * 16) - 8;
    unsigned int top = (((short)cursor->offset_y + (short)cursor->y) * 16) - 9;
    int texture_u = (code & FONT_MARK_COLUMN_MASK) << 7;
    int texture_v = (code & FONT_MARK_ROW_MASK) << 1;
    int draw_width = (width * (short)cursor->scale_x) >> 3;
    int advance = draw_width / 16;
    /* kept: the mark height and the full alpha are both 0x80; the original adds the register it stores the alpha
     * from (written as two constants, the add takes an immediate). */
    int full = FONT_MARK_HEIGHT;

    sprite->tag_low = FONT_MARK_TAG_LOW;
    sprite->tag_high = FONT_MARK_TAG_HIGH;
    sprite->registers_low = FONT_MARK_REGISTERS;
    sprite->registers_high = 0;
    sprite->texture = FONT_MARK_TEX0;
    sprite->red = cursor->red;
    sprite->green = cursor->green;
    sprite->blue = cursor->blue;
    sprite->alpha = full;
    sprite->corners[0].texture_u_or_x = texture_u;
    sprite->corners[0].texture_v_or_y = texture_v;
    sprite->corners[0].x = left;
    sprite->corners[0].y = top;
    sprite->corners[0].depth = cursor->depth;
    sprite->corners[0].depth_upper = 0;
    sprite->corners[1].texture_u_or_x = texture_u + width;
    sprite->corners[1].texture_v_or_y = texture_v + full;
    sprite->corners[1].x = left + draw_width;
    sprite->corners[1].y = top + (short)cursor->scale_y * 16;
    sprite->corners[1].depth = cursor->depth;
    sprite->corners[1].depth_upper = 0;
    cursor->x += advance;
    sceVif1PkAddDirectDataN(cursor->packet, sprite, FONT_MARK_QWORDS);
}

/* Draws the mark markIndex as a 128-texel mark. */
void x3_xglFontFlushSubMark(int markIndex) {
    x3_xglFontDrawMark(markIndex, 128);
}

/* Draws the hex value as a 96-texel mark. */
void x3_xglFontFlushSubHex(int hexValue) {
    x3_xglFontDrawMark(hexValue, 96);
}

/* Line break: moves the draw cursor back to its origin and down by the default width. */
void x3_xglFontFlushSubCRLF(void) {
    FontDrawCursor *cursor = (FontDrawCursor *)0x70000000;

    cursor->x = cursor->origin_x;
    cursor->y += (signed char)xglFontState.default_width;
}

/* Glyph index of an EUC-JP code. Returns int, unlike XS2's unsigned short: the shared return is not
 * truncated, only the kanji and pair results are (an unsigned short return adds the masks). */
int x3_xglFontGetGlyphIndex(unsigned char eucRow, unsigned char eucColumn) {
    int glyph;

    if (eucRow < EUC_ROW_KANJI_LEVEL1) {
        glyph = FONT_GLYPH_NONE;
        switch (eucRow) {
        case EUC_ROW_SYMBOLS:
            glyph = (unsigned short)(eucColumn - EUC_FIRST);
            if (eucColumn == EUC_SYMBOL_FLAGGED_A || eucColumn == EUC_SYMBOL_FLAGGED_B ||
                eucColumn >= EUC_SYMBOL_FLAGGED_FROM) {
                glyph |= FONT_GLYPH_SYMBOL_FLAG;
            }
            break;
        case EUC_ROW_SYMBOLS_2:
            switch (eucColumn & 0xF0) {
            case 0xA0: glyph = (eucColumn & 0xF) + FONT_GLYPH_SYMBOL_FLAG + 93; break;
            case 0xE0: glyph = (eucColumn & 0xF) + 108; break;
            case 0xF0: glyph = (eucColumn & 0xF) + 117; break;
            }
            break;
        case EUC_ROW_ALNUM:
            switch (eucColumn & 0xE0) {
            case 0xA0: glyph = (eucColumn & 0xF) + 128; break;
            case 0xC0: glyph = (eucColumn & 0x1F) + 137; break;
            case 0xE0: glyph = (eucColumn & 0x1F) + 163; break;
            }
            break;
        case EUC_ROW_HIRAGANA: glyph = eucColumn + 31; break;
        case EUC_ROW_KATAKANA: glyph = eucColumn + 127; break;
        case EUC_ROW_GREEK:
            if (eucColumn < 0xC0) {
                glyph = (eucColumn & 0x1F) + 383;
            } else {
                glyph = (eucColumn & 0x1F) + 407;
            }
            break;
        case EUC_ROW_CYRILLIC: glyph = (unsigned short)(eucColumn < 0xD0 ? eucColumn + 271 : eucColumn + 256); break;
        case EUC_ROW_BOX_DRAWING: glyph = eucColumn + 351; break;
        case EUC_ROW_HALF_WIDTH: glyph = eucColumn + 256; break;
        case EUC_ROW_NEC_SPECIAL: glyph = eucColumn + 383; break;
        }
    } else if (eucRow < EUC_ROW_KANJI_LEVEL2) {
        glyph = (unsigned short)((eucRow - EUC_ROW_KANJI_LEVEL1) * FONT_JIS_ROW_SIZE + (eucColumn - EUC_FIRST) +
                                 FONT_GLYPH_KANJI_BASE);
    } else {
        glyph = (unsigned short)x3_xglFontFindPairGlyph(eucRow, eucColumn);
    }
    return glyph;
}

/* Position commands: the coordinate bias of the compact x/y codes, the add and keep-origin bits of
 * FONT_OP_POSITION and the tab stop width. */
#define FONT_POS_ADD_X 0x08
#define FONT_POS_ADD_Y 0x10
#define FONT_POS_KEEP_ORIGIN 0x80
#define FONT_POS_X_BIAS 0x100
#define FONT_POS_Y_BIAS 0x400
#define FONT_TAB_WIDTH 64
/* The cursor style bits FONT_OP_RESET clears. */
#define FONT_CURSOR_STYLE_BITS (FONT_CURSOR_COMPACT | FONT_CURSOR_PROPORTIONAL | FONT_CURSOR_WIDE_ASCII)
/* An effect mode of FONT_OP_NEWLINE's value starts a new line instead. */
#define FONT_EFFECT_NEWLINE 10
/* Hex glyphs that are not digits. */
#define FONT_HEX_MINUS 0x10
#define FONT_HEX_POINT 0x11
#define FONT_HEX_BLANK 0x20
/* A real number: digits 0..7 of the integer part, then eight fraction digits. */
#define FONT_REAL_INTEGER_DIGITS 8
#define FONT_REAL_PRINTED_DIGITS 9
#define FONT_FLOAT_MANTISSA_MASK 0x7FFFFF
#define FONT_FLOAT_HIDDEN_BIT 0x800000
#define FONT_FLOAT_EXPONENT_SHIFT_BASE 150
/* The mark glyph drawn for the codes 0x80..0x9F. */
#define FONT_MARK_UNKNOWN 0x7F
/* Glyph images: the proportional and compact glyphs from index FONT_GLYPH_SPAN_BASE on, fixed glyphs
 * FONT_GLYPH_FIXED_SPAN texels wide; heights in 12.4 texels. */
#define FONT_GLYPH_SPAN_BASE 0x240
#define FONT_GLYPH_FIXED_SPAN 0x130
#define FONT_GLYPH_HEIGHT 0x180
#define FONT_GLYPH_COMPACT_HEIGHT 0xC0
#define FONT_PROPORTIONAL_GLYPHS 0x180

/* FONT_OP_HEX_DIGITS: digit_index + 1 hex digits of a 32-bit value. */
struct FontLiteralHexCommand {
    unsigned char opcode;
    unsigned char digit_index;
    unsigned char value_high;
    unsigned char value_mid_high;
    unsigned char value_mid_low;
    unsigned char value_low;
};

/* FONT_OP_INCLUDE: the address of a text that is drawn in place. */
struct FontIncludeCommand {
    unsigned char opcode;
    unsigned char text_high;
    unsigned char text_mid_high;
    unsigned char text_mid_low;
    unsigned char text_low;
};

typedef void (*FontExtFunc)(FontDrawCursor *cursor, void *argument);

/* FONT_OP_CALLBACK: a function (24-bit address) and its argument. */
struct FontExtCommand {
    unsigned char opcode;
    unsigned char function_high;
    unsigned char function_middle;
    unsigned char function_low;
    unsigned char argument_high;
    unsigned char argument_mid_high;
    unsigned char argument_mid_low;
    unsigned char argument_low;
};

extern unsigned char x3_fontGsResetPacket[];

/* XS2 xglFontFlushCore: draws the queued text at the cursor, running the control codes below 32 and the inline
 * "$" commands; returns the text position it stopped at (the terminator). */
unsigned char *x3_xglFontFlushCore(FontDrawCursor *cursor, unsigned char *text) {
    signed char real_digits[16];
    signed char integer_digits[32];

    while (*text != 0) {
        unsigned char opcode;

        if (*text == '$' && x3_xglFontInlineCommand(cursor, (const char **)&text) != 0) {
            continue;
        }
        opcode = *text;
        switch (opcode) {
        case FONT_OP_POS_X_0:
        case FONT_OP_POS_X_1:
        case FONT_OP_POS_X_2: {
            unsigned int position_high = text[0];
            unsigned int position_low = text[1];
            int position;

            text += 2;
            position = position_low + (position_high << 8) - FONT_POS_X_BIAS;
            cursor->x = position;
            cursor->origin_x = position;
            break;
        }
        case FONT_OP_POS_Y_0:
        case FONT_OP_POS_Y_1: {
            unsigned int position_high = text[0];
            unsigned int position_low = text[1];
            int position;

            text += 2;
            position = position_low + (position_high << 8) - FONT_POS_Y_BIAS;
            cursor->y = position;
            break;
        }
        case FONT_OP_DEPTH: {
            int depth = (text[1] << 16) + (text[2] << 8) + text[3];

            text += 4;
            cursor->depth = depth;
            break;
        }
        case FONT_OP_NOP: text++; break;
        case FONT_OP_POSITION: {
            unsigned char flags = text[1];

            text += 2;
            if (flags & FONT_POS_SET_X) {
                cursor->x = text[1] + (text[0] << 8);
                if (!(flags & FONT_POS_KEEP_ORIGIN)) {
                    cursor->origin_x = cursor->x;
                }
                text += 2;
            }
            if (flags & FONT_POS_SET_Y) {
                cursor->y = text[1] + (text[0] << 8);
                text += 2;
            }
            if (flags & FONT_POS_SET_DEPTH) {
                cursor->depth = (text[0] << 16) + (text[1] << 8) + text[2];
                text += 3;
            }
            if (flags & FONT_POS_ADD_X) {
                cursor->x += text[1] + (text[0] << 8);
                if (!(flags & FONT_POS_KEEP_ORIGIN)) {
                    cursor->origin_x = cursor->x;
                }
                text += 2;
            }
            if (flags & FONT_POS_ADD_Y) {
                cursor->y += text[1] + (text[0] << 8);
                text += 2;
            }
            break;
        }
        case FONT_OP_TAB:
            text++;
            cursor->x = (cursor->x + FONT_TAB_WIDTH) & ~(FONT_TAB_WIDTH - 1);
            break;
        case FONT_OP_NEWLINE:
            x3_xglFontFlushSubCRLF();
            text++;
            break;
        case FONT_OP_RESET:
            cursor->effect = FONT_EFFECT_PLAIN;
            cursor->red = cursor->green = cursor->blue = FONT_COLOR_NEUTRAL;
            cursor->alpha_abcd = 0;
            cursor->scale_x = FONT_SCALE_ONE;
            cursor->alpha = FONT_ALPHA_NEUTRAL;
            cursor->scale_y = FONT_SCALE_ONE;
            cursor->drawFlags &= ~FONT_CURSOR_STYLE_BITS;
            sceVif1PkAddDirectDataN(cursor->packet, x3_fontGsResetPacket, 4);
            text++;
            break;
        case FONT_OP_COLOR:
            cursor->red = text[1];
            cursor->green = text[2];
            cursor->blue = text[3];
            text += 4;
            break;
        case FONT_OP_EFFECT_MODE:
            if (text[1] == FONT_EFFECT_NEWLINE) {
                x3_xglFontFlushSubCRLF();
            } else {
                cursor->effect = text[1];
                x3_xglFontQueueEffectTest(cursor);
            }
            text += 2;
            break;
        case FONT_OP_EFFECT_PARAMS:
            cursor->effect_x = text[1];
            cursor->effect_y = text[2];
            cursor->effect_red = text[3];
            cursor->effect_green = text[4];
            cursor->effect_blue = text[5];
            text += 6;
            break;
        case FONT_OP_BLEND: {
            struct FontAlphaWrite *packet;

            cursor->alpha_abcd = text[1];
            cursor->alpha_fix = text[2];
            cursor->alpha = text[3];
            packet = x3_xglFontAllocGifPacket(cursor, 1);
            packet->alpha_abcd = cursor->alpha_abcd;
            packet->alpha_fix = cursor->alpha_fix;
            packet->register_address = GS_ALPHA_1;
            text += 4;
            break;
        }
        case FONT_OP_HEX_DIGITS: {
            const struct FontLiteralHexCommand *command = (const struct FontLiteralHexCommand *)text;
            unsigned int value = ((unsigned int)command->value_high << 24) +
                                 ((unsigned int)command->value_mid_high << 16) +
                                 ((unsigned int)command->value_mid_low << 8) + command->value_low;
            int digit = command->digit_index;

            while (digit >= 0) {
                x3_xglFontFlushSubHex((value >> (digit * 4)) & 15);
                digit--;
            }
            text += sizeof(*command);
            break;
        }
        case FONT_OP_NUMBER: {
            const struct FontNumericCommand *command = (const struct FontNumericCommand *)text;

            if (command->radix == FONT_NUMERIC_FLOAT) {
                unsigned int mid_high = (unsigned int)command->numberSecondByte << 16;
                unsigned int high = (unsigned int)command->numberTopByte << 24;
                unsigned int mid = ((unsigned int)command->numberThirdByte << 8) + mid_high;
                unsigned int bits = high + command->numberLowByte + mid;
                unsigned int mantissa = (bits & FONT_FLOAT_MANTISSA_MASK) + FONT_FLOAT_HIDDEN_BIT;
                unsigned int shift = FONT_FLOAT_EXPONENT_SHIFT_BASE - ((bits >> 23) & 255);
                long long integer;
                unsigned long long mask;
                unsigned long long fraction;
                int digit;
                int printed;
                int remaining;

                if ((int)bits < 0) {
                    x3_xglFontFlushSubHex(FONT_HEX_MINUS);
                } else {
                    x3_xglFontFlushSubHex(FONT_HEX_BLANK);
                }
                if (shift >= 32) {
                    integer = 0;
                    mask = (0x100000000ULL << (shift - 32)) - 1;
                } else {
                    integer = mantissa >> shift;
                    mask = (int)((1U << shift) - 1);
                }
                fraction = mantissa & mask;
                for (digit = FONT_REAL_INTEGER_DIGITS - 1; digit >= 0; digit--) {
                    real_digits[digit] = integer % 10;
                    integer /= 10;
                    fraction *= 10;
                    if (shift >= 32) {
                        real_digits[digit + FONT_REAL_INTEGER_DIGITS] = ((long long)fraction >> 32) >> (shift - 32);
                    } else {
                        real_digits[digit + FONT_REAL_INTEGER_DIGITS] = (long long)fraction >> shift;
                    }
                    fraction &= mask;
                }
                printed = 0;
                for (digit = 0; digit < FONT_REAL_INTEGER_DIGITS - 1; digit++) {
                    if (real_digits[digit] || printed) {
                        printed++;
                        x3_xglFontFlushSubHex(real_digits[digit]);
                    }
                }
                x3_xglFontFlushSubHex(real_digits[FONT_REAL_INTEGER_DIGITS - 1]);
                x3_xglFontFlushSubHex(FONT_HEX_POINT);
                printed += 2;
                remaining = FONT_REAL_INTEGER_DIGITS - 1;
                for (; remaining >= 0 && printed < FONT_REAL_PRINTED_DIGITS; remaining--) {
                    printed++;
                    x3_xglFontFlushSubHex(real_digits[remaining + FONT_REAL_INTEGER_DIGITS]);
                }
            } else {
                int suppress_zero = 0;
                int radix = command->radix;
                int digit = command->digits_minus_one;
                unsigned int value = ((unsigned int)command->numberTopByte << 24) +
                                     ((unsigned int)command->numberSecondByte << 16) +
                                     ((unsigned int)command->numberThirdByte << 8) + command->numberLowByte;

                if (radix == 10) {
                    suppress_zero = 1;
                    if ((int)value < 0) {
                        value = -value;
                        suppress_zero = 2;
                    }
                }
                integer_digits[digit + 1] = -1;
                while (digit >= 0) {
                    integer_digits[digit] = value % radix;
                    value /= radix;
                    digit--;
                }
                for (digit = 0; integer_digits[digit] >= 0; digit++) {
                    if (suppress_zero && !integer_digits[digit] && integer_digits[digit + 1] >= 0) {
                        if (suppress_zero == 2 && integer_digits[digit + 1] > 0) {
                            x3_xglFontFlushSubHex(FONT_HEX_MINUS);
                        } else {
                            x3_xglFontFlushSubHex(FONT_HEX_BLANK);
                        }
                    } else {
                        x3_xglFontFlushSubHex(integer_digits[digit]);
                        suppress_zero = 0;
                    }
                }
            }
            text += sizeof(*command);
            break;
        }
        case FONT_OP_SCALE:
            cursor->scale_x = text[1];
            cursor->scale_y = text[2];
            x3_xglFontSetTextureFilter(cursor, 1);
            text += 3;
            break;
        /* Code 19: horizontal and vertical clamp masks from text[1] and text[2]. As in the original, the vertical mask
         * and random bits are taken from text[1] (the horizontal byte); only the vertical test reads text[2]. */
        case FONT_OP_EFFECT_PACKET: {
            struct FontEffectScratchPacket *packet =
                (struct FontEffectScratchPacket *)(((uintptr_t)cursor->effectArea.qwords + 0xF) & ~(uintptr_t)0xF);
            long long horizontal_mode;
            long long horizontal_mask;
            long long vertical_mask;
            long long vertical_mode;
            long long horizontal_random;
            long long vertical_random;

            packet->vif_tag = GIF_TAG_NREG_1 | GIF_TAG_EOP | 1;
            packet->vif_count = GIF_AD;
            if (!text[1]) {
                horizontal_mode = 1;
                horizontal_mask = horizontal_random = 0;
            } else {
                unsigned long long mask_byte = text[1];

                horizontal_mode = 3;
                horizontal_mask = mask_byte ^ 0x3FF;
                if (mask_byte & 0x80) {
                    horizontal_random = text[1] & x3_xglSRand();
                } else {
                    horizontal_random = 0;
                }
            }
            if (!text[2]) {
                vertical_mode = 1;
                vertical_mask = vertical_random = 0;
            } else {
                vertical_mode = 3;
                vertical_mask = text[1] ^ 0x3FF;
                if (text[2] & 0x80) {
                    vertical_random = text[1] & x3_xglSRand();
                } else {
                    vertical_random = 0;
                }
            }
            packet->payload_count = 8;
            packet->effect_state = horizontal_mode | (vertical_mode << 2) | (horizontal_mask << 4) |
                                   (horizontal_random << 14) | (vertical_mask << 24) | (vertical_random << 34);
            sceVif1PkAddDirectDataN(cursor->packet, packet, 2);
            text += 3;
            break;
        }
        case FONT_OP_CONFIG: {
            const unsigned char *payload = text + 2;
            int length = text[1];

            text += length + 2;
            switch (payload[0]) {
            case FONT_CONFIG_LINE_HEIGHT:
                if (length == 2) {
                    xglFontState.default_width = payload[1];
                }
                break;
            case FONT_CONFIG_DEFAULT_WIDTH:
                if (length == 2) {
                    xglFontState.glyph_default_width = payload[1];
                }
                break;
            case FONT_CONFIG_WRAP_WIDTH:
                if (length == 3) {
                    xglFontState.wrap_width = (payload[1] << 8) + payload[2];
                }
                break;
            case FONT_CONFIG_PROPORTIONAL_MODE:
                if (length == 2) {
                    xglFontState.proportional_mode = payload[1];
                }
                break;
            case FONT_CONFIG_HORIZONTAL_SHIFT:
                if (length == 2) {
                    xglFontState.horizontal_shift = payload[1];
                }
                break;
            }
            break;
        }
        case FONT_OP_INCLUDE: {
            const struct FontIncludeCommand *command = (const struct FontIncludeCommand *)text;
            unsigned char *included = (unsigned char *)(((unsigned int)command->text_high << 24) +
                                                        ((unsigned int)command->text_mid_high << 16) +
                                                        ((unsigned int)command->text_mid_low << 8) + command->text_low);

            text += sizeof(*command);
            x3_xglFontFlushCore(cursor, included);
            break;
        }
        case FONT_OP_CALLBACK: {
            const struct FontExtCommand *command = (const struct FontExtCommand *)text;
            FontExtFunc callback = (FontExtFunc)(((unsigned int)command->function_high << 16) +
                                                 ((unsigned int)command->function_middle << 8) + command->function_low);
            void *argument = (void *)(((unsigned int)command->argument_high << 24) +
                                      ((unsigned int)command->argument_mid_high << 16) +
                                      ((unsigned int)command->argument_mid_low << 8) + command->argument_low);

            text += sizeof(*command);
            callback(cursor, argument);
            break;
        }
        case FONT_OP_COMPACT:
            if (text[1]) {
                x3_xglFontSetTextureFilter(cursor, 0);
                cursor->drawFlags |= FONT_CURSOR_COMPACT;
            } else {
                x3_xglFontSetTextureFilter(cursor, 1);
                cursor->drawFlags &= ~FONT_CURSOR_COMPACT;
            }
            text += 2;
            break;
        case FONT_OP_STYLE: {
            unsigned char bits = text[1];
            unsigned char flags = cursor->drawFlags & (~(FONT_CURSOR_PROPORTIONAL | FONT_CURSOR_WIDE_ASCII) & 0xFF);

            text += 2;
            if (bits & FONT_STYLE_PROPORTIONAL) {
                flags |= FONT_CURSOR_PROPORTIONAL;
            }
            if (bits & FONT_STYLE_WIDE_ASCII) {
                flags |= FONT_CURSOR_WIDE_ASCII;
            }
            cursor->drawFlags = flags;
            break;
        }
        case FONT_OP_GLYPH:
            x3_xglFontFlushSubMark(text[1]);
            text += 2;
            break;
        case 20:
        case 26:
        case 28:
        case 29:
        case 30:
        case 31: break;
        default: {
            struct FontStateQueue *state;
            unsigned char high = opcode;
            unsigned char low;
            unsigned int code;

            if ((signed char)high >= 0) {
                if (cursor->drawFlags & FONT_CURSOR_WIDE_ASCII) {
                    code = x3_xglFontCharToEuc(high);
                    high = code >> 8;
                    low = code;
                } else {
                    code = high;
                    low = 0;
                }
                text++;
            } else {
                /* kept: the original reads the two-byte code through this copy and does not load text again after
                 * the call below; written with text itself it does. */
                unsigned char *glyph = text;

                low = glyph[1];
                if (x3_xglFontIsTextureGlyphCode(high, low)) {
                    text = glyph + 2;
                    code = ((high << 8) + low) & 0xFFFF;
                } else {
                    low = high + 0x80;
                    high = 0xA9;
                    text = glyph + 1;
                    code = ((high << 8) + low) & 0xFFFF;
                }
            }
            state = &xglFontState;
            if ((short)state->wrap_width > 0 && opcode == ' ' &&
                (short)cursor->x - cursor->origin_x + x3_xglFontGetStringWidth2((const char *)text, 1) >
                    (short)state->wrap_width) {
                x3_xglFontFlushSubCRLF();
            } else if (code < 0x80) {
                x3_xglFontFlushSubMark(opcode);
            } else if (code < 0xA0) {
                x3_xglFontFlushSubMark(FONT_MARK_UNKNOWN);
            } else {
                code = x3_xglFontGetGlyphIndex(high, low);
                if (cursor->drawFlags & FONT_CURSOR_COMPACT) {
                    int left;
                    int width;

                    code = (unsigned short)x3_xglFontGetProportionalSize(code);
                    width = x3_xglFontGetGlyphWidth(code, &left);
                    x3_xglFontFlushSub(code + FONT_GLYPH_SPAN_BASE, left, width << 4, FONT_GLYPH_COMPACT_HEIGHT);
                } else if ((cursor->drawFlags & FONT_CURSOR_PROPORTIONAL) && code < FONT_PROPORTIONAL_GLYPHS) {
                    int left;
                    int width = x3_xglFontGetGlyphWidth(code, &left);

                    x3_xglFontFlushSub(code + FONT_GLYPH_SPAN_BASE, left, width << 4, FONT_GLYPH_HEIGHT);
                } else {
                    x3_xglFontFlushSub(code, 0, FONT_GLYPH_FIXED_SPAN, FONT_GLYPH_HEIGHT);
                }
            }
            break;
        }
        }
    }
    return text;
}

/* The glyph span table behind the glyph pixels of the font texture: per glyph a halfword with the
 * first column in the low byte and the column after the last in the high byte, both stored minus one
 * (the read adds 0x100). */
#define FONT_GLYPH_SPAN_OFFSET 0x78000
#define FONT_GLYPH_SPAN_BIAS 0x100
/* The fixed cell (proportional_mode set): half = mode / 2, FONT_FIXED_DEFAULT_HALF when that is 0;
 * the glyph spans columns FONT_FIXED_CENTER + 1 - half up to FONT_FIXED_CENTER + half. */
#define FONT_FIXED_CENTER 10
#define FONT_FIXED_DEFAULT_HALF 5

/* The drawn width of a glyph: the fixed cell when proportional_mode is set, the default width for
 * glyph 0, else the glyph's span from the table. A non-null leftBound receives the first column in
 * 1/16 pixel units. */
int x3_xglFontGetGlyphWidth(int glyph, int *leftBound) {
    unsigned char left;
    int right;
    unsigned char mode;

    if (xglFontState.proportional_mode != 0) {
        mode = xglFontState.proportional_mode;
        left = mode >> 1;
        if (left == 0) {
            left = FONT_FIXED_DEFAULT_HALF;
        }
        right = left + FONT_FIXED_CENTER;
        left = FONT_FIXED_CENTER + 1 - left;
    } else if (glyph == 0) {
        right = xglFontState.glyph_default_width;
        left = 0;
    } else {
        unsigned short span;

        span = ((unsigned short *)(xglFontState.texture_buffer + FONT_GLYPH_SPAN_OFFSET))[glyph] + FONT_GLYPH_SPAN_BIAS;
        left = span;
        right = span >> 8;
        if (left != 0) {
            left = left - 1;
        }
    }
    if (leftBound != 0) {
        *leftBound = left << 4;
    }
    return right - left + 1;
}

extern unsigned char x3_gXglFontStatePacket[];
extern unsigned char x3_gFontBuildStatePacket[];
extern unsigned char x3_gFontBuildSamplerPacket[];
void sceVif1PkCloseDirectHLCode();
void sceVif1PkCnt();
void sceVif1PkOpenDirectHLCode();

/* reloadMode: the flush passes 0; this build does not read it. */
void x3_xglFontBuildPacket(FontDrawCursor *cursor, int reloadMode) {
    XglPacket *packet;
    u32 *direct_state;
    u8 *texture;

    packet = cursor->packet;
    if (packet->directCode != 0) {
        direct_state = packet->directState;
        if (direct_state != 0) {
            sceVif1PkCloseDirectHLCode(packet);
            packet = cursor->packet;
            if (direct_state[0] == 0x51000000) {
                packet->write_cursor -= 4;
            }
        }
    }
    sceVif1PkRef(cursor->packet, x3_gXglFontStatePacket, 0x107, 0, 0, 0);
    sceVif1PkRef(cursor->packet, x3_gFontBuildStatePacket, 8, 0, 0, 0);
    texture = xglFontState.texture_buffer + 0x1A0;
    sceVif1PkRef(cursor->packet, x3_gFontBuildSamplerPacket, 7, 0, 0, 0);
    sceVif1PkRef(cursor->packet, texture, 8, 0, 0x51000008, 0);
    sceVif1PkRef(cursor->packet, texture, 8, 0, 0x51000008, 0);
    sceVif1PkRef(cursor->packet, texture, 8, 0, 0x51000008, 0);
    sceVif1PkRef(cursor->packet, texture, 8, 0, 0x51000008, 0);
    sceVif1PkRef(cursor->packet, texture, 8, 0, 0x51000008, 0);
    sceVif1PkRef(cursor->packet, texture, 8, 0, 0x51000008, 0);
    sceVif1PkRef(cursor->packet, texture, 8, 0, 0x51000008, 0);
    sceVif1PkRef(cursor->packet, texture, 8, 0, 0x51000008, 0);
    if (xglFontState.fontFlags & 0x80) {
        x3_xglFontUploadPlane();
    }
    sceVif1PkCnt(cursor->packet, 0);
    sceVif1PkOpenDirectHLCode(cursor->packet, 0);
    x3_xglFontQueueEffectTest(cursor);
}

#define SCRATCHPAD_BASE 0x70000000
#define FONT_SCREEN_ORIGIN_X 0x700
#define FONT_SCREEN_ORIGIN_Y 0x720
#define FONT_COLOR_INITIAL 127
#define FONT_ALPHA_SOURCE_BLEND 0x44
#define GS_ALPHA_OPAQUE 0x80

/* Draws one queued text from text and returns the address of its terminating zero. */
/* The two quadwords that end the font packet (X2 test_15). */
extern unsigned char x3_gFontFlushTailPacket[];

/* Sets up the drawing cursor at the base of the scratchpad, starts the font packet,
 * draws every text queued behind xglFontState (zero-separated, ended by an empty one), closes the packet
 * and empties the queue. */
void x3_xglFontFlush(void) {
    FontDrawCursor *cursor = (FontDrawCursor *)SCRATCHPAD_BASE;
    unsigned char *text;

    *xglFontState.queue_cursor = 0;
    cursor->depth = -1;
    cursor->blue = FONT_COLOR_INITIAL;
    cursor->green = FONT_COLOR_INITIAL;
    cursor->red = FONT_COLOR_INITIAL;
    cursor->offset_x = FONT_SCREEN_ORIGIN_X;
    cursor->offset_y = FONT_SCREEN_ORIGIN_Y;
    cursor->drawFlags = 0;
    cursor->effect_y = cursor->effect_x = cursor->effect = 1;
    cursor->effect_red = 0;
    cursor->scale_x = FONT_SCALE_ONE;
    cursor->effect_green = 0;
    cursor->alpha_abcd = FONT_ALPHA_SOURCE_BLEND;
    cursor->alpha = GS_ALPHA_OPAQUE;
    cursor->effect_blue = 0;
    cursor->effect_alpha = 0;
    cursor->alpha_fix = 0;
    cursor->scale_y = FONT_SCALE_ONE;
    cursor->packet = x3_xglPacketGetCurrent();
    x3_xglFontBuildPacket(cursor, 0);
    xglFontState.glyph_upload_count = 0;
    text = xglFontState.queue;
    while (*text != 0) {
        text = x3_xglFontFlushCore(cursor, text) + 1;
    }
    sceVif1PkAddDirectDataN(cursor->packet, x3_gFontFlushTailPacket, 2);
    sceVif1PkCloseDirectHLCode(cursor->packet);
    x3_xglFontBufferReset();
}

/* Flushes the queued font text (same as xglFontFlush). */
void x3_xglFontUpdateState(void) {
    x3_xglFontFlush();
}

/* The FontState flags halfword (0x007E7E04), read and written through the splat symbol. */
extern unsigned short xglFontStateFlags[];

/* Returns the FontState flags halfword. */
unsigned short x3_xglFontGetFlags(void) {
    return xglFontStateFlags[0];
}

/* Stores the FontState flags halfword, keeping the debug-print bit (FONT_STATE_DEBUG_PRINT) unchanged. */
void x3_xglFontSetFlags(int fontFlags) {
    xglFontStateFlags[0] = fontFlags & (0xFFFF & ~FONT_STATE_DEBUG_PRINT);
}

/* Four 16x16 colour patterns: the left and right halves of two images of 16 rows x 32 words
 * (the splat labels gFontColorPatternARightHalf / gFontColorPatternBRightHalf mark the right halves). */
#define FONT_PATTERN_SIZE 16
extern unsigned int x3_fontColorPatternA[FONT_PATTERN_SIZE][FONT_PATTERN_SIZE * 2];
extern unsigned int x3_fontColorPatternB[FONT_PATTERN_SIZE][FONT_PATTERN_SIZE * 2 - 1];

/* Fills the four patterns from the four colours: the colour index runs along the row (x & 3),
 * in 4x2 cells ((x >> 2) & 1, (y & 1) << 1), in 8x2-row cells ((x >> 3) & 1, y & 2), and down
 * the rows ((y >> 2) & 3). */
void x3_xglFontSetColorPatterns(const unsigned int *colors) {
    unsigned int *pixel;
    int x;
    int y;

    pixel = &x3_fontColorPatternA[0][0];
    for (y = 0; y < FONT_PATTERN_SIZE; y++) {
        for (x = 0; x < FONT_PATTERN_SIZE; x++) {
            *pixel++ = colors[x & 3];
        }
        pixel += FONT_PATTERN_SIZE;
    }
    pixel = &x3_fontColorPatternA[0][FONT_PATTERN_SIZE];
    for (y = 0; y < FONT_PATTERN_SIZE; y++) {
        for (x = 0; x < FONT_PATTERN_SIZE; x++) {
            *pixel++ = colors[((x >> 2) & 1) | ((y << 1) & 2)];
        }
        pixel += FONT_PATTERN_SIZE;
    }
    pixel = &x3_fontColorPatternB[0][0];
    for (y = 0; y < FONT_PATTERN_SIZE; y++) {
        for (x = 0; x < FONT_PATTERN_SIZE; x++) {
            *pixel++ = colors[((x >> 3) & 1) | (y & 2)];
        }
        pixel += FONT_PATTERN_SIZE;
    }
    pixel = &x3_fontColorPatternB[0][FONT_PATTERN_SIZE];
    for (y = 0; y < FONT_PATTERN_SIZE; y++) {
        for (x = 0; x < FONT_PATTERN_SIZE; x++) {
            *pixel++ = colors[(y >> 2) & 3];
        }
        pixel += FONT_PATTERN_SIZE;
    }
}

/* The font texture file name; the language code goes in at +4 and the font digit at +0xB. */
char *x3_xglFontTexturePath = "mnu\\xx\\font0.bin";
#define FONT_PATH_LANGUAGE_OFFSET 4
#define FONT_PATH_DIGIT_OFFSET 0xB

/* XS2 xglFontLoad: selects font fontIndex and reads its texture (waiting for the read when notify is
 * CD_NOTIFY_CURRENT, with the dummy callback); a negative index only reports the current font. Returns
 * the previous selection. */
unsigned char x3_xglFontLoad(int fontIndex, CdCompletionCallback *notify) {
    unsigned char previousFont;
    int readMode;

    previousFont = xglFontState.font_selection;
    if (fontIndex < 0) {
        return previousFont;
    }
    xglFontState.font_selection = fontIndex;
    if (notify != CD_NOTIFY_CURRENT) {
        readMode = CD_READ_ASYNC;
    } else {
        readMode = 0;
        notify = CD_NOTIFY_DUMMY;
    }
    x3_xglGetLanguageCode(x3_xglFontTexturePath + FONT_PATH_LANGUAGE_OFFSET);
    x3_xglFontTexturePath[FONT_PATH_DIGIT_OFFSET] = fontIndex + '0';
    x3_xglCdReadFile(x3_xglFontTexturePath, xglFontState.texture_buffer, readMode, notify);
    x3_xglFontUploadPlane();
    return previousFont;
}

/* The font texture the loader reads into (X2 fontTextureBuffer). Declared 25728 bytes long, but the loader and the
 * plane upload reach at least 0x78C00 bytes from its start (the 1-bit plane sits at +0x78400), so it stands for the
 * head of a larger area; the size is kept for the data layout. */
static unsigned char fontTextureBuffer[25728];

/* fontFlags bit: scaled glyphs are allowed (the glyph draw checks it). */
#define FONT_STATE_SCALE 0x10
#define FONT_SELECTION_NONE 0xFF
#define FONT_DEFAULT_FONT 1

/* Resets the font state, loads the default font and sets the default layout (X2 xglFontInitial). */
void x3_xglFontInitial(void) {
    xglFontState.font_selection = FONT_SELECTION_NONE;
    xglFontState.texture_buffer = fontTextureBuffer;
    x3_xglFontLoad(FONT_DEFAULT_FONT, CD_NOTIFY_CURRENT);
    x3_xglFontBufferReset();
    xglFontState.fontFlags = FONT_STATE_SCALE;
    xglFontState.default_width = 24;
    xglFontState.glyph_default_width = 4;
    xglFontState.depth_test = 1;
    xglFontState.character_spacing = 0;
    xglFontState.proportional_mode = 0;
    xglFontState.horizontal_shift = 0;
    xglFontState.wrap_width = 0;
    xglFontState.compact_width = FONT_SCALE_ONE;
    xglFontState.compact_height = FONT_SCALE_ONE;
    xglFontState.ruby_offset_y = 2;
}

/* .data, autolit and the inline table: the tables of the font, in address order. */
unsigned int x3_fontColorPatternA[16][32] = {
    {0, 0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0, 0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0, 0,           0,           0,           0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu,
     0, 0,           0,           0,           0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu},
    {0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu},
    {0, 0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0, 0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0, 0,           0,           0,           0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu,
     0, 0,           0,           0,           0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu},
    {0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu},
    {0, 0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0, 0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0, 0,           0,           0,           0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu,
     0, 0,           0,           0,           0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu},
    {0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu},
    {0, 0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0, 0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0, 0,           0,           0,           0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu,
     0, 0,           0,           0,           0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu},
    {0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu},
    {0, 0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0, 0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0, 0,           0,           0,           0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu,
     0, 0,           0,           0,           0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu},
    {0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu},
    {0, 0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0, 0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0, 0,           0,           0,           0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu,
     0, 0,           0,           0,           0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu},
    {0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu},
    {0, 0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0, 0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0, 0,           0,           0,           0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu,
     0, 0,           0,           0,           0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu},
    {0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu},
    {0, 0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0, 0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0, 0,           0,           0,           0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu,
     0, 0,           0,           0,           0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu},
    {0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu, 0,           0x2affffffu, 0x55ffffffu, 0x80ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu},
};
unsigned int x3_fontColorPatternB[FONT_PATTERN_SIZE][FONT_PATTERN_SIZE * 2 - 1] = {
    {0,           0,           0,           0,           0, 0, 0, 0, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu,
     0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0, 0, 0, 0, 0,           0,           0,           0,
     0,           0,           0,           0,           0, 0, 0},
    {0,           0,           0,           0,           0,           0,           0, 0, 0, 0x2affffffu, 0x2affffffu,
     0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0, 0, 0, 0,           0,
     0,           0,           0,           0,           0,           0,           0, 0, 0},
    {0,
     0,
     0x55ffffffu,
     0x55ffffffu,
     0x55ffffffu,
     0x55ffffffu,
     0x55ffffffu,
     0x55ffffffu,
     0x55ffffffu,
     0x55ffffffu,
     0x80ffffffu,
     0x80ffffffu,
     0x80ffffffu,
     0x80ffffffu,
     0x80ffffffu,
     0x80ffffffu,
     0x80ffffffu,
     0x80ffffffu,
     0,
     0,
     0,
     0,
     0,
     0,
     0,
     0,
     0,
     0,
     0,
     0,
     0},
    {0,
     0,
     0,
     0x55ffffffu,
     0x55ffffffu,
     0x55ffffffu,
     0x55ffffffu,
     0x55ffffffu,
     0x55ffffffu,
     0x55ffffffu,
     0x55ffffffu,
     0x80ffffffu,
     0x80ffffffu,
     0x80ffffffu,
     0x80ffffffu,
     0x80ffffffu,
     0x80ffffffu,
     0x80ffffffu,
     0x80ffffffu,
     0,
     0,
     0,
     0,
     0,
     0,
     0,
     0,
     0,
     0,
     0,
     0},
    {0,           0,           0,           0,           0,           0,           0,           0,
     0,           0,           0,           0,           0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu,
     0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu,
     0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu},
    {0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0,           0,           0,
     0,           0,           0,           0,           0,           0x2affffffu, 0x2affffffu, 0x2affffffu,
     0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu,
     0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu},
    {0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x55ffffffu, 0x55ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu, 0x80ffffffu,
     0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x2affffffu, 0x2affffffu,
     0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu},
    {0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x55ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu,
     0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x2affffffu,
     0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu},
    {0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu,
     0,           0,           0,           0,           0,           0,           0,           0,
     0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu},
    {0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu,
     0x55ffffffu, 0,           0,           0,           0,           0,           0,           0,
     0,           0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu,
     0x2affffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu},
    {0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu,
     0x80ffffffu, 0x80ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu},
    {0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu,
     0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu},
    {0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0,           0,           0,           0,
     0,           0,           0,           0,           0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu,
     0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu},
    {0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu,
     0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0,           0,           0,
     0,           0,           0,           0,           0,           0x2affffffu, 0x2affffffu, 0x2affffffu,
     0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x2affffffu, 0x80ffffffu, 0x80ffffffu},
    {0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu,
     0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x55ffffffu, 0x55ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu, 0x80ffffffu,
     0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu},
    {0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu,
     0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x55ffffffu,
     0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x55ffffffu, 0x80ffffffu,
     0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu, 0x80ffffffu},
};
unsigned short x3_asciiEucTable[128] = {
    0xffff, 0x80ff, 0xffff, 0x80ff, 0xffff, 0x80ff, 0xffff, 0x80ff, 0xffff, 0x80ff, 0xffff, 0x80ff, 0xffff,
    0x80ff, 0xffff, 0x80ff, 0xffff, 0x80ff, 0xffff, 0x80ff, 0xffff, 0x80ff, 0xffff, 0x80ff, 0xffff, 0x80ff,
    0xffff, 0x80ff, 0xffff, 0x80ff, 0xffff, 0x80ff, 0xa1a1, 0xa1aa, 0xa1c9, 0xa1f4, 0xa1f0, 0xa1f3, 0xa1f5,
    0xa1c7, 0xa1ca, 0xa1cb, 0xa1f6, 0xa1dc, 0xa1a4, 0xa1dd, 0xa1a5, 0xa1bf, 0xa3b0, 0xa3b1, 0xa3b2, 0xa3b3,
    0xa3b4, 0xa3b5, 0xa3b6, 0xa3b7, 0xa3b8, 0xa3b9, 0xa1a7, 0xa1a8, 0xa1e3, 0xa1e1, 0xa1e4, 0xa1a9, 0xa1f7,
    0xa3c1, 0xa3c2, 0xa3c3, 0xa3c4, 0xa3c5, 0xa3c6, 0xa3c7, 0xa3c8, 0xa3c9, 0xa3ca, 0xa3cb, 0xa3cc, 0xa3cd,
    0xa3ce, 0xa3cf, 0xa3d0, 0xa3d1, 0xa3d2, 0xa3d3, 0xa3d4, 0xa3d5, 0xa3d6, 0xa3d7, 0xa3d8, 0xa3d9, 0xa3da,
    0xa1ce, 0xa1ef, 0xa1cf, 0xa1b0, 0xa1b2, 0xa1c6, 0xa3e1, 0xa3e2, 0xa3e3, 0xa3e4, 0xa3e5, 0xa3e6, 0xa3e7,
    0xa3e8, 0xa3e9, 0xa3ea, 0xa3eb, 0xa3ec, 0xa3ed, 0xa3ee, 0xa3ef, 0xa3f0, 0xa3f1, 0xa3f2, 0xa3f3, 0xa3f4,
    0xa3f5, 0xa3f6, 0xa3f7, 0xa3f8, 0xa3f9, 0xa3fa, 0xa1d0, 0xa1c3, 0xa1d1, 0xa1c1, 0xa1a1,
};
unsigned char x3_xglFontPairTableFlagged[208] = {
    0xe6, 0xab, 0xf3, 0xd3, 0xe3, 0xfe, 0xe0, 0xfa, 0xec, 0xde, 0xe0, 0xc9, 0xf4, 0xa3, 0xe5, 0xba, 0xd2, 0xeb, 0xf1,
    0xd9, 0xdd, 0xa3, 0xed, 0xb4, 0xed, 0xb0, 0xe2, 0xf9, 0xe1, 0xd6, 0xd2, 0xd5, 0xe2, 0xd6, 0xe1, 0xb4, 0xe1, 0xc6,
    0xd9, 0xd4, 0xd4, 0xbf, 0xd3, 0xc8, 0xd6, 0xe0, 0xd8, 0xe1, 0xe9, 0xe1, 0xd1, 0xb3, 0xd1, 0xaf, 0xdb, 0xc8, 0xe9,
    0xae, 0xdd, 0xd3, 0xe1, 0xef, 0xe6, 0xc7, 0xe0, 0xfb, 0xd9, 0xa3, 0xe6, 0xc6, 0xe3, 0xe2, 0xd8, 0xeb, 0xe2, 0xc7,
    0xdb, 0xb0, 0xd6, 0xd6, 0xd2, 0xf0, 0xef, 0xe5, 0xd9, 0xcf, 0xe3, 0xd2, 0xf1, 0xa4, 0xe4, 0xb5, 0xd3, 0xde, 0xd9,
    0xb9, 0xd0, 0xca, 0xdb, 0xa9, 0xdf, 0xd6, 0xde, 0xe8, 0xed, 0xf7, 0xdd, 0xa5, 0xe5, 0xab, 0xda, 0xf8, 0xe2, 0xf9,
    0xf3, 0xd5, 0xd3, 0xf9, 0xdf, 0xf5, 0xe2, 0xc1, 0xda, 0xf4, 0xd6, 0xb5, 0xe3, 0xaa, 0xee, 0xb0, 0xed, 0xf0, 0xd4,
    0xfa, 0xd9, 0xc7, 0xd8, 0xb3, 0xd9, 0xe6, 0xee, 0xb1, 0xea, 0xe3, 0xd9, 0xc9, 0xda, 0xf2, 0xdb, 0xe6, 0xdd, 0xe0,
    0xe7, 0xdf, 0xd7, 0xc7, 0xd7, 0xca, 0xd8, 0xde, 0xd8, 0xac, 0xd3, 0xcf, 0xd3, 0xb7, 0xd2, 0xea, 0xdb, 0xfe, 0xdb,
    0xe5, 0xd1, 0xf7, 0xdb, 0xa3, 0xd7, 0xfc, 0xda, 0xb3, 0xdc, 0xd8, 0xe9, 0xca, 0xd9, 0xb1, 0xd1, 0xeb, 0xd0, 0xfa,
    0xd1, 0xb4, 0xdd, 0xb5, 0xe6, 0xf5, 0xd3, 0xa3, 0xdd, 0xea, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
unsigned char x3_xglFontPairTablePlain[56] = {
    0xe2, 0xc1, 0xe3, 0xfe, 0xed, 0xbf, 0xd7, 0xc7, 0xd7, 0xd3, 0xd1, 0xb3, 0xe0, 0xc9, 0xdf, 0xea, 0xe5, 0xba, 0xdf,
    0xe1, 0xed, 0xb4, 0xed, 0xb0, 0xe2, 0xc7, 0xd6, 0xe0, 0xf1, 0xd9, 0xdb, 0xa3, 0xd3, 0xe4, 0xde, 0xe8, 0xd6, 0xb5,
    0xd8, 0xb3, 0xd9, 0xb9, 0xe6, 0xab, 0xd9, 0xc7, 0xd0, 0xca, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
unsigned int x3_fontNibbleMasks[18] = {
    0,           0xff000000u, 0x00ff0000u, 0xffff0000u, 0x0000ff00u, 0xff00ff00u, 0x00ffff00u, 0xffffff00u,
    0x000000ffu, 0xff0000ffu, 0x00ff00ffu, 0xffff00ffu, 0x0000ffffu, 0xff00ffffu, 0x00ffffffu, 0xffffffffu,
};
unsigned char x3_fontPlaneUploadSetup[112] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x51, 0x04, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x10, 0x0e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x08, 0x1b, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x51,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x20, 0x00, 0x00, 0x00, 0x52, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x53, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
unsigned int x3_gFontFilterNearestPacket[8] = {
    0x00008001u, 0x10000000u, 0x0000000eu, 0, 0, 0, 0x00000014u, 0,
};
unsigned int x3_gFontFilterBilinearPacket[8] = {
    0x00008001u, 0x10000000u, 0x0000000eu, 0, 0x00000060u, 0, 0x00000014u, 0,
};
unsigned char x3_spcode_0[32] = {
    0x00, 0x01, 0x01, 0x01, 0x01, 0x01, 0x03, 0x00, 0xff, 0x00, 0x00, 0x00, 0x03, 0x01, 0x05, 0x03,
    0x05, 0x06, 0x02, 0x02, 0x00, 0xff, 0x04, 0x07, 0x01, 0x01, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00,
};
unsigned int x3_xglFontResetPacket[16] = {
    0x00008003u, 0x10000000u, 0x0000000eu, 0, 0, 0, 0x00000014u, 0,
    0x00050000u, 0,           0x00000047u, 0, 0, 0, 0x00000042u, 0,
};
unsigned char x3_fontGlyphUploadSetup[112] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x51, 0x04, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x10, 0x0e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xe0, 0x3f,
    0x01, 0x13, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x51,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x14, 0x00, 0x00, 0x00, 0x18, 0x00, 0x00, 0x00, 0x52, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x53, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x1e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
signed char x3_fontEffectShadowOffsets[8] = {
    1, 1, 0, 0, 0, 0, 0, 0,
};
signed char x3_fontEffectOutlineOffsets[16] = {
    0, -1, -1, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0,
};
signed char x3_fontEffectBoldOffsets[8] = {
    1, 0, 1, 0, 0, 0, 0, 0,
};
unsigned char x3_fontGsResetPacket[64] = {
    0x03, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x0e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x14, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x47, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x42, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
unsigned char x3_gFontBuildStatePacket[128] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x07, 0x00, 0x00, 0x51, 0x06, 0x80, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x10, 0x0e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x42,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x14, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x49, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
unsigned char x3_gFontBuildSamplerPacket[112] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x51, 0x04, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x10, 0x0e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xe0, 0x3f,
    0x01, 0x00, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x51,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x52, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x53, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
unsigned char x3_gFontFlushTailPacket[32] = {
    0x01, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x0e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
/* The inline command names kept in xenoActor's .sdata (the splat labels gXenoActorShortNameHan..gXenoActorShortNameAx).
 */
extern char x3_gXenoActorShortNameAx[4];
extern char x3_gXenoActorShortNameAy[4];
extern char x3_gXenoActorShortNameAz[4];
extern char x3_gXenoActorShortNameRx[4];
extern char x3_gXenoActorShortNameRy[4];
extern char x3_gXenoActorShortNameCol[4];
extern char x3_gXenoActorShortNameBg[4];
extern char x3_gXenoActorShortNameXx[4];
extern char x3_gXenoActorShortNameHan[4];

/* Inline "$name;" command table: name, then the parser; the last two entries are the terminator. */
struct FontInlineCommand x3_fontInlineCommands[20] = {
    {x3_gXenoActorShortNameAx, x3_xglFontCmdAx},
    {x3_gXenoActorShortNameAy, x3_xglFontCmdAx},
    {x3_gXenoActorShortNameAz, x3_xglFontCmdAx},
    {x3_gXenoActorShortNameRx, x3_xglFontCmdRx},
    {x3_gXenoActorShortNameRy, x3_xglFontCmdRx},
    {"init", x3_xglFontCmdInit},
    {"save", x3_xglFontCmdInit},
    {"load", x3_xglFontCmdInit},
    {x3_gXenoActorShortNameCol, x3_xglFontCmdCol},
    {x3_gXenoActorShortNameBg, x3_xglFontCmdBg},
    {"shadow", x3_xglFontCmdShadow},
    {"alpha", x3_xglFontCmdAlpha},
    {"zoom", x3_xglFontCmdZoom},
    {x3_gXenoActorShortNameXx, x3_xglFontCmdXx},
    {"ruby", x3_xglFontCmdRuby},
    {"prop", x3_xglFontCmdHan},
    {x3_gXenoActorShortNameHan, x3_xglFontCmdHan},
    {"mark", x3_xglFontCmdMark},
    {0, 0},
    {0, 0},
};

/* .bss, autobss: the uninitialized data of this file, in address order. */
/* The font state (0x007E7E00..0x007EA380); the flag bytes, the window view and
   gFontStatePackedDoubleword..gFontStateExtendedTable are splat labels inside it, resolved by address. */
static struct FontStateQueue xglFontState;
static unsigned char fontTextureBuffer[25728];
u8 x3_gFontGlyphMetricBytes[8285];
u8 x3_gFontGlyphPaletteBytes[3333];
u16 x3_gFontHalfwidthIndexTable[3205];
u8 x3_gFontKanjiBitmapBytes[29081];
u8 x3_gFontPageSelectBytes[5];
u16 x3_gFontPageIndexTable[4091];
u64 x3_gFontPacketQuadwordCache[1024];
u64 x3_gFontTableEntryQuadwords[2];
static u64 gFontStaticQuadwordTable[10];
u64 x3_gFontCommandQuadwordTable[244];
u8 x3_gFontPaletteBytes[2093];
u8 x3_gFontTexelBufferBytes[14336];
u8 x3_gFontClutBytes[2048];
u8 x3_gFontTextureTileBytes[6144];
u8 x3_gFontAlphaTileBytes[6144];
u8 x3_gFontRasterBytes[10240];
u8 x3_gFontScanlineBytes[2048];
u8 x3_gFontGlyphBitmapBytes[21737];
u16 x3_gFontUnicodeIndexWords[373];
u16 x3_gFontGlyphWidthWords[31785];
u16 x3_gFontKerningWords[983];
u8 x3_gFontGlyphOffsetBytes[2085];
u8 x3_gFontAdvanceBytes[4095];
u16 x3_gFontKanjiIndexWords[29117];
u16 x3_gFontLineBreakWords[12];
u16 x3_gFontSpacingWords[549];
u8 x3_gFontColorTableBytes[21];
u8 x3_gFontKanjiGlyphBytes[30092];
u8 x3_gFontCodeBitmapBytes[33523];
static u32 gFontStaticWordTable[475];
u64 x3_gFontSpriteQuadwordCache[8192];
u8 x3_gFontFallbackBytes[6177];
u8 x3_gFontRasterPageBytes[57512];
u8 x3_gFontKanjiAuxBytes[1847];
u8 x3_gFontHalfwidthGlyphBytes[6177];
u8 x3_gFontTrailingBytes[4959];
static u32 fontExpandedPlane[FONT_PLANE_BYTES * 2];
