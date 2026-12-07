#include "common.h"
#include "main/ee_stdarg.h"
#include "main/xgl_pad.h"
#include "main/xgl_render.h"
#include "main/channelTableDebug.h"

#include <stdio.h>
#include <string.h>

/* One entry of the TEST MENU: its title and the start, update (every frame until it returns 0) and finish functions. */
typedef struct DebugTestEntry {
    const char *title;
    int (*start)(void);
    int (*update)(void);
    int (*finish)(void);
} DebugTestEntry;

extern const DebugTestEntry x3_gEffectTestMenuRows[2];
extern const char x3_kEffectTestNowLoadingText[];
extern const char x3_gEffectTestMenuHeaderText[];
extern const char x3_gEffectTestMenuExitHintText[];
extern char x3_gChannelTableCursorMarkText[];
extern PadRecord x3_PadData[];
void x3_xglSleep(void);
void x3_xglRenderClearFrame(void);
void x3_xglRenderIoBegin(void);

/* The clear colour of the TEST MENU, a dark blue: red 0, green 64, blue 128, alpha 0 (red in the low byte). */
#define EFFECT_TEST_CLEAR_COLOR 0x00804000u

/* Effect-test menu loop: the pad selects an entry (the rows of x3_gEffectTestMenuRows), the entry's start handler runs on
 * pressed 0x20 and its update handler runs every frame until it returns zero. This loop is a loop of logic frames on
 * x3_xglSleep. */
void x3_effectTestMenuRun(void) {
    int selected = 0;
    int isRunning = 0;
    int i;

    x3_xglRenderClearFrame();
    x3_xglRenderClearColor(EFFECT_TEST_CLEAR_COLOR);
    x3_xglRenderIoBegin();
    while (1) {
        if (isRunning == 0) {
            if (x3_PadData[0].repeated & 0x1000) {
                selected--;
                if (selected < 0) {
                    selected++;
                }
            }
            if (x3_PadData[0].repeated & 0x4000) {
                selected++;
                if (x3_gEffectTestMenuRows[selected].update == 0) {
                    selected--;
                }
            }
            if (x3_PadData[0].pressed & 0x20) {
                if (x3_gEffectTestMenuRows[selected].start != 0) {
                    x3_channelTableDebugPrintfUnconditional(170, 210, x3_kEffectTestNowLoadingText);
                    x3_xglSleep();
                    x3_xglSleep();
                    x3_gEffectTestMenuRows[selected].start();
                }
                isRunning = 1;
            }
            x3_channelTableDebugPrintfUnconditional(15, 15, x3_gEffectTestMenuHeaderText);
            x3_channelTableDebugPrintfUnconditional(20, selected * 8 + 38, x3_gChannelTableCursorMarkText);
            x3_channelTableDebugPrintfUnconditional(5, 215, x3_gEffectTestMenuExitHintText);
            if (x3_gEffectTestMenuRows[0].update != 0) {
                i = 0;
                do {
                    x3_channelTableDebugPrintf(30, i * 8 + 38, x3_gEffectTestMenuRows[i].title);
                    i++;
                } while (x3_gEffectTestMenuRows[i].update != 0);
            }
            if (x3_PadData[0].pressed & 0x40) {
                return;
            }
        } else {
            if (x3_gEffectTestMenuRows[selected].update != 0) {
                if (x3_gEffectTestMenuRows[selected].update() == 0) {
                    if (x3_gEffectTestMenuRows[selected].finish != 0) {
                        x3_gEffectTestMenuRows[selected].finish();
                    }
                    x3_gChannelTableEnabled = 1;
                    x3_xglRenderClearColor(EFFECT_TEST_CLEAR_COLOR);
                    isRunning = 0;
                }
            }
        }
        x3_xglSleep();
    }
}

/* The control bytes in front of every line of the page rows (13 bytes) and of the title stack and the cursor mark
 * (17 bytes). */
extern const unsigned char x3_channelTableDebugPrefix[16];
extern const unsigned char x3_channelTableMenuPrefix[24];
void x3_xglFontDebugPrintf(s32 x, s32 y, const char *format, ...);

/* Debug text at (x, y) while the channel tables are enabled. The 13-byte control prefix from
   channelTableDebugPrefix starts the line, the formatted text is written from byte 13. */
void x3_channelTableDebugPrintf(s32 x, s32 y, const char *format, ...) {
    va_list formatArgs;
    char lineText[0x100];

    va_start(formatArgs, format);
    if (x3_gChannelTableEnabled != 0) {
        memcpy(lineText, x3_channelTableDebugPrefix, 14);
        memset(&lineText[14], 0, 0xF2);
        vsnprintf(&lineText[13], sizeof(lineText) - 13, format, formatArgs);
        x3_xglFontDebugPrintf(x, y, lineText);
    }
    va_end(formatArgs);
}

/* Debug text at (x, y) while the channel tables are enabled: prefixLength bytes of prefix,
   then the formatted text. */
void x3_channelTableDebugPrintfPrefixed(const char *prefix, s32 prefixLength, s32 x, s32 y, const char *format, ...) {
    va_list formatArgs;
    char lineText[0x100];

    if (x3_gChannelTableEnabled != 0) {
        va_start(formatArgs, format);
        memcpy(lineText, prefix, prefixLength);
        vsnprintf(&lineText[prefixLength], sizeof(lineText) - prefixLength, format, formatArgs);
        x3_xglFontDebugPrintf(x, y, lineText);
        va_end(formatArgs);
    }
}

/* Same line as channelTableDebugPrintf printed unconditionally (no channel-table enable check). */
void x3_channelTableDebugPrintfUnconditional(s32 x, s32 y, const char *format, ...) {
    va_list formatArgs;
    char lineText[0x100];

    memcpy(lineText, x3_channelTableDebugPrefix, 14);
    memset(&lineText[14], 0, 0xF2);
    va_start(formatArgs, format);
    vsnprintf(&lineText[13], sizeof(lineText) - 13, format, formatArgs);
    x3_xglFontDebugPrintf(x, y, lineText);
    va_end(formatArgs);
}

void x3_channelTableDebugPrintfPrefixed(const char *prefix, s32 prefixLength, s32 x, s32 y, const char *format, ...);

/* The table set: the pages shown, the selected level and the text buffer of the text functions. */
ChannelTableSet x3_gChannelTableSet;

/* Sets the flag that gates the channel-table debug text (channelTableDebugPrintf and its prefixed form). */
void x3_channelTableEnabledSet(s32 enabled) {
    x3_gChannelTableEnabled = enabled;
}

/* Turns the channel-table debug text on. */
void x3_channelTableEnable(void) {
    x3_gChannelTableEnabled = 1;
}

/* Turns the channel-table debug text off. */
void x3_channelTableDisable(void) {
    x3_gChannelTableEnabled = 0;
}

/* The root (page) pointer in the selected slot of the table set. */
ChannelRoot *x3_channelTableSelectedRootGet(void) {
    return x3_gChannelTableSet.channelTables[x3_gChannelTableSet.selected];
}

/* The record under the cursor of the selected table. */
ChannelRecord *x3_channelTableSelectedRecordGet(void) {
    ChannelRoot *selectedTable;

    selectedTable = x3_gChannelTableSet.channelTables[x3_gChannelTableSet.selected];
    return selectedTable->records + selectedTable->cursorIndex;
}

/* The value word of the record under the cursor: what the steppers of cycleStep.c and cyclicValue.c change. */
s32 *x3_channelTableSelectedValue(void) {
    return &x3_channelTableSelectedRecordGet()->typedValue;
}

/* The record being drawn: set by channelTableMenuUpdate while it prints a row. */
ChannelRecord *x3_channelTableDrawnRecordGet(void) {
    return x3_gChannelTableSet.drawnRecord;
}

/* Walks the root array (ends at a root without title). Each root with records gets its record count and cursor reset,
   a record that links to a nested table walks that table first. */
void x3_channelTableResetRecords(ChannelRoot *rootArray) {
    ChannelRoot *root;
    s32 recordPosition;

    if (rootArray->title == 0) {
        return;
    }
    root = rootArray;
    do {
        if (root->records != 0) {
            recordPosition = 0;
            if (root->records[0].name != 0) {
                do {
                    if (root->records[recordPosition].childTable != 0) {
                        x3_channelTableResetRecords(root->records[recordPosition].childTable);
                    }
                    recordPosition++;
                } while (root->records[recordPosition].name != 0);
            }
            root->recordCount = recordPosition;
            root->cursorIndex = 0;
        }
        root++;
    } while (root->title != 0);
}

/* Clears the table set, makes tableRoots the first slot (also the selected one), marks the set ready and resets the
   records of that root array. */
void x3_channelTableBegin(ChannelRoot *tableRoots) {
    memset(&x3_gChannelTableSet, 0, sizeof(ChannelTableSet));
    x3_gChannelTableSet.channelTables[0] = tableRoots;
    x3_gChannelTableSet.ready = 1;
    x3_gChannelTableSet.selected = 0;
    x3_channelTableResetRecords(tableRoots);
}

/* Descends into the table linked from the row under the cursor of the selected table, when that table has records:
   it becomes the next slot and is selected. */
void x3_channelTableEnterChild(void) {
    s32 selectedSlot = x3_gChannelTableSet.selected;
    ChannelRoot *selectedTable = x3_gChannelTableSet.channelTables[selectedSlot];
    ChannelRecord *cursorRecord;
    ChannelRoot *childTable;

    if (selectedTable->records == 0) {
        return;
    }
    if (selectedTable->records->name == 0) {
        return;
    }
    cursorRecord = selectedTable->records + selectedTable->cursorIndex;
    childTable = cursorRecord->childTable;
    if (childTable == 0) {
        return;
    }
    if (childTable->records == 0) {
        return;
    }
    x3_gChannelTableSet.channelTables[selectedSlot + 1] = childTable;
    x3_gChannelTableSet.selected = selectedSlot + 1;
}

extern char x3_channelTableFormatName[];
extern char x3_gChannelTableCircleMarkText[];
extern const char x3_channelTableFormatTwoStrings[8];
extern const char x3_channelTableFormatHex[8];
extern const char x3_channelTableFormatFloat[8];
extern const char x3_channelTableLabelOn[8];
extern const char x3_channelTableLabelOff[8];
extern const char x3_channelTableFormatInt[8];
extern char x3_gChannelTableNoHandlerMarkText[];

/* Channel table menu, run once per frame: the pad moves the cursor and runs the record handlers,
   then every table level and record is drawn. PadData.repeated: 0x40 backs out of the top level,
   0x1000 and 0x4000 move the cursor up and down, 0x20 / 0x2000 / 0x8000 run fn90 / fn98 / fn94. */
void x3_channelTableMenuUpdate(void) {
    ChannelRoot *activeRoot;
    ChannelRecord *drawRecord;
    s32 menuLevel;
    s32 recordPosition;
    s32 drawX;
    s32 drawY;
    s32 scanIndex;
    s32 wrappedIndex;
    s32 levelRecordTotal;
    ChannelTableSet *channelTableSet = &x3_gChannelTableSet;

    for (menuLevel = 0; menuLevel <= channelTableSet->selected; menuLevel++) {
        drawX = menuLevel * 8 + 5;
        drawY = menuLevel * 6 + 5;
        x3_channelTableDebugPrintfPrefixed((const char *)x3_channelTableMenuPrefix, 17, drawX, drawY,
                                           x3_channelTableFormatName, channelTableSet->channelTables[menuLevel]->title);
    }
    menuLevel--;
    activeRoot = channelTableSet->channelTables[menuLevel];
    if ((x3_PadData[0].repeated & 0x40) != 0) {
        if (menuLevel != 0) {
            channelTableSet->channelTables[menuLevel] = 0;
            channelTableSet->selected--;
        }
    }
    if (activeRoot->records == 0) {
        return;
    }
    if (channelTableSet->ready != 0) {
        if (activeRoot->recordCount != 0) {
            levelRecordTotal = activeRoot->recordCount;
            if ((x3_PadData[0].repeated & 0x1000) != 0) {
                scanIndex = activeRoot->cursorIndex;
                do {
                    wrappedIndex = levelRecordTotal - 1;
                    if (scanIndex - 1 >= 0) {
                        wrappedIndex = scanIndex - 1;
                    }
                    activeRoot->cursorIndex = wrappedIndex;
                    scanIndex = wrappedIndex;
                } while (activeRoot->records[scanIndex].visible == 0);
            }
            if ((x3_PadData[0].repeated & 0x4000) != 0) {
                do {
                    activeRoot->cursorIndex = activeRoot->cursorIndex + 1;
                    if (activeRoot->cursorIndex > activeRoot->recordCount - 1) {
                        activeRoot->cursorIndex = 0;
                    }
                } while (activeRoot->records[activeRoot->cursorIndex].visible == 0);
            }
        }
    }
    if ((x3_PadData[0].repeated & 0x20) != 0) {
        if (activeRoot->records[activeRoot->cursorIndex].fn90 != 0) {
            activeRoot->records[activeRoot->cursorIndex].fn90();
        }
    }
    if ((x3_PadData[0].repeated & 0x2000) != 0) {
        if (activeRoot->records[activeRoot->cursorIndex].fn98 != 0) {
            activeRoot->records[activeRoot->cursorIndex].fn98();
        }
    }
    if ((x3_PadData[0].repeated & 0x8000) != 0) {
        if (activeRoot->records[activeRoot->cursorIndex].fn94 != 0) {
            activeRoot->records[activeRoot->cursorIndex].fn94();
        }
    }
    for (recordPosition = 0; recordPosition < activeRoot->recordCount; recordPosition++) {
        drawRecord = &activeRoot->records[recordPosition];
        channelTableSet->drawnRecord = drawRecord;
        drawX = menuLevel * 8 + 13;
        drawY = (menuLevel + recordPosition) * 6 + 11;
        if (drawRecord->fn8C != 0) {
            drawRecord->fn8C();
            x3_channelTableDebugPrintf(drawX, drawY, x3_channelTableFormatTwoStrings, drawRecord->name,
                                       channelTableSet->text);
        } else {
            switch (drawRecord->displayType) {
            case 1:
                x3_channelTableDebugPrintf(drawX, drawY, x3_channelTableFormatHex, drawRecord->name,
                                           drawRecord->typedValue);
                break;
            case 2:
                x3_channelTableDebugPrintf(drawX, drawY, x3_channelTableFormatFloat, drawRecord->name,
                                           (double)drawRecord->floatValue);
                break;
            case 3:
                x3_channelTableDebugPrintf(drawX, drawY, x3_channelTableFormatTwoStrings, drawRecord->name,
                                           drawRecord->typedValue != 0 ? x3_channelTableLabelOn
                                                                       : x3_channelTableLabelOff);
                break;
            case 0:
                x3_channelTableDebugPrintf(drawX, drawY, x3_channelTableFormatInt, drawRecord->name,
                                           drawRecord->typedValue);
                break;
            case 4:
                x3_channelTableDebugPrintf(drawX, drawY, x3_channelTableFormatTwoStrings, drawRecord->name,
                                           drawRecord->text);
                break;
            case 5:
                x3_channelTableDebugPrintf(drawX, drawY, x3_channelTableFormatName, drawRecord->name);
                break;
            }
        }
    }
    if (activeRoot->recordCount == 0) {
        return;
    }
    drawX = menuLevel * 8 + 5;
    drawY = (menuLevel + activeRoot->cursorIndex) * 6 + 11;
    {
        const char *prefix = (const char *)x3_channelTableMenuPrefix;
        ChannelRecord *selectedRecord = &activeRoot->records[activeRoot->cursorIndex];
        char *format;
        if (selectedRecord->childTable != 0) {
            if (selectedRecord->childTable->records != 0) {
                format = x3_gChannelTableCircleMarkText;
            } else {
                format = x3_gChannelTableNoHandlerMarkText;
            }
        } else {
            if (selectedRecord->fn90 != 0) {
                format = x3_gChannelTableCircleMarkText;
            } else {
                format = x3_gChannelTableNoHandlerMarkText;
            }
        }
        x3_channelTableDebugPrintfPrefixed(prefix, 17, drawX, drawY, format);
    }
}

/* Toggles the value of the row under the cursor of the selected table between 0 and 1. */
void x3_channelTableToggleTerminator(void) {
    ChannelRecord *record = x3_channelTableSelectedRecordGet();

    record->typedValue = record->typedValue == 0;
}

s32 x3_gChannelTableEnabled = 1;

/* JP: ＞
 * EN: Cursor mark (menu pointer) */
char x3_gChannelTableCursorMarkText[4] = "\xa1\xe4";

char x3_channelTableFormatName[4] = "%s";

/* JP: ○
 * EN: Circle mark */
char x3_gChannelTableCircleMarkText[4] = "\xa1\xfb";

char x3_gChannelTableNoHandlerMarkText[4] = "\xa1\xdc";

s32 x3_gChannelTableStateWord = 0;

s32 x3_gChannelTableLimitWord = 0x11;

/* The bytes of the words 0x0C0A0A12, 0x0DADAD00, 0x01010E03, 0x19000000, 2 and 0. */
const unsigned char x3_channelTableMenuPrefix[24] = {0x12, 0x0A, 0x0A, 0x0C, 0x00, 0xAD, 0xAD, 0x0D, 0x03, 0x0E, 0x01, 0x01,
                                                     0x00, 0x00, 0x00, 0x19, 0x02, 0x00, 0x00, 0x00, 0, 0, 0, 0};

extern const char x3_gEffectTestMenuTitleText[];
int x3_effectTestInit(void);
int x3_effectTestUpdate(void);
int x3_effectTestReleaseActors(void);

/* Effect-test menu rows read by effectTestMenuRun: title, start, update, finish. The second row has a zero update
 * handler, which ends the list. */
const DebugTestEntry x3_gEffectTestMenuRows[2] = {
    {x3_gEffectTestMenuTitleText, x3_effectTestInit, x3_effectTestUpdate, x3_effectTestReleaseActors},
    {"", 0, 0, 0},
};

/* JP:  1. 画面エフェクトテスト
 * EN:  1. Screen effect test */
const char x3_gEffectTestMenuTitleText[32] = " 1. \xb2"
                                          "\xe8"
                                          "\xcc"
                                          "\xcc"
                                          "\xa5"
                                          "\xa8"
                                          "\xa5"
                                          "\xd5"
                                          "\xa5"
                                          "\xa7"
                                          "\xa5"
                                          "\xaf"
                                          "\xa5"
                                          "\xc8"
                                          "\xa5"
                                          "\xc6"
                                          "\xa5"
                                          "\xb9"
                                          "\xa5"
                                          "\xc8"
                                          "";

const char x3_kEffectTestNowLoadingText[16] = "now loading...";

/* JP: ＴＥＳＴ　ＭＥＮＵ
 * EN: TEST MENU */
const char x3_gEffectTestMenuHeaderText[24] = "\xa3"
                                           "\xd4"
                                           "\xa3"
                                           "\xc5"
                                           "\xa3"
                                           "\xd3"
                                           "\xa3"
                                           "\xd4"
                                           "\xa1"
                                           "\xa1"
                                           "\xa3"
                                           "\xcd"
                                           "\xa3"
                                           "\xc5"
                                           "\xa3"
                                           "\xce"
                                           "\xa3"
                                           "\xd5"
                                           "";

/* JP: ×：ＥＸＩＴ
 * EN: (X): EXIT */
const char x3_gEffectTestMenuExitHintText[16] = "\xa1"
                                             "\xdf"
                                             "\xa1"
                                             "\xa7"
                                             "\xa3"
                                             "\xc5"
                                             "\xa3"
                                             "\xd8"
                                             "\xa3"
                                             "\xc9"
                                             "\xa3"
                                             "\xd4"
                                             "";

/* The bytes of the words 0x0D0A0A12, 0x01010E03, 0x19000000 and 2. */
const unsigned char x3_channelTableDebugPrefix[16] = {0x12, 0x0A, 0x0A, 0x0D, 0x03, 0x0E, 0x01, 0x01,
                                                      0x00, 0x00, 0x00, 0x19, 0x02, 0x00, 0x00, 0x00};

const char x3_channelTableFormatTwoStrings[8] = "%s%s";

const char x3_channelTableFormatHex[8] = "%s0x%x";

const char x3_channelTableFormatFloat[8] = "%s%f";

/* JP: ＯＮ
 * EN: ON */
const char x3_channelTableLabelOn[8] = "\xa3"
                                    "\xcf"
                                    "\xa3"
                                    "\xce"
                                    "";

/* JP: ＯＦＦ
 * EN: OFF */
const char x3_channelTableLabelOff[8] = "\xa3"
                                     "\xcf"
                                     "\xa3"
                                     "\xc6"
                                     "\xa3"
                                     "\xc6"
                                     "";

const char x3_channelTableFormatInt[8] = "%s%d";

const unsigned int x3_gChannelTableMenuPrefixWords[6] = {0xC0A0A12u, 0xDADAD00u, 0x1010E03u, 0x19000000u, 2, 0};