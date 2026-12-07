#include "common.h"
#include "main/menuStatusWindows.h"

typedef int s32;

typedef unsigned int u32;

typedef signed char s8;

typedef unsigned char u8;

#define CATEGORY_WINDOW_ROWS 0xA
#define offsetof(type, field) ((u32) & ((type *)0)->field)
#define CONTAINER_OF(member, type, field) ((type *)((void *)(member) - offsetof(type, field)))

/* Counter with a [start, end) range (same layout as include/main/listCursor.h). */
typedef struct WindowCursor {
    /* 0x00 */ s32 unk_00;
    /* 0x04 */ s32 stepPosition;
    /* 0x08 */ s32 lastStepPosition;
    /* 0x0C */ s32 windowStart;
    /* 0x10 */ s32 windowEnd;
    /* 0x14 */ s32 windowLastIndex;
    /* 0x18 */ s32 savedStepPosition;
    /* 0x1C */ s32 flag_a;
    /* 0x20 */ s32 flag_b;
    /* 0x24 */ s8 flag_c;
} WindowCursor;

/* One 36-byte bank record of the Database context, viewed from its percent word: the bank percentage (0 = nothing
 * unlocked yet) and the flag that makes the row show the new-entry marker. */
typedef struct CategoryBankRecord {
    s32 percent;     /* +0x00: the bank percentage */
    s32 hasNewEntry; /* +0x04: bank has entries to look at; tested by the draw loops */
    u8 unk_08[0x14 - 0x08];
    s32 title; /* +0x14 of the record: the bank title text passed to njStringSetLineText */
    u8 unk_18[0x24 - 0x18];
} CategoryBankRecord;

/* The Database context block (0x1DC4 bytes, cleared by databaseContextClear): the fields the category list reads. */
typedef struct DatabaseContext {
    s32 totalPercent; /* +0x00: the total percentage over all banks, shown by the total row */
    u8 unk_04[0x08 - 0x04];
    s32 listedBankCount; /* +0x08: number of banks with an unlocked entry; the row count of the list cursor */
    u8 unk_0C[0x30 - 0x0C];
    CategoryBankRecord bankRecords[29]; /* +0x30: 36-byte bank records, indexed by bank */
    u8 unk_444[0x44C - 0x444];
    s32 cursorBank; /* +0x44C: the bank under the list cursor */
    u8 unk_450[0x458 - 0x450];
    s32 windowEnd;   /* +0x458 */
    s32 cursorIndex; /* +0x45C: window start + cursor row */
    s32 windowStart; /* +0x460 */
    u8 unk_464[0x4A0 - 0x464];
    s32 listedBanks[0x647]; /* +0x4A0: listed banks, indexed by cursorIndex (window start + cursor row) */
    s32 listMode;           /* +0x1DBC: list mode, 0 = by category (rows), otherwise the plain panel */
    u8 unk_1DC0[0x1DC4 - 0x1DC0];
} DatabaseContext;

/* One row widget of the category list (also the total percentage row at gCategoryTotalRow, 0x1250 past the state
 * block). */
typedef struct CategoryRow {
    float offset_x; /* +0x00: left edge of the row, written first, reread after the plane calls */
    float offset_y; /* +0x04 */
    u8 unk_08[0x10 - 0x08];
    u8 plane_10[0xD0 - 0x10];  /* +0x10: name box (njPlaneInit target) */
    u8 plane_D0[0x190 - 0xD0]; /* +0xD0: percentage box (njPlaneInit target) */
    s32 title;                 /* +0x190: category title text, stored only when nonzero */
    s32 percentage;            /* +0x194: the percentage shown */
    s8 flag_198;               /* +0x198: row state 0..3 (normal, cursor, empty, cursor on empty) */
    s8 flag_199;               /* +0x199: when set the percentage box, % sign and digits are hidden */
    u8 unk_19A[0x1A4 - 0x19A];
} CategoryRow;

/* The whole work area of the category list (0x1F60 bytes): the code reaches its parts as offsets from
   gCategoryListState; gTopChoiceStrings (top choice strings), gCategoryRows (the ten rows),
   gCategoryTotalRow (total row), gTopChoiceCursor (top choice cursor), gCategoryListCursor (list cursor),
   gCategoryListScratch and gCategoryListHasEntries (new-entry flag) are labels inside it. */
typedef struct CategoryListState {
    DatabaseContext *context;
    u8 unk_04[0x10 - 0x04];
    u8 unk_10[0x1F60 - 0x10];
} CategoryListState;

/* The category list cursor at gCategoryListCursor, followed by its unread tail (0x134 bytes in all). */
typedef struct CategoryListCursor {
    WindowCursor cursor;
    u8 unk_28[0x134 - 0x28];
} CategoryListCursor;

static CategoryListState gCategoryListState;
extern CategoryListCursor gCategoryListCursor;
extern WindowCursor gTopChoiceCursor;
extern CategoryRow gCategoryTotalRow;
extern s32 gCategoryListHasEntries[4];
extern unsigned char x3_gDatabaseEntryFlags[];

/* Offsets of the list cursor and of the total row inside the work area at gCategoryListState. */
#define CATEGORY_CURSOR_OFFSET 0x141C
#define CATEGORY_TOTAL_ROW_OFFSET 0x1250
#define CATEGORY_FLAG_OFFSET 0x1F50
#define gCategoryStateOfCursor (*(CategoryListState *)((u8 *)&gCategoryListCursor.cursor - CATEGORY_CURSOR_OFFSET))
#define gCategoryStateOfTotalRow (*(CategoryListState *)((u8 *)&gCategoryTotalRow - CATEGORY_TOTAL_ROW_OFFSET))

void x3_listCursorSetWrapMode(WindowCursor *cursor, s8 value);
void x3_listCursorSetButtonPair(WindowCursor *cursor, s8 value);
void x3_listCursorSetItemCount(WindowCursor *cursor, s32 value);
void x3_listCursorSetWindowStart(WindowCursor *cursor, s32 value);
void x3_listCursorSetRow(WindowCursor *cursor, s32 value);
void x3_listCursorClear(WindowCursor *cursor);
void x3_listCursorSet(WindowCursor *cursor, s32 start, s32 end, s32 last);
s32 x3_listCursorGetPosition(WindowCursor *cursor);
s32 x3_listCursorGetRow(WindowCursor *cursor);
s32 x3_listCursorGetWindowStart(WindowCursor *cursor);
s32 x3_listCursorUpdate(WindowCursor *cursor);
void x3_sineWavesReset();

/* Empty hook: does nothing. */
void x3_categoryListNoop(void) {}

/* Stores context as the Database context pointer of the category list work area. */
void x3_categoryListBindContext(DatabaseContext *context) {
    gCategoryListState.context = context;
}

/* Restores the window (cursor row and window start) kept in the Database context into the list cursor, so the list
 * reopens on the row it was left on. */
void x3_categoryListWindowRestore(void) {
    CategoryListState *state;

    state = &gCategoryStateOfCursor;
    x3_listCursorSetRow(&gCategoryListCursor.cursor, state->context->windowEnd);
    x3_listCursorSetWindowStart(&gCategoryListCursor.cursor, state->context->windowStart);
}

/* Resets the list cursor to the top row and window start 0. */
void x3_categoryListWindowReset(void) {
    x3_listCursorSetRow(&gCategoryListCursor.cursor, 0);
    x3_listCursorSetWindowStart(&gCategoryListCursor.cursor, 0);
}

/* Returns gCategoryListHasEntries: 1 when the category under the cursor has unlocked entries. */
s32 x3_categoryListHasEntries(void) {
    return gCategoryListHasEntries[0];
}

/* The same work area seen at its tail: the mode copy (0x13F0), the panel width (0x1444) and the new-entry flag
 * (0x1F50). */
typedef struct CategoryListStateTail {
    u8 unk_00[0x13F0];
    s32 modeCopy;
    u8 unk_13F4[0x1444 - 0x13F4];
    s32 panelWidth;
    u8 unk_1448[0x1F50 - 0x1448];
    s32 hasEntriesFlag;
} CategoryListStateTail;

extern u8 gTopChoiceStrings[512];
extern float x3_gCategoryListLayout[];
s32 x3_databaseTextGet(s32 text);
void x3_njStringReset(void *string);
void x3_njStringSetPosition(void *string, float x, float y);
void x3_njStringSetFlags(void *string, s32 styleFlags);
void x3_njStringSetLineText(void *string, s32 limit);
void x3_njStringSetZoom(void *string, s32 zoomX, s32 zoomY);

/* Opens the top choice: builds its two lines (Database texts 47 and 48, "By Category" and "Alphabetical") and a
 * two-row cursor that starts on the current list mode. The cursor sits at offset 0x13E4 of gTopChoiceStrings. */
void x3_topChoiceOpen(void) {
    u8 *stringBuffer;
    u8 *choiceStringA;
    u8 *choiceStringB;
    WindowCursor *cursor;

    stringBuffer = gTopChoiceStrings;
    choiceStringA = stringBuffer;
    x3_njStringReset(choiceStringA);
    x3_njStringSetFlags(choiceStringA, 12);
    x3_njStringSetZoom(choiceStringA, 15, 15);
    x3_njStringSetPosition(choiceStringA, x3_gCategoryListLayout[20] + 28.0f, x3_gCategoryListLayout[21] + 1.0f);
    x3_njStringSetLineText(choiceStringA, x3_databaseTextGet(47));
    choiceStringB = stringBuffer + 256;
    x3_njStringReset(choiceStringB);
    x3_njStringSetFlags(choiceStringB, 12);
    x3_njStringSetZoom(choiceStringB, 15, 15);
    x3_njStringSetPosition(choiceStringB, x3_gCategoryListLayout[20] + 28.0f, x3_gCategoryListLayout[21] + 1.0f + 25.0f);
    x3_njStringSetLineText(choiceStringB, x3_databaseTextGet(48));
    cursor = (WindowCursor *)(stringBuffer + 5092);
    x3_listCursorClear(cursor);
    x3_listCursorSetWrapMode(cursor, 2);
    x3_listCursorSetItemCount(cursor, 2);
    x3_listCursorSet(cursor, 0, 0, 2);
    x3_listCursorSetButtonPair(cursor, 0);
    x3_listCursorSetWindowStart(cursor, 0);
    x3_listCursorSetRow(cursor, ((CategoryListState *)(stringBuffer - 16))->context->listMode);
}

/* Moves the top choice cursor (gTopChoiceCursor) with the pad, then reads its row; the value is not used. */
void x3_topChoiceCursorUpdate(void) {
    WindowCursor *topCursor;
    topCursor = &gTopChoiceCursor;
    x3_listCursorUpdate(&gTopChoiceCursor);
    x3_listCursorGetRow(&gTopChoiceCursor);
    topCursor = &gTopChoiceCursor;
}

s32 x3_xglFontGetDepthIndex(void);
s32 x3_xglFontGetStateMask(void);
void x3_xglFontSetDepthIndex(s32 index);
void x3_xglFontBindAtlas(void);
void x3_njStringDraw(void *string);

/* Draws the two lines of the top choice. The line under the cursor gets a framed bar whose level follows
 * menuPulseFastGet, the other one an empty frame. */
void x3_topChoiceDraw(void) {
    FontRect rect;
    s32 i;
    s32 colorIndex;
    s32 stateMask;
    s32 x;
    s32 y;

    colorIndex = x3_xglFontGetDepthIndex();
    stateMask = x3_xglFontGetStateMask();
    x3_xglFontSetDepthIndex(0x00FFFF01);
    x3_xglFontBindAtlas();
    for (i = 0; i < 2; i++) {
        x = ((s32)x3_gCategoryListLayout[20]) << 4;
        y = ((s32)x3_gCategoryListLayout[21] + i * 25) << 4;
        rect.left = x + 28664;
        rect.top = y + 29176;
        rect.right = x + 31704;
        rect.bottom = y + 29576;
        if (x3_listCursorGetRow(&gTopChoiceCursor) == i) {
            x3_rectDrawLevelFrame(&rect, (u8)(127 - (x3_menuPulseFastGet() >> 1)), 0);
        } else {
            x3_rectDrawLevelFrame(&rect, 0, 0);
        }
        x3_njStringDraw(gTopChoiceStrings + i * 256);
    }
    x3_fontQueueColorState(stateMask);
    x3_xglFontSetDepthIndex(colorIndex);
}

/* Reads the row count of the top choice cursor; the value is not used. */
void x3_topChoiceCountRead(void) {
    x3_listCursorGetPosition(&gTopChoiceCursor);
}

extern const float x3_gCategoryPanelDefaults[];
extern u8 gCategoryRows[4160];
void x3_categoryRowInit(CategoryRow *row);
void x3_categoryRowSetHidePercent(CategoryRow *row, s8 flagValue);
void x3_categoryRowPlace(CategoryRow *row, float x, float y);

/* Builds the ten category rows of mode 0: initialises each row widget and places it at its gCategoryListLayout
 * position, then stores the panel width 223 and clears the mode copy at 0x13F0. */
void x3_categoryRowsInit(void) {
    CategoryRow *row;
    s32 i;

    for (i = 0; i < 10; i++) {
        row = (CategoryRow *)(gCategoryRows + i * 416);
        x3_categoryRowInit(row);
        x3_categoryRowSetHidePercent(row, 0);
        x3_categoryRowPlace(row, x3_gCategoryListLayout[i * 2], x3_gCategoryListLayout[i * 2 + 1]);
    }
    ((CategoryListStateTail *)&gCategoryListState)->panelWidth = (s32)x3_gCategoryPanelDefaults[0];
    ((CategoryListStateTail *)&gCategoryListState)->modeCopy = 0;
}

void x3_linedPanelInit(u8 *host);
void x3_linedPanelSetTitle(u8 *host, s32 handle);
void x3_linedPanelSetLastRow(u8 *host, s32 value);
void x3_linedPanelSetWidth(u8 *host, float level);
void x3_linedPanelSetOffset(u8 *host, float x, float y);
void x3_linedPanelSetMargin(u8 *host, s32 value);
void x3_linedPanelSetRowSpacing(u8 *host, s32 value);
void x3_listFrameSetPosition(u8 *host, float x, float y);

/* Builds the plain panel of mode 1: sets its width (16 less when 11 or more banks are listed, to leave room for the
 * scroll bar), initialises the frame (plane host at offset 5200), then places the ten row strings and sets the mode
 * copy. */
void x3_categoryPanelInit(void) {
    u8 *planeHost;
    u8 *rowString;
    s32 i;

    ((CategoryListStateTail *)&gCategoryListState)->panelWidth = (s32)x3_gCategoryPanelDefaults[0];
    if (gCategoryListState.context->listedBankCount >= 11) {
        ((CategoryListStateTail *)&gCategoryListState)->panelWidth = (s32)(x3_gCategoryPanelDefaults[0] - 16.0f);
    }
    planeHost = (u8 *)&gCategoryListState + 5200;
    x3_linedPanelInit(planeHost);
    x3_linedPanelSetTitle(planeHost, x3_databaseTextGet(1));
    x3_linedPanelSetLastRow(planeHost, 10);
    x3_linedPanelSetWidth(planeHost, (float)((CategoryListStateTail *)&gCategoryListState)->panelWidth);
    x3_linedPanelSetOffset(planeHost, x3_gCategoryListLayout[0], x3_gCategoryListLayout[1]);
    x3_linedPanelSetMargin(planeHost, 16);
    x3_linedPanelSetRowSpacing(planeHost, 22);
    x3_listFrameSetPosition(planeHost, 14.0f, 4.0f);
    for (i = 0; i < 10; i++) {
        rowString = (u8 *)&gCategoryListState + 5456 + i * 256;
        x3_njStringReset(rowString);
        x3_njStringSetPosition(rowString, x3_gCategoryListLayout[0] + 14.0f,
                            ((x3_gCategoryListLayout[1] + (float)(i * 22)) + 14.0f) + 2.0f);
        x3_njStringSetZoom(rowString, 15, 15);
        x3_njStringSetFlags(rowString, 12);
    }
    ((CategoryListStateTail *)&gCategoryListState)->modeCopy = 1;
}

void x3_categoryRowsInit(void);
void x3_categoryPanelInit(void);

/* Sets up the category list for the current mode: builds the rows (mode 0) or the panel (mode 1), clears the
 * list cursor, gives it as many rows as there are listed banks with a window of at most CATEGORY_WINDOW_ROWS rows,
 * then calls sineWavesReset. */
void x3_categoryListSetup(void) {
    CategoryListState *state;
    s32 listMode;
    s32 listedCount;

    listMode = gCategoryListState.context->listMode;
    if (listMode == 0) {
        x3_categoryRowsInit();
    } else {
        x3_categoryPanelInit();
    }
    state = &gCategoryStateOfCursor;
    x3_listCursorClear(&gCategoryListCursor.cursor);
    x3_listCursorSetWrapMode(&gCategoryListCursor.cursor, 2);
    x3_listCursorSetButtonPair(&gCategoryListCursor.cursor, 0);
    listedCount = state->context->listedBankCount;
    if (listedCount < CATEGORY_WINDOW_ROWS) {
        x3_listCursorSetItemCount(&gCategoryListCursor.cursor, listedCount);
        x3_listCursorSet(&gCategoryListCursor.cursor, 0, 0, state->context->listedBankCount);
    } else {
        x3_listCursorSetItemCount(&gCategoryListCursor.cursor, listedCount);
        x3_listCursorSet(&gCategoryListCursor.cursor, 0, 0, CATEGORY_WINDOW_ROWS);
    }
    x3_sineWavesReset();
}

void x3_listCursorSetWindowSize(WindowCursor *cursor, s32 value);

/* Counts the banks of the ten-row window whose percentage is nonzero and stores the count as the cursor last index.
 * No caller. */
void x3_categoryListCountListed(void) {
    s32 start;
    s32 rowIndex;
    s32 countedBanks;
    s32 i;

    start = x3_listCursorGetWindowStart(&gCategoryListCursor.cursor);
    countedBanks = 0;
    rowIndex = start;
    for (i = 0; i < 10; i++) {
        if (gCategoryStateOfCursor.context->bankRecords[rowIndex].percent != 0) {
            countedBanks++;
        }
        rowIndex++;
    }
    x3_listCursorSetWindowSize(&gCategoryListCursor.cursor, countedBanks);
}

void x3_categoryRowSetTitle(CategoryRow *row, s32 limit);
void x3_categoryRowSetPercent(CategoryRow *row, s32 percentage);
void x3_categoryRowSetState(CategoryRow *row, s8 flagValue);

/* Refreshes the ten row widgets of mode 0 from the bank records of the window: each row gets its state, title and
 * percentage, and gCategoryListHasEntries is set when the bank under the cursor has entries. The goto loop is kept: its
 * emitted order decides the match. */
void x3_categoryRowsUpdate(void) {
    WindowCursor *cursor;
    CategoryListState *state;
    CategoryRow *row;
    s32 windowStart;
    s32 bankRecordOffset;
    s32 percentProbeOffset;
    s32 markerProbeOffset;
    s32 index;

    cursor = (WindowCursor *)((u8 *)&gCategoryListState + 0x141C);
    index = 0;
    if (index == 0) {
        windowStart = x3_listCursorGetWindowStart(cursor);
    }
    state = &gCategoryListState;
    bankRecordOffset = windowStart * 36;
    row = (CategoryRow *)((u8 *)cursor - 4620);
    markerProbeOffset = 32;
    percentProbeOffset = bankRecordOffset + 32;
nextStep: {
    if (*(s32 *)((u8 *)state->context + percentProbeOffset + 16) == 0) {
        x3_categoryRowSetState(row, 2);
    } else {
        x3_categoryRowSetState(row, 0);
    }
    percentProbeOffset += 36;
    if (index == gCategoryListState.context->cursorBank) {
        if (*(s32 *)((u8 *)gCategoryListState.context + markerProbeOffset + 16) == 0) {
            x3_categoryRowSetState(row, 3);
        } else {
            x3_categoryRowSetState(row, 1);
            ((CategoryListStateTail *)&gCategoryListState)->hasEntriesFlag = 1;
        }
    }
    markerProbeOffset += 36;
    x3_categoryRowSetTitle(row, *(s32 *)(bankRecordOffset + (u32)state->context + 20));
    index++;
    x3_categoryRowSetPercent(row, *(s32 *)(bankRecordOffset + (u32)state->context + 48));
    row = (CategoryRow *)((u8 *)row + 416);
    bankRecordOffset += 36;
}

    if (index < 10) {
        goto nextStep;
    }
    ((CategoryListStateTail *)&gCategoryListState)->modeCopy = gCategoryListState.context->listMode;
}

void x3_njStringSetTint(void *string, x3_s64 value);
void x3_listFrameSetPlane(void *plane);

/* Refreshes the ten row strings of mode 1: each row shows its bank title, dark when the bank has no entries, grey
 * when it has, highlighted on the bank under the cursor, then the frame plane is placed. */
void x3_categoryPanelRowsRefresh(void) {
    s32 start;
    s32 i;
    s32 recordIndex;

    start = x3_listCursorGetWindowStart((WindowCursor *)((u8 *)&gCategoryListState + CATEGORY_CURSOR_OFFSET));
    for (i = 0; i < 10; i++) {
        recordIndex = gCategoryListState.context->listedBanks[start + i];
        if (gCategoryListState.context->bankRecords[recordIndex].percent == 0) {
            x3_njStringSetTint((u8 *)&gCategoryListState + 5456 + i * 256, 0x80323232);
        } else {
            x3_njStringSetTint((u8 *)&gCategoryListState + 5456 + i * 256, 0x80626262);
        }
        if (recordIndex == gCategoryListState.context->cursorBank) {
            if (gCategoryListState.context->bankRecords[recordIndex].percent == 0) {
                x3_njStringSetTint((u8 *)&gCategoryListState + 5456 + i * 256, 0x80323232);
            } else {
                x3_njStringSetTint((u8 *)&gCategoryListState + 5456 + i * 256, 0x80767B5D);
                ((CategoryListStateTail *)&gCategoryListState)->hasEntriesFlag = 1;
            }
        }
        if (i < gCategoryListState.context->listedBankCount) {
            x3_njStringSetLineText((u8 *)&gCategoryListState + 5456 + i * 256,
                                ((CategoryBankRecord *)gCategoryListState.context)[recordIndex].title);
        } else {
            x3_njStringSetLineText((u8 *)&gCategoryListState + 5456 + i * 256, 0);
        }
    }
    ((CategoryListStateTail *)&gCategoryListState)->modeCopy = gCategoryListState.context->listMode;
    x3_listFrameSetPlane((u8 *)&gCategoryListState + 5200);
}

void x3_categoryRowsUpdate(void);
void x3_categoryPanelRowsRefresh(void);

/* Per-frame refresh of the category list: clears gCategoryListHasEntries and the window start, moves the list cursor
 * with the pad (unless bit 0 of gDatabaseEntryFlags[0], the notice flag, is set), stores the cursor row and window
 * start in the context and the bank under the cursor, refreshes the rows or the panel by mode, and sets the total
 * percentage row. */
void x3_categoryListUpdate(void) {
    CategoryListState *state;
    WindowCursor *listCursor;
    s32 windowEnd;
    s32 windowStart;
    s32 cursorBank;
    s32 cursorIndex;
    s32 listMode;

    state = &gCategoryListState;
    listCursor = (WindowCursor *)((u8 *)state + CATEGORY_CURSOR_OFFSET);
    *(s32 *)((u8 *)state + CATEGORY_FLAG_OFFSET) = 0;
    state->context->windowStart = 0;
    windowEnd = x3_gDatabaseEntryFlags[0];
    if (!(windowEnd & 1)) {
        x3_listCursorUpdate(listCursor);
    }
    windowEnd = x3_listCursorGetRow(listCursor);
    state->context->windowEnd = windowEnd;
    windowStart = x3_listCursorGetWindowStart(listCursor);
    state->context->windowStart = windowStart;
    cursorIndex = state->context->windowEnd + windowStart;
    listMode = state->context->listMode;
    state->context->cursorIndex = cursorIndex;
    cursorBank = state->context->listedBanks[cursorIndex];
    state->context->cursorBank = cursorBank;
    if (listMode == 0) {
        x3_categoryRowsUpdate();
    } else {
        x3_categoryPanelRowsRefresh();
    }
    x3_categoryRowSetPercent(&gCategoryTotalRow, gCategoryStateOfTotalRow.context->totalPercent);
}

void x3_categoryRowDraw(CategoryRow *row);
void x3_categoryTotalRowDraw(CategoryRow *row);
void x3_planeSineFadeDraw(s32 x, s32 y, s32 mode);
void x3_xglFontFlush(void);

/* Draws the ten category rows of mode 0: each row is drawn, and when its bank has a new entry the pulsing marker
 * is drawn at its left edge. The total percentage row is drawn last. */
void x3_categoryRowsDraw(void) {
    CategoryRow *row;
    u8 *rows;
    u8 **contextPointerSlot;
    u8 *context;
    s32 bankRecordOffset;
    s32 rowOffset;
    s32 i;
    float markerOffsetY;

    rows = gCategoryRows;
    contextPointerSlot = (u8 **)(rows - 528);
    row = (CategoryRow *)rows;
    markerOffsetY = 2.0f;
    bankRecordOffset = 48;
    rowOffset = 0;
    i = 9;
    do {
        x3_categoryRowDraw((CategoryRow *)((u8 *)rowOffset + (u32)rows));
        rowOffset += 416;
        context = *contextPointerSlot;
        if (*(s32 *)(context + bankRecordOffset + 4) != 0) {
            x3_planeSineFadeDraw((s32)row->offset_x, (s32)(row->offset_y + markerOffsetY), 1);
        }
        bankRecordOffset += 36;
        row = (CategoryRow *)((u8 *)row + 416);
        i--;
    } while (i >= 0);
    x3_xglFontFlush();
    x3_categoryTotalRowDraw(&gCategoryTotalRow);
}

extern u8 gCategoryListScratch[2560];
void x3_listFrameSetPlane(void *host);
u32 x3_sineWaveMidGet(void);
s32 x3_linedPanelGetHeight(u8 *host);
void x3_listFrameDraw(u8 *p);

/* Draws the plain panel of mode 1: the frame, the ten row strings with their new-entry markers, the cursor bar in
 * a blinking colour, the scroll bar when 11 or more banks are listed, and the total percentage row. */
void x3_categoryPanelDraw(void) {
    FontRect rect;
    FontRect rectB;
    CategoryListState *state;
    float *panelOrigin;
    s32 windowStart;
    s32 windowEnd;
    s32 colorIndex;
    s32 rowY;
    s32 i;
    s32 recordIndex;
    s32 barLevel;
    s32 levelFifth;
    unsigned long long blinkAlpha;
    unsigned long long blinkColour;

    windowStart = x3_listCursorGetWindowStart(&gCategoryListCursor.cursor);
    windowEnd = x3_listCursorGetRow(&gCategoryListCursor.cursor);
    colorIndex = x3_xglFontGetDepthIndex();
    x3_listFrameDraw((u8 *)&gCategoryListCursor + 52);
    rowY = 0;
    for (i = 0; i < 10; i++) {
        recordIndex = gCategoryStateOfCursor.context->listedBanks[windowStart + i];
        x3_njStringDraw((u8 *)&gCategoryListCursor + 308 + i * 256);
        if (gCategoryStateOfCursor.context->bankRecords[recordIndex].hasNewEntry != 0) {
            if (i < gCategoryStateOfCursor.context->listedBankCount) {
                x3_planeSineFadeDraw((s32)x3_gCategoryListLayout[0], (s32)(x3_gCategoryListLayout[1] + 16.0f + (float)rowY), 1);
            }
        }
        rowY += 22;
    }
    state = &gCategoryListState;
    x3_fontQueueDepthTest(0);
    panelOrigin = x3_gCategoryListLayout;
    rect.left = ((s32)panelOrigin[0] << 4) + 28664;
    levelFifth = ((CategoryListStateTail *)state)->panelWidth / 5;
    rect.top = ((s32)(panelOrigin[1] + (float)(windowEnd * 22) + 14.0f + 2.0f) << 4) + 29176;
    rect.bottom = ((s32)(panelOrigin[1] + (float)(windowEnd * 22) + 14.0f + 2.0f + 22.0f) << 4) + 29176;
    rect.right = ((s32)(panelOrigin[0] + (float)levelFifth) << 4) + 28664;
    x3_xglFontSetDepthIndex(0x00FFFFF0);
    blinkAlpha = ((x3_sineWaveMidGet() >> 1) & 0xff) + 42;
    blinkColour = (blinkAlpha << 24) | 0x00E3FF5F;
    x3_fontQueueRectTwoColors(&rect, 0x00E3FF5F, blinkColour, 257);
    barLevel = ((CategoryListStateTail *)state)->panelWidth;
    levelFifth = barLevel / 5;
    rect.right = ((s32)(panelOrigin[0] + (float)barLevel) << 4) + 28664;
    rect.left = ((s32)(panelOrigin[0] + (float)levelFifth) << 4) + 28664;
    blinkAlpha = ((x3_sineWaveMidGet() >> 1) & 0xff) + 42;
    blinkColour = (blinkAlpha << 24) | 0x00E3FF5F;
    x3_fontQueueRectTwoColors(&rect, blinkColour, 0x00E3FF5F, 257);
    x3_xglFontSetDepthIndex(colorIndex);
    if (state->context->listedBankCount >= 11) {
        s32 barRightX;
        s32 barLeftX;
        barRightX = (unsigned short)((CategoryListStateTail *)state)->panelWidth + (s32)panelOrigin[0];
        barLeftX = barRightX << 4;
        barLeftX += 28664;
        rectB.left = barLeftX;
        rectB.top = ((s32)panelOrigin[1] << 4) + 29176;
        rectB.right = (barRightX << 4) + 28920;
        rectB.bottom = ((s32)(panelOrigin[1] + (float)x3_linedPanelGetHeight((u8 *)state + 5200)) << 4) + 29176;
        x3_xglFontBindAtlas();
        x3_scrollBarDraw(&rectB, state->context->listedBankCount, 10, windowStart);
    }
    x3_categoryTotalRowDraw((u8 *)state + 4688);
    x3_xglFontFlush();
}

void x3_categoryRowsDraw(void);
void x3_categoryPanelDraw(void);

/* Draws the category list: the rows when the list mode is 0, otherwise the plain panel. */
void x3_categoryListDraw(void) {
    s32 listMode;

    listMode = gCategoryListState.context->listMode;
    if (listMode == 0) {
        x3_categoryRowsDraw();
        return;
    }
    x3_categoryPanelDraw();
}

/* Reads the row count of the list cursor; the value is not used. No caller. */
void x3_categoryListCountRead(void) {
    x3_listCursorGetPosition(&gCategoryListCursor.cursor);
}

void x3_njPlaneInit(void *element);

/* Initialises both planes of a row widget and clears its two state fields. */
void x3_categoryRowInit(CategoryRow *row) {
    x3_njPlaneInit(row->plane_10);
    x3_njPlaneInit(row->plane_D0);
    row->flag_198 = 0;
    row->flag_199 = 0;
}

/* Stores title as the row's category title unless it is zero. */
void x3_categoryRowSetTitle(CategoryRow *row, s32 limit) {
    if (limit != 0) {
        row->title = limit;
    }
}

/* Stores percentage as the row's percentage. */
void x3_categoryRowSetPercent(CategoryRow *row, s32 percentage) {
    row->percentage = percentage;
}

extern const float x3_gCategoryRowPlaneOrigins[4];
void x3_njPlaneSetSize(void *plane, float x, float y);
void x3_njPlaneSetOffset(void *plane, float x, float y);
void x3_njPlaneSetTintWord(void *plane, unsigned long long color);

/* Places one row at (x, y): sets its offsets, the origins and offsets of its two planes (name box and percentage box)
 * and their tint word. */
void x3_categoryRowPlace(CategoryRow *row, float x, float y) {
    const float *planeOrigins = x3_gCategoryRowPlaneOrigins;

    row->offset_x = x;
    row->offset_y = y;
    x3_njPlaneSetSize(row->plane_10, planeOrigins[0], planeOrigins[1]);
    x3_njPlaneSetSize(row->plane_D0, planeOrigins[2], planeOrigins[3]);
    x3_njPlaneSetOffset(row->plane_10, row->offset_x, row->offset_y);
    x3_njPlaneSetOffset(row->plane_D0, row->offset_x + 152.0f, row->offset_y);
    x3_njPlaneSetTintWord(row->plane_10, 0x73221E1D);
    x3_njPlaneSetTintWord(row->plane_D0, 0x73221E1D);
}

/* Stores flagValue in flag_199; when it is nonzero the percentage box, the % sign and the digits are hidden. */
void x3_categoryRowSetHidePercent(CategoryRow *row, s8 flagValue) {
    row->flag_199 = flagValue;
}

/* Stores flagValue in flag_198, the row state (colours and highlight) that categoryRowDraw switches on. */
void x3_categoryRowSetState(CategoryRow *row, s8 flagValue) {
    row->flag_198 = flagValue;
}

void x3_njPlaneDrawBoxBlend(void *plane, s32 inset, u32 colour, u32 blendMode);
void x3_njPlaneDrawDefault(void *plane, s32 level);
s32 x3_xglFontDrawDigits(s32 x, s32 y, s32 value, s32 count);

/* Draws one category row: its name box, the title and % texts, the state colouring and highlight (flag_198) and the
 * percentage digits when flag_199 is clear. */
void x3_categoryRowDraw(CategoryRow *row) {
    u8 limitString[0x100];
    u8 percentString[0x100];
    short rect[4];
    s32 colourIndex;
    s32 rowState;

    colourIndex = x3_xglFontGetDepthIndex();
    rect[0] = (short)(((s32)((float *)row->plane_10)[0] << 4) + 28664);
    rect[1] = (short)(((s32)((float *)row->plane_10)[1] << 4) + 29176);
    rect[2] = (short)(((s32)(((float *)row->plane_10)[0] + x3_gCategoryRowPlaneOrigins[0]) << 4) + 28664);
    rect[3] = (short)(((s32)(((float *)row->plane_10)[1] + x3_gCategoryRowPlaneOrigins[1]) << 4) + 29176);
    x3_njStringReset(percentString);
    x3_njStringSetPosition(percentString, row->offset_x + 194.0f, row->offset_y + 1.0f);
    x3_njStringSetFlags(percentString, 0xC);
    x3_njStringSetLineText(percentString, (s32) "%");
    x3_njStringReset(limitString);
    x3_njStringSetPosition(limitString, row->offset_x + 11.0f, row->offset_y + 1.0f);
    x3_njStringSetFlags(limitString, 4);
    x3_njStringSetZoom(limitString, 15, 15);
    x3_njStringSetLineText(limitString, row->title);
    x3_njPlaneDrawBoxBlend(row->plane_10, 0x22, 0x73312A29, 1);
    if (row->flag_199 == 0) {
        x3_njPlaneDrawDefault(row->plane_D0, 0);
    }

    rowState = row->flag_198;
    switch (rowState) {
    case 1:
        x3_njStringSetTint(percentString, ((x3_s64)0x8076 << 0x10) | 0x7B5D);
        x3_njStringSetTint(limitString, ((x3_s64)0x8076 << 0x10) | 0x7B5D);
        x3_fontQueueDepthTest(0);
        x3_xglFontSetDepthIndex(0xFFFFF0);
        x3_fontQueueRectTwoColors(rect, ((x3_s64)(((x3_sineWaveMidGet() >> 1) & 0xFF) + 10) << 24) | 0xE3FF5F, 0xE3FF5F, 257);
        x3_fontQueueColorState(0x80767B5D);
        break;
    case 3:
        x3_njStringSetTint(percentString, ((x3_s64)0x8032 << 0x10) | 0x3232);
        x3_njStringSetTint(limitString, ((x3_s64)0x8032 << 0x10) | 0x3232);
        x3_fontQueueDepthTest(0);
        x3_xglFontSetDepthIndex(0xFFFFF0);
        x3_fontQueueRectTwoColors(rect, ((x3_s64)(((x3_sineWaveMidGet() >> 1) & 0xFF) + 10) << 24) | 0xE3FF5F, 0xE3FF5F, 257);
        x3_fontQueueColorState(0x80323232);
        break;
    case 2:
        x3_njStringSetTint(percentString, ((x3_s64)0x8032 << 0x10) | 0x3232);
        x3_njStringSetTint(limitString, ((x3_s64)0x8032 << 0x10) | 0x3232);
        x3_fontQueueColorState(0x80323232);
        break;
    case 0:
    default:
        x3_njStringSetTint(percentString, ((x3_s64)0x8065 << 0x10) | 0x6565);
        x3_njStringSetTint(limitString, ((x3_s64)0x8065 << 0x10) | 0x6565);
        x3_fontQueueColorState(0x80656565);
        break;
    }

    if (row->flag_199 == 0) {
        x3_njStringDraw(percentString);
    }
    x3_njStringDraw(limitString);
    x3_xglFontBindAtlas();
    x3_xglFontSetDepthIndex(0xFFFFF0);
    if (row->flag_199 == 0) {
        x3_xglFontDrawDigits((((s32)row->offset_x << 4) + 31672) & 0xFFF8, (((s32)row->offset_y << 4) + 29224) & 0xFFF8,
                          row->percentage, 16);
    }
    x3_xglFontSetDepthIndex(colourIndex);
}

void x3_njPlaneSetTint(void *plane, float r, float g, float b);
void x3_njPlaneSetLevel(void *plane, float level);
s32 x3_xglFontDrawStringScaled(s32 x, s32 y, s32 text, s32 scale);

/* Draws the total percentage row at layout point 11: two dark planes, the % sign, the caption (Database text 4) and
 * the total percentage digits. */
void x3_categoryTotalRowDraw(CategoryRow *row) {
    u8 labelString[0x100];
    void *barPlaneLeft;
    void *barPlaneRight;
    const float *planeOrigins;
    s32 text;

    planeOrigins = x3_gCategoryRowPlaneOrigins;
    barPlaneLeft = row->plane_10;
    x3_njPlaneInit(barPlaneLeft);
    barPlaneRight = row->plane_D0;
    x3_njPlaneInit(barPlaneRight);
    row->offset_x = x3_gCategoryListLayout[22];
    row->offset_y = x3_gCategoryListLayout[23];
    x3_njPlaneSetSize(barPlaneLeft, planeOrigins[2], planeOrigins[3]);
    x3_njPlaneSetSize(barPlaneRight, planeOrigins[2], planeOrigins[3]);
    x3_njPlaneSetOffset(barPlaneLeft, row->offset_x, row->offset_y);
    x3_njPlaneSetOffset(barPlaneRight, row->offset_x + 71.0f, row->offset_y);
    x3_njPlaneSetTint(barPlaneLeft, 29.0f, 30.0f, 34.0f);
    x3_njPlaneSetLevel(barPlaneLeft, 115.0f);
    x3_njPlaneSetTint(barPlaneRight, 27.0f, 28.0f, 32.0f);
    x3_njPlaneSetLevel(barPlaneRight, 115.0f);
    x3_njStringReset(labelString);
    x3_njStringSetPosition(labelString, row->offset_x + 113.0f, row->offset_y);
    x3_njStringSetFlags(labelString, 0xC);
    x3_njStringSetLineText(labelString, (s32) "%");
    x3_njStringSetTint(labelString, ((x3_s64)0x8062 << 0x10) | 0x6262);
    x3_njPlaneDrawBoxBlend(barPlaneLeft, 0x22, 0x73312A29, 1);
    x3_njPlaneDrawDefault(barPlaneRight, 0);
    x3_njStringDraw(labelString);
    x3_xglFontBindAtlas();
    x3_xglFontSetDepthIndex(0xFFFFF0);
    x3_fontQueueColorState(-0x7FA9D1D3);
    text = x3_databaseTextGet(4);
    x3_xglFontDrawStringScaled((((s32)row->offset_x << 4) + 0x7088) & 0xFFF8,
                            (((s32)row->offset_y << 4) + 0x7258) & 0xFFF8, text, 0xE);
    x3_fontQueueColorState(-0x7F9D9D9E);
    x3_xglFontDrawDigits((((s32)row->offset_x << 4) + 0x76D8) & 0xFFF8, (((s32)row->offset_y << 4) + 0x7228) & 0xFFF8,
                      row->percentage, 0x10);
}

extern u8 gTopChoiceStrings[512];
extern u8 gCategoryRows[4160];
extern u8 gCategoryListScratch[2560];

const float x3_gCategoryRowPlaneOrigins[4] = {152.0f, 25.0f, 71.0f, 25.0f};

const float x3_gCategoryPanelDefaults[4] = {223.0f, 25.0f, 0.0f, 0.0f};

float x3_gCategoryListLayout[24] = {32.0f, 47.0f,  32.0f, 72.0f,  32.0f, 97.0f,  32.0f,  122.0f,
                                 32.0f, 147.0f, 32.0f, 172.0f, 32.0f, 197.0f, 32.0f,  222.0f,
                                 32.0f, 247.0f, 32.0f, 272.0f, 16.0f, 47.0f,  113.0f, 346.0f};

/* .bss, autobss: the uninitialized data of this file, in address order. */
static CategoryListState gCategoryListState;
