#include "common.h"
#include <stdint.h>
#include "shared.h"
#include "main/gameLoop.h"
#include "main/runtime.h"
#include "main/sound_driver.h"
#include "main/xgl_pad.h"
#include "main/control_entry.h"
#include "main/xgl_font.h"
#include "main/gameLoopRuntime.h"
#include "main/soundCue.h"

/* No header owns the C library prototypes used here. */

extern const char *x3_gDebugSaveWordHalfNames[];
extern const char x3_gDebugCursorString[];
extern char x3_gDebugSeMenuName[];
extern char x3_gDebugUmnModeName[];
extern s32 x3_gDebugSaveWordRow;
extern s32 x3_gDebugSaveWordHalf;
extern s32 x3_gDebugSaveWordBitIndex;
extern PadRecord x3_PadData[];
/* Callees and scaffold symbols used by the debug menus (defined elsewhere). */
void x3_xglPacketSetSendMode(s32 sendMode);
extern s32 x3_gDebugBitmapIndex;
extern s32 x3_gDebugBitmapSecondIndex;
extern s32 x3_gDebugLoopFlagCursor;
extern s32 x3_gDebugFootSeRow;
extern s32 x3_gDebugFootSeBank;
extern s32 x3_gDebugFootSeNum;
extern Vector4 x3_gDebugSeOrigin; /* (0, 0, 0, 1) */
extern s32 x3_gDebugSeRow;
extern s32 x3_gDebugSeBank;
extern s32 x3_gDebugSeIndex;
extern short x3_gDebugSeBankBaseIds[];
extern const char *x3_gDebugSeBankNames[];
extern s32 x3_gDebugSaveByteIndex;

/* Control codes in front of every debug menu line. */
#define DEBUG_FONT_PREFIX "\022\010\020"
/* Pages of the top-level debug menu. */
#define DEBUG_MENU_PAGE_COUNT 9
/* The loop flag menu edits bits 16..28 of the loop flags word 1. */
#define DEBUG_LOOP_FLAG_COUNT 13
#define DEBUG_LOOP_FLAG_FIRST_MASK 0x10000
#define DEBUG_LOOP_FLAG_SEND_MODE_BIT 28
/* Index ranges of the bit, byte and mode-bit editors (all powers of two, used as wrap masks). */
#define DEBUG_BITMAP_INDEX_MASK 0x3FF
#define SAVE_FLAG_BYTE_INDEX_MASK 0x1F
#define DEBUG_MODE_BIT_INDEX_MASK 0x7FF
/* Inventory editor (page "Item"): one row per inventory category, followed by the GOLD (money) row. */
#define DEBUG_INVENTORY_KIND_COUNT 9
#define DEBUG_INVENTORY_COUNT_LIMIT 100
#define DEBUG_GOLD_LIMIT 100000000

/* Hex dump: an optional title line, then 16 bytes per line as hex (with a gap after bytes 7 and 15) and the
 * same bytes as text ('.' for non-printable). A line count <= 0 dumps 16 lines. */

void x3_debugHexDump(const u8 *dumpAddress, s32 lineCount, const char *title) {
    s32 line;
    s32 i;
    const u8 *hexCursor;
    const u8 *asciiCursor;

    if (lineCount <= 0) {
        lineCount = 16;
    }
    if (title != 0) {
        printf("%s\n", title);
    }
    if (dumpAddress == 0) {
        printf("[NULL]\n");
        return;
    }
    for (line = 0; line < lineCount; line++) {
        printf("$%08X: ", (unsigned int)(uintptr_t)dumpAddress);
        hexCursor = dumpAddress;
        asciiCursor = dumpAddress;
        for (i = 0; i < 16; i++) {
            printf("%02X ", *hexCursor++);
            if (i == 7 || i == 15) {
                printf(" ");
            }
        }
        for (i = 15; i >= 0; i--) {
            /* the byte is read twice (test, then value), as in the original */
            printf("%c", (*asciiCursor >= 0x20 && *asciiCursor < 0x7F) ? *asciiCursor : '.');
            asciiCursor++;
        }
        printf("\n");
        dumpAddress += 16;
    }
}

/* Prints a vector: its address, then its four components as text. */
void x3_debugPrintVector(const float *vector) {
    printf("Vector [$%08X]\n", (unsigned int)(uintptr_t)vector);
    printf("%.2f/%.2f/%.2f/%.2f\n", vector[0], vector[1], vector[2], vector[3]);
}

/* Prints a 4x4 matrix: its address, then one line per row. */
void x3_debugPrintMatrix(const float *matrix) {
    printf("Matrix [$%08X]\n", (unsigned int)(uintptr_t)matrix);
    printf("%.2f/%.2f/%.2f/%.2f\n", matrix[0], matrix[1], matrix[2], matrix[3]);
    printf("%.2f/%.2f/%.2f/%.2f\n", matrix[4], matrix[5], matrix[6], matrix[7]);
    printf("%.2f/%.2f/%.2f/%.2f\n", matrix[8], matrix[9], matrix[10], matrix[11]);
    printf("%.2f/%.2f/%.2f/%.2f\n", matrix[12], matrix[13], matrix[14], matrix[15]);
}

extern s32 x3_gDebugTopMenuPage;
extern const char *x3_gDebugMenuPageNames[];
void x3_debugSaveWordEditor(void);
void x3_debugLoopFlagMenu(void);
void x3_debugStateIndexEditor(void);
void x3_debugBitmapEditor(void);
void x3_debugSaveByteEditor(void);
void x3_debugBitmapSecondEditor(void);
void x3_debugInventoryEditor(void);
void x3_debugSeTester(void);
void x3_debugFootSeTester(void);

/* Page names of the debug menu (the SE entry is the sdata string below); the NULL ends the list. */
const char *x3_gDebugMenuPageNames[] = {
    "CF Debug Flags", "Scenario", "1bit", "8bit", "Enemy", "Tresure", "Item", x3_gDebugSeMenuName, "FootSE", 0,
};

/* Top-level debug menu loop: L1/R1 select the page (wrapping), the page title is shown and the page
 * handler runs every frame; holding L2 and pressing L3 leaves the menu. */
void x3_debugMenuLoop(void) {
    void (*menu[DEBUG_MENU_PAGE_COUNT])(void) = {x3_debugLoopFlagMenu,    x3_debugStateIndexEditor, x3_debugBitmapEditor,
                                                 x3_debugSaveByteEditor,  x3_debugSaveWordEditor,   x3_debugBitmapSecondEditor,
                                                 x3_debugInventoryEditor, x3_debugSeTester,         x3_debugFootSeTester};
    char textBuffer[32];
    /* Pad halfwords are read once per frame into unsigned locals (matches the original register use). */
    unsigned held, pressed;
    while (1) {
        x3_xglSleep();
        held = x3_PadData[0].held;
        pressed = x3_PadData[0].pressed;
        if ((held & PAD_L2) && (pressed & PAD_L3)) {
            break;
        }
        if (pressed & PAD_L1) {
            x3_gDebugTopMenuPage = (x3_gDebugTopMenuPage != 0) ? x3_gDebugTopMenuPage - 1 : DEBUG_MENU_PAGE_COUNT - 1;
        }
        if (pressed & PAD_R1) {
            x3_gDebugTopMenuPage = (x3_gDebugTopMenuPage == DEBUG_MENU_PAGE_COUNT - 1) ? 0 : x3_gDebugTopMenuPage + 1;
        }
        sprintf(textBuffer, DEBUG_FONT_PREFIX "%s", x3_gDebugMenuPageNames[x3_gDebugTopMenuPage]);
        x3_xglFontDebugPrintf(0x10, 0x8, textBuffer);
        menu[x3_gDebugTopMenuPage]();
    }
    x3_xglSleep();
}

extern const char *x3_gDebugLoopFlagNames[];
/* Loop flag names, one per flag; the NULL ends the list. */
const char *x3_gDebugLoopFlagNames[] = {
    "DISPUID:   ", "DISPFLAG:  ", "NOPRELOAD: ", "DISPPERF:  ", "FASTMOVE:  ", "60FPS:     ", "DEBUGPAUSE:",
    "NOEFPACK:  ", "NOLCHANGE: ", "NOENCOUNT: ", "MIZUGI:    ", "HAKASE:    ", "PKTOVER:   ", 0,
};

/* The cursor string of the debug menus: the font control codes and a '>'. */
const char x3_gDebugCursorString[8] = "\022\010\020>";

/* Debug flag menu: UP/DOWN move the cursor over the 13 flags (wrapping), TRIANGLE/CROSS toggle the selected
 * flag, which lives in bits 16..28 of the loop flags word 1. The flags are listed with their state, and bit
 * 28 of the word drives the packet send mode. */
void x3_debugLoopFlagMenu(void) {
    s32 buttons;
    s32 i;
    s32 mask; /* one flag-bit mask variable shared by the toggle and the listing (its register follows) */
    char textBuffer[32];

    buttons = x3_PadData[0].repeated | x3_PadData[0].groupRepeated;
    if (buttons & PAD_UP) {
        /* 64-bit limits: the original compares against long variables (codegen-forcing: gives the xori/li+xor
         * compare). The other menus below limit their cursors the same way. */
        x3_s64 minLimit = 0, maxLimit = DEBUG_LOOP_FLAG_COUNT - 1;
        x3_gDebugLoopFlagCursor = (x3_gDebugLoopFlagCursor != minLimit) ? x3_gDebugLoopFlagCursor - 1 : maxLimit;
    }
    if (buttons & PAD_DOWN) {
        x3_s64 minLimit = 0, maxLimit = DEBUG_LOOP_FLAG_COUNT - 1;
        x3_gDebugLoopFlagCursor = (x3_gDebugLoopFlagCursor == maxLimit) ? minLimit : x3_gDebugLoopFlagCursor + 1;
    }
    if (buttons & (PAD_TRIANGLE | PAD_CROSS)) {
        mask = DEBUG_LOOP_FLAG_FIRST_MASK << x3_gDebugLoopFlagCursor;
        GAME_LOOP_BLOCK->subFlags ^= mask;
    }
    sprintf(textBuffer, x3_gDebugCursorString);
    x3_xglFontDebugPrintf(0x8, x3_gDebugLoopFlagCursor * 8 + 0x18, textBuffer);
    for (i = 0; i < DEBUG_LOOP_FLAG_COUNT; i++) {
        mask = DEBUG_LOOP_FLAG_FIRST_MASK << i;
        sprintf(textBuffer, DEBUG_FONT_PREFIX "%s %d", x3_gDebugLoopFlagNames[i], (GAME_LOOP_BLOCK->subFlags & mask) != 0);
        x3_xglFontDebugPrintf(0x10, i * 8 + 0x18, textBuffer);
    }
    x3_xglPacketSetSendMode((GAME_LOOP_BLOCK->subFlags >> DEBUG_LOOP_FLAG_SEND_MODE_BIT) & 1);
}

#define SAVE_STATE_DIGIT_COUNT 8 /* the state index as hex digits */
#define HEX_DIGIT_BITS 4
#define HEX_DIGIT_MASK 0xF
extern s32 x3_gDebugStateDigitCursor;
/* Save state index editor: the index is shown as 8 hex digits. LEFT/RIGHT move the digit cursor (wrapping over
 * the 8 digits, counted from the lowest), TRIANGLE/CROSS step the selected digit by +1/-1 (wrapping within the
 * digit) and store the index back. */
void x3_debugStateIndexEditor(void) {
    s32 buttons;
    s32 hit; /* one test variable shared by the LEFT and the edit tests (required to match) */
    s32 storyProgress;
    s32 shift;
    s32 digit;
    s32 keep;
    char textBuffer[32];

    buttons = x3_PadData[0].repeated | x3_PadData[0].groupRepeated;
    hit = buttons & PAD_LEFT;
    if (hit) {
        x3_gDebugStateDigitCursor++;
        x3_gDebugStateDigitCursor &= SAVE_STATE_DIGIT_COUNT - 1;
    }
    if (buttons & PAD_RIGHT) {
        x3_gDebugStateDigitCursor--;
        x3_gDebugStateDigitCursor &= SAVE_STATE_DIGIT_COUNT - 1;
    }
    storyProgress = x3_storyProgressGet();
    shift = x3_gDebugStateDigitCursor * HEX_DIGIT_BITS;
    digit = (storyProgress >> shift) & HEX_DIGIT_MASK;
    if (buttons & PAD_TRIANGLE) {
        digit++;
    } else {
        digit--;
    }
    digit &= HEX_DIGIT_MASK;
    keep = storyProgress & ~(HEX_DIGIT_MASK << shift);
    hit = buttons & (PAD_TRIANGLE | PAD_CROSS);
    if (hit) {
        digit <<= shift;
        storyProgress = keep | digit;
        x3_storyProgressSet(storyProgress);
    }
    sprintf(textBuffer, DEBUG_FONT_PREFIX "%08X", storyProgress);
    x3_xglFontDebugPrintf(0x10, 0x18, textBuffer);
    sprintf(textBuffer, DEBUG_FONT_PREFIX "^");
    x3_xglFontDebugPrintf(0x10 + (SAVE_STATE_DIGIT_COUNT - 1 - x3_gDebugStateDigitCursor) * 4, 0x20, textBuffer);
}

/* One-bit flag editor over the first bitmap: LEFT/RIGHT move the bit index (SQUARE held: steps of ten),
 * TRIANGLE/CROSS toggle the bit, and the index and the bit value are shown. */
void x3_debugBitmapEditor(void) {
    PadRecord *pad = x3_PadData;
    s32 buttons;
    s32 groupRepeated;
    s32 held;
    s32 buttonDelta;
    s32 bit;
    char textBuffer[32];

    /* separate load: groupRepeated goes through its own local, unlike the byte editor below (required to match) */
    groupRepeated = pad->groupRepeated;
    buttons = pad->repeated | groupRepeated;
    held = pad->held;
    buttonDelta = 0;
    if (buttons & (PAD_LEFT | PAD_RIGHT)) {
        if (buttons & PAD_LEFT) {
            buttonDelta = (held & PAD_SQUARE) ? -10 : -1;
        }
        if (buttons & PAD_RIGHT) {
            buttonDelta = (held & PAD_SQUARE) ? 10 : 1;
        }
        x3_gDebugBitmapIndex = (x3_gDebugBitmapIndex + buttonDelta) & DEBUG_BITMAP_INDEX_MASK;
    }
    bit = x3_bitmapTestBit(x3_gDebugBitmapIndex);
    if (buttons & (PAD_TRIANGLE | PAD_CROSS)) {
        bit = 1 - bit;
        x3_bitmapSetBit(x3_gDebugBitmapIndex, bit);
    }
    sprintf(textBuffer, DEBUG_FONT_PREFIX "#%04d: %d", x3_gDebugBitmapIndex, bit);
    x3_xglFontDebugPrintf(0x10, 0x18, textBuffer);
}

/* Byte-flag editor over the save flag bytes: LEFT/RIGHT move the byte index (0..0x1F), CROSS/TRIANGLE
 * step the value by -1/+1, SQUARE/CIRCLE by -10/+10, and the value is stored back every frame. */
void x3_debugSaveByteEditor(void) {
    PadRecord *pad = x3_PadData;
    s32 buttons;
    s32 saveFlagValue;
    char textBuffer[32];

    buttons = pad->repeated | pad->groupRepeated;
    if (buttons & PAD_LEFT) {
        x3_gDebugSaveByteIndex--;
        x3_gDebugSaveByteIndex &= SAVE_FLAG_BYTE_INDEX_MASK;
    }
    if (buttons & PAD_RIGHT) {
        x3_gDebugSaveByteIndex++;
        x3_gDebugSaveByteIndex &= SAVE_FLAG_BYTE_INDEX_MASK;
    }
    saveFlagValue = x3_saveFlagByteGet(x3_gDebugSaveByteIndex);
    if (buttons & PAD_TRIANGLE) {
        saveFlagValue++;
        saveFlagValue &= 0xFF;
    }
    if (buttons & PAD_CROSS) {
        saveFlagValue--;
        saveFlagValue &= 0xFF;
    }
    if (buttons & PAD_SQUARE) {
        saveFlagValue = (saveFlagValue - 10) & 0xFF;
    }
    if (buttons & PAD_CIRCLE) {
        saveFlagValue = (saveFlagValue + 10) & 0xFF;
    }
    x3_saveFlagByteSet(x3_gDebugSaveByteIndex, saveFlagValue);
    sprintf(textBuffer, DEBUG_FONT_PREFIX "#%02d: %03d", x3_gDebugSaveByteIndex, saveFlagValue);
    x3_xglFontDebugPrintf(0x10, 0x18, textBuffer);
}

/* Names of the two halves of the save word table (MODE flag of the "Enemy" page). */
const char *x3_gDebugSaveWordHalfNames[] = {"NORMAL", x3_gDebugUmnModeName};

/* Save word table editor (page "Enemy"): UP/DOWN pick the row (row 0: the MODE flag
 * that selects the lower or upper half of the table, row 1: the bit index). LEFT/RIGHT change the selected value
 * (the MODE flag toggles; the bit index steps by 1, or by 10 with SQUARE held), and TRIANGLE/CROSS toggle the bit
 * on row 1. The MODE name, the index and the bit value are shown. */
void x3_debugSaveWordEditor(void) {
    unsigned int singleStep;
    PadRecord *pad = x3_PadData;
    char menuTextBuffer[32];
    s32 menuButtons;
    s32 heldButtons;
    s32 indexDelta;
    s32 bit;
    s32 newRow;
    s32 newHalf;
    s32 newWordBitIndex;

    heldButtons = pad->held;
    menuButtons = pad->repeated | pad->groupRepeated;
    indexDelta = 0;
    if (menuButtons & (PAD_UP | PAD_DOWN)) {
        newRow = 1 - x3_gDebugSaveWordRow;
        x3_gDebugSaveWordRow = newRow;
    }
    bit = x3_saveWordTestBit(x3_gDebugSaveWordBitIndex, x3_gDebugSaveWordHalf);
    switch (x3_gDebugSaveWordRow) {
    case 0:
        if (menuButtons & (PAD_LEFT | PAD_RIGHT | PAD_TRIANGLE | PAD_CROSS)) {
            newHalf = 1 - x3_gDebugSaveWordHalf;
            x3_gDebugSaveWordHalf = newHalf;
        }
        break;

    case 1:
        if (menuButtons & (PAD_LEFT | PAD_RIGHT)) {
            if (menuButtons & PAD_LEFT) {
                /* Codegen-forcing: a literal -1 here, and a literal 1 in the PAD_RIGHT branch below, do not match;
                 * gDebugSaveWordRow (the row) is 1 in this case, so it supplies the step of one. */
                singleStep = 1;
                indexDelta = (!(heldButtons & PAD_SQUARE)) ? (-singleStep) : (-10);
            }
            if (menuButtons & PAD_RIGHT) {
                indexDelta = (!(heldButtons & PAD_SQUARE)) ? (x3_gDebugSaveWordRow) : (10);
            }
            newWordBitIndex = (x3_gDebugSaveWordBitIndex + indexDelta) & DEBUG_MODE_BIT_INDEX_MASK;
            x3_gDebugSaveWordBitIndex = newWordBitIndex;
        }
        if (menuButtons & (PAD_TRIANGLE | PAD_CROSS)) {
            bit = 1 - x3_saveWordTestBit(x3_gDebugSaveWordBitIndex, x3_gDebugSaveWordHalf);
            x3_saveWordSetBit(x3_gDebugSaveWordBitIndex, x3_gDebugSaveWordHalf, bit);
        }
        break;
    }

    sprintf(menuTextBuffer, x3_gDebugCursorString);
    x3_xglFontDebugPrintf(8, (x3_gDebugSaveWordRow * 8) + 0x18, menuTextBuffer);
    sprintf(menuTextBuffer, DEBUG_FONT_PREFIX "MODE: %s", x3_gDebugSaveWordHalfNames[x3_gDebugSaveWordHalf]);
    x3_xglFontDebugPrintf(0x10, 0x18, menuTextBuffer);
    sprintf(menuTextBuffer, DEBUG_FONT_PREFIX "#%04d: %d", x3_gDebugSaveWordBitIndex, bit);
    x3_xglFontDebugPrintf(0x10, 0x20, menuTextBuffer);
}

/* Same editor over the second bitmap: LEFT/RIGHT move the bit index (SQUARE held: steps of ten),
 * TRIANGLE/CROSS toggle the bit, and the index and the bit value are shown. */
void x3_debugBitmapSecondEditor(void) {
    PadRecord *pad = x3_PadData;
    s32 buttons;
    s32 groupRepeated;
    s32 held;
    s32 buttonDelta;
    s32 bit;
    char textBuffer[32];

    /* separate load: groupRepeated goes through its own local, unlike the byte editor below (required to match) */
    groupRepeated = pad->groupRepeated;
    buttons = pad->repeated | groupRepeated;
    held = pad->held;
    buttonDelta = 0;
    if (buttons & (PAD_LEFT | PAD_RIGHT)) {
        if (buttons & PAD_LEFT) {
            buttonDelta = (held & PAD_SQUARE) ? -10 : -1;
        }
        if (buttons & PAD_RIGHT) {
            buttonDelta = (held & PAD_SQUARE) ? 10 : 1;
        }
        x3_gDebugBitmapSecondIndex = (x3_gDebugBitmapSecondIndex + buttonDelta) & DEBUG_BITMAP_INDEX_MASK;
    }
    bit = x3_bitmapSecondTestBit(x3_gDebugBitmapSecondIndex);
    if (buttons & (PAD_TRIANGLE | PAD_CROSS)) {
        bit = 1 - bit;
        x3_bitmapSecondSetBit(x3_gDebugBitmapSecondIndex, bit);
    }
    sprintf(textBuffer, DEBUG_FONT_PREFIX "#%04d: %d", x3_gDebugBitmapSecondIndex, bit);
    x3_xglFontDebugPrintf(0x10, 0x18, textBuffer);
}

extern s32 x3_gDebugInventoryRow;
extern s32 x3_gDebugInventoryItemIndex[];
extern const char *x3_gDebugInventoryKindNames[];
/* Category names of the inventory editor (the GOLD entry is its money line). */
const char *x3_gDebugInventoryKindNames[] = {
    "ITEM  ", "WEAPON", "ARMOR ", "ACC   ", "FRAME ", "ENERGY", "CPU   ", "DISK  ", "EVENT ", "GOLD",
};

/* Item index chosen for each inventory category. */
s32 x3_gDebugInventoryItemIndex[10] = {0};

/* Inventory editor: UP/DOWN pick a row (9 inventory categories and GOLD), LEFT/RIGHT step the row's item index
 * (wrapping at 192), and TRIANGLE/CROSS/SQUARE/CIRCLE change the item count by +1/-1/-10/+10 (GOLD: +-1 and
 * +-1000). It reads and writes inventory counts only. */
void x3_debugInventoryEditor(void) {
    s32 buttons;
    s32 itemIndex;
    s32 buttonDelta;
    s32 editedCount;
    s32 i;
    char textBuffer[32];

    buttons = x3_PadData[0].repeated | x3_PadData[0].groupRepeated;
    if (buttons & PAD_UP) {
        x3_s64 minLimit = 0, maxLimit = DEBUG_INVENTORY_KIND_COUNT;
        x3_gDebugInventoryRow = (x3_gDebugInventoryRow != minLimit) ? x3_gDebugInventoryRow - 1 : maxLimit;
    }
    if (buttons & PAD_DOWN) {
        x3_s64 minLimit = 0, maxLimit = DEBUG_INVENTORY_KIND_COUNT;
        x3_gDebugInventoryRow = (x3_gDebugInventoryRow == maxLimit) ? minLimit : x3_gDebugInventoryRow + 1;
    }
    itemIndex = x3_gDebugInventoryItemIndex[x3_gDebugInventoryRow];
    if (buttons & (PAD_LEFT | PAD_RIGHT)) {
        buttonDelta = (buttons & PAD_LEFT) ? -1 : 0;
        if (buttons & PAD_RIGHT) {
            buttonDelta = 1;
        }
        itemIndex += buttonDelta;
        if (itemIndex < 0) {
            itemIndex += INVENTORY_CATEGORY_CAPACITY;
        }
        if (itemIndex >= INVENTORY_CATEGORY_CAPACITY) {
            itemIndex -= INVENTORY_CATEGORY_CAPACITY;
        }
        x3_gDebugInventoryItemIndex[x3_gDebugInventoryRow] = itemIndex;
    }
    if (x3_gDebugInventoryRow < DEBUG_INVENTORY_KIND_COUNT) {
        editedCount = x3_itemCountGet(x3_gDebugInventoryRow, itemIndex);
        buttonDelta = 0;
        if (buttons & PAD_TRIANGLE) {
            buttonDelta = 1;
        }
        if (buttons & PAD_CROSS) {
            buttonDelta = -1;
        }
        if (buttons & PAD_SQUARE) {
            buttonDelta = -10;
        }
        if (buttons & PAD_CIRCLE) {
            buttonDelta = 10;
        }
        editedCount += buttonDelta;
        if (editedCount < 0) {
            editedCount += DEBUG_INVENTORY_COUNT_LIMIT;
        }
        if (editedCount >= DEBUG_INVENTORY_COUNT_LIMIT) {
            editedCount -= DEBUG_INVENTORY_COUNT_LIMIT;
        }
        if (buttonDelta != 0) {
            x3_itemCountSet(x3_gDebugInventoryRow, itemIndex, editedCount);
        }
    } else {
        editedCount = x3_itemCountGet(INVENTORY_KIND_MONEY, 0);
        buttonDelta = 0;
        if (buttons & PAD_TRIANGLE) {
            buttonDelta = 1;
        }
        if (buttons & PAD_CROSS) {
            buttonDelta = -1;
        }
        if (buttons & PAD_SQUARE) {
            buttonDelta = -1000;
        }
        if (buttons & PAD_CIRCLE) {
            buttonDelta = 1000;
        }
        editedCount += buttonDelta;
        if (editedCount < 0) {
            editedCount += DEBUG_GOLD_LIMIT;
        }
        if (editedCount > DEBUG_GOLD_LIMIT - 1) {
            editedCount -= DEBUG_GOLD_LIMIT;
        }
        if (buttonDelta != 0) {
            x3_itemCountSet(INVENTORY_KIND_MONEY, 0, editedCount);
        }
    }
    sprintf(textBuffer, x3_gDebugCursorString);
    x3_xglFontDebugPrintf(0x8, x3_gDebugInventoryRow * 8 + 0x18, textBuffer);
    for (i = 0; i < DEBUG_INVENTORY_KIND_COUNT; i++) {
        sprintf(textBuffer, DEBUG_FONT_PREFIX "%s #%03d: %2d", x3_gDebugInventoryKindNames[i], x3_gDebugInventoryItemIndex[i],
                x3_itemCountGet(i, x3_gDebugInventoryItemIndex[i]));
        x3_xglFontDebugPrintf(0x10, i * 8 + 0x18, textBuffer);
    }
    /* i is now DEBUG_INVENTORY_KIND_COUNT: the name entry of the GOLD row. */
    sprintf(textBuffer, DEBUG_FONT_PREFIX "%s:  %8d", x3_gDebugInventoryKindNames[i],
            x3_itemCountGet(INVENTORY_KIND_MONEY, 0));
    x3_xglFontDebugPrintf(0x10, 0x60, textBuffer);
}

/* Sound id base of each SE tester bank: debugSeTester adds the index to it. */
short x3_gDebugSeBankBaseIds[] = {1, 64, 90, 96, 128, 160, 175, 185, 201, 236, 0, 0};

/* Map names of the SE tester banks; the NULLs pad the list. */
const char *x3_gDebugSeBankNames[] = {
    "SYSTEM", "FOOT", "BREAK", "MAP_M", "MAP_BG", "MAP00_M", "MAP00_BG", "MAP00_FOOT", "MAP00", "MAP00b", 0, 0,
};

/* Sound effect tester: UP/DOWN pick the page (bank or index), LEFT/RIGHT step the selected value, CIRCLE plays
 * the voice for the bank base plus index, and CROSS runs the sound reset. */
void x3_debugSeTester(void) {
    s32 buttons;
    char textBuffer[32];

    buttons = x3_PadData[0].repeated | x3_PadData[0].groupRepeated;
    if (buttons & (PAD_UP | PAD_DOWN)) {
        x3_gDebugSeRow = (x3_gDebugSeRow + 1) & 1;
    }
    if (buttons & PAD_LEFT) {
        if (x3_gDebugSeRow == 0) {
            /* 64-bit limits: the original compares against long variables (gives the original compare/select code) */
            x3_s64 minLimit = 0, maxLimit = 9;
            x3_gDebugSeBank = (minLimit < x3_gDebugSeBank) ? x3_gDebugSeBank - 1 : maxLimit;
        } else {
            x3_s64 minLimit = 0, maxLimit = 99;
            x3_gDebugSeIndex = (minLimit < x3_gDebugSeIndex) ? x3_gDebugSeIndex - 1 : maxLimit;
        }
    }
    if (buttons & PAD_RIGHT) {
        if (x3_gDebugSeRow == 0) {
            x3_s64 minLimit = 0, maxLimit = 9;
            x3_gDebugSeBank = (x3_gDebugSeBank < maxLimit) ? x3_gDebugSeBank + 1 : minLimit;
        } else {
            x3_s64 minLimit = 0, maxLimit = 99;
            x3_gDebugSeIndex = (x3_gDebugSeIndex < maxLimit) ? x3_gDebugSeIndex + 1 : minLimit;
        }
    }
    if (buttons & PAD_CIRCLE) {
        x3_seVoiceStartDefault(x3_gDebugSeBankBaseIds[x3_gDebugSeBank] + x3_gDebugSeIndex);
    }
    if (buttons & PAD_CROSS) {
        x3_soundChannelsReset();
    }
    sprintf(textBuffer, x3_gDebugCursorString);
    x3_xglFontDebugPrintf(0x8, x3_gDebugSeRow * 8 + 0x18, textBuffer);
    sprintf(textBuffer, DEBUG_FONT_PREFIX "BANK: %s", x3_gDebugSeBankNames[x3_gDebugSeBank]);
    x3_xglFontDebugPrintf(0x10, 0x18, textBuffer);
    sprintf(textBuffer, DEBUG_FONT_PREFIX "INDEX: %d", x3_gDebugSeIndex);
    x3_xglFontDebugPrintf(0x10, 0x20, textBuffer);
}

/* The (0, 0, 0, 1) vector given to the foot SE command. */
Vector4 x3_gDebugSeOrigin = {0.0f, 0.0f, 0.0f, 1.0f};

/* Foot SE tester: UP/DOWN pick the page (bank or number), LEFT/RIGHT step the selected value and CIRCLE plays
 * the sound with that bank and number. */
void x3_debugFootSeTester(void) {
    s32 buttons;
    char textBuffer[32];

    buttons = x3_PadData[0].repeated | x3_PadData[0].groupRepeated;
    if (buttons & (PAD_UP | PAD_DOWN)) {
        x3_gDebugFootSeRow = (x3_gDebugFootSeRow + 1) & 1;
    }
    if (buttons & PAD_LEFT) {
        if (x3_gDebugFootSeRow == 0) {
            /* 64-bit limits: the original compares against long variables (gives the original compare/select code) */
            x3_s64 minLimit = 0, maxLimit = 4;
            x3_gDebugFootSeBank = (minLimit < x3_gDebugFootSeBank) ? x3_gDebugFootSeBank - 1 : maxLimit;
        } else {
            x3_s64 minLimit = 0, maxLimit = 3;
            x3_gDebugFootSeNum = (minLimit < x3_gDebugFootSeNum) ? x3_gDebugFootSeNum - 1 : maxLimit;
        }
    }
    if (buttons & PAD_RIGHT) {
        if (x3_gDebugFootSeRow == 0) {
            x3_s64 minLimit = 0, maxLimit = 4;
            x3_gDebugFootSeBank = (x3_gDebugFootSeBank < maxLimit) ? x3_gDebugFootSeBank + 1 : minLimit;
        } else {
            x3_s64 minLimit = 0, maxLimit = 3;
            x3_gDebugFootSeNum = (x3_gDebugFootSeNum < maxLimit) ? x3_gDebugFootSeNum + 1 : minLimit;
        }
    }
    if (buttons & PAD_CIRCLE) {
        x3_footstepCommand(x3_gDebugFootSeBank, x3_gDebugFootSeNum, 0, &x3_gDebugSeOrigin);
    }
    sprintf(textBuffer, x3_gDebugCursorString);
    x3_xglFontDebugPrintf(0x8, x3_gDebugFootSeRow * 8 + 0x18, textBuffer);
    sprintf(textBuffer, DEBUG_FONT_PREFIX "BANK: %d", x3_gDebugFootSeBank);
    x3_xglFontDebugPrintf(0x10, 0x18, textBuffer);
    sprintf(textBuffer, DEBUG_FONT_PREFIX "NUM: %d", x3_gDebugFootSeNum);
    x3_xglFontDebugPrintf(0x10, 0x20, textBuffer);
}

/* Scalars of the debug menus (the sdata items), the SE and UMN names, in address order. */
char x3_gDebugSeMenuName[4] = "SE";
s32 x3_gDebugTopMenuPage = 0;
s32 x3_gDebugLoopFlagCursor = 0;
s32 x3_gDebugStateDigitCursor = 0;
s32 x3_gDebugBitmapIndex = 0;
s32 x3_gDebugSaveByteIndex = 0;
s32 x3_gDebugSaveWordRow = 0;
s32 x3_gDebugSaveWordHalf = 0;
s32 x3_gDebugSaveWordBitIndex = 0;
char x3_gDebugUmnModeName[4] = "UMN";
s32 x3_gDebugBitmapSecondIndex = 0;
s32 x3_gDebugInventoryRow = 0;
s32 x3_gDebugSeRow = 0;
s32 x3_gDebugSeBank = 0;
s32 x3_gDebugSeIndex = 0;
s32 x3_gDebugFootSeRow = 0;
s32 x3_gDebugFootSeBank = 0;
s32 x3_gDebugFootSeNum = 0;
/* .sdata: one more word after the sound cue number; nothing reads it. */
s32 x3_gDebugSoundCueSpareWord = 0;
