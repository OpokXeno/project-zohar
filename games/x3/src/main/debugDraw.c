#include "common.h"
#include "main/ee_stdarg.h"

typedef int s32;

typedef float f32;

#include "gs.h"

/* Glyph stroke data of the debug text: a glyph is its advance, then (x, y) byte pairs; GLYPH_BREAK lifts the pen
 * and DEBUG_GLYPH_END ends it. Each glyph array is named after its character; the pointer tables are indexed by
 * character code minus a base (the compiler folds the base into the table address). The strokes are lines drawn by the
 * developer tools (event viewer, profile list). */
extern u16 gRenderDepthBase[];
extern u64 (*x3_xglDirectQueueBuffer)[2];
extern int x3_xglDirectQueueCount;

/* kept: the one-member views keep the int queue count and the buffer pointer in their own alias sets. */
typedef struct DirectQueueBufferView {
    u64 (*records)[2];
} DirectQueueBufferView;

typedef struct DirectQueueCountView {
    int queueCount;
} DirectQueueCountView;

#define DEBUG_GLYPH_STROKE_BREAK 0xFE
#define DEBUG_GLYPH_END 0xFF
#define GLYPH_BREAK DEBUG_GLYPH_STROKE_BREAK, DEBUG_GLYPH_STROKE_BREAK

#define QUEUE_COUNT (((DirectQueueCountView *)&x3_xglDirectQueueCount)->queueCount)

/* The next free A+D record of the direct queue, as two words. */
static inline u64 *queueBegin(void) {
    return ((DirectQueueBufferView *)&x3_xglDirectQueueBuffer)->records[QUEUE_COUNT];
}

/* Adds the quadwords written between packetStart and cursor to the queue count. */
static inline void queueCommit(u64 *cursor, u64 *packetStart) {
    QUEUE_COUNT += ((u32)cursor - (u32)packetStart) >> 4;
}

/* The digit glyphs '0'..'9' (the first ten entries of the upper-case table). */

/* '0' */
u8 x3_gDebugGlyphZero[28] = {
    7, /* advance */
    1, 2, 1, 6, 2, 7, 4, 7, 5, 6, 5, 2, 4, 1, 2, 1, 1, 2, GLYPH_BREAK, 5, 2, 1, 6, 5, 2, DEBUG_GLYPH_END,
};

/* '1' */
u8 x3_gDebugGlyphOne[10] = {
    7, /* advance */
    2, 2, 3, 1, 3, 7, 3, 1, DEBUG_GLYPH_END,
};

/* '2' */
u8 x3_gDebugGlyphTwo[18] = {
    7, /* advance */
    1, 2, 2, 1, 4, 1, 5, 2, 5, 3, 1, 7, 5, 7, 1, 7, DEBUG_GLYPH_END,
};

/* '3' */
u8 x3_gDebugGlyphThree[30] = {
    7, /* advance */
    1, 2, 2, 1, 4, 1, 5, 2, 5, 3, 4, 4, 2, 4, 4, 4, 5, 5, 5, 6, 4, 7, 2, 7, 1, 6, 2, 7, DEBUG_GLYPH_END,
};

/* '4' */
u8 x3_gDebugGlyphFour[12] = {
    7, /* advance */
    4, 7, 4, 1, 1, 6, 5, 6, 1, 6, DEBUG_GLYPH_END,
};

/* '5' */
u8 x3_gDebugGlyphFive[22] = {
    7, /* advance */
    5, 1, 1, 1, 1, 4, 4, 4, 5, 5, 5, 6, 4, 7, 2, 7, 1, 6, 2, 7, DEBUG_GLYPH_END,
};

/* '6' */
u8 x3_gDebugGlyphSix[24] = {
    7, /* advance */
    5, 2, 4, 1, 2, 1, 1, 2, 1, 6, 2, 7, 4, 7, 5, 6, 5, 5, 4, 4, 1, 4, DEBUG_GLYPH_END,
};

/* '7' */
u8 x3_gDebugGlyphSeven[10] = {
    7, /* advance */
    1, 1, 5, 1, 2, 7, 5, 1, DEBUG_GLYPH_END,
};

/* '8' */
u8 x3_gDebugGlyphEight[36] = {
    7, /* advance */
    2, 1, 4, 1, 5, 2, 5,
    3, 4, 4, 2, 4, 1, 5,
    1, 6, 2, 7, 4, 7, 5,
    6, 5, 5, 4, 4, 2, 4,
    1, 3, 2, 3, 2, 1, DEBUG_GLYPH_END,
};

/* '9' */
u8 x3_gDebugGlyphNine[24] = {
    7, /* advance */
    1, 6, 2, 7, 4, 7, 5, 6, 5, 2, 4, 1, 2, 1, 1, 2, 1, 3, 2, 4, 5, 4, DEBUG_GLYPH_END,
};

u8 x3_gDebugGlyphUnderscore[8] = {
    7, /* advance */
    0, 7, 6, 7, 0, 7, DEBUG_GLYPH_END,
};

u8 x3_gDebugGlyphPeriod[12] = {
    7, /* advance */
    2, 6, 3, 6, 3, 7, 2, 7, 2, 6, DEBUG_GLYPH_END,
};

u8 x3_gDebugGlyphSlash[8] = {
    7, /* advance */
    5, 1, 1, 7, 5, 1, DEBUG_GLYPH_END,
};

u8 x3_gDebugGlyphParenOpen[12] = {
    7, /* advance */
    4, 1, 3, 2, 3, 6, 4, 7, 3, 6, DEBUG_GLYPH_END,
};

u8 x3_gDebugGlyphParenClose[12] = {
    7, /* advance */
    2, 1, 3, 2, 3, 6, 2, 7, 3, 6, DEBUG_GLYPH_END,
};

/* 'A' */
u8 x3_gDebugGlyphUpperA[18] = {
    7, /* advance */
    1, 7, 1, 3, 3, 1, 5, 3, 5, 7, 5, 5, 1, 5, 5, 5, DEBUG_GLYPH_END,
};

/* 'B' */
u8 x3_gDebugGlyphUpperB[26] = {
    7, /* advance */
    1, 7, 1, 1, 4, 1, 5, 2, 5, 3, 4, 4, 1, 4, 4, 4, 5, 5, 5, 6, 4, 7, 1, 7, DEBUG_GLYPH_END,
};

/* 'C' */
u8 x3_gDebugGlyphUpperC[20] = {
    7, /* advance */
    5, 2, 4, 1, 2, 1, 1, 2, 1, 6, 2, 7, 4, 7, 5, 6, 4, 7, DEBUG_GLYPH_END,
};

/* 'D' */
u8 x3_gDebugGlyphUpperD[18] = {
    7, /* advance */
    1, 7, 1, 1, 4, 1, 5, 2, 5, 6, 4, 7, 1, 7, 4, 7, DEBUG_GLYPH_END,
};

/* 'E' */
u8 x3_gDebugGlyphUpperE[20] = {
    7, /* advance */
    5, 1, 1, 1, 1, 7, 5, 7, 1, 7, GLYPH_BREAK, 1, 4, 4, 4, 1, 4, DEBUG_GLYPH_END,
};

/* 'F' */
u8 x3_gDebugGlyphUpperF[14] = {
    7, /* advance */
    5, 1, 1, 1, 1, 7, 1, 4, 4, 4, 1, 4, DEBUG_GLYPH_END,
};

/* 'G' */
u8 x3_gDebugGlyphUpperG[24] = {
    7, /* advance */
    5, 2, 4, 1, 2, 1, 1, 2, 1, 6, 2, 7, 4, 7, 5, 6, 5, 4, 4, 4, 5, 4, DEBUG_GLYPH_END,
};

/* 'H' */
u8 x3_gDebugGlyphUpperH[16] = {
    7, /* advance */
    1, 1, 1, 7, 1, 4, 5, 4, 5, 1, 5, 7, 5, 1, DEBUG_GLYPH_END,
};

/* 'I' */
u8 x3_gDebugGlyphUpperI[16] = {
    7, /* advance */
    2, 1, 4, 1, 3, 1, 3, 7, 4, 7, 2, 7, 4, 7, DEBUG_GLYPH_END,
};

/* 'J' */
u8 x3_gDebugGlyphUpperJ[16] = {
    7, /* advance */
    3, 1, 5, 1, 4, 1, 4, 6, 3, 7, 2, 7, 1, 6, DEBUG_GLYPH_END,
};

/* 'K' */
u8 x3_gDebugGlyphUpperK[18] = {
    7, /* advance */
    1, 1, 1, 7, 1, 4, 2, 4, 5, 1, 2, 4, 5, 7, 2, 4, DEBUG_GLYPH_END,
};

/* 'L' */
u8 x3_gDebugGlyphUpperL[10] = {
    7, /* advance */
    1, 1, 1, 7, 5, 7, 1, 7, DEBUG_GLYPH_END,
};

/* 'M' */
u8 x3_gDebugGlyphUpperM[14] = {
    7, /* advance */
    1, 7, 1, 1, 3, 7, 5, 1, 5, 7, 5, 1, DEBUG_GLYPH_END,
};

/* 'N' */
u8 x3_gDebugGlyphUpperN[12] = {
    7, /* advance */
    1, 7, 1, 1, 5, 7, 5, 1, 5, 7, DEBUG_GLYPH_END,
};

/* 'O' */
u8 x3_gDebugGlyphUpperO[20] = {
    7, /* advance */
    1, 2, 1, 6, 2, 7, 4, 7, 5, 6, 5, 2, 4, 1, 2, 1, 1, 2, DEBUG_GLYPH_END,
};

/* 'P' */
u8 x3_gDebugGlyphUpperP[18] = {
    7, /* advance */
    1, 7, 1, 1, 4, 1, 5, 2, 5, 3, 4, 4, 1, 4, 4, 4, DEBUG_GLYPH_END,
};

/* 'Q' */
u8 x3_gDebugGlyphUpperQ[28] = {
    7, /* advance */
    1, 2, 1, 6, 2, 7, 4, 7, 5, 6, 5, 2, 4, 1, 2, 1, 1, 2, GLYPH_BREAK, 3, 5, 5, 7, 3, 5, DEBUG_GLYPH_END,
};

/* 'R' */
u8 x3_gDebugGlyphUpperR[26] = {
    7, /* advance */
    1, 7, 1, 1, 4, 1, 5, 2, 5, 3, 4, 4, 1, 4, 4, 4, GLYPH_BREAK, 2, 4, 5, 7, 2, 4, DEBUG_GLYPH_END,
};

/* 'S' */
u8 x3_gDebugGlyphUpperS[28] = {
    7, /* advance */
    5, 2, 4, 1, 2, 1, 1, 2, 1, 3, 2, 4, 4, 4, 5, 5, 5, 6, 4, 7, 2, 7, 1, 6, 2, 7, DEBUG_GLYPH_END,
};

/* 'T' */
u8 x3_gDebugGlyphUpperT[12] = {
    7, /* advance */
    1, 1, 5, 1, 3, 1, 3, 7, 3, 1, DEBUG_GLYPH_END,
};

/* 'U' */
u8 x3_gDebugGlyphUpperU[16] = {
    7, /* advance */
    1, 1, 1, 6, 2, 7, 4, 7, 5, 6, 5, 1, 5, 6, DEBUG_GLYPH_END,
};

/* 'V' */
u8 x3_gDebugGlyphUpperV[10] = {
    7, /* advance */
    1, 1, 3, 7, 5, 1, 3, 7, DEBUG_GLYPH_END,
};

/* 'W' */
u8 x3_gDebugGlyphUpperW[14] = {
    7, /* advance */
    1, 1, 2, 7, 3, 1, 4, 7, 5, 1, 4, 7, DEBUG_GLYPH_END,
};

/* 'X' */
u8 x3_gDebugGlyphUpperX[16] = {
    7, /* advance */
    1, 1, 5, 7, 1, 1, GLYPH_BREAK, 1, 7, 5, 1, 1, 7, DEBUG_GLYPH_END,
};

/* 'Y' */
u8 x3_gDebugGlyphUpperY[14] = {
    7, /* advance */
    1, 1, 3, 4, 3, 7, 3, 4, 5, 1, 3, 4, DEBUG_GLYPH_END,
};

typedef struct DebugGlyphUpperZAndTable {
    u8 glyph[16];   /* 'Z', padded to the table's alignment */
    u8 *glyphs[36]; /* indexed by character code minus 48 (digits) or minus 55 (upper case) */
} DebugGlyphUpperZAndTable;

typedef struct DebugGlyphLowerZAndTable {
    u8 glyph[16];   /* 'z', padded to the table's alignment */
    u8 *glyphs[28]; /* indexed by character code minus 97; the last two entries are null */
} DebugGlyphLowerZAndTable;

DebugGlyphUpperZAndTable x3_gDebugGlyphUpperZAndTable = {
    {
        7, /* advance */
        1,
        1,
        5,
        1,
        1,
        7,
        5,
        7,
        1,
        7,
        DEBUG_GLYPH_END,
    },
    {
        x3_gDebugGlyphZero,   x3_gDebugGlyphOne,    x3_gDebugGlyphTwo,    x3_gDebugGlyphThree,
        x3_gDebugGlyphFour,   x3_gDebugGlyphFive,   x3_gDebugGlyphSix,    x3_gDebugGlyphSeven,
        x3_gDebugGlyphEight,  x3_gDebugGlyphNine,   x3_gDebugGlyphUpperA, x3_gDebugGlyphUpperB,
        x3_gDebugGlyphUpperC, x3_gDebugGlyphUpperD, x3_gDebugGlyphUpperE, x3_gDebugGlyphUpperF,
        x3_gDebugGlyphUpperG, x3_gDebugGlyphUpperH, x3_gDebugGlyphUpperI, x3_gDebugGlyphUpperJ,
        x3_gDebugGlyphUpperK, x3_gDebugGlyphUpperL, x3_gDebugGlyphUpperM, x3_gDebugGlyphUpperN,
        x3_gDebugGlyphUpperO, x3_gDebugGlyphUpperP, x3_gDebugGlyphUpperQ, x3_gDebugGlyphUpperR,
        x3_gDebugGlyphUpperS, x3_gDebugGlyphUpperT, x3_gDebugGlyphUpperU, x3_gDebugGlyphUpperV,
        x3_gDebugGlyphUpperW, x3_gDebugGlyphUpperX, x3_gDebugGlyphUpperY, x3_gDebugGlyphUpperZAndTable.glyph,
    },
};

/* 'a' */
u8 x3_gDebugGlyphLowerA[20] = {
    7, /* advance */
    2, 2, 4, 2, 5, 3, 5, 7, 2, 7, 1, 6, 1, 5, 2, 4, 5, 4, DEBUG_GLYPH_END,
};

/* 'b' */
u8 x3_gDebugGlyphLowerB[16] = {
    7, /* advance */
    1, 1, 1, 7, 4, 7, 5, 6, 5, 5, 4, 4, 1, 4, DEBUG_GLYPH_END,
};

/* 'c' */
u8 x3_gDebugGlyphLowerC[20] = {
    7, /* advance */
    5, 4, 4, 3, 2, 3, 1, 4, 1, 6, 2, 7, 4, 7, 5, 6, 4, 7, DEBUG_GLYPH_END,
};

/* 'd' */
u8 x3_gDebugGlyphLowerD[16] = {
    7, /* advance */
    5, 1, 5, 7, 2, 7, 1, 6, 1, 5, 2, 4, 5, 4, DEBUG_GLYPH_END,
};

/* 'e' */
u8 x3_gDebugGlyphLowerE[22] = {
    7, /* advance */
    1, 5, 5, 5, 5, 4, 4, 3, 2, 3, 1, 4, 1, 6, 2, 7, 5, 7, 2, 7, DEBUG_GLYPH_END,
};

/* 'f' */
u8 x3_gDebugGlyphLowerF[18] = {
    7, /* advance */
    5, 1, 4, 1, 3, 2, 3, 7, 3, 3, 1, 3, 5, 3, 4, 3, DEBUG_GLYPH_END,
};

/* 'g' */
u8 x3_gDebugGlyphLowerG[22] = {
    7, /* advance */
    2, 8, 4, 8, 5, 7, 5, 4, 4, 3, 2, 3, 1, 4, 1, 5, 2, 6, 5, 6, DEBUG_GLYPH_END,
};

/* 'h' */
u8 x3_gDebugGlyphLowerH[16] = {
    7, /* advance */
    1, 0, 1, 7, 1, 3, 4, 3, 5, 4, 5, 7, 5, 4, DEBUG_GLYPH_END,
};

/* 'i' */
u8 x3_gDebugGlyphLowerI[14] = {
    7, /* advance */
    3, 7, 3, 4, 3, 7, GLYPH_BREAK, 3, 2, 3, 1, DEBUG_GLYPH_END,
};

/* 'j' */
u8 x3_gDebugGlyphLowerJ[18] = {
    7, /* advance */
    1, 7, 2, 7, 3, 6, 3, 4, 3, 6, GLYPH_BREAK, 3, 2, 3, 1, DEBUG_GLYPH_END,
};

/* 'k' */
u8 x3_gDebugGlyphLowerK[30] = {
    7, /* advance */
    1, 1, 1, 7, 1, 5, 2, 5, 3, 4, 4, 4, 5, 3, 4, 4, GLYPH_BREAK, 2, 5, 3, 6, 4, 6, 5, 7, 4, 6, DEBUG_GLYPH_END,
};

/* 'l' */
u8 x3_gDebugGlyphLowerL[10] = {
    7, /* advance */
    3, 1, 3, 6, 4, 7, 3, 6, DEBUG_GLYPH_END,
};

/* 'm' */
u8 x3_gDebugGlyphLowerM[26] = {
    7, /* advance */
    1, 7, 1, 3, 2, 3, 3, 4, 4, 3, 5, 4, 5, 7, 5, 6, GLYPH_BREAK, 3, 4, 3, 7, 3, 4, DEBUG_GLYPH_END,
};

/* 'n' */
u8 x3_gDebugGlyphLowerN[14] = {
    7, /* advance */
    1, 7, 1, 3, 4, 3, 5, 4, 5, 7, 5, 4, DEBUG_GLYPH_END,
};

/* 'o' */
u8 x3_gDebugGlyphLowerO[20] = {
    7, /* advance */
    1, 6, 2, 7, 4, 7, 5, 6, 5, 4, 4, 3, 2, 3, 1, 4, 1, 6, DEBUG_GLYPH_END,
};

/* 'p' */
u8 x3_gDebugGlyphLowerP[16] = {
    7, /* advance */
    1, 8, 1, 3, 4, 3, 5, 4, 5, 5, 4, 6, 1, 6, DEBUG_GLYPH_END,
};

/* 'q' */
u8 x3_gDebugGlyphLowerQ[16] = {
    7, /* advance */
    5, 8, 5, 3, 2, 3, 1, 4, 1, 5, 2, 6, 5, 6, DEBUG_GLYPH_END,
};

/* 'r' */
u8 x3_gDebugGlyphLowerR[14] = {
    7, /* advance */
    1, 3, 1, 7, 1, 5, 3, 3, 5, 3, 3, 3, DEBUG_GLYPH_END,
};

/* 's' */
u8 x3_gDebugGlyphLowerS[20] = {
    7, /* advance */
    5, 3, 2, 3, 1, 4, 2, 5, 4, 5, 5, 6, 4, 7, 1, 7, 4, 7, DEBUG_GLYPH_END,
};

/* 't' */
u8 x3_gDebugGlyphLowerT[14] = {
    7, /* advance */
    3, 1, 3, 7, 3, 3, 1, 3, 5, 3, 1, 3, DEBUG_GLYPH_END,
};

/* 'u' */
u8 x3_gDebugGlyphLowerU[14] = {
    7, /* advance */
    1, 3, 1, 6, 2, 7, 5, 7, 5, 3, 5, 7, DEBUG_GLYPH_END,
};

/* 'v' */
u8 x3_gDebugGlyphLowerV[14] = {
    7, /* advance */
    1, 3, 1, 5, 3, 7, 5, 5, 5, 3, 5, 5, DEBUG_GLYPH_END,
};

/* 'w' */
u8 x3_gDebugGlyphLowerW[26] = {
    7, /* advance */
    1, 3, 1, 6, 2, 7, 3, 6, 4, 7, 5, 6, 5, 3, 5, 4, GLYPH_BREAK, 3, 3, 3, 6, 3, 3, DEBUG_GLYPH_END,
};

/* 'x' */
u8 x3_gDebugGlyphLowerX[16] = {
    7, /* advance */
    1, 3, 5, 7, 1, 3, GLYPH_BREAK, 1, 7, 5, 3, 1, 7, DEBUG_GLYPH_END,
};

/* 'y' */
u8 x3_gDebugGlyphLowerY[16] = {
    7, /* advance */
    1, 3, 3, 7, 5, 3, 3, 7, 2, 8, 1, 8, 2, 8, DEBUG_GLYPH_END,
};

DebugGlyphLowerZAndTable x3_gDebugGlyphLowerZAndTable = {
    {
        7, /* advance */
        1,
        3,
        5,
        3,
        4,
        4,
        1,
        7,
        5,
        7,
        1,
        7,
        DEBUG_GLYPH_END,
    },
    {
        x3_gDebugGlyphLowerA, x3_gDebugGlyphLowerB,
        x3_gDebugGlyphLowerC, x3_gDebugGlyphLowerD,
        x3_gDebugGlyphLowerE, x3_gDebugGlyphLowerF,
        x3_gDebugGlyphLowerG, x3_gDebugGlyphLowerH,
        x3_gDebugGlyphLowerI, x3_gDebugGlyphLowerJ,
        x3_gDebugGlyphLowerK, x3_gDebugGlyphLowerL,
        x3_gDebugGlyphLowerM, x3_gDebugGlyphLowerN,
        x3_gDebugGlyphLowerO, x3_gDebugGlyphLowerP,
        x3_gDebugGlyphLowerQ, x3_gDebugGlyphLowerR,
        x3_gDebugGlyphLowerS, x3_gDebugGlyphLowerT,
        x3_gDebugGlyphLowerU, x3_gDebugGlyphLowerV,
        x3_gDebugGlyphLowerW, x3_gDebugGlyphLowerX,
        x3_gDebugGlyphLowerY, x3_gDebugGlyphLowerZAndTable.glyph,
    },
};

void x3_nmlPacketGsInit(void);
void x3_xglDirectQueueSubmitRef(void);
void x3_xglDirectQueueDefer(int sendFlag, int key);

/* Draws one glyph of the debug text at (penX, penY) as one GS packet in the direct queue: submitted now when
 * flushNow is set, deferred otherwise. Returns the advance: the glyph's first byte, 7 for a space, 0 for a
 * character without a glyph. */
u8 x3_debugDrawChar(u8 character, int penX, int penY, float scale, u32 color, u32 z, int flushNow) {
    u8 advance = 0;
    u8 *glyph = 0;
    int charCode = character;

    if (charCode >= 48 && charCode < 58) {
        glyph = x3_gDebugGlyphUpperZAndTable.glyphs[charCode - 48];
    } else if (charCode >= 65 && charCode < 91) {
        glyph = x3_gDebugGlyphUpperZAndTable.glyphs[charCode - 55];
    } else if (charCode >= 97 && charCode < 123) {
        glyph = x3_gDebugGlyphLowerZAndTable.glyphs[charCode - 97];
    } else if (charCode == 46) {
        glyph = x3_gDebugGlyphPeriod;
    } else if (charCode == 47) {
        glyph = x3_gDebugGlyphSlash;
    } else if (charCode == 95) {
        glyph = x3_gDebugGlyphUnderscore;
    } else if (charCode == 40) {
        glyph = x3_gDebugGlyphParenOpen;
    } else if (charCode == 41) {
        glyph = x3_gDebugGlyphParenClose;
    } else if (charCode == 32) {
        return 7;
    }
    if (glyph == 0) {
        return advance;
    }
    advance = *glyph++;

    if (flushNow != 0) {
        u64 *cursor;

        x3_nmlPacketGsInit();
        cursor = queueBegin();
        {
            u64 *packetStart = cursor;
            cursor[0] = 0x50000;
            cursor[1] = 0x47;
            cursor += 2;
            GS_PUT(cursor, GS_ZBUF_1, GS_SET_ZBUF(gRenderDepthBase[0], 1, 0));
            GS_PUT(cursor, GS_RGBAQ,
                   GS_SET_RGBAQ(color & 0xFF, (color >> 8) & 0xFF, (color >> 16) & 0xFF, color >> 24, 0x3F800000));
            GS_PUT(cursor, GS_PRIM, 2);
            while (*glyph != DEBUG_GLYPH_END) {
                if (*glyph == DEBUG_GLYPH_STROKE_BREAK) {
                    GS_PUT(cursor, GS_PRIM, 2);
                } else {
                    GS_PUT(cursor, GS_XYZF2,
                           GS_SET_XYZ((penX + (int)(scale * (float)glyph[0]) + 0x700) << 4,
                                      (penY + (int)(scale * (float)glyph[1]) + 0x720) << 4, z));
                }
                glyph += 2;
            }
            queueCommit(cursor, packetStart);
        }
        x3_xglDirectQueueSubmitRef();
    } else {
        u64 *cursor;

        x3_nmlPacketGsInit();
        cursor = queueBegin();
        {
            u64 *packetStart = cursor;
            cursor[0] = 0x50000;
            cursor[1] = 0x47;
            cursor += 2;
            GS_PUT(cursor, GS_ZBUF_1, GS_SET_ZBUF(gRenderDepthBase[0], 1, 0));
            GS_PUT(cursor, GS_RGBAQ,
                   GS_SET_RGBAQ(color & 0xFF, (color >> 8) & 0xFF, (color >> 16) & 0xFF, color >> 24, 0x3F800000));
            GS_PUT(cursor, GS_PRIM, 2);
            while (*glyph != DEBUG_GLYPH_END) {
                if (*glyph == DEBUG_GLYPH_STROKE_BREAK) {
                    GS_PUT(cursor, GS_PRIM, 2);
                } else {
                    GS_PUT(cursor, GS_XYZF2,
                           GS_SET_XYZ((penX + (int)(scale * (float)glyph[0]) + 0x700) << 4,
                                      (penY + (int)(scale * (float)glyph[1]) + 0x720) << 4, z));
                }
                glyph += 2;
            }
            queueCommit(cursor, packetStart);
        }
        x3_xglDirectQueueDefer(0, 10);
    }
    return advance;
}

u8 x3_debugDrawChar(u8 ch, int x, int y, float scale, u32 color, u32 z, int flush);

/* Draws text from x: each character goes to debugDrawChar at x plus the width so far times weight;
 * returns the total width. strlen (the length of text) is called again on every pass. */
s32 x3_debugDrawString(const char *text, s32 x, s32 y, f32 weight, s32 color, s32 depth, s32 flushNow) {
    unsigned int i;
    s32 width;

    width = 0;
    for (i = 0; i < strlen(text); i++) {
        width += x3_debugDrawChar(text[i], (f32)x + width * weight, y, weight, color, depth, flushNow);
    }
    return width;
}

/* debugDrawString with a shadow: the text is drawn first at x + 1, y + 1 in color 0, then at x, y in color;
 * returns the width of the second pass. */
s32 x3_debugDrawStringShadow(const char *text, s32 x, s32 y, f32 weight, s32 color, s32 depth, s32 flushNow) {
    unsigned int i;
    s32 width;

    width = 0;
    for (i = 0; i < strlen(text); i++) {
        width += x3_debugDrawChar(text[i], (f32)(x + 1) + width * weight, y + 1, weight, 0, depth, flushNow);
    }
    width = 0;
    for (i = 0; i < strlen(text); i++) {
        width += x3_debugDrawChar(text[i], (f32)x + width * weight, y, weight, color, depth, flushNow);
    }
    return width;
}

/* Debug text color, scale (weight) and depth set by debugDrawStyleSet. */
s32 x3_gDebugTextColor = -1;
f32 x3_gDebugTextScale = 1.0f;
s32 x3_gDebugTextDepth = 0xFFFFFF;
/* Not debug text: the light change flag that the model library tests in pxyFlush; it is defined in this file although
 * it is not debug text. */
s32 x3_gPxyLightDirtyFlag = 0;

/* Stores the color, scale (weight) and depth that debugDrawPrintf draws its text with, in gDebugTextColor,
 * gDebugTextScale and gDebugTextDepth. */
void x3_debugDrawStyleSet(s32 color, s32 depth, f32 weight) {
    x3_gDebugTextColor = color;
    x3_gDebugTextScale = weight;
    x3_gDebugTextDepth = depth;
}


#define DEBUG_TEXT_BUFFER_SIZE 0x200

/* printf-style front end of debugDrawString: formats into a local buffer and draws it at x, y with the
 * color, scale and depth debugDrawStyleSet stored (flushNow 1). */
void x3_debugDrawPrintf(s32 x, s32 y, const char *format, ...) {
    char text[DEBUG_TEXT_BUFFER_SIZE];
    va_list formatArgs;

    va_start(formatArgs, format);
    vsprintf(text, format, formatArgs);
    x3_debugDrawString(text, x, y, x3_gDebugTextScale, x3_gDebugTextColor, x3_gDebugTextDepth, 1);
}
