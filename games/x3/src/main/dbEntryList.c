#include "common.h"
#include "main/databaseContext.h"
#include "main/njString.h"
#include "main/planeHost.h"
#include "main/listFrame.h"
#include "main/fontQueue.h"
#include "main/sineWaves.h"
#include "main/listCursor.h"
#include "main/xglFontDraw.h"

extern s32 x3_gModelViewerListCounts[];

/* Returns entry listIndex of gModelViewerListCounts (the kept model counts that the model viewer lists use). */
s32 x3_modelViewerListCountGet(s32 listIndex) {
    return x3_gModelViewerListCounts[listIndex];
}


/* The entry list block: the Database context, the 15 entry records, the list frame, the 15 row strings, the text
 * window with its detail text, the summary window and the tier of each row. */
typedef struct DbEntryListBlock {
    DatabaseContext *context;
    DatabaseRecord entryRecords[15];
    ListFrame listFrame;
    NjString rowStrings[15];
    ListFrame textWindow;
    NjString detailText;
    ListFrame summary;
    signed char rowFlags[16];
} DbEntryListBlock;

extern DbEntryListBlock x3_gDbEntryListState;
extern ListCursor x3_gDbEntryListCursorSet[2];
#define gCategoryCursor (x3_gDbEntryListCursorSet[0])
#define gEntryCursor (x3_gDbEntryListCursorSet[1])

/* Stores the Database context in the entry list block. */
void x3_dbEntryListContextSet(DatabaseContext *context) {
    x3_gDbEntryListState.context = context;
}

void x3_njStringSetTint(NjString *string, unsigned long long color);
void x3_njStringResetWindow(NjString *string);
void x3_njStringDrawWindow(NjString *string);
void x3_sineWavesReset(void);
extern float x3_gDbEntryListLayout[];

/* Builds the Database entry list: the 15-row list frame with its row strings, the text window for the short entry text,
   the summary window, the category cursor (window clamped to 10 categories) and the entry cursor (15 rows). */
void x3_dbEntryListInit(void) {
    ListFrame *listPlane;
    ListFrame *textWindow;
    NjString *listText;
    NjString *detailText;
    ListFrame *planeC;
    s32 i;
    s32 categoryCount;
    DbEntryListBlock *block = &x3_gDbEntryListState;

    listPlane = &block->listFrame;
    listText = block->rowStrings;
    x3_linedPanelInit(listPlane);
    x3_linedPanelSetTitle(listPlane, x3_databaseTextGet(1));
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
        listText++;
    }

    textWindow = &block->textWindow;
    detailText = &block->detailText;
    planeC = &block->summary;
    x3_linedPanelInit(textWindow);
    x3_linedPanelSetTitle(textWindow, x3_databaseTextGet(0));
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
    categoryCount = block->context->listedSlotCount;
    if (categoryCount < 10) {
        x3_listCursorSetItemCount(&gCategoryCursor, categoryCount);
        x3_listCursorSet(&gCategoryCursor, 0, 0, block->context->listedSlotCount);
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


void x3_scrollBarDraw(short *rect, s32 count, s32 depth, s32 value);
void x3_scaleRecordDrawLabel(s32 x, s32 y, s32 alpha, const DatabaseRecord *record);
void x3_xglFontFlush(void);
void x3_xglFontBindAtlas(void);
void x3_xglFontSetDepthIndex(s32 colourIndex);
s32 x3_xglFontGetDepthIndex(void);
void x3_njStringDraw(NjString *stringHeader);
extern s32 x3_gDbEntryListShownBank[1];

/* The tier number of a row (0 nothing, 1 to 3 the tier shown) from the flag bits of its entry. */
static s32 dbEntryRowTier(const DatabaseRecord *record) {
    s32 labelFlags = x3_gDatabaseEntryFlags[record->entryNumber & (DATABASE_ENTRY_MAX - 1)];

    if (labelFlags & 8) {
        return 3;
    }
    if (labelFlags & 4) {
        return 2;
    }
    if (labelFlags & 2) {
        return 1;
    }
    return 0;
}

/* Refreshes the entry list for the current bank without moving the cursors: restores the saved entry cursor, rebuilds
   the entry cursor, loads the entry records of the visible rows with their tier numbers and sets the short text. */
void x3_dbEntryListRefresh(void) {
    DbEntryListBlock *block = &x3_gDbEntryListState;
    DatabaseContext *context = block->context;
    s32 currentBank;
    s32 entryCount;
    s32 windowStart;
    s32 i;
    s32 labelIndex;

    currentBank = context->cursors.currentBank;
    entryCount = context->bankSlots[currentBank].placedCount;
    x3_listCursorSetWindowStart(&gCategoryCursor, context->cursors.categoryWindowStart);
    x3_listCursorSetRow(&gCategoryCursor, context->cursors.categoryRow);
    context->cursors.entryRow = context->bankSlots[currentBank].entryRow;
    context->cursors.entryPosition = context->bankSlots[currentBank].entryPosition;
    context->cursors.windowStart = context->bankSlots[currentBank].windowStart;
    x3_listCursorSetItemCount(&gEntryCursor, entryCount);
    if (entryCount >= 16) {
        x3_listCursorSet(&gEntryCursor, context->cursors.windowStart, context->cursors.entryRow, 15);
    } else {
        x3_listCursorSet(&gEntryCursor, context->cursors.windowStart, context->cursors.entryRow, entryCount);
    }
    windowStart = context->cursors.windowStart;
    for (i = 0; i < 15 && windowStart + i < entryCount; i++) {
        x3_databaseRecordLoad(&block->entryRecords[i], currentBank, windowStart + i);
        x3_njStringSetLineText(&block->rowStrings[i], block->entryRecords[i].nameText);
        block->rowFlags[i] = dbEntryRowTier(&block->entryRecords[i]);
    }
    labelIndex = block->rowFlags[context->cursors.entryRow] - 1;
    if (labelIndex < 0) {
        labelIndex = 0;
    }
    block->detailText.layoutFirstVisibleLine = -1;
    x3_njStringSetText(&block->detailText, (unsigned char *)block->entryRecords[context->cursors.entryRow].shortText[labelIndex]);
}

/* Counts the active rows among the ten rows from the category cursor window start and stores the count as the window
   size of the category cursor. */
void x3_dbEntryListActiveRowsCount(void) {
    s32 windowStart;
    s32 activeCount;
    s32 i;
    DatabaseContext *context = x3_gDbEntryListState.context;

    windowStart = x3_listCursorGetWindowStart(&gCategoryCursor);
    activeCount = 0;
    for (i = 0; i < 10; i++) {
        /* The original read the percentage word of the bank at window start + i, up to ten past the 30 banks. */
        if (windowStart + i < DATABASE_BANK_MAX && context->bankSlots[windowStart + i].percent != 0) {
            activeCount++;
        }
    }
    x3_listCursorSetWindowSize(&gCategoryCursor, activeCount);
}

/* Per-frame update of the entry list: steps the category cursor (its row plus window start selects the bank through
   listedSlots), restores the bank's saved entry cursor when the bank changed, steps the entry cursor and saves it back,
   then refreshes the row strings, tier numbers and short text and publishes the help text and entry name. */
void x3_dbEntryListUpdate(void) {
    DbEntryListBlock *block = &x3_gDbEntryListState;
    DatabaseContext *context = block->context;
    s32 currentBank;
    s32 entryCount;
    s32 i;
    s32 labelIndex;
    s32 entryNumber;
    s32 shownTotal;
    s32 selected;

    x3_listCursorUpdate(&gCategoryCursor);
    context->cursors.categoryWindowStart = x3_listCursorGetWindowStart(&gCategoryCursor);
    shownTotal = x3_gDbEntryListShownBank[0];
    context->cursors.categoryRow = x3_listCursorGetRow(&gCategoryCursor);
    context->cursors.categoryPosition = context->cursors.categoryRow + context->cursors.categoryWindowStart;
    currentBank = context->listedSlots[context->cursors.categoryPosition];
    context->cursors.currentBank = currentBank;
    entryCount = context->bankSlots[currentBank].placedCount;
    context->cursors.entryRow = context->bankSlots[currentBank].entryRow;
    context->cursors.entryPosition = context->bankSlots[currentBank].entryPosition;
    context->cursors.windowStart = context->bankSlots[currentBank].windowStart;
    if (shownTotal != currentBank) {
        x3_listCursorSetItemCount(&gEntryCursor, entryCount);
        if (entryCount >= 16) {
            x3_listCursorSet(&gEntryCursor, context->cursors.windowStart, context->cursors.entryRow, 15);
        } else {
            x3_listCursorSet(&gEntryCursor, context->cursors.windowStart, context->cursors.entryRow, entryCount);
        }
        for (i = 0; i < 15; i++) {
            x3_njStringSetLineText(&block->rowStrings[i], 0);
        }
    }
    x3_listCursorUpdate(&gEntryCursor);
    context->cursors.entryRow = x3_listCursorGetRow(&gEntryCursor);
    context->cursors.windowStart = x3_listCursorGetWindowStart(&gEntryCursor);
    context->cursors.entryPosition = context->cursors.entryRow + context->cursors.windowStart;
    context->cursors.tableIndex = context->cursors.entryPosition;
    context->bankSlots[currentBank].entryRow = context->cursors.entryRow;
    context->bankSlots[currentBank].entryPosition = context->cursors.entryPosition;
    context->bankSlots[currentBank].windowStart = context->cursors.windowStart;
    {
        s32 firstRowCopy = context->cursors.windowStart;

        for (i = 0; i < 15 && i < entryCount; i++) {
            if (i == context->cursors.entryRow) {
                x3_njStringSetTint(&block->rowStrings[i], 0x80767b5dUL);
            } else {
                x3_njStringSetTint(&block->rowStrings[i], 0x80626262UL);
            }
            entryNumber = context->recordPlacements[context->placedRecords[context->bankSlots[currentBank].placedBefore +
                                                                          firstRowCopy + i]]
                              .index;
            x3_databaseRecordLoad(&block->entryRecords[i], currentBank, entryNumber);
            x3_njStringSetLineText(&block->rowStrings[i], block->entryRecords[i].nameText);
            block->rowFlags[i] = dbEntryRowTier(&block->entryRecords[i]);
        }
    }
    labelIndex = block->rowFlags[context->cursors.entryRow] - 1;
    if (labelIndex < 0) {
        labelIndex = 0;
    }
    block->detailText.layoutFirstVisibleLine = -1;
    x3_njStringSetText(&block->detailText, (unsigned char *)block->entryRecords[context->cursors.entryRow].shortText[labelIndex]);
    selected = context->cursors.entryRow;
    x3_gDbEntryListShownBank[0] = currentBank;
    context->helpText = context->bankSlots[currentBank].titleText;
    context->entryName = block->entryRecords[selected].nameText;
    x3_listFrameSetPlane(&block->listFrame);
    x3_listFrameSetPlane(&block->textWindow);
    x3_listFrameSetPlane(&block->summary);
}

s32 x3_gDbEntryListShownBank[1] = {0};
/* Draws the entry list: the pulsing highlight bar of the cursor row, the 15 row strings, the text window, the summary
   window with the two percentages, the scroll bar and the new/updated label beside each visible row. */
void x3_dbEntryListDraw(void) {
    NjString stringHeaderA;
    NjString stringHeaderB;
    short highlightRect[4];
    short barRect[4];
    s32 currentBank;
    s32 entryCount;
    s32 cursorRow;
    s32 savedColourIndex;
    s32 pulseAlpha;
    s32 drawCount;
    s32 i;
    DbEntryListBlock *block = &x3_gDbEntryListState;
    DatabaseContext *context = block->context;

    currentBank = context->cursors.currentBank;
    entryCount = context->bankSlots[currentBank].placedCount;

    x3_njStringReset(&stringHeaderA);
    x3_njStringSetPosition(&stringHeaderA, block->summary.offsetX + 144.0f, block->summary.offsetY + 17.0f);
    x3_njStringSetFlags(&stringHeaderA, 12);
    x3_njStringSetLineText(&stringHeaderA, "%");

    x3_njStringReset(&stringHeaderB);
    x3_njStringSetPosition(&stringHeaderB, block->summary.offsetX + 144.0f, block->summary.offsetY + 39.0f);
    x3_njStringSetFlags(&stringHeaderB, 12);
    x3_njStringSetLineText(&stringHeaderB, "%");

    x3_listFrameDraw(&block->listFrame);

    if (entryCount > 0) {
        cursorRow = x3_listCursorGetRow(&gEntryCursor);
        savedColourIndex = x3_xglFontGetDepthIndex();
        x3_fontQueueDepthTest(0);
        highlightRect[0] = ((s32)x3_gDbEntryListLayout[0] << 4) + 0x6FF8;
        highlightRect[1] = ((s32)x3_gDbEntryListLayout[3 + 2 * cursorRow] << 4) + 0x71F8;
        highlightRect[2] = ((s32)(x3_gDbEntryListLayout[0] + 80.0f) << 4) + 0x6FF8;
        highlightRect[3] = ((s32)(x3_gDbEntryListLayout[3 + 2 * cursorRow] + 22.0f) << 4) + 0x71F8;
        x3_xglFontSetDepthIndex(0xFFFFF0);
        pulseAlpha = (((unsigned int)x3_sineWaveMidGet() >> 1) & 0xFF) + 0x2A;
        x3_fontQueueRectTwoColors((FontRect *)highlightRect, 0xE3FF5F, (s32)(((x3_s64)pulseAlpha << 24) | 0xE3FF5F), 257);
        highlightRect[0] = ((s32)x3_gDbEntryListLayout[0] << 4) + 0x74F8;
        highlightRect[2] = ((s32)(x3_gDbEntryListLayout[0] + 290.0f) << 4) + 0x6FF8;
        pulseAlpha = (((unsigned int)x3_sineWaveMidGet() >> 1) & 0xFF) + 0x2A;
        x3_fontQueueRectTwoColors((FontRect *)highlightRect, (s32)(((x3_s64)pulseAlpha << 24) | 0xE3FF5F), 0xE3FF5F, 257);
        x3_xglFontSetDepthIndex(savedColourIndex);
    }

    for (i = 0; i < 15; i++) {
        x3_njStringDraw(&block->rowStrings[i]);
    }

    x3_listFrameDraw(&block->textWindow);
    x3_njStringDrawWindow(&block->detailText);
    x3_listFrameDraw(&block->summary);
    x3_xglFontBindAtlas();
    x3_fontQueueColorState(0x80562E2D);

    x3_xglFontDrawRightAligned16(((((s32)block->summary.offsetX) << 4) + 0x7678) & 0xFFF8,
                              ((((s32)block->summary.offsetY) << 4) + 0x7368) & 0xFFF8, x3_databaseTextGet(3), 14);
    x3_xglFontDrawRightAligned16(((((s32)block->summary.offsetX) << 4) + 0x7678) & 0xFFF8,
                              ((((s32)block->summary.offsetY) << 4) + 0x74A8) & 0xFFF8, x3_databaseTextGet(4), 14);
    x3_fontQueueColorState(0x80626262);
    x3_xglFontDrawDigits(((((s32)block->summary.offsetX) << 4) + 0x78B8) & 0xFFF8,
                      ((((s32)block->summary.offsetY) << 4) + 0x7318) & 0xFFF8,
                      context->bankSlots[currentBank].percent, 16);
    x3_xglFontDrawDigits(((((s32)block->summary.offsetX) << 4) + 0x78B8) & 0xFFF8,
                      ((((s32)block->summary.offsetY) << 4) + 0x7498) & 0xFFF8, context->percent, 16);

    x3_njStringDraw(&stringHeaderA);
    x3_njStringDraw(&stringHeaderB);

    barRect[0] = ((s32)x3_gDbEntryListLayout[40] << 4) + 0x6FF8;
    barRect[1] = ((s32)x3_gDbEntryListLayout[41] << 4) + 0x71F8;
    barRect[2] = ((s32)(x3_gDbEntryListLayout[40] + 16.0f) << 4) + 0x6FF8;
    barRect[3] = ((s32)(x3_gDbEntryListLayout[41] + 362.0f) << 4) + 0x71F8;
    x3_scrollBarDraw(barRect, entryCount, 15, context->cursors.windowStart);
    x3_xglFontFlush();

    drawCount = context->bankSlots[context->cursors.currentBank].placedCount;
    drawCount = (drawCount < 16) ? drawCount : 15;
    {
        const float *labelPos = &x3_gDbEntryListLayout[3];

        for (i = 0; i < drawCount; i++) {
            pulseAlpha = ((unsigned int)x3_sineWaveSlowGet() >> 1) & 0xFF;
            x3_scaleRecordDrawLabel((s32)labelPos[-1], (s32)labelPos[0], pulseAlpha, &block->entryRecords[i]);
            labelPos += 2;
        }
    }
    x3_xglFontSetAlphaScale(0x80);
}

/* Recomputes the category cursor words of the context from the current bank and the old position (window start = bank -
   position, row = position, position = bank). */
void x3_dbEntryListCursorsSync(void) {
    DatabaseContext *context = x3_gDbEntryListState.context;
    s32 currentBank;
    s32 categoryWindowStart;
    s32 categoryRow;

    currentBank = context->cursors.currentBank;
    categoryWindowStart = currentBank - context->cursors.categoryPosition;
    categoryRow = currentBank - categoryWindowStart;
    context->cursors.categoryWindowStart = categoryWindowStart;
    context->cursors.categoryRow = categoryRow;
    context->cursors.categoryPosition = categoryRow + categoryWindowStart;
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
DbEntryListBlock x3_gDbEntryListState;
ListCursor x3_gDbEntryListCursorSet[2];
