#include "common.h"
#include "main/databaseContext.h"
#include "main/fontQueue.h"
#include "main/listFrame.h"
#include "main/menuStatusWindows.h"
#include "main/njPlane.h"
#include "main/njString.h"
#include "main/padStatus.h"
#include "main/planeHost.h"
#include "main/selectPanel.h"
#include "main/sineWaves.h"
#include "main/xglFontDraw.h"
#include "main/xgl_font.h"
#include "main/categoryList.h"

#define CATEGORY_WINDOW_ROWS 0xA
#define CATEGORY_ROW_COUNT 10

/* Port: the work area of the category list is a record with named members. The original reached the rows, the cursors,
 * the lined panel and the row strings as offsets from one block (the labels gCategoryRows, gCategoryTotalRow, gTopChoiceCursor,
 * gCategoryListCursor and gCategoryListHasEntries were places inside it). The strings and the planes grew with their
 * pointers, so no offset of the original holds. */

/* Counter with a [start, end) range (same layout as ListCursor of listCursor.c). */
typedef struct WindowCursor {
    s32 unk_00;
    s32 stepPosition;
    s32 lastStepPosition;
    s32 windowStart;
    s32 windowEnd;
    s32 windowLastIndex;
    s32 savedStepPosition;
    s32 flag_a;
    s32 flag_b;
    s8 flag_c;
} WindowCursor;

/* One row widget of the category list (also the total percentage row): the name box, the percentage box, the title and
 * the percentage shown. rowState is 0..3 (normal, cursor, empty, cursor on empty), hidePercent hides the percentage box,
 * the % sign and the digits. */
typedef struct CategoryRow {
    f32 offset_x; /* left edge of the row, written first, reread after the plane calls */
    f32 offset_y;
    u8 unk_08[8];
    DrawPlaneSlot nameBox;    /* njPlaneInit target */
    DrawPlaneSlot percentBox; /* njPlaneInit target */
    const char *title;        /* category title text, stored only when nonzero */
    s32 percentage;
    s8 rowState;
    s8 hidePercent;
} CategoryRow;

/* The whole work area of the category list. */
typedef struct CategoryListState {
    DatabaseContext *context;
    NjString topChoice[2];
    CategoryRow rows[CATEGORY_ROW_COUNT];
    CategoryRow totalRow;
    s32 modeCopy;
    WindowCursor topCursor;
    WindowCursor listCursor;
    s32 panelWidth;
    ListFrame panel;
    NjString rowStrings[CATEGORY_ROW_COUNT];
    s32 hasEntriesFlag;
} CategoryListState;

static CategoryListState gCategoryListState;

void x3_listCursorSetWrapMode(WindowCursor *cursor, s8 value);
void x3_listCursorSetButtonPair(WindowCursor *cursor, s8 value);
void x3_listCursorSetItemCount(WindowCursor *cursor, s32 value);
void x3_listCursorSetWindowStart(WindowCursor *cursor, s32 value);
void x3_listCursorSetRow(WindowCursor *cursor, s32 value);
void x3_listCursorSetWindowSize(WindowCursor *cursor, s32 value);
void x3_listCursorClear(WindowCursor *cursor);
void x3_listCursorSet(WindowCursor *cursor, s32 start, s32 end, s32 last);
s32 x3_listCursorGetPosition(WindowCursor *cursor);
s32 x3_listCursorGetRow(WindowCursor *cursor);
s32 x3_listCursorGetWindowStart(WindowCursor *cursor);
s32 x3_listCursorUpdate(WindowCursor *cursor);
void x3_planeSineFadeDraw(s32 x, s32 y);

extern const float x3_gCategoryPanelDefaults[];
extern const float x3_gCategoryRowPlaneOrigins[4];
extern float x3_gCategoryListLayout[];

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

    state = &gCategoryListState;
    x3_listCursorSetRow(&state->listCursor, state->context->cursors.categoryRow);
    x3_listCursorSetWindowStart(&state->listCursor, state->context->cursors.categoryWindowStart);
}

/* Resets the list cursor to the top row and window start 0. */
void x3_categoryListWindowReset(void) {
    x3_listCursorSetRow(&gCategoryListState.listCursor, 0);
    x3_listCursorSetWindowStart(&gCategoryListState.listCursor, 0);
}

/* Returns 1 when the category under the cursor has unlocked entries. */
s32 x3_categoryListHasEntries(void) {
    return gCategoryListState.hasEntriesFlag;
}

/* Opens the top choice: builds its two lines (Database texts 47 and 48, "By Category" and "Alphabetical") and a
 * two-row cursor that starts on the current list mode. */
void x3_topChoiceOpen(void) {
    NjString *choiceStringA;
    NjString *choiceStringB;
    WindowCursor *cursor;

    choiceStringA = &gCategoryListState.topChoice[0];
    x3_njStringReset(choiceStringA);
    x3_njStringSetFlags(choiceStringA, 12);
    x3_njStringSetZoom(choiceStringA, 15, 15);
    x3_njStringSetPosition(choiceStringA, x3_gCategoryListLayout[20] + 28.0f, x3_gCategoryListLayout[21] + 1.0f);
    x3_njStringSetLineText(choiceStringA, x3_databaseTextGet(47));
    choiceStringB = &gCategoryListState.topChoice[1];
    x3_njStringReset(choiceStringB);
    x3_njStringSetFlags(choiceStringB, 12);
    x3_njStringSetZoom(choiceStringB, 15, 15);
    x3_njStringSetPosition(choiceStringB, x3_gCategoryListLayout[20] + 28.0f, x3_gCategoryListLayout[21] + 1.0f + 25.0f);
    x3_njStringSetLineText(choiceStringB, x3_databaseTextGet(48));
    cursor = &gCategoryListState.topCursor;
    x3_listCursorClear(cursor);
    x3_listCursorSetWrapMode(cursor, 2);
    x3_listCursorSetItemCount(cursor, 2);
    x3_listCursorSet(cursor, 0, 0, 2);
    x3_listCursorSetButtonPair(cursor, 0);
    x3_listCursorSetWindowStart(cursor, 0);
    x3_listCursorSetRow(cursor, gCategoryListState.context->workAreaSelector);
}

/* Moves the top choice cursor with the pad, then reads its row; the value is not used. */
void x3_topChoiceCursorUpdate(void) {
    x3_listCursorUpdate(&gCategoryListState.topCursor);
    x3_listCursorGetRow(&gCategoryListState.topCursor);
}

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
        if (x3_listCursorGetRow(&gCategoryListState.topCursor) == i) {
            x3_rectDrawLevelFrame(&rect, (u8)(127 - (x3_menuPulseFastGet() >> 1)), 0);
        } else {
            x3_rectDrawLevelFrame(&rect, 0, 0);
        }
        x3_njStringDraw(&gCategoryListState.topChoice[i]);
    }
    x3_fontQueueColorState(stateMask);
    x3_xglFontSetDepthIndex(colorIndex);
}

/* Reads the position of the top choice cursor. The Database screen takes it as the list mode. */
s32 x3_topChoiceCountRead(void) {
    return x3_listCursorGetPosition(&gCategoryListState.topCursor);
}

void x3_categoryRowInit(CategoryRow *row);
void x3_categoryRowSetHidePercent(CategoryRow *row, s8 flagValue);
void x3_categoryRowPlace(CategoryRow *row, float x, float y);

/* Builds the ten category rows of mode 0: initialises each row widget and places it at its gCategoryListLayout
 * position, then stores the panel width 223 and clears the mode copy. */
void x3_categoryRowsInit(void) {
    CategoryRow *row;
    s32 i;

    for (i = 0; i < CATEGORY_ROW_COUNT; i++) {
        row = &gCategoryListState.rows[i];
        x3_categoryRowInit(row);
        x3_categoryRowSetHidePercent(row, 0);
        x3_categoryRowPlace(row, x3_gCategoryListLayout[i * 2], x3_gCategoryListLayout[i * 2 + 1]);
    }
    gCategoryListState.panelWidth = (s32)x3_gCategoryPanelDefaults[0];
    gCategoryListState.modeCopy = 0;
}

/* Builds the plain panel of mode 1: sets its width (16 less when 11 or more banks are listed, to leave room for the
 * scroll bar), initialises the frame, then places the ten row strings and sets the mode copy. */
void x3_categoryPanelInit(void) {
    ListFrame *planeHost;
    NjString *rowString;
    s32 i;

    gCategoryListState.panelWidth = (s32)x3_gCategoryPanelDefaults[0];
    if (gCategoryListState.context->listedSlotCount >= 11) {
        gCategoryListState.panelWidth = (s32)(x3_gCategoryPanelDefaults[0] - 16.0f);
    }
    planeHost = &gCategoryListState.panel;
    x3_linedPanelInit(planeHost);
    x3_linedPanelSetTitle(planeHost, x3_databaseTextGet(1));
    x3_linedPanelSetLastRow(planeHost, 10);
    x3_linedPanelSetWidth(planeHost, (float)gCategoryListState.panelWidth);
    x3_linedPanelSetOffset(planeHost, x3_gCategoryListLayout[0], x3_gCategoryListLayout[1]);
    x3_linedPanelSetMargin(planeHost, 16);
    x3_linedPanelSetRowSpacing(planeHost, 22);
    x3_listFrameSetPosition(planeHost, 14.0f, 4.0f);
    for (i = 0; i < CATEGORY_ROW_COUNT; i++) {
        rowString = &gCategoryListState.rowStrings[i];
        x3_njStringReset(rowString);
        x3_njStringSetPosition(rowString, x3_gCategoryListLayout[0] + 14.0f,
                               ((x3_gCategoryListLayout[1] + (float)(i * 22)) + 14.0f) + 2.0f);
        x3_njStringSetZoom(rowString, 15, 15);
        x3_njStringSetFlags(rowString, 12);
    }
    gCategoryListState.modeCopy = 1;
}

/* Sets up the category list for the current mode: builds the rows (mode 0) or the panel (mode 1), clears the
 * list cursor, gives it as many rows as there are listed banks with a window of at most CATEGORY_WINDOW_ROWS rows,
 * then calls sineWavesReset. */
void x3_categoryListSetup(void) {
    CategoryListState *state;
    s32 listMode;
    s32 listedCount;

    state = &gCategoryListState;
    listMode = state->context->workAreaSelector;
    if (listMode == 0) {
        x3_categoryRowsInit();
    } else {
        x3_categoryPanelInit();
    }
    x3_listCursorClear(&state->listCursor);
    x3_listCursorSetWrapMode(&state->listCursor, 2);
    x3_listCursorSetButtonPair(&state->listCursor, 0);
    listedCount = state->context->listedSlotCount;
    if (listedCount < CATEGORY_WINDOW_ROWS) {
        x3_listCursorSetItemCount(&state->listCursor, listedCount);
        x3_listCursorSet(&state->listCursor, 0, 0, state->context->listedSlotCount);
    } else {
        x3_listCursorSetItemCount(&state->listCursor, listedCount);
        x3_listCursorSet(&state->listCursor, 0, 0, CATEGORY_WINDOW_ROWS);
    }
    x3_sineWavesReset();
}

/* Counts the banks of the ten-row window whose percentage is nonzero and stores the count as the cursor last index.
 * No caller. */
void x3_categoryListCountListed(void) {
    s32 start;
    s32 rowIndex;
    s32 countedBanks;
    s32 i;

    start = x3_listCursorGetWindowStart(&gCategoryListState.listCursor);
    countedBanks = 0;
    rowIndex = start;
    for (i = 0; i < 10; i++) {
        if (gCategoryListState.context->bankSlots[rowIndex].percent != 0) {
            countedBanks++;
        }
        rowIndex++;
    }
    x3_listCursorSetWindowSize(&gCategoryListState.listCursor, countedBanks);
}

void x3_categoryRowSetTitle(CategoryRow *row, const char *title);
void x3_categoryRowSetPercent(CategoryRow *row, s32 percentage);
void x3_categoryRowSetState(CategoryRow *row, s8 flagValue);

/* Refreshes the ten row widgets of mode 0 from the bank records of the window: each row gets its state, title and
 * percentage, and the has-entries flag is set when the bank under the cursor has entries. The state tests read the
 * bank of the window row, the cursor test reads the bank with the row's own index, as the original. */
void x3_categoryRowsUpdate(void) {
    CategoryListState *state;
    CategoryRow *row;
    s32 windowStart;
    s32 index;

    state = &gCategoryListState;
    windowStart = x3_listCursorGetWindowStart(&state->listCursor);
    for (index = 0; index < 10; index++) {
        row = &state->rows[index];
        if (state->context->bankSlots[windowStart + index].percent == 0) {
            x3_categoryRowSetState(row, 2);
        } else {
            x3_categoryRowSetState(row, 0);
        }
        if (index == state->context->cursors.currentBank) {
            if (state->context->bankSlots[index].percent == 0) {
                x3_categoryRowSetState(row, 3);
            } else {
                x3_categoryRowSetState(row, 1);
                state->hasEntriesFlag = 1;
            }
        }
        x3_categoryRowSetTitle(row, state->context->bankSlots[windowStart + index].titleText);
        x3_categoryRowSetPercent(row, state->context->bankSlots[windowStart + index].percent);
    }
    state->modeCopy = state->context->workAreaSelector;
}

/* Refreshes the ten row strings of mode 1: each row shows its bank title, dark when the bank has no entries, grey
 * when it has, highlighted on the bank under the cursor, then the frame plane is placed. */
void x3_categoryPanelRowsRefresh(void) {
    CategoryListState *state;
    s32 start;
    s32 i;
    s32 recordIndex;

    state = &gCategoryListState;
    start = x3_listCursorGetWindowStart(&state->listCursor);
    for (i = 0; i < 10; i++) {
        recordIndex = state->context->listedSlots[start + i];
        if (state->context->bankSlots[recordIndex].percent == 0) {
            x3_njStringSetTint(&state->rowStrings[i], 0x80323232);
        } else {
            x3_njStringSetTint(&state->rowStrings[i], 0x80626262);
        }
        if (recordIndex == state->context->cursors.currentBank) {
            if (state->context->bankSlots[recordIndex].percent == 0) {
                x3_njStringSetTint(&state->rowStrings[i], 0x80323232);
            } else {
                x3_njStringSetTint(&state->rowStrings[i], 0x80767B5D);
                state->hasEntriesFlag = 1;
            }
        }
        if (i < state->context->listedSlotCount) {
            x3_njStringSetLineText(&state->rowStrings[i], state->context->bankSlots[recordIndex].titleText);
        } else {
            x3_njStringSetLineText(&state->rowStrings[i], 0);
        }
    }
    state->modeCopy = state->context->workAreaSelector;
    x3_listFrameSetPlane(&state->panel);
}

/* Per-frame refresh of the category list: clears the has-entries flag and the window start, moves the list cursor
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
    listCursor = &state->listCursor;
    state->hasEntriesFlag = 0;
    state->context->cursors.categoryWindowStart = 0;
    windowEnd = x3_gDatabaseEntryFlags[0];
    if (!(windowEnd & 1)) {
        x3_listCursorUpdate(listCursor);
    }
    windowEnd = x3_listCursorGetRow(listCursor);
    state->context->cursors.categoryRow = windowEnd;
    windowStart = x3_listCursorGetWindowStart(listCursor);
    state->context->cursors.categoryWindowStart = windowStart;
    cursorIndex = state->context->cursors.categoryRow + windowStart;
    listMode = state->context->workAreaSelector;
    state->context->cursors.categoryPosition = cursorIndex;
    cursorBank = state->context->listedSlots[cursorIndex];
    state->context->cursors.currentBank = cursorBank;
    if (listMode == 0) {
        x3_categoryRowsUpdate();
    } else {
        x3_categoryPanelRowsRefresh();
    }
    x3_categoryRowSetPercent(&state->totalRow, state->context->percent);
}

void x3_categoryRowDraw(CategoryRow *row);
void x3_categoryTotalRowDraw(CategoryRow *row);

/* Draws the ten category rows of mode 0: each row is drawn, and when its bank has a new entry the pulsing marker
 * is drawn at its left edge. The total percentage row is drawn last. */
void x3_categoryRowsDraw(void) {
    CategoryListState *state;
    CategoryRow *row;
    s32 i;
    float markerOffsetY;

    state = &gCategoryListState;
    markerOffsetY = 2.0f;
    for (i = 0; i < CATEGORY_ROW_COUNT; i++) {
        row = &state->rows[i];
        x3_categoryRowDraw(row);
        if (state->context->bankSlots[i].enabled != 0) {
            x3_planeSineFadeDraw((s32)row->offset_x, (s32)(row->offset_y + markerOffsetY));
        }
    }
    x3_xglFontFlush();
    x3_categoryTotalRowDraw(&state->totalRow);
}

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

    state = &gCategoryListState;
    windowStart = x3_listCursorGetWindowStart(&state->listCursor);
    windowEnd = x3_listCursorGetRow(&state->listCursor);
    colorIndex = x3_xglFontGetDepthIndex();
    x3_listFrameDraw(&state->panel);
    rowY = 0;
    for (i = 0; i < 10; i++) {
        recordIndex = state->context->listedSlots[windowStart + i];
        x3_njStringDraw(&state->rowStrings[i]);
        if (state->context->bankSlots[recordIndex].enabled != 0) {
            if (i < state->context->listedSlotCount) {
                x3_planeSineFadeDraw((s32)x3_gCategoryListLayout[0], (s32)(x3_gCategoryListLayout[1] + 16.0f + (float)rowY));
            }
        }
        rowY += 22;
    }
    x3_fontQueueDepthTest(0);
    panelOrigin = x3_gCategoryListLayout;
    rect.left = ((s32)panelOrigin[0] << 4) + 28664;
    levelFifth = state->panelWidth / 5;
    rect.top = ((s32)(panelOrigin[1] + (float)(windowEnd * 22) + 14.0f + 2.0f) << 4) + 29176;
    rect.bottom = ((s32)(panelOrigin[1] + (float)(windowEnd * 22) + 14.0f + 2.0f + 22.0f) << 4) + 29176;
    rect.right = ((s32)(panelOrigin[0] + (float)levelFifth) << 4) + 28664;
    x3_xglFontSetDepthIndex(0x00FFFFF0);
    blinkAlpha = ((x3_sineWaveMidGet() >> 1) & 0xff) + 42;
    blinkColour = (blinkAlpha << 24) | 0x00E3FF5F;
    x3_fontQueueRectTwoColors(&rect, 0x00E3FF5F, (u32)blinkColour, 257);
    barLevel = state->panelWidth;
    levelFifth = barLevel / 5;
    rect.right = ((s32)(panelOrigin[0] + (float)barLevel) << 4) + 28664;
    rect.left = ((s32)(panelOrigin[0] + (float)levelFifth) << 4) + 28664;
    blinkAlpha = ((x3_sineWaveMidGet() >> 1) & 0xff) + 42;
    blinkColour = (blinkAlpha << 24) | 0x00E3FF5F;
    x3_fontQueueRectTwoColors(&rect, (u32)blinkColour, 0x00E3FF5F, 257);
    x3_xglFontSetDepthIndex(colorIndex);
    if (state->context->listedSlotCount >= 11) {
        s32 barRightX;
        s32 barLeftX;
        barRightX = (unsigned short)state->panelWidth + (s32)panelOrigin[0];
        barLeftX = barRightX << 4;
        barLeftX += 28664;
        rectB.left = barLeftX;
        rectB.top = ((s32)panelOrigin[1] << 4) + 29176;
        rectB.right = (barRightX << 4) + 28920;
        rectB.bottom = ((s32)(panelOrigin[1] + (float)x3_linedPanelGetHeight(&state->panel)) << 4) + 29176;
        x3_xglFontBindAtlas();
        x3_scrollBarDraw(&rectB, state->context->listedSlotCount, 10, windowStart);
    }
    x3_categoryTotalRowDraw(&state->totalRow);
    x3_xglFontFlush();
}

/* Draws the category list: the rows when the list mode is 0, otherwise the plain panel. */
void x3_categoryListDraw(void) {
    s32 listMode;

    listMode = gCategoryListState.context->workAreaSelector;
    if (listMode == 0) {
        x3_categoryRowsDraw();
        return;
    }
    x3_categoryPanelDraw();
}

/* Reads the position of the list cursor; the value is not used. No caller. */
void x3_categoryListCountRead(void) {
    x3_listCursorGetPosition(&gCategoryListState.listCursor);
}

/* Initialises both planes of a row widget and clears its two state fields. */
void x3_categoryRowInit(CategoryRow *row) {
    x3_njPlaneInit(&row->nameBox.plane);
    x3_njPlaneInit(&row->percentBox.plane);
    row->rowState = 0;
    row->hidePercent = 0;
}

/* Stores title as the row's category title unless it is zero. */
void x3_categoryRowSetTitle(CategoryRow *row, const char *title) {
    if (title != 0) {
        row->title = title;
    }
}

/* Stores percentage as the row's percentage. */
void x3_categoryRowSetPercent(CategoryRow *row, s32 percentage) {
    row->percentage = percentage;
}

/* Places one row at (x, y): sets its offsets, the origins and offsets of its two planes (name box and percentage box)
 * and their tint word. */
void x3_categoryRowPlace(CategoryRow *row, float x, float y) {
    const float *planeOrigins = x3_gCategoryRowPlaneOrigins;

    row->offset_x = x;
    row->offset_y = y;
    x3_njPlaneSetSize(&row->nameBox.plane, planeOrigins[0], planeOrigins[1]);
    x3_njPlaneSetSize(&row->percentBox.plane, planeOrigins[2], planeOrigins[3]);
    x3_njPlaneSetOffset(&row->nameBox.plane, row->offset_x, row->offset_y);
    x3_njPlaneSetOffset(&row->percentBox.plane, row->offset_x + 152.0f, row->offset_y);
    x3_njPlaneSetTintWord(&row->nameBox.plane, 0x73221E1D);
    x3_njPlaneSetTintWord(&row->percentBox.plane, 0x73221E1D);
}

/* Stores flagValue in hidePercent, when it is nonzero the percentage box, the % sign and the digits are hidden. */
void x3_categoryRowSetHidePercent(CategoryRow *row, s8 flagValue) {
    row->hidePercent = flagValue;
}

/* Stores flagValue in rowState, the row state (colours and highlight) that categoryRowDraw switches on. */
void x3_categoryRowSetState(CategoryRow *row, s8 flagValue) {
    row->rowState = flagValue;
}

/* Draws one category row: its name box, the title and % texts, the state colouring and highlight (rowState) and the
 * percentage digits when hidePercent is clear. */
void x3_categoryRowDraw(CategoryRow *row) {
    NjString limitString;
    NjString percentString;
    FontRect rect;
    s32 colourIndex;
    s32 rowState;

    colourIndex = x3_xglFontGetDepthIndex();
    rect.left = (u16)(((s32)row->nameBox.plane.offset_x << 4) + 28664);
    rect.top = (u16)(((s32)row->nameBox.plane.offset_y << 4) + 29176);
    rect.right = (u16)(((s32)(row->nameBox.plane.offset_x + x3_gCategoryRowPlaneOrigins[0]) << 4) + 28664);
    rect.bottom = (u16)(((s32)(row->nameBox.plane.offset_y + x3_gCategoryRowPlaneOrigins[1]) << 4) + 29176);
    x3_njStringReset(&percentString);
    x3_njStringSetPosition(&percentString, row->offset_x + 194.0f, row->offset_y + 1.0f);
    x3_njStringSetFlags(&percentString, 0xC);
    x3_njStringSetLineText(&percentString, "%");
    x3_njStringReset(&limitString);
    x3_njStringSetPosition(&limitString, row->offset_x + 11.0f, row->offset_y + 1.0f);
    x3_njStringSetFlags(&limitString, 4);
    x3_njStringSetZoom(&limitString, 15, 15);
    x3_njStringSetLineText(&limitString, row->title);
    x3_njPlaneDrawBoxBlend(&row->nameBox.plane, 0x22, 0x73312A29, 1);
    if (row->hidePercent == 0) {
        x3_njPlaneDrawDefault(&row->percentBox.plane, 0);
    }

    rowState = row->rowState;
    switch (rowState) {
    case 1:
        x3_njStringSetTint(&percentString, ((u64)0x8076 << 0x10) | 0x7B5D);
        x3_njStringSetTint(&limitString, ((u64)0x8076 << 0x10) | 0x7B5D);
        x3_fontQueueDepthTest(0);
        x3_xglFontSetDepthIndex(0xFFFFF0);
        x3_fontQueueRectTwoColors(&rect, (u32)((((u64)(((x3_sineWaveMidGet() >> 1) & 0xFF) + 10)) << 24) | 0xE3FF5F),
                                  0xE3FF5F, 257);
        x3_fontQueueColorState(0x80767B5D);
        break;
    case 3:
        x3_njStringSetTint(&percentString, ((u64)0x8032 << 0x10) | 0x3232);
        x3_njStringSetTint(&limitString, ((u64)0x8032 << 0x10) | 0x3232);
        x3_fontQueueDepthTest(0);
        x3_xglFontSetDepthIndex(0xFFFFF0);
        x3_fontQueueRectTwoColors(&rect, (u32)((((u64)(((x3_sineWaveMidGet() >> 1) & 0xFF) + 10)) << 24) | 0xE3FF5F),
                                  0xE3FF5F, 257);
        x3_fontQueueColorState(0x80323232);
        break;
    case 2:
        x3_njStringSetTint(&percentString, ((u64)0x8032 << 0x10) | 0x3232);
        x3_njStringSetTint(&limitString, ((u64)0x8032 << 0x10) | 0x3232);
        x3_fontQueueColorState(0x80323232);
        break;
    case 0:
    default:
        x3_njStringSetTint(&percentString, ((u64)0x8065 << 0x10) | 0x6565);
        x3_njStringSetTint(&limitString, ((u64)0x8065 << 0x10) | 0x6565);
        x3_fontQueueColorState(0x80656565);
        break;
    }

    if (row->hidePercent == 0) {
        x3_njStringDraw(&percentString);
    }
    x3_njStringDraw(&limitString);
    x3_xglFontBindAtlas();
    x3_xglFontSetDepthIndex(0xFFFFF0);
    if (row->hidePercent == 0) {
        x3_xglFontDrawDigits((((s32)row->offset_x << 4) + 31672) & 0xFFF8, (((s32)row->offset_y << 4) + 29224) & 0xFFF8,
                             row->percentage, 16);
    }
    x3_xglFontSetDepthIndex(colourIndex);
}

/* Draws the total percentage row at layout point 11: two dark planes, the % sign, the caption (Database text 4) and
 * the total percentage digits. */
void x3_categoryTotalRowDraw(CategoryRow *row) {
    NjString labelString;
    NjPlane *barPlaneLeft;
    NjPlane *barPlaneRight;
    const float *planeOrigins;
    const char *text;

    planeOrigins = x3_gCategoryRowPlaneOrigins;
    barPlaneLeft = &row->nameBox.plane;
    x3_njPlaneInit(barPlaneLeft);
    barPlaneRight = &row->percentBox.plane;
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
    x3_njStringReset(&labelString);
    x3_njStringSetPosition(&labelString, row->offset_x + 113.0f, row->offset_y);
    x3_njStringSetFlags(&labelString, 0xC);
    x3_njStringSetLineText(&labelString, "%");
    x3_njStringSetTint(&labelString, ((u64)0x8062 << 0x10) | 0x6262);
    x3_njPlaneDrawBoxBlend(barPlaneLeft, 0x22, 0x73312A29, 1);
    x3_njPlaneDrawDefault(barPlaneRight, 0);
    x3_njStringDraw(&labelString);
    x3_xglFontBindAtlas();
    x3_xglFontSetDepthIndex(0xFFFFF0);
    x3_fontQueueColorState(-0x7FA9D1D3);
    text = x3_databaseTextGet(4);
    x3_xglFontDrawStringScaled((((s32)row->offset_x << 4) + 0x7088) & 0xFFF8, (((s32)row->offset_y << 4) + 0x7258) & 0xFFF8,
                               (const s8 *)text, 0xE);
    x3_fontQueueColorState(-0x7F9D9D9E);
    x3_xglFontDrawDigits((((s32)row->offset_x << 4) + 0x76D8) & 0xFFF8, (((s32)row->offset_y << 4) + 0x7228) & 0xFFF8,
                         row->percentage, 0x10);
}

const float x3_gCategoryRowPlaneOrigins[4] = {152.0f, 25.0f, 71.0f, 25.0f};

const float x3_gCategoryPanelDefaults[4] = {223.0f, 25.0f, 0.0f, 0.0f};

float x3_gCategoryListLayout[24] = {32.0f, 47.0f,  32.0f, 72.0f,  32.0f, 97.0f,  32.0f,  122.0f,
                                    32.0f, 147.0f, 32.0f, 172.0f, 32.0f, 197.0f, 32.0f,  222.0f,
                                    32.0f, 247.0f, 32.0f, 272.0f, 16.0f, 47.0f,  113.0f, 346.0f};
