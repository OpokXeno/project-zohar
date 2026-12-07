#include "common.h"
#include "main/ee_stdarg.h"
#include "main/xgl_pad.h"
#include "main/xgl_render.h"

typedef struct DebugTestEntry {
    const char *title;
    void (*start)(void);
    int (*update)(void);
    void (*finish)(void);
} DebugTestEntry;

typedef struct DebugTestMenu {
    DebugTestEntry entries[1];
} DebugTestMenu;

extern const void *const x3_gEffectTestMenuRows[8];
extern const char x3_kEffectTestNowLoadingText[];
extern const char x3_gEffectTestMenuHeaderText[];
extern const char x3_gEffectTestMenuExitHintText[];
extern char x3_gChannelTableCursorMarkText[];
extern PadRecord x3_PadData;
extern s32 x3_gChannelTableEnabled;
void x3_xglSleep(void);
void x3_xglRenderClearFrame(void);
void x3_xglRenderIoBegin(void);
void x3_channelTableDebugPrintf(int x, int y, const char *format, ...);
void x3_channelTableDebugPrintfUnconditional(int x, int y, const char *format, ...);

/* Effect-test menu: the pad selects an entry (gEffectTestMenuRows rows of four words), the entry's start handler
   runs on pressed 0x20 and its update handler runs every frame until it returns zero. */
#define MENU_ROW(i) (((const DebugTestEntry *)x3_gEffectTestMenuRows)[i])

// Effect-test menu loop: pad bits 0x1000/0x4000 move the selection, pressed 0x20 starts the selected row (MENU_ROW),
// its update runs each frame until it returns 0; pressed 0x40 returns.
void x3_effectTestMenuRun(void) {
    const DebugTestEntry *menuEntries = (const DebugTestEntry *)x3_gEffectTestMenuRows;
    int (*const *rowUpdates)(void);
    int (*const *runRowUpdates)(void);
    void (*const *startHandler)(void);
    int selected = 0;
    int isRunning = 0;
    int i;

    x3_xglRenderClearFrame();
    x3_gEnvFlags.color.red = 0;
    x3_gEnvFlags.color.green = 0x40;
    x3_gEnvFlags.color.blue = 0x80;
    x3_gEnvFlags.color.alpha = 0;
    x3_xglRenderIoBegin();
    while (1) {
        if (isRunning == 0) {
            if (x3_PadData.repeated & 0x1000) {
                selected--;
                if (selected < 0) {
                    selected++;
                }
            }
            rowUpdates = &menuEntries[0].update;
            if (x3_PadData.repeated & 0x4000) {
                selected++;
                if (rowUpdates[selected * 4] == 0) {
                    selected--;
                }
            }
            if (x3_PadData.pressed & 0x20) {
                startHandler = &MENU_ROW(selected).start;
                if (*startHandler != 0) {
                    x3_channelTableDebugPrintfUnconditional(170, 210, x3_kEffectTestNowLoadingText);
                    x3_xglSleep();
                    x3_xglSleep();
                    (*startHandler)();
                }
                isRunning = 1;
            }
            x3_channelTableDebugPrintfUnconditional(15, 15, x3_gEffectTestMenuHeaderText);
            x3_channelTableDebugPrintfUnconditional(20, selected * 8 + 38, x3_gChannelTableCursorMarkText);
            x3_channelTableDebugPrintfUnconditional(5, 215, x3_gEffectTestMenuExitHintText);
            if (menuEntries->update != 0) {
                i = 0;
                do {
                    x3_channelTableDebugPrintf(30, i * 8 + 38, MENU_ROW(i).title);
                    i++;
                } while (MENU_ROW(i).update != 0);
            }
            if (x3_PadData.pressed & 0x40) {
                return;
            }
        } else {
            const DebugTestMenu *runMenu = (const DebugTestMenu *)x3_gEffectTestMenuRows;
            runRowUpdates = &menuEntries[0].update;
            if (runRowUpdates[selected * 4] != 0) {
                if (runRowUpdates[selected * 4]() == 0) {
                    if (runMenu->entries[selected].finish != 0) {
                        runMenu->entries[selected].finish();
                    }
                    x3_gChannelTableEnabled = 1;
                    x3_gEnvFlags.color.green = 0x40;
                    x3_gEnvFlags.color.blue = 0x80;
                    x3_gEnvFlags.color.red = 0;
                    x3_gEnvFlags.color.alpha = 0;
                    isRunning = 0;
                }
            }
        }
        x3_xglSleep();
    }
}

typedef struct DebugTextPrefix {
    char prefixBytes[14];
} DebugTextPrefix;

typedef int s32;

extern const unsigned int x3_channelTableDebugPrefix[4];
void x3_xglFontDebugPrintf(s32 x, s32 y, const char *text);

/* Debug text at (x, y) while the channel tables are enabled. The 13-byte control prefix from
   channelTableDebugPrefix starts the line; the formatted text is written from byte 13. */
void x3_channelTableDebugPrintf(s32 x, s32 y, const char *format, ...) {
    va_list formatArgs;
    char lineText[0x100];

    va_start(formatArgs, format);
    if (x3_gChannelTableEnabled != 0) {
        *(DebugTextPrefix *)lineText = *(const DebugTextPrefix *)x3_channelTableDebugPrefix;
        memset(&lineText[14], 0, 0xF2);
        vsprintf(&lineText[13], format, formatArgs);
        x3_xglFontDebugPrintf(x, y, lineText);
    }
}


/* Debug text at (x, y) while the channel tables are enabled: prefixLength bytes of prefix,
   then the formatted text. */
void x3_channelTableDebugPrintfPrefixed(const char *prefix, s32 prefixLength, s32 x, s32 y, const char *format, ...) {
    va_list formatArgs;
    char lineText[0x100];

    if (x3_gChannelTableEnabled != 0) {
        va_start(formatArgs, format);
        memcpy(lineText, prefix, prefixLength);
        vsprintf(&lineText[prefixLength], format, formatArgs);
        x3_xglFontDebugPrintf(x, y, lineText);
    }
}

/* Same line as channelTableDebugPrintf printed unconditionally (no channel-table enable check). */
void x3_channelTableDebugPrintfUnconditional(s32 x, s32 y, const char *format, ...) {
    va_list formatArgs;
    char lineText[0x100];

    *(DebugTextPrefix *)lineText = *(const DebugTextPrefix *)x3_channelTableDebugPrefix;
    memset(&lineText[14], 0, 0xF2);
    va_start(formatArgs, format);
    vsprintf(&lineText[13], format, formatArgs);
    x3_xglFontDebugPrintf(x, y, lineText);
}

/* A table of the selected slot seen as the root array element: the records base word at +4 and the cursor at +8
 * (the word at +8 is the cursor, not a count). */
typedef struct ChannelTable {
    unsigned char unmodeled_00[4];
    s32 recordBase;  /* +0x04 */
    s32 cursorIndex; /* +0x08 */
} ChannelTable;

typedef struct ChannelRecord {
    s32 name;       /* +0x00 */
    s32 typedValue; /* +0x04 */
    unsigned char unmodeled_08[0x84 - 0x08];
    s32 displayType;          /* +0x84 */
    s32 visible;              /* +0x88 */
    void (*fn8C)(void);       /* +0x8C */
    void (*fn90)(void);       /* +0x90 */
    void (*fn94)(void);       /* +0x94 */
    void (*fn98)(void);       /* +0x98 */
    ChannelTable *childTable; /* +0x9C */
} ChannelRecord;

/* Byte stride of one ChannelRecord inside a table. */
#define CHANNEL_RECORD_SIZE 0xA0

/* The 0x134-byte table at gChannelTableSetStorage: ten slot pointers, the selected slot at +0x28 and a ready flag at
 * +0x2C. */
typedef struct ChannelTableSet {
    void *channelTables[10]; /* +0x00: slot[0] also receives the index given to channelTableBegin */
    s32 selected;            /* +0x28 */
    s32 ready;               /* +0x2C */
    unsigned char unmodeled_30[0x130 - 0x30];
    ChannelRecord *drawnRecord; /* +0x130 */
} ChannelTableSet;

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

extern unsigned char x3_gChannelTableSetStorage[];

#define gChannelTableSet (*(ChannelTableSet *)x3_gChannelTableSetStorage)

/* The root (page) pointer in the selected slot of gChannelTableSet. */
void *x3_channelTableSelectedRootGet(void) {
    return gChannelTableSet.channelTables[gChannelTableSet.selected];
}

/* Address of the record under the cursor of the selected table: recordBase plus cursorIndex records of 0xA0 bytes. */
s32 x3_channelTableSelectedRecordGet(void) {
    ChannelTable *selectedTable;

    selectedTable = gChannelTableSet.channelTables[gChannelTableSet.selected];
    return selectedTable->recordBase + selectedTable->cursorIndex * CHANNEL_RECORD_SIZE;
}

extern s32 x3_gChannelTableDrawnRecord[];

/* The record being drawn: the word at +0x130 of the channel table set (the word after its 304 bytes of storage). */
s32 x3_channelTableDrawnRecordGet(void) {
    return x3_gChannelTableDrawnRecord[0];
}

typedef struct ChannelRoot {
    s32 active;                  /* +0x00 */
    ChannelRecord *levelRecords; /* +0x04 */
    s32 cursorIndex;             /* +0x08 */
    s32 levelRecordCount;        /* +0x0C */
} ChannelRoot;

/* kept: the void * levelRecords view decides the emitted order in channelTableResetRecords (see ChannelRoot). */
typedef struct ChannelRootRaw {
    s32 active;
    void *levelRecords;
    s32 cursorIndex;
    s32 levelRecordCount;
} ChannelRootRaw;

/* Walks the root array at rootArrayAddress (ends at active == 0). Each root with records gets its
   record count and cursor reset; a record that links to a nested table walks that table first. */
void x3_channelTableResetRecords(s32 rootArrayAddress);

void x3_channelTableResetRecords(s32 rootArrayAddress) {
    ChannelRoot *root;
    s32 recordPosition;
    ChannelRecord *recordArray;

    if (((ChannelRoot *)rootArrayAddress)->active == 0) {
        return;
    }
    root = (ChannelRoot *)rootArrayAddress;
    do {
        if (root->levelRecords != 0) {
            recordPosition = 0;
            if (root->levelRecords[0].name != 0) {
                do {
                    recordArray = (ChannelRecord *)((ChannelRootRaw *)root)->levelRecords;
                    if (recordArray[recordPosition].childTable != 0) {
                        x3_channelTableResetRecords((s32)recordArray[recordPosition].childTable);
                        recordArray = root->levelRecords;
                    }
                    recordPosition++;
                } while (recordArray[recordPosition].name != 0);
            }
            root->levelRecordCount = recordPosition;
            root->cursorIndex = 0;
        }
        root++;
    } while (root->active != 0);
}

/* Clears gChannelTableSet, makes tableId the first slot (also the selected one), marks the set ready and resets
   the records of that root array. */
void x3_channelTableBegin(s32 tableId) {
    memset(&gChannelTableSet, 0, sizeof(ChannelTableSet));
    gChannelTableSet.channelTables[0] = (void *)tableId;
    gChannelTableSet.ready = 1;
    gChannelTableSet.selected = 0;
    x3_channelTableResetRecords(tableId);
}

/* Descends into the table linked from the selected table's terminator record, when that table has
   records: it becomes the next slot and is selected. */
void x3_channelTableEnterChild(void) {
    s32 selectedSlot = gChannelTableSet.selected;
    ChannelTable *selectedTable = gChannelTableSet.channelTables[selectedSlot];
    ChannelRecord *terminatorRecord;
    ChannelTable *childTable;
    s32 cursorIndex;

    cursorIndex = selectedTable->cursorIndex;
    if (selectedTable->recordBase == 0) {
        return;
    }
    if (((ChannelRecord *)selectedTable->recordBase)->name == 0) {
        return;
    }
    terminatorRecord = (ChannelRecord *)(cursorIndex * CHANNEL_RECORD_SIZE + selectedTable->recordBase);
    childTable = terminatorRecord->childTable;
    if (childTable == 0) {
        return;
    }
    if (childTable->recordBase == 0) {
        return;
    }
    gChannelTableSet.channelTables[selectedSlot + 1] = childTable;
    gChannelTableSet.selected = selectedSlot + 1;
}

extern char x3_channelTableFormatName[];
extern char x3_gChannelTableCircleMarkText[];
extern const unsigned int x3_channelTableMenuPrefix[6];
extern const char x3_channelTableFormatTwoStrings[8];
extern const char x3_channelTableFormatHex[8];
extern const char x3_channelTableFormatFloat[8];
extern const char x3_channelTableLabelOn[8];
extern const char x3_channelTableLabelOff[8];
extern const char x3_channelTableFormatInt[8];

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
    ChannelTableSet *channelTableSet = &gChannelTableSet;
    extern char x3_gChannelTableNoHandlerMarkText[];

    for (menuLevel = 0; menuLevel <= channelTableSet->selected; menuLevel++) {
        drawX = menuLevel * 8 + 5;
        drawY = menuLevel * 6 + 5;
        x3_channelTableDebugPrintfPrefixed((const char *)x3_channelTableMenuPrefix, 17, drawX, drawY, x3_channelTableFormatName,
                                        ((ChannelRoot *)channelTableSet->channelTables[menuLevel])->active);
    }
    menuLevel--;
    activeRoot = (ChannelRoot *)channelTableSet->channelTables[menuLevel];
    if ((x3_PadData.repeated & 0x40) != 0) {
        if (menuLevel != 0) {
            channelTableSet->channelTables[menuLevel] = 0;
            channelTableSet->selected--;
        }
    }
    if (activeRoot->levelRecords == 0) {
        return;
    }
    if (gChannelTableSet.ready != 0) {
        if (activeRoot->levelRecordCount != 0) {
            levelRecordTotal = activeRoot->levelRecordCount;
            if ((x3_PadData.repeated & 0x1000) != 0) {
                scanIndex = activeRoot->cursorIndex;
                do {
                    wrappedIndex = levelRecordTotal - 1;
                    if (scanIndex - 1 >= 0) {
                        wrappedIndex = scanIndex - 1;
                    }
                    activeRoot->cursorIndex = wrappedIndex;
                    scanIndex = wrappedIndex;
                } while (activeRoot->levelRecords[scanIndex].visible == 0);
            }
            if ((x3_PadData.repeated & 0x4000) != 0) {
                do {
                    activeRoot->cursorIndex = activeRoot->cursorIndex + 1;
                    if (activeRoot->cursorIndex > activeRoot->levelRecordCount - 1) {
                        activeRoot->cursorIndex = 0;
                    }
                } while (activeRoot->levelRecords[activeRoot->cursorIndex].visible == 0);
            }
        }
    }
    if ((x3_PadData.repeated & 0x20) != 0) {
        if (activeRoot->levelRecords[activeRoot->cursorIndex].fn90 != 0) {
            activeRoot->levelRecords[activeRoot->cursorIndex].fn90();
        }
    }
    if ((x3_PadData.repeated & 0x2000) != 0) {
        if (activeRoot->levelRecords[activeRoot->cursorIndex].fn98 != 0) {
            activeRoot->levelRecords[activeRoot->cursorIndex].fn98();
        }
    }
    if ((x3_PadData.repeated & 0x8000) != 0) {
        if (activeRoot->levelRecords[activeRoot->cursorIndex].fn94 != 0) {
            activeRoot->levelRecords[activeRoot->cursorIndex].fn94();
        }
    }
    for (recordPosition = 0; recordPosition < activeRoot->levelRecordCount; recordPosition++) {
        drawRecord = &activeRoot->levelRecords[recordPosition];
        channelTableSet->drawnRecord = drawRecord;
        drawX = menuLevel * 8 + 13;
        drawY = (menuLevel + recordPosition) * 6 + 11;
        if (activeRoot->levelRecords[recordPosition].fn8C != 0) {
            activeRoot->levelRecords[recordPosition].fn8C();
            x3_channelTableDebugPrintf(drawX, drawY, x3_channelTableFormatTwoStrings,
                                    activeRoot->levelRecords[recordPosition].name,
                                    (const char *)channelTableSet->unmodeled_30);
        } else {
            switch (activeRoot->levelRecords[recordPosition].displayType) {
            case 1:
                x3_channelTableDebugPrintf(drawX, drawY, x3_channelTableFormatHex,
                                        activeRoot->levelRecords[recordPosition].name,
                                        activeRoot->levelRecords[recordPosition].typedValue);
                break;
            case 2:
                x3_channelTableDebugPrintf(drawX, drawY, x3_channelTableFormatFloat,
                                        activeRoot->levelRecords[recordPosition].name,
                                        (double)*(float *)&activeRoot->levelRecords[recordPosition].typedValue);
                break;
            case 3:
                x3_channelTableDebugPrintf(
                    drawX, drawY, x3_channelTableFormatTwoStrings, activeRoot->levelRecords[recordPosition].name,
                    activeRoot->levelRecords[recordPosition].typedValue != 0 ? x3_channelTableLabelOn
                                                                             : x3_channelTableLabelOff);
                break;
            case 0:
                x3_channelTableDebugPrintf(drawX, drawY, x3_channelTableFormatInt,
                                        activeRoot->levelRecords[recordPosition].name,
                                        activeRoot->levelRecords[recordPosition].typedValue);
                break;
            case 4:
                x3_channelTableDebugPrintf(drawX, drawY, x3_channelTableFormatTwoStrings,
                                        activeRoot->levelRecords[recordPosition].name,
                                        (const char *)&activeRoot->levelRecords[recordPosition].typedValue);
                break;
            case 5:
                x3_channelTableDebugPrintf(drawX, drawY, x3_channelTableFormatName,
                                        activeRoot->levelRecords[recordPosition].name);
                break;
            }
        }
    }
    if (activeRoot->levelRecordCount == 0) {
        return;
    }
    drawX = menuLevel * 8 + 5;
    drawY = (menuLevel + activeRoot->cursorIndex) * 6 + 11;
    {
        const char *prefix = (const char *)x3_channelTableMenuPrefix;
        ChannelRecord *selectedRecord = &activeRoot->levelRecords[activeRoot->cursorIndex];
        char *format;
        if (selectedRecord->childTable != 0) {
            if (selectedRecord->childTable->recordBase != 0) {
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

/* Toggles the typed value word of the selected table terminator record between 0 and 1. */
void x3_channelTableToggleTerminator(void) {
    ChannelTable *selectedTable = gChannelTableSet.channelTables[gChannelTableSet.selected];
    ChannelRecord *terminatorRecord =
        (ChannelRecord *)(selectedTable->cursorIndex * CHANNEL_RECORD_SIZE + selectedTable->recordBase);

    terminatorRecord->typedValue = terminatorRecord->typedValue == 0;
}

unsigned char x3_gChannelTableSetStorage[304] = {0};

s32 x3_gChannelTableDrawnRecord[2] = {0};

s32 x3_gChannelTableEnabled = 1;

s32 x3_gEffectTestMenuEndTitle = 0;

/* JP: ＞
 * EN: Cursor mark (menu pointer) */
char x3_gChannelTableCursorMarkText[4] = "\xa1\xe4";

char x3_channelTableFormatName[4] = "%s";

/* JP: ○
 * EN: Circle mark */
char x3_gChannelTableCircleMarkText[4] = "\xa1\xfb";

s32 x3_gChannelTableNoHandlerMarkText = 0xDCA1;

s32 x3_gChannelTableStateWord = 0;

s32 x3_gChannelTableLimitWord = 0x11;

const unsigned int x3_channelTableMenuPrefix[6] = {0x0C0A0A12, 0x0DADAD00, 0x01010E03, 0x19000000, 2, 0};

extern const char x3_gEffectTestMenuTitleText[];
void x3_effectTestInit();
void x3_effectTestUpdate();
void x3_effectTestReleaseActors();

/* Effect-test menu rows read by effectTestMenuRun, four words each: title, start, update, finish. The second row has
 * a zero update handler, which ends the list. */
const void *const x3_gEffectTestMenuRows[8] = {x3_gEffectTestMenuTitleText,
                                            x3_effectTestInit,
                                            x3_effectTestUpdate,
                                            x3_effectTestReleaseActors,
                                            &x3_gEffectTestMenuEndTitle,
                                            0,
                                            0,
                                            0};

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

const unsigned int x3_channelTableDebugPrefix[4] = {0xD0A0A12u, 0x1010E03u, 0x19000000u, 2};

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
