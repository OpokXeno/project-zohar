#include "common.h"

typedef int s32;

extern s32 x3_gModelViewerListCounts[];

/* Returns entry listIndex of gModelViewerListCounts (the kept model counts that the model viewer lists use). */
s32 x3_modelViewerListCountGet(s32 listIndex) {
    return x3_gModelViewerListCounts[listIndex];
}

struct DbContextListView;
extern struct DbContextListView *gDbEntryListContext[];

/* Stores the Database context in the handle slot gDbEntryListContext[0], the first word of gDbEntryListState, the entry
 * list block. */
void x3_dbEntryListContextSet(struct DbContextListView *context) {
    gDbEntryListContext[0] = context;
}

/* One bank record of the Database context (0x24 bytes, from +0x08; the context holds bank b at frames[b + 1]):
   unlocked entry count, percentage, title text, unlocked entries before the bank and the saved entry cursor. */
typedef struct DbBankRecord {
    s32 entryCount;
    s32 percent;
    unsigned char unmodeled_08[4];
    s32 titleText;
    s32 unlockedBefore;
    s32 entryRow;
    s32 entryPosition;
    s32 windowStart;
    s32 unmodeled_20;
} DbBankRecord;

/* Placement of one entry number: bank and record index of its record. */
typedef struct DbRecordPlacement {
    short unmodeled_00;
    short recordIndex;
} DbRecordPlacement;

/* The Database context (gDatabaseContextBlock) as the entry list sees it: current bank, category cursor (row, position,
   window start), entry cursor (row, position, window start), help text, entry name and the placement tables. */
typedef struct DbContextListView {
    s32 unmodeled_0000[2];
    DbBankRecord frames[30];
    unsigned char unmodeled_0440[0xC];
    s32 currentBank;
    s32 entryPositionCopy;
    unsigned char unmodeled_0454[4];
    s32 categoryRow;
    s32 categoryPosition;
    s32 categoryWindowStart;
    s32 entryRow;
    s32 entryPosition;
    s32 windowStart;
    unsigned char unmodeled_0470[0x24];
    s32 helpText;
    s32 entryName;
    unsigned char unmodeled_049C[4];
    s32 listedBanks[30];
    DbRecordPlacement recordPlacements[1024];
    s32 placedRecords[1024];
} DbContextListView;

typedef struct DbEntryRecord {
    s32 unmodeled_00;
    s32 flagIndex;
    unsigned char unmodeled_08[0xC];
    s32 count;
    unsigned char unmodeled_18[0xC];
    unsigned char *labels[3];
    unsigned char unmodeled_30[0x98];
} DbEntryRecord;

typedef struct ListCursor {
    s32 movedPending;
    s32 position;
    s32 lastItemIndex;
    s32 windowStart;
    s32 cursorRow;
    s32 lastRowIndex;
    s32 positionSaved;
    s32 buttonPair;
    s32 pageJumpSource;
    signed char wrapMode;
} ListCursor;

typedef struct DbEntryListRow {
    s32 active;
    unsigned char unmodeled_04[32];
} DbEntryListRow;

typedef struct DbEntryListRows {
    unsigned char unmodeled_00[0x30];
    DbEntryListRow rows[64];
} DbEntryListRows;

s32 x3_listCursorGetWindowStart(ListCursor *cursor);
void x3_listCursorSetWindowSize(ListCursor *cursor, s32 newWindowSize);
extern struct DbEntryListBlock x3_gDbEntryListState;
extern ListCursor x3_gDbEntryListCursorSet[2];
#define gCategoryCursor (x3_gDbEntryListCursorSet[0])
#define gEntryCursor (x3_gDbEntryListCursorSet[1])

#define gEntryListFrame ((unsigned char *)&x3_gDbEntryListState + 0xBC0)

#define gEntryTextWindow ((unsigned char *)&x3_gDbEntryListState + 0x1BC0)
extern unsigned char x3_gDatabaseEntryFlags[];
void x3_listCursorSetWindowStart(ListCursor *cursor, s32 value);
void x3_listCursorSetRow(ListCursor *cursor, s32 value);
void x3_listCursorSetItemCount(ListCursor *cursor, s32 newItemCount);
void x3_listCursorSet(ListCursor *cursor, s32 newWindowStart, s32 newRow, s32 newItemCount);
s32 x3_databaseRecordLoad(void *record, s32 bank, s32 entryNumber);
void x3_njStringSetLineText(void *string, s32 value);
void x3_njStringSetText(unsigned char *string, unsigned char *text);
s32 x3_databaseTextGet(s32 channel);
void x3_linedPanelInit(unsigned char *plane);
void x3_linedPanelSetTitle(unsigned char *plane, s32 channel);
void x3_linedPanelSetLastRow(unsigned char *plane, s32 value);
void x3_linedPanelSetWidth(unsigned char *plane, float level);
void x3_linedPanelSetOffset(unsigned char *plane, float x, float y);
void x3_linedPanelSetMargin(unsigned char *plane, s32 value);
void x3_linedPanelSetRowSpacing(unsigned char *plane, s32 value);
void x3_listFrameSetPosition(unsigned char *plane, float x, float y);
void x3_njStringReset(unsigned char *text);
void x3_njStringResetWindow(unsigned char *text);
void x3_njStringSetPosition(unsigned char *text, float x, float y);
void x3_njStringSetFlags(unsigned char *text, s32 flags);
void x3_njStringSetZoom(unsigned char *text, s32 x, s32 y);
void x3_njStringSetPositionB(unsigned char *text, float x, float y);
void x3_njStringSetZoomB(unsigned char *text, s32 x, s32 y);
void x3_njStringSetFlagsB(unsigned char *text, s32 flags);
void x3_njStringSetColorB(unsigned char *text, s32 r, s32 g, s32 b);
void x3_njStringSetVisibleLineSpan(unsigned char *text, s32 span);
void x3_njStringSetWordFC(unsigned char *text, s32 value);
void x3_listCursorClear(ListCursor *cursor);
void x3_listCursorSetButtonPair(ListCursor *cursor, s32 value);
void x3_listCursorSetPageJumpSource(ListCursor *cursor, s32 value);
void x3_listCursorSetWrapMode(ListCursor *cursor, s32 value);
void x3_sineWavesReset(void);
void x3_sineWavesSetPhase(s32 phase);
extern float x3_gDbEntryListLayout[];

/* Builds the Database entry list: the 15-row list frame with its row strings, the text window for the short entry text,
   the summary window, the category cursor (window clamped to 10 categories) and the entry cursor (15 rows). */
void x3_dbEntryListInit(void) {
    unsigned char *listPlane;
    unsigned char *textWindow;
    unsigned char *listText;
    unsigned char *detailText;
    unsigned char *planeC;
    s32 i;
    s32 channel;
    s32 categoryCount;
    DbContextListView **contextSlot;

    listPlane = gEntryListFrame;
    listText = listPlane + 256;
    x3_linedPanelInit(listPlane);
    channel = x3_databaseTextGet(1);
    x3_linedPanelSetTitle(listPlane, channel);
    x3_linedPanelSetLastRow(listPlane, 15);
    x3_linedPanelSetWidth(listPlane, 290.0f);
    x3_linedPanelSetOffset(listPlane, x3_gDbEntryListLayout[0], x3_gDbEntryListLayout[1]);
    x3_linedPanelSetMargin(listPlane, 16);
    x3_linedPanelSetRowSpacing(listPlane, 22);
    x3_listFrameSetPosition(listPlane, 14.0f, 4.0f);
    for (i = 0; i < 15; i++) {
        x3_njStringReset(listText);
        x3_njStringSetPosition(listText, x3_gDbEntryListLayout[2 * i + 2], x3_gDbEntryListLayout[2 * i + 3]);
        x3_njStringSetFlags(listText, 12);
        x3_njStringSetZoom(listText, 15, 15);
        listText += 256;
    }

    textWindow = gEntryTextWindow;
    detailText = textWindow + 256;
    planeC = textWindow + 528;
    x3_linedPanelInit(textWindow);
    channel = x3_databaseTextGet(0);
    x3_linedPanelSetTitle(textWindow, channel);
    x3_linedPanelSetLastRow(textWindow, 7);
    x3_linedPanelSetWidth(textWindow, 172.0f);
    x3_linedPanelSetOffset(textWindow, x3_gDbEntryListLayout[32], x3_gDbEntryListLayout[33]);
    x3_linedPanelSetMargin(textWindow, 16);
    x3_linedPanelSetRowSpacing(textWindow, 22);
    x3_listFrameSetPosition(textWindow, 9.0f, 4.0f);
    x3_njStringResetWindow(detailText);
    x3_njStringSetPositionB(detailText, x3_gDbEntryListLayout[34], x3_gDbEntryListLayout[35]);
    x3_njStringSetZoomB(detailText, 13, 13);
    x3_njStringSetFlagsB(detailText, 100);
    x3_njStringSetColorB(detailText, 196, 196, 196);
    x3_njStringSetVisibleLineSpan(detailText, 7);
    x3_njStringSetWordFC(detailText, 170);
    x3_linedPanelInit(planeC);
    x3_linedPanelSetLastRow(planeC, 2);
    x3_linedPanelSetWidth(planeC, 172.0f);
    x3_linedPanelSetOffset(planeC, x3_gDbEntryListLayout[38], x3_gDbEntryListLayout[39]);
    x3_linedPanelSetMargin(planeC, 16);
    x3_linedPanelSetRowSpacing(planeC, 22);

    x3_listCursorClear(&gCategoryCursor);
    x3_listCursorSetWrapMode(&gCategoryCursor, 2);
    x3_listCursorSetButtonPair(&gCategoryCursor, 2);
    /* kept: the handle is read from the block base (textWindow - 0x1BC0); a direct gDbEntryListContext read changes the
     * load order. */
    contextSlot = (DbContextListView **)(textWindow - 7104);
    categoryCount = ((s32 *)contextSlot[0])[2];
    if (categoryCount < 10) {
        x3_listCursorSetItemCount(&gCategoryCursor, categoryCount);
        x3_listCursorSet(&gCategoryCursor, 0, 0, ((s32 *)contextSlot[0])[2]);
    } else {
        x3_listCursorSetItemCount(&gCategoryCursor, categoryCount);
        x3_listCursorSet(&gCategoryCursor, 0, 0, 10);
    }
    x3_listCursorClear(&gEntryCursor);
    x3_listCursorSetWrapMode(&gEntryCursor, 2);
    x3_listCursorSet(&gEntryCursor, 0, 0, 15);
    x3_listCursorSetButtonPair(&gEntryCursor, 0);
    x3_listCursorSetPageJumpSource(&gEntryCursor, 3);
    x3_sineWavesReset();
    x3_sineWavesSetPhase(96);
}

typedef struct DetailText {
    unsigned char unmodeled_00[0x106];
    short markerIndex;
    unsigned char unmodeled_108[8];
} DetailText;

/* The block at gDbEntryListContext: the Database context pointer, the 15 entry records, the list frame, the 15 row
 * strings and the text window. */
typedef struct DbEntryListBlock {
    DbContextListView *context;
    DbEntryRecord entryRecords[15];
    unsigned char unmodeled_0BBC[4];
    unsigned char listFrame[256];
    unsigned char rowStrings[3840];
    unsigned char textWindow[256];
    DetailText detailText;
    float summaryOffset[2];
    unsigned char unmodeled_0210[0xF8];
    signed char rowFlags[16];
} DbEntryListBlock;

extern ListCursor x3_gDbEntryListCursorSet[2];
extern DbEntryListBlock x3_gDbEntryListState;
void x3_scrollBarDraw(short *rect, s32 count, s32 depth, s32 value);
void x3_scaleRecordDrawLabel(s32 x, s32 y, s32 alpha, unsigned char *record);
s32 x3_sineWaveSlowGet(void);
s32 x3_sineWaveMidGet(void);
void x3_xglFontDrawDigits(s32 x, s32 y, s32 value, s32 count);
void x3_xglFontDrawRightAligned16(s32 x, s32 y, s32 channel, s32 count);
void x3_xglFontSetAlphaScale(s32 alphaScale);
void x3_xglFontFlush(void);
void x3_xglFontBindAtlas(void);
void x3_fontQueueColorState(s32 mask);
void x3_fontQueueRectTwoColors(short *rect, s32 colourA, s32 colourB, s32 depth);
void x3_fontQueueDepthTest(s32 depthTest);
void x3_xglFontSetDepthIndex(s32 colourIndex);
s32 x3_xglFontGetDepthIndex(void);
void x3_listFrameDraw(void *listFrame);
void x3_njStringDrawWindow(unsigned char *stringHeader);
void x3_njStringDraw(unsigned char *stringHeader);
extern s32 x3_gDbEntryListShownBank[1];
void x3_listFrameSetPlane(void *plane);
void x3_njStringSetTint(void *text, x3_u64 color);
s32 x3_listCursorGetRow(ListCursor *cursor);
void x3_listCursorUpdate(ListCursor *cursor);

/* Refreshes the entry list for the current bank without moving the cursors: restores the saved entry cursor, rebuilds
   the entry cursor, loads the entry records of the visible rows with their tier numbers and sets the short text. */
void x3_dbEntryListRefresh(void) {
    s32 currentBank;
    s32 entryCount;
    s32 windowStart;
    s32 i;
    s32 labelFlags;
    s32 labelIndex;

    currentBank = x3_gDbEntryListState.context->currentBank;
    entryCount = x3_gDbEntryListState.context->frames[currentBank + 1].entryCount;
    x3_listCursorSetWindowStart(&x3_gDbEntryListCursorSet[0], x3_gDbEntryListState.context->categoryWindowStart);
    x3_listCursorSetRow(&x3_gDbEntryListCursorSet[0], x3_gDbEntryListState.context->categoryRow);
    x3_gDbEntryListState.context->entryRow = x3_gDbEntryListState.context->frames[currentBank].entryRow;
    x3_gDbEntryListState.context->entryPosition = x3_gDbEntryListState.context->frames[currentBank].entryPosition;
    x3_gDbEntryListState.context->windowStart = x3_gDbEntryListState.context->frames[currentBank].windowStart;
    x3_listCursorSetItemCount(&x3_gDbEntryListCursorSet[1], entryCount);
    if (entryCount >= 16) {
        x3_listCursorSet(&x3_gDbEntryListCursorSet[1], x3_gDbEntryListState.context->windowStart,
                      x3_gDbEntryListState.context->entryRow, 15);
    } else {
        x3_listCursorSet(&x3_gDbEntryListCursorSet[1], x3_gDbEntryListState.context->windowStart,
                      x3_gDbEntryListState.context->entryRow, entryCount);
    }
    windowStart = x3_gDbEntryListState.context->windowStart;
    for (i = 0; i < 15 && windowStart + i < entryCount; i++) {
        x3_databaseRecordLoad(&x3_gDbEntryListState.entryRecords[i], currentBank, windowStart + i);
        x3_njStringSetLineText(&x3_gDbEntryListState.rowStrings[256 * i], x3_gDbEntryListState.entryRecords[i].count);
        labelFlags = x3_gDatabaseEntryFlags[x3_gDbEntryListState.entryRecords[i].flagIndex];
        if (labelFlags & 8) {
            x3_gDbEntryListState.rowFlags[i] = 3;
        } else if (labelFlags & 4) {
            x3_gDbEntryListState.rowFlags[i] = 2;
        } else if (labelFlags & 2) {
            x3_gDbEntryListState.rowFlags[i] = 1;
        } else {
            x3_gDbEntryListState.rowFlags[i] = 0;
        }
    }
    labelIndex = x3_gDbEntryListState.rowFlags[x3_gDbEntryListState.context->entryRow] - 1;
    if (labelIndex < 0) {
        labelIndex = 0;
    }
    x3_gDbEntryListState.detailText.markerIndex = -1;
    x3_njStringSetText(&x3_gDbEntryListState.detailText,
                    x3_gDbEntryListState.entryRecords[x3_gDbEntryListState.context->entryRow].labels[labelIndex]);
}

/* Counts the active rows among the ten rows from the category cursor window start and stores the count as the window
   size of the category cursor. */
void x3_dbEntryListActiveRowsCount(void) {
    s32 x3_modelViewerStart;
    s32 activeCount;
    s32 i;
    DbEntryListRows *rowTable;

    x3_modelViewerStart = x3_listCursorGetWindowStart(&gCategoryCursor);
    activeCount = 0;
    rowTable = (DbEntryListRows *)gDbEntryListContext[0];
    for (i = 0; i < 10; i++) {
        if (rowTable->rows[x3_modelViewerStart + i].active != 0) {
            activeCount++;
        }
    }
    x3_listCursorSetWindowSize(&gCategoryCursor, activeCount);
}

/* Per-frame update of the entry list: steps the category cursor (its row plus window start selects the bank through
   listedBanks), restores the bank's saved entry cursor when the bank changed, steps the entry cursor and saves it back,
   then refreshes the row strings, tier numbers and short text and publishes the help text and entry name. */
void x3_dbEntryListUpdate(void) {
    s32 currentBank;
    s32 frameIndex;
    s32 entryCount;
    s32 i;
    s32 labelFlags;
    s32 labelIndex;
    s32 snapshotEnd;
    s32 entryNumber;
    unsigned char *frameBytes;
    s32 saveOffset;
    s32 shownTotal;
    s32 previousTotal;
    s32 selected;

    x3_listCursorUpdate(&x3_gDbEntryListCursorSet[0]);
    x3_gDbEntryListState.context->categoryWindowStart = x3_listCursorGetWindowStart(&x3_gDbEntryListCursorSet[0]);
    previousTotal = x3_listCursorGetRow(&x3_gDbEntryListCursorSet[0]);
    /* kept: frameBytes addresses the frame table one word off (+12); the reads below are the frame fields. */
    frameBytes = (unsigned char *)x3_gDbEntryListState.context + 12;
    shownTotal = x3_gDbEntryListShownBank[0];
    x3_gDbEntryListState.context->categoryRow = previousTotal;
    x3_gDbEntryListState.context->categoryPosition =
        x3_gDbEntryListState.context->categoryRow + x3_gDbEntryListState.context->categoryWindowStart;
    currentBank = x3_gDbEntryListState.context->listedBanks[x3_gDbEntryListState.context->categoryPosition];
    x3_gDbEntryListState.context->currentBank = currentBank;
    frameIndex = currentBank;
    entryCount = ((s32 *)(frameBytes + 36 * currentBank))[8];
    saveOffset = 36 * currentBank + 16;
    x3_gDbEntryListState.context->entryRow = *(s32 *)(frameBytes + saveOffset);
    x3_gDbEntryListState.context->entryPosition = x3_gDbEntryListState.context->frames[currentBank].entryPosition;
    x3_gDbEntryListState.context->windowStart = x3_gDbEntryListState.context->frames[currentBank].windowStart;
    if (shownTotal != currentBank) {
        x3_listCursorSetItemCount(&x3_gDbEntryListCursorSet[1], entryCount);
        if (entryCount >= 16) {
            x3_listCursorSet(&x3_gDbEntryListCursorSet[1], x3_gDbEntryListState.context->windowStart,
                          x3_gDbEntryListState.context->entryRow, 15);
        } else {
            x3_listCursorSet(&x3_gDbEntryListCursorSet[1], x3_gDbEntryListState.context->windowStart,
                          x3_gDbEntryListState.context->entryRow, entryCount);
        }
        for (i = 0; i < 15; i++) {
            x3_njStringSetLineText(&x3_gDbEntryListState.rowStrings[256 * i], 0);
        }
    }
    x3_listCursorUpdate(&x3_gDbEntryListCursorSet[1]);
    snapshotEnd = x3_listCursorGetRow(&x3_gDbEntryListCursorSet[1]);
    x3_gDbEntryListState.context->entryRow = snapshotEnd;
    x3_gDbEntryListState.context->windowStart = x3_listCursorGetWindowStart(&x3_gDbEntryListCursorSet[1]);
    x3_gDbEntryListState.context->entryPosition =
        x3_gDbEntryListState.context->entryRow + x3_gDbEntryListState.context->windowStart;
    x3_gDbEntryListState.context->entryPositionCopy = x3_gDbEntryListState.context->entryPosition;
    x3_gDbEntryListState.context->frames[frameIndex].entryRow = x3_gDbEntryListState.context->entryRow;
    x3_gDbEntryListState.context->frames[frameIndex].entryPosition = x3_gDbEntryListState.context->entryPosition;
    x3_gDbEntryListState.context->frames[frameIndex].windowStart = x3_gDbEntryListState.context->windowStart;
    {
        s32 firstRowCopy;
        firstRowCopy = x3_gDbEntryListState.context->windowStart;
        for (i = 0; i < 15 && i < entryCount; i++) {
            if (i == x3_gDbEntryListState.context->entryRow) {
                x3_njStringSetTint(&x3_gDbEntryListState.rowStrings[256 * i], 0x80767b5dUL);
            } else {
                x3_njStringSetTint(&x3_gDbEntryListState.rowStrings[256 * i], 0x80626262UL);
            }
            entryNumber = x3_gDbEntryListState.context
                              ->recordPlacements[x3_gDbEntryListState.context->placedRecords
                                                     [x3_gDbEntryListState.context->frames[frameIndex].unlockedBefore +
                                                      firstRowCopy + i]]
                              .recordIndex;
            x3_databaseRecordLoad(&x3_gDbEntryListState.entryRecords[i], frameIndex, entryNumber);
            x3_njStringSetLineText(&x3_gDbEntryListState.rowStrings[256 * i], x3_gDbEntryListState.entryRecords[i].count);
            labelFlags = x3_gDatabaseEntryFlags[x3_gDbEntryListState.entryRecords[i].flagIndex];
            if (labelFlags & 8) {
                x3_gDbEntryListState.rowFlags[i] = 3;
            } else if (labelFlags & 4) {
                x3_gDbEntryListState.rowFlags[i] = 2;
            } else if (labelFlags & 2) {
                x3_gDbEntryListState.rowFlags[i] = 1;
            } else {
                x3_gDbEntryListState.rowFlags[i] = 0;
            }
        }
    }
    labelIndex = x3_gDbEntryListState.rowFlags[x3_gDbEntryListState.context->entryRow] - 1;
    if (labelIndex < 0) {
        labelIndex = 0;
    }
    x3_gDbEntryListState.detailText.markerIndex = -1;
    x3_njStringSetText(&x3_gDbEntryListState.detailText,
                    x3_gDbEntryListState.entryRecords[x3_gDbEntryListState.context->entryRow].labels[labelIndex]);
    selected = x3_gDbEntryListState.context->entryRow;
    x3_gDbEntryListShownBank[0] = frameIndex;
    x3_gDbEntryListState.context->helpText = ((s32 *)((unsigned char *)x3_gDbEntryListState.context + 36 * frameIndex))[5];
    x3_gDbEntryListState.context->entryName = x3_gDbEntryListState.entryRecords[selected].count;
    x3_listFrameSetPlane(x3_gDbEntryListState.listFrame);
    x3_listFrameSetPlane(x3_gDbEntryListState.textWindow);
    x3_listFrameSetPlane(&x3_gDbEntryListState.summaryOffset);
}

s32 x3_gDbEntryListShownBank[1] = {0};
/* Draws the entry list: the pulsing highlight bar of the cursor row, the 15 row strings, the text window, the summary
   window with the two percentages, the scroll bar and the new/updated label beside each visible row. */
void x3_dbEntryListDraw(void) {
    unsigned char stringHeaderA[0x100];
    unsigned char stringHeaderB[0x100];
    short highlightRect[4];
    short barRect[4];
    s32 currentBank;
    s32 entryCount;
    s32 cursorRow;
    s32 savedColourIndex;
    s32 pulseAlpha;
    s32 drawCount;
    s32 channel;
    s32 i;
    DbEntryListBlock *block;
    DbEntryListBlock *blockCopy;
    unsigned char *textWindow;

    /* kept: blockCopy is a second pointer to gDbEntryListState; the compiler keeps both. */
    block = &x3_gDbEntryListState;
    currentBank = block->context->currentBank;
    entryCount = block->context->frames[currentBank + 1].entryCount;

    x3_njStringReset(stringHeaderA);
    x3_njStringSetPosition(stringHeaderA, block->summaryOffset[0] + 144.0f, block->summaryOffset[1] + 17.0f);
    x3_njStringSetFlags(stringHeaderA, 12);
    x3_njStringSetLineText(stringHeaderA, (s32) "%");

    x3_njStringReset(stringHeaderB);
    x3_njStringSetPosition(stringHeaderB, block->summaryOffset[0] + 144.0f, block->summaryOffset[1] + 39.0f);
    x3_njStringSetFlags(stringHeaderB, 12);
    x3_njStringSetLineText(stringHeaderB, (s32) "%");

    /* kept: the coordinates below are 12.4 fixed point (value << 4, masked to 8 bytes); the mask is the emitted form.
     */
    x3_listFrameDraw(block->listFrame);

    if (entryCount > 0) {
        cursorRow = x3_listCursorGetRow(&x3_gDbEntryListCursorSet[1]);
        savedColourIndex = x3_xglFontGetDepthIndex();
        x3_fontQueueDepthTest(0);
        highlightRect[0] = ((s32)x3_gDbEntryListLayout[0] << 4) + 0x6FF8;
        highlightRect[1] = ((s32)x3_gDbEntryListLayout[3 + 2 * cursorRow] << 4) + 0x71F8;
        highlightRect[2] = ((s32)(x3_gDbEntryListLayout[0] + 80.0f) << 4) + 0x6FF8;
        highlightRect[3] = ((s32)(x3_gDbEntryListLayout[3 + 2 * cursorRow] + 22.0f) << 4) + 0x71F8;
        x3_xglFontSetDepthIndex(0xFFFFF0);
        pulseAlpha = (((unsigned int)x3_sineWaveMidGet() >> 1) & 0xFF) + 0x2A;
        x3_fontQueueRectTwoColors(highlightRect, 0xE3FF5F, (s32)(((x3_s64)pulseAlpha << 24) | 0xE3FF5F), 257);
        highlightRect[0] = ((s32)x3_gDbEntryListLayout[0] << 4) + 0x74F8;
        highlightRect[2] = ((s32)(x3_gDbEntryListLayout[0] + 290.0f) << 4) + 0x6FF8;
        pulseAlpha = (((unsigned int)x3_sineWaveMidGet() >> 1) & 0xFF) + 0x2A;
        x3_fontQueueRectTwoColors(highlightRect, (s32)(((x3_s64)pulseAlpha << 24) | 0xE3FF5F), 0xE3FF5F, 257);
        x3_xglFontSetDepthIndex(savedColourIndex);
    }

    for (i = 0; i < 15; i++) {
        x3_njStringDraw(&x3_gDbEntryListState.rowStrings[256 * i]);
    }

    textWindow = x3_gDbEntryListState.textWindow;
    x3_listFrameDraw(textWindow);
    blockCopy = &x3_gDbEntryListState;
    x3_njStringDrawWindow(textWindow + 256);
    textWindow += 528;
    x3_listFrameDraw(textWindow);
    x3_xglFontBindAtlas();
    x3_fontQueueColorState(0x80562E2D);

    channel = x3_databaseTextGet(3);
    x3_xglFontDrawRightAligned16(((((s32)blockCopy->summaryOffset[0]) << 4) + 0x7678) & 0xFFF8,
                              ((((s32)blockCopy->summaryOffset[1]) << 4) + 0x7368) & 0xFFF8, channel, 14);
    channel = x3_databaseTextGet(4);
    x3_xglFontDrawRightAligned16(((((s32)blockCopy->summaryOffset[0]) << 4) + 0x7678) & 0xFFF8,
                              ((((s32)blockCopy->summaryOffset[1]) << 4) + 0x74A8) & 0xFFF8, channel, 14);
    x3_fontQueueColorState(0x80626262);
    x3_xglFontDrawDigits(((((s32)blockCopy->summaryOffset[0]) << 4) + 0x78B8) & 0xFFF8,
                      ((((s32)blockCopy->summaryOffset[1]) << 4) + 0x7318) & 0xFFF8,
                      blockCopy->context->frames[currentBank + 1].percent, 16);
    x3_xglFontDrawDigits(((((s32)blockCopy->summaryOffset[0]) << 4) + 0x78B8) & 0xFFF8,
                      ((((s32)blockCopy->summaryOffset[1]) << 4) + 0x7498) & 0xFFF8,
                      blockCopy->context->unmodeled_0000[0], 16);

    x3_njStringDraw(stringHeaderA);
    x3_njStringDraw(stringHeaderB);

    barRect[0] = ((s32)x3_gDbEntryListLayout[40] << 4) + 0x6FF8;
    barRect[1] = ((s32)x3_gDbEntryListLayout[41] << 4) + 0x71F8;
    barRect[2] = ((s32)(x3_gDbEntryListLayout[40] + 16.0f) << 4) + 0x6FF8;
    barRect[3] = ((s32)(x3_gDbEntryListLayout[41] + 362.0f) << 4) + 0x71F8;
    x3_scrollBarDraw(barRect, entryCount, 15, blockCopy->context->windowStart);
    x3_xglFontFlush();

    drawCount = blockCopy->context->frames[blockCopy->context->currentBank + 1].entryCount;
    drawCount = (drawCount < 16) ? drawCount : 15;
    if (drawCount > 0) {
        unsigned char *labelRecord = (unsigned char *)blockCopy->entryRecords;
        float *labelPos = &x3_gDbEntryListLayout[3];
        i = drawCount;
        do {
            pulseAlpha = ((unsigned int)x3_sineWaveSlowGet() >> 1) & 0xFF;
            i--;
            x3_scaleRecordDrawLabel((s32)labelPos[-1], (s32)labelPos[0], pulseAlpha, labelRecord);
            labelPos += 2;
            labelRecord += 200;
        } while (i != 0);
    }
    x3_xglFontSetAlphaScale(0x80);
}

/* Recomputes the category cursor words of the context from the current bank and the old position (window start = bank -
   position, row = position, position = bank). */
void x3_dbEntryListCursorsSync(void) {
    DbContextListView *context;
    s32 currentBank;
    s32 categoryWindowStart;
    s32 categoryRow;
    s32 categoryPosition;

    context = gDbEntryListContext[0];
    currentBank = context->currentBank;
    categoryWindowStart = currentBank - context->categoryPosition;
    categoryRow = currentBank - categoryWindowStart;
    context->categoryWindowStart = categoryWindowStart;
    context->categoryRow = categoryRow;
    categoryPosition = categoryRow + categoryWindowStart;
    context->categoryPosition = categoryPosition;
}

float x3_gDbEntryListLayout[42] = {13.0f,  47.0f,  27.0f,  64.0f,  27.0f,  86.0f,  27.0f,  108.0f, 27.0f,  130.0f, 27.0f,
                                152.0f, 27.0f,  174.0f, 27.0f,  196.0f, 27.0f,  218.0f, 27.0f,  240.0f, 27.0f,  262.0f,
                                27.0f,  284.0f, 27.0f,  306.0f, 27.0f,  328.0f, 27.0f,  350.0f, 27.0f,  372.0f, 327.0f,
                                47.0f,  336.0f, 64.0f,  428.0f, 294.0f, 327.0f, 333.0f, 303.0f, 47.0f};

s32 x3_gLayoutPointTable[32] = {0,   74, 26,  131, 26,  219, 80,  30, 108, 30, 136, 30, 164, 30, 192, 30,
                             220, 30, 248, 30,  276, 30,  304, 30, 332, 30, 360, 30, 447, 30, 0,   101};

s32 x3_gModelViewerListCounts[6];
s32 x3_gModelViewerTitlesFlagWords[9];
s32 x3_gModelViewerSecondaryFlagSlot[18];
unsigned char x3_gModelViewerObjectBlockData[8];
/* 414 words: gModelViewerFlagCStorage is the last word (an inner label). */
s32 x3_gVmHandleStorage[414];
s32 x3_gModelViewerStatusWords[12];
/* gDbEntryListContext is the first word of the entry list block (gDbEntryListState). */
DbEntryListBlock x3_gDbEntryListState;
ListCursor x3_gDbEntryListCursorSet[2];
unsigned char x3_gSceneLinkCache[16];
unsigned char x3_gMainGlobals[528];
