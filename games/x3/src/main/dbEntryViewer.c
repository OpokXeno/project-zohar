#include "common.h"
#include "main/databaseContext.h"
#include "main/fontQueue.h"
#include "main/keyGuide.h"
#include "main/listFrame.h"
#include "main/menuStatusWindows.h"
#include "main/njPlane.h"
#include "main/njString.h"
#include "main/planeHost.h"
#include "main/sineWaves.h"
#include "main/sound_driver.h"
#include "main/xglDebugFile.h"
#include "main/xglFontDraw.h"
#include "main/xgl_font.h"
#include "x3_ui2d.h"

#include <stdio.h>
#include <string.h>
#include "main/listCursor.h"
#include "x3_text.h"

/* The entry viewer of the Database: the text page of one entry with its picture, its link list and the history of the
 * links followed. It works on the Database context of databaseScreen.c and keeps its own state in one block, gPanel.
 * The original reached the parts of that block through byte offsets. Here each part is a member. The Database record
 * is a DatabaseRecord with real text pointers, the planes and strings are NjPlane and NjString members, and the
 * picture box is drawn through the 2D state. */

/* Two floats: an x and a y position. */
typedef struct PanelVec2 {
    f32 x;
    f32 y;
} PanelVec2;

/* The cursor of a scrolling list (listCursor.c). The record is the one listCursor.c defines. */


/* The first words of the menu pad snapshot that menuPad.c keeps. */
typedef struct PanelPad {
    u16 held;
    u16 pressed;
    u16 repeated;
} PanelPad;
PanelPad *x3_menuPadGet(void);

void x3_keyGuideClearEntries(void);
void x3_njStringResetWindow(NjString *string);
void x3_njStringDrawWindow(NjString *string);
void x3_xglFontSetDepthIndex(s32 index);
s32 x3_xglFontGetDepthIndex(void);
void x3_databaseLabelBuild(char *labelBuffer, const char *labelText, s32 index);
s32 x3_jpegLoadAsync(const char *path);
s32 x3_jpegDecodeIsDone(void);
void x3_jpegDrawDecoded(void);

/* The slot of the entry page: its position, the title bar plane with its name text, the number plane with its text
 * and the body plane with the text window. */
typedef struct PanelHead {
    f32 x;                         /* the position of the page */
    f32 y;
    NjPlaneWithTail framePlane;    /* the title bar */
    NjString titleString;          /* the entry name, or the built label of a type 9 entry */
    NjPlaneWithTail numberPlane;
    NjString numberString;         /* "No." and the entry number */
    NjPlaneWithTail bodyPlane;
    NjString bodyString;           /* the long text of the tier, a text window */
    s32 textFocus;                 /* 1 while the text has the focus (scrolls), 0 while the link list has it */
    char labelBuffer[0x80];        /* the built label of a type 9 entry */
} PanelHead;

/* The link list: its position, the number of filled links, the list frame, the five link texts and the focus flag. */
typedef struct PanelList {
    f32 x;
    f32 y;
    s32 rowCount;
    ListFrame frame;
    NjString entries[5];
    s32 listFocus; /* 1 while the link list has the focus: the highlight bars pulse over the current row */
} PanelList;

/* The position of the picture box. */
typedef struct PanelCellLabel {
    f32 x;
    f32 y;
    s32 cleared;
} PanelCellLabel;

typedef enum { PANEL_ARRIVED_DIRECT = 0, PANEL_ARRIVED_BY_LINK = 1 } PanelArrival;

#define PANEL_LINK_COUNT 11

/* The entry viewer block. */
typedef struct PanelViewer {
    DatabaseContext *setup;
    DatabaseRecord record;  /* the record of the shown entry (x3_databaseRecordLoad) */
    PanelHead head;
    PanelList list;
    PanelCellLabel cell;
    s32 tier;               /* 0 to 2, from the flags of the entry */
    s32 slots[PANEL_LINK_COUNT]; /* the entry numbers of the links, -1 for none */
    ListCursor counters[2]; /* [0] the link list, [1] the entry list of the bank */
    s32 lastEntry;
    PanelArrival arrivedByLink;
    s32 picturePending;     /* a picture was asked for */
    s8 focus;               /* 0 text, 1 link list, 2 and 3 as the original's states */
    s8 collapsed;           /* the entry has no picture box and a taller text */
} PanelViewer;

static PanelViewer gPanel;
static char gPanelNumberText[24];
static DatabaseKeyGuidePair gPanelKeyGuide[7];

extern f32 x3_gPanelLayoutValues[];

const char x3_gPanelJpegDir[8] = "jpg\\";
const char x3_gPanelJpegBaseName[8] = "\\dtimg_";
const char x3_gPanelImageNumberFormat[8] = "%04d";
const char x3_gPanelJpegSuffix[8] = ".jpg";
const char x3_gPanelIntFormat[4] = "%d";
char x3_gPanelNoLabel[4] = X3_TEXT_ARRAY(X3_TEXT_MAIN_G_PANEL_NO_LABEL);

/* Stores the Database context the viewer shows. */
void x3_panelStateWordSet(DatabaseContext *context) {
    gPanel.setup = context;
}

void x3_dbEntryViewerLayoutInit(void);

/* Resets the entry viewer block: fills the (button, text) pairs of the key guide, clears the two list cursors and the
 * status words, and empties the link history. */
void x3_panelStateReset(void) {
    DatabaseContext *context;

    gPanelKeyGuide[0].button = 16;
    gPanelKeyGuide[0].text = x3_databaseTextGet(29);
    gPanelKeyGuide[1].button = 64;
    gPanelKeyGuide[1].text = x3_databaseTextGet(28);
    gPanelKeyGuide[2].button = 32;
    gPanelKeyGuide[2].text = 0;
    gPanelKeyGuide[3].button = 32;
    gPanelKeyGuide[3].text = x3_databaseTextGet(31);
    gPanelKeyGuide[4].button = 128;
    gPanelKeyGuide[4].text = x3_databaseTextGet(30);
    gPanelKeyGuide[5].button = 8;
    gPanelKeyGuide[5].text = x3_databaseTextGet(34);
    gPanelKeyGuide[6].button = 4;
    gPanelKeyGuide[6].text = 0;
    x3_dbEntryViewerLayoutInit();
    x3_listCursorClear(&gPanel.counters[0]);
    x3_listCursorSetWrapMode(&gPanel.counters[0], 2);
    x3_listCursorSet(&gPanel.counters[0], 0, 0, 5);
    x3_listCursorSetButtonPair(&gPanel.counters[0], 0);
    x3_listCursorClear(&gPanel.counters[1]);
    x3_listCursorSetWrapMode(&gPanel.counters[1], 2);
    x3_listCursorSet(&gPanel.counters[1], 0, 0, 15);
    x3_listCursorSetButtonPair(&gPanel.counters[1], 2);
    context = gPanel.setup;
    gPanel.focus = 0;
    gPanel.arrivedByLink = PANEL_ARRIVED_DIRECT;
    gPanel.picturePending = 0;
    gPanel.lastEntry = 0;
    context->historyDepth = 0;
    memset(context->history, -1, sizeof(context->history));
}

/* Empty state hook (enter): nothing to do. */
void x3_stateNoopEnter(void) {}

/* Empty state hook (leave): nothing to do. */
void x3_stateNoopLeave(void) {}

/* Sets the tier of the entry from its flag bits (2, 4 and 8 pick the first, second and third text). */
static void panelTierUpdate(void) {
    if (x3_gDatabaseEntryFlags[gPanel.record.entryNumber] & 2) {
        gPanel.tier = 0;
    }
    if (x3_gDatabaseEntryFlags[gPanel.record.entryNumber] & 4) {
        gPanel.tier = 1;
    }
    if (x3_gDatabaseEntryFlags[gPanel.record.entryNumber] & 8) {
        gPanel.tier = 2;
    }
}

/* Loads the record of the entry the context points at (the entry of the bank at the cursor of its list). */
static void panelEntryRecordLoad(DatabaseContext *context) {
    s32 bank = context->cursors.currentBank;
    s32 tableBase = context->cursors.tableIndex;

    x3_databaseRecordLoad(&gPanel.record, bank,
                          context->recordPlacements[context->placedRecords[context->bankSlots[bank].placedBefore +
                                                                          tableBase]].index);
}

/* Loads link i of the link list: link 0 comes from the history of the context when it is not empty, the others from the
 * links of the record. */
static void panelLoadSlot(s32 i) {
    if (i == 0) {
        gPanel.slots[0] = gPanel.setup->history[gPanel.setup->historyDepth - 1];
    } else {
        gPanel.slots[i] = gPanel.record.links[i][gPanel.tier];
    }
}

/* Refreshes the entry viewer block for the current entry: loads the thresholds and tier, rebuilds the link list (from
 * the link history when historyDepth > 0, else from the record), sets the two list cursors and formats the number text. */
void x3_dbEntryViewerRefresh(void) {
    DatabaseRecord slotRecords[5];
    char numberText[16];
    DatabaseContext *setup;
    s32 entryNumber;
    s32 entryRowCount;
    s32 slotPlacement;
    s32 i;

    entryNumber = gPanel.setup->cursors.currentBank;
    entryRowCount = gPanel.setup->bankSlots[entryNumber].placedCount;
    x3_listCursorSetItemCount(&gPanel.counters[1], entryRowCount);
    if (entryRowCount >= 16) {
        x3_listCursorSet(&gPanel.counters[1], gPanel.setup->cursors.windowStart, gPanel.setup->cursors.entryRow, 15);
    } else {
        x3_listCursorSet(&gPanel.counters[1], gPanel.setup->cursors.windowStart, gPanel.setup->cursors.entryRow,
                         entryRowCount);
    }
    setup = gPanel.setup;
    panelEntryRecordLoad(setup);
    panelTierUpdate();

    memset(gPanel.slots, -1, sizeof(gPanel.slots));
    if (gPanel.setup->historyDepth > 0) {
        i = 0;
        do {
            panelLoadSlot(i);
            if (gPanel.slots[i] < 0) {
                break;
            }
            i++;
        } while (i < PANEL_LINK_COUNT);
        x3_listCursorSetItemCount(&gPanel.counters[0], i);
        if (i >= 6) {
            x3_listCursorSet(&gPanel.counters[0], 0, 0, 5);
        } else {
            x3_listCursorSet(&gPanel.counters[0], 0, 0, i);
        }
    } else {
        i = 0;
        do {
            gPanel.slots[i] = gPanel.record.links[i + 1][gPanel.tier];
            if (gPanel.slots[i] < 0) {
                break;
            }
            i++;
        } while (i < 10);
        x3_listCursorSetItemCount(&gPanel.counters[0], i);
        if (i >= 6) {
            x3_listCursorSetWindowSize(&gPanel.counters[0], 5);
        } else {
            x3_listCursorSetWindowSize(&gPanel.counters[0], i);
        }
    }

    for (i = 0; i < 5; i++) {
        slotPlacement = gPanel.slots[i];
        if (slotPlacement >= 0) {
            x3_databaseRecordLoad(&slotRecords[i], gPanel.setup->recordPlacements[slotPlacement].slot,
                                  gPanel.setup->recordPlacements[slotPlacement].index);
        }
    }

    memset(gPanelNumberText, 0, 18);
    sprintf(numberText, x3_gPanelIntFormat, gPanel.record.entryNumber);
    memcpy(gPanelNumberText, x3_gPanelNoLabel, sizeof(x3_gPanelNoLabel));
    strcat(gPanelNumberText, numberText);
}

void x3_dbEntryViewerScrollText(PanelHead *head);
void x3_panelRecordTextSet(PanelHead *head, s32 stateIndex);
void x3_panelSlotStringsRefresh(PanelList *list);
void x3_dbEntryViewerPicturePath(char *pathBuffer);
void x3_panelFramePlace(void);

/* Rebuilds the key guide from a list of the pairs of gPanelKeyGuide. */
static void panelKeyGuideSet(const s32 *pairs, s32 count) {
    s32 i;

    x3_keyGuideClearEntries();
    for (i = 0; i < count; i++) {
        x3_keyGuideAddEntry(gPanelKeyGuide[pairs[i]].button, gPanelKeyGuide[pairs[i]].text);
    }
    x3_keyGuideCommit();
}

/* The key guide of the text focus: the long text page (type 8) has no link key. */
static void panelKeyGuideText(void) {
    static const s32 longPage[4] = {0, 1, 5, 6};
    static const s32 shortPage[5] = {0, 1, 4, 5, 6};

    if (gPanel.record.kind == 8) {
        panelKeyGuideSet(longPage, 4);
    } else {
        panelKeyGuideSet(shortPage, 5);
    }
}

/* Per-frame update of the entry viewer: refreshes the counters and the entry of the context, rebuilds the link list and
 * the picture path when the entry changed, scrolls the text, and on SQUARE (bit 0x80 of the pad word) plays system sound
 * 6 and toggles the focus between the text and the links. */
void x3_dbEntryViewerUpdate(void) {
    DatabaseContext *setup;
    char jpegPath[256];
    s32 entryNumber;
    s32 headSlotPlacement;
    s32 counterBegin;
    s32 counterFinish;
    s32 i;
    s32 panelMode;
    s32 setupKind;
    s32 stateBits;
    PanelPad *menuPad;

    entryNumber = gPanel.setup->cursors.currentBank;
    headSlotPlacement = gPanel.slots[0];
    x3_listCursorUpdate(&gPanel.counters[1]);
    panelMode = gPanel.focus;
    switch (panelMode) {
    case 0:
    case 3:
        x3_dbEntryViewerScrollText(&gPanel.head);
        gPanel.list.listFocus = 0;
        gPanel.head.textFocus = 1;
        gPanel.cell.cleared = 0;
        break;
    case 1:
    case 2:
        if (headSlotPlacement >= 0) {
            x3_listCursorUpdate(&gPanel.counters[0]);
        }
        gPanel.cell.cleared = 0;
        gPanel.head.textFocus = 0;
        gPanel.list.listFocus = 1;
        break;
    }

    gPanel.setup->cursors.entryRow = x3_listCursorGetRow(&gPanel.counters[1]);
    counterBegin = x3_listCursorGetWindowStart(&gPanel.counters[1]);
    setup = gPanel.setup;
    setup->cursors.windowStart = counterBegin;
    counterFinish = setup->cursors.entryRow;
    setup->cursors.tableIndex = counterFinish + counterBegin;
    setup->cursors.entryPosition = counterFinish + counterBegin;
    setup->bankSlots[entryNumber].entryRow = counterFinish;
    setup->bankSlots[entryNumber].entryPosition = setup->cursors.entryPosition;
    setup->bankSlots[entryNumber].windowStart = setup->cursors.windowStart;
    panelEntryRecordLoad(setup);
    panelTierUpdate();

    if (gPanel.lastEntry != gPanel.record.entryNumber) {
        gPanel.head.bodyString.layoutFirstVisibleLine = 255;
        gPanel.focus = 0;
        gPanel.head.bodyString.firstVisibleLine = 0;
        memset(gPanel.slots, -1, sizeof(gPanel.slots));
        if (gPanel.arrivedByLink == PANEL_ARRIVED_DIRECT) {
            gPanel.setup->historyDepth = 0;
            memset(gPanel.setup->history, -1, sizeof(gPanel.setup->history));
        }
        gPanel.arrivedByLink = PANEL_ARRIVED_DIRECT;
        if (gPanel.setup->historyDepth > 0) {
            for (i = 0; i < PANEL_LINK_COUNT; i++) {
                panelLoadSlot(i);
                if (gPanel.slots[i] == -1) {
                    break;
                }
            }
        } else {
            for (i = 0; i < 10; i++) {
                gPanel.slots[i] = gPanel.record.links[i + 1][gPanel.tier];
                if (gPanel.slots[i] == -1) {
                    break;
                }
            }
        }
        x3_listCursorSetItemCount(&gPanel.counters[0], i);
        if (i >= 6) {
            x3_listCursorSet(&gPanel.counters[0], 0, 0, 5);
        } else {
            x3_listCursorSet(&gPanel.counters[0], 0, 0, i);
        }
        memset(jpegPath, 0, 256);
        x3_dbEntryViewerPicturePath(jpegPath);
        if (x3_jpegLoadAsync(jpegPath) != 0) {
            gPanel.picturePending = 1;
        } else {
            gPanel.picturePending = 0;
        }
        panelKeyGuideText();
        stateBits = x3_gDatabaseEntryFlags[gPanel.record.entryNumber];
        if (stateBits & 1) {
            x3_gDatabaseEntryFlags[gPanel.record.entryNumber] = stateBits & 0xFE;
        }
    }

    gPanel.setup->helpText = gPanel.record.labelText;
    gPanel.setup->entryName = gPanel.record.nameText;
    x3_panelRecordTextSet(&gPanel.head, gPanel.record.entryNumber);
    x3_panelSlotStringsRefresh(&gPanel.list);
    if (gPanel.collapsed == 0) {
        menuPad = x3_menuPadGet();
        if (menuPad->pressed & 0x80) {
            static const s32 linkPage[6] = {0, 1, 3, 4, 5, 6};

            x3_seVoiceStartDefault(6);
            if (gPanel.focus > 0) {
                gPanel.focus = 0;
            } else if (gPanel.focus == 0) {
                gPanel.focus = 1;
            }
            switch (gPanel.focus) {
            case 0:
            case 2:
            case 3:
                panelKeyGuideText();
                break;
            case 1:
                panelKeyGuideSet(linkPage, 6);
                break;
            }
        }
    }

    setupKind = gPanel.setup->workAreaSelector;
    if ((setupKind == 0 && gPanel.record.kind == 8) || (setupKind == 1 && gPanel.record.unk_C0 == 8)) {
        gPanel.collapsed = 1;
    } else {
        gPanel.collapsed = 0;
    }
    x3_panelFramePlace();
    gPanel.lastEntry = gPanel.record.entryNumber;
}

/* Follows the link under the cursor when its entry has link bits (0xE) set: pushes the shown entry on the link history,
 * sets the new entry and its counters. Returns 1 when a link was followed, 0 otherwise. */
s32 x3_dbEntryViewerFollowLink(void) {
    DatabaseContext *setup = gPanel.setup;
    s32 slot;
    s32 entryNumber;
    s32 tableBase;
    s32 entryRowCount;
    s32 limit;
    s32 fillDepth;
    s32 newFillDepth;
    s32 i;
    s32 row;
    s32 *fillCursor;

    slot = gPanel.slots[x3_listCursorGetPosition(&gPanel.counters[0])];
    if (slot == -1) {
        return 0;
    }
    if ((x3_gDatabaseEntryFlags[slot] & 0xE) == 0) {
        return 0;
    }
    entryNumber = setup->flagPlacements[slot].slot;
    tableBase = setup->flagPlacements[slot].index;
    setup->cursors.currentBank = entryNumber;
    setup->cursors.tableIndex = tableBase;
    entryRowCount = setup->bankSlots[entryNumber].placedCount;
    setup->cursors.categoryPosition = entryNumber;
    if (entryRowCount >= 16) {
        limit = entryRowCount - 15;
        if (tableBase < limit) {
            setup->cursors.windowStart = tableBase;
            setup->cursors.entryRow = 0;
        } else {
            setup->cursors.windowStart = limit;
            setup->cursors.entryRow = tableBase - entryRowCount + 15;
        }
    } else {
        setup->cursors.entryRow = tableBase;
        setup->cursors.windowStart = 0;
    }

    fillDepth = setup->historyDepth;
    if (fillDepth >= 0) {
        if (fillDepth > 0 && x3_listCursorGetPosition(&gPanel.counters[0]) == 0) {
            newFillDepth = setup->historyDepth - 1;
            if (newFillDepth < 0) {
                newFillDepth = 0;
            }
            setup->historyDepth = newFillDepth;
            setup->history[newFillDepth] = -1;
        } else {
            if (setup->historyDepth == 10 && setup->history[9] != -1) {
                fillCursor = setup->history;
                for (i = 9; i >= 0; i--) {
                    *fillCursor = fillCursor[1];
                    fillCursor++;
                }
                setup->history[9] = gPanel.lastEntry;
            } else {
                setup->history[setup->historyDepth] = gPanel.lastEntry;
            }
            fillDepth = setup->historyDepth + 1;
            setup->historyDepth = fillDepth;
            if (fillDepth >= 11) {
                setup->historyDepth = 10;
            }
        }
    }

    gPanel.lastEntry = 0;
    gPanel.arrivedByLink = PANEL_ARRIVED_BY_LINK;
    if (setup->listedSlotCount >= 11) {
        if (setup->cursors.categoryPosition >= 11) {
            setup->cursors.categoryWindowStart = setup->cursors.categoryPosition - 9;
            setup->cursors.categoryRow = 9;
        } else {
            setup->cursors.categoryRow = setup->cursors.categoryPosition;
            setup->cursors.categoryWindowStart = 0;
        }
    } else {
        setup->cursors.categoryWindowStart = 0;
        setup->cursors.categoryRow = setup->cursors.categoryPosition;
        for (row = 0; row < DATABASE_BANK_MAX; row++) {
            if (setup->cursors.categoryRow == setup->listedSlots[row]) {
                setup->cursors.categoryRow = row;
                break;
            }
        }
    }
    return 1;
}

void x3_dbEntryViewerDrawFrame(void);

/* Draws the frame and restores the font colour index that was current before the call. */
void x3_panelDrawKeepFontColor(void) {
    s32 savedState;

    savedState = x3_xglFontGetDepthIndex();
    x3_dbEntryViewerDrawFrame();
    x3_xglFontSetDepthIndex(savedState);
}

/* Returns the panel status byte: the focus of the viewer (1 while the link list has it). */
s32 x3_panelStatusByteGet(void) {
    return gPanel.focus;
}

/* Initializes the planes and strings of the entry page, and clears its position. */
void x3_panelRecordInit(PanelHead *head) {
    head->x = 0.0f;
    head->y = 0.0f;
    x3_njPlaneInit(&head->framePlane.plane);
    x3_njPlaneSetSize(&head->framePlane.plane, 417.0f, 47.0f);
    x3_njPlaneSetTint(&head->framePlane.plane, 27.0f, 28.0f, 32.0f);
    x3_njPlaneSetLevel(&head->framePlane.plane, 115.0f);
    x3_njStringReset(&head->titleString);
    x3_njStringSetFlags(&head->titleString, 0x100C);
    x3_njStringSetTint(&head->titleString, 0x80545934ULL);
    x3_njPlaneInit(&head->numberPlane.plane);
    x3_njPlaneSetSize(&head->numberPlane.plane, 74.0f, 47.0f);
    x3_njPlaneSetTint(&head->numberPlane.plane, 27.0f, 28.0f, 32.0f);
    x3_njPlaneSetLevel(&head->numberPlane.plane, 115.0f);
    x3_njStringReset(&head->numberString);
    x3_njStringSetZoom(&head->numberString, 0xE, 0x10);
    x3_njStringSetFlags(&head->numberString, 0xC);
    x3_njPlaneInit(&head->bodyPlane.plane);
    x3_njPlaneSetSize(&head->bodyPlane.plane, 471.0f, 194.0f);
    x3_njPlaneSetTint(&head->bodyPlane.plane, 27.0f, 28.0f, 32.0f);
    x3_njPlaneSetLevel(&head->bodyPlane.plane, 115.0f);
    x3_njStringResetWindow(&head->bodyString);
    x3_njStringSetFlagsB(&head->bodyString, 0x2C);
    x3_njStringSetZoomB(&head->bodyString, 0xF, 0xF);
    x3_njStringSetColorB(&head->bodyString, 0xC4, 0xC4, 0xC4);
    x3_njStringSetVisibleLineSpan(&head->bodyString, 7);
    x3_njStringSetWordFC(&head->bodyString, 0x1C0);
    head->textFocus = 0;
}

/* Stores (x, y) as the position of vec. */
void x3_vec2SetPosition(PanelVec2 *vec, f32 x, f32 y) {
    vec->x = x;
    vec->y = y;
}

/* Scrolls the long text of the entry (firstVisibleLine is the first shown line) from the pad bits (0x1000 and 0x8000
 * step it up, 0x4000 and 0x2000 step it down) and clamps it to the text length. The page is 11 lines for a type 8
 * entry, else 7. The window string keeps the lines shown in visibleLineSpan, its line count in currentLine and the first
 * shown line in firstVisibleLine. */
void x3_dbEntryViewerScrollText(PanelHead *head) {
    NjString *loop = &head->bodyString;
    s32 loopStep;

    if (x3_menuPadGet()->repeated & 0x1000) {
        if (loop->firstVisibleLine > 0) {
            loop->firstVisibleLine = loop->firstVisibleLine - 1;
        }
        if (loop->currentLine <= loop->visibleLineSpan) {
            loop->firstVisibleLine = 0;
        } else if (loop->firstVisibleLine <= 0) {
            loop->firstVisibleLine = 0;
        }
    }
    if (x3_menuPadGet()->repeated & 0x4000) {
        loop->firstVisibleLine = loop->firstVisibleLine + 1;
        if (loop->currentLine <= loop->visibleLineSpan) {
            loop->firstVisibleLine = 0;
        } else if (loop->currentLine - loop->visibleLineSpan < loop->firstVisibleLine) {
            loop->firstVisibleLine = loop->currentLine - loop->visibleLineSpan;
        }
    }
    loopStep = 11;
    if (gPanel.record.unk_C0 != 8) {
        loopStep = 7;
    }
    if (x3_menuPadGet()->repeated & 0x8000) {
        if (loop->firstVisibleLine > 0) {
            loop->firstVisibleLine = loop->firstVisibleLine - loopStep;
        }
        if (loop->currentLine <= loop->visibleLineSpan) {
            loop->firstVisibleLine = 0;
        }
        if (loop->firstVisibleLine <= 0) {
            loop->firstVisibleLine = 0;
        }
    }
    if (x3_menuPadGet()->repeated & 0x2000) {
        loop->firstVisibleLine = loop->firstVisibleLine + loopStep;
        if (loop->currentLine <= loop->visibleLineSpan) {
            loop->firstVisibleLine = 0;
            return;
        }
        if (loop->currentLine - loop->visibleLineSpan < loop->firstVisibleLine) {
            loop->firstVisibleLine = loop->currentLine - loop->visibleLineSpan;
        }
    }
}

/* Fills the text parts of the entry page: the title string (a built label when the entry is type 9), the long text
 * of the tier chosen by the flag bits of the entry and the number text. */
void x3_panelRecordTextSet(PanelHead *head, s32 stateIndex) {
    char numberText[16];
    s32 labelSlot;
    unsigned char stateBits;

    if (gPanel.record.unk_C0 == 9) {
        memset(head->labelBuffer, 0, sizeof(head->labelBuffer));
        x3_databaseLabelBuild(head->labelBuffer, gPanel.record.nameText, gPanel.record.unk_C4);
        x3_njStringSetLineText(&head->titleString, head->labelBuffer);
    } else {
        x3_njStringSetLineText(&head->titleString, gPanel.record.nameText);
    }
    stateBits = x3_gDatabaseEntryFlags[stateIndex];
    if (stateBits & 4) {
        labelSlot = 1;
    } else {
        labelSlot = 0;
    }
    if (stateBits & 8) {
        labelSlot = 2;
    }
    x3_njStringSetText(&head->bodyString, (unsigned char *)gPanel.record.longText[labelSlot]);
    sprintf(numberText, x3_gPanelIntFormat, gPanel.record.entryNumber);
    memcpy(gPanelNumberText, x3_gPanelNoLabel, sizeof(x3_gPanelNoLabel));
    strcat(gPanelNumberText, numberText);
    x3_njStringSetLineText(&head->numberString, gPanelNumberText);
}

/* Draws the entry page at its position: the entry label, the highlight box of the text, the scroll bar and the planes. */
void x3_panelSlotDraw(PanelHead *slot) {
    FontRect rect;
    NjPlaneWithTail slotPlane;
    NjPlane *statePlane;
    const char *label;
    f32 rightX;
    f32 bottomY;
    s32 rectLeftBase = 0x8D68;

    x3_xglFontBindAtlas();
    x3_fontQueueColorState(0x80562E2D);
    if (gPanel.setup->workAreaSelector == 0) {
        label = x3_databaseTextGet(gPanel.record.kind + 5);
        x3_xglFontDrawStringScaled(((s32)slot->x * 0x10 + 0x7078) & 0xFFF8, ((s32)slot->y * 0x10 + 0x7258) & 0xFFF8,
                                   (const s8 *)label, 0x10);
    } else if (gPanel.record.unk_C0 < 0) {
    } else {
        label = x3_databaseTextGet(gPanel.record.unk_C0 + 5);
        x3_xglFontDrawStringScaled(((s32)slot->x * 0x10 + 0x7078) & 0xFFF8, ((s32)slot->y * 0x10 + 0x7258) & 0xFFF8,
                                   (const s8 *)label, 0x10);
    }
    statePlane = &slot->bodyPlane.plane;
    if (slot->textFocus == 0) {
        x3_njPlaneSetTint(statePlane, 128.0f, 128.0f, 128.0f);
        x3_njPlaneSetLevel(statePlane, 128.0f);
    } else {
        if (gPanel.focus == 3) {
            x3_njPlaneSetTint(statePlane, 0.0f, 0.0f, 0.0f);
            x3_njPlaneSetLevel(statePlane, 115.0f);
        } else {
            x3_njPlaneSetTint(statePlane, 64.0f, 64.0f, 64.0f);
            x3_njPlaneSetLevel(statePlane, 115.0f);
        }
    }
    x3_njPlaneSetTint(statePlane, 27.0f, 28.0f, 32.0f);
    x3_njPlaneSetLevel(statePlane, 115.0f);
    x3_njPlaneDrawBoxBlend(statePlane, 0x22, 0x73312A29, 1);
    if ((gPanel.setup->workAreaSelector == 0 && gPanel.record.kind == 8) ||
        (gPanel.setup->workAreaSelector == 1 && gPanel.record.unk_C0 == 8)) {
        rightX = slot->x + 16.0f + 471.0f;
        bottomY = slot->y + 315.0f + 47.0f;
        rect.left = (s16)(((s32)slot->x * 0x10) + rectLeftBase);
        rect.top = (s16)((s32)slot->y * 0x10 + 0x74E8);
        rect.right = (s16)(((s32)rightX * 0x10) + 0x6FF8);
        rect.bottom = (s16)(((s32)bottomY * 0x10) + 0x71F8);
        x3_scrollBarDraw(&rect, slot->bodyString.currentLine, 0xB, slot->bodyString.firstVisibleLine);
        if (slot->textFocus != 0) {
            x3_njStringDrawWindow(&slot->bodyString);
        }
        x3_njStringDraw(&slot->titleString);
        x3_njStringDraw(&slot->numberString);
        x3_xglFontFlush();
    } else {
        rightX = slot->x + 16.0f + 471.0f;
        bottomY = slot->y + 194.0f + 47.0f;
        rect.left = (s16)(((s32)slot->x * 0x10) + rectLeftBase);
        rect.top = (s16)((s32)slot->y * 0x10 + 0x74E8);
        rect.right = (s16)(((s32)rightX * 0x10) + 0x6FF8);
        rect.bottom = (s16)(((s32)bottomY * 0x10) + 0x71F8);
        x3_scrollBarDraw(&rect, slot->bodyString.currentLine, 7, slot->bodyString.firstVisibleLine);
        x3_njStringDraw(&slot->titleString);
        x3_njStringDraw(&slot->numberString);
        x3_njStringDrawWindow(&slot->bodyString);
        x3_xglFontFlush();
        if (slot->textFocus == 0) {
            x3_njPlaneInit(&slotPlane.plane);
            x3_njPlaneSetOffset(&slotPlane.plane, slot->x, slot->y);
            x3_njPlaneSetSize(&slotPlane.plane, 487.0f, 241.0f);
            x3_njPlaneSetTint(&slotPlane.plane, 0.0f, 0.0f, 0.0f);
            x3_njPlaneSetLevel(&slotPlane.plane, 64.0f);
            x3_njPlaneSubmitGsRecords(&slotPlane.plane);
        }
    }
}

/* Initialises the link list: clears its three leading words, sets up the frame (title, five rows, width 253, margin and
 * row spacing, position 10, 2), resets its five link strings, and clears the focus flag last. */
void x3_panelBlockInit(PanelList *list) {
    const char *title;
    s32 i;

    list->x = 0.0f;
    list->y = 0.0f;
    list->rowCount = 0;
    x3_linedPanelInit(&list->frame);
    title = x3_databaseTextGet(2);
    x3_linedPanelSetTitle(&list->frame, title);
    x3_linedPanelSetLastRow(&list->frame, 5);
    x3_linedPanelSetWidth(&list->frame, 253.0f);
    x3_linedPanelSetMargin(&list->frame, 0xE);
    x3_linedPanelSetRowSpacing(&list->frame, 0x12);
    x3_listFrameSetPosition(&list->frame, 10.0f, 2.0f);
    for (i = 0; i < 5; i++) {
        x3_njStringReset(&list->entries[i]);
        x3_njStringSetZoom(&list->entries[i], 0xE, 0xE);
        x3_njStringSetFlags(&list->entries[i], 0xC);
    }
    list->listFocus = 0;
}

/* Stores (x, y) as the size of vec. */
void x3_vec2SetSize(PanelVec2 *vec, f32 x, f32 y) {
    vec->x = x;
    vec->y = y;
}

/* Counts the filled links into list->rowCount and refreshes the five link strings with the name and colour of each. */
void x3_panelSlotStringsRefresh(PanelList *list) {
    DatabaseRecord recordBuffers[5];
    s32 slotValues[5];
    s32 i;

    memset(slotValues, 0, sizeof(slotValues));
    list->rowCount = 0;
    for (i = 0; i < PANEL_LINK_COUNT && gPanel.slots[i] >= 0; i++) {
        list->rowCount += 1;
    }
    for (i = 0; i < 5; i++) {
        slotValues[i] = gPanel.slots[i + x3_listCursorGetWindowStart(&gPanel.counters[0])];
        if (slotValues[i] < 0) {
            x3_njStringSetLineText(&list->entries[i], 0);
        } else {
            x3_databaseRecordLoad(&recordBuffers[i], gPanel.setup->recordPlacements[slotValues[i]].slot,
                                  gPanel.setup->recordPlacements[slotValues[i]].index);
            if (gPanel.setup->workAreaSelector != 0 && i + x3_listCursorGetWindowStart(&gPanel.counters[0]) == 0) {
                x3_njStringSetLineText(&list->entries[i], x3_databaseTextGet(0x33));
            } else if (x3_gDatabaseEntryFlags[recordBuffers[i].entryNumber] & 0xE) {
                x3_njStringSetLineText(&list->entries[i], recordBuffers[i].nameText);
            } else {
                x3_njStringSetLineText(&list->entries[i], x3_text(X3_TEXT_MAIN_G_PANEL_UNKNOWN_LABEL));
            }
            if (list->listFocus != 0) {
                if (i == x3_listCursorGetRow(&gPanel.counters[0])) {
                    if (x3_gDatabaseEntryFlags[recordBuffers[i].entryNumber] & 0xE) {
                        x3_njStringSetColor(&list->entries[i], 0xBA, 0xF7, 0xEC);
                    } else {
                        x3_njStringSetColor(&list->entries[i], 0x32, 0x32, 0x32);
                    }
                } else if (x3_gDatabaseEntryFlags[recordBuffers[i].entryNumber] & 0xE) {
                    x3_njStringSetColor(&list->entries[i], 0x65, 0x65, 0x65);
                } else {
                    x3_njStringSetColor(&list->entries[i], 0x32, 0x32, 0x32);
                }
            } else if (x3_gDatabaseEntryFlags[recordBuffers[i].entryNumber] & 0xE) {
                x3_njStringSetColor(&list->entries[i], 0x65, 0x65, 0x65);
            } else {
                x3_njStringSetColor(&list->entries[i], 0x32, 0x32, 0x32);
            }
        }
    }
}

/* Draws the link list: its frame, the highlight bars over the current row (when it has the focus and links), the five
 * link strings, the scroll bar and, when it has not the focus, a dimming plane. */
void x3_panelBlockDraw(PanelList *list) {
    FontRect highlightRect;
    FontRect listRect;
    NjPlaneWithTail plane;
    s32 i;
    s32 savedColourIndex;
    s32 counterEnd;
    s32 pulseColour;
    s32 counterStart;
    s32 rowCount;
    f32 layoutX;
    f32 layoutY;

    x3_listFrameDraw(&list->frame);
    if (list->listFocus != 0 && list->rowCount > 0) {
        counterEnd = x3_listCursorGetRow(&gPanel.counters[0]);
        savedColourIndex = x3_xglFontGetDepthIndex();
        x3_fontQueueDepthTest(0);
        layoutX = x3_gPanelLayoutValues[4];
        layoutY = x3_gPanelLayoutValues[5 + counterEnd * 2];
        highlightRect.left = ((s32)layoutX << 4) + 0x6FF8;
        highlightRect.top = ((s32)layoutY << 4) + 0x71F8;
        highlightRect.right = ((s32)(layoutX + 64.0f) << 4) + 0x6FF8;
        highlightRect.bottom = ((s32)(layoutY + 20.0f) << 4) + 0x71F8;
        x3_xglFontSetDepthIndex(0xFFFFF0);
        pulseColour = (s32)(((long long)((((unsigned int)x3_sineWaveMidGet() >> 1) & 0xFF) + 0x2A) << 24) | 0xE3FF5FLL);
        x3_fontQueueRectTwoColors(&highlightRect, 0xE3FF5F, pulseColour, 0x101);
        highlightRect.left = ((s32)x3_gPanelLayoutValues[4] << 4) + 0x73F8;
        highlightRect.right = ((s32)(x3_gPanelLayoutValues[4] + 253.0f) << 4) + 0x6FF8;
        pulseColour = (s32)(((long long)((((unsigned int)x3_sineWaveMidGet() >> 1) & 0xFF) + 0x2A) << 24) | 0xE3FF5FLL);
        x3_fontQueueRectTwoColors(&highlightRect, pulseColour, 0xE3FF5F, 0x101);
        x3_xglFontSetDepthIndex(savedColourIndex);
    }
    for (i = 4; i >= 0; i--) {
        x3_njStringDraw(&list->entries[i]);
    }
    x3_xglFontBindAtlas();
    counterStart = x3_listCursorGetWindowStart(&gPanel.counters[0]);
    rowCount = list->rowCount;
    listRect.left = ((s32)list->x << 4) + 0x7FC8;
    listRect.top = ((s32)list->y << 4) + 0x71F8;
    listRect.right = ((s32)(list->x + 253.0f + 13.0f) << 4) + 0x6FF8;
    listRect.bottom = ((s32)(list->y + 118.0f) << 4) + 0x71F8;
    if (rowCount < 5) {
        rowCount = 5;
    }
    x3_scrollBarDraw(&listRect, rowCount, 5, counterStart);
    x3_xglFontFlush();
    if (list->listFocus == 0) {
        x3_njPlaneInit(&plane.plane);
        x3_njPlaneSetOffset(&plane.plane, list->x, list->y);
        x3_njPlaneSetSize(&plane.plane, 269.0f, 115.0f);
        x3_njPlaneSetTint(&plane.plane, 0.0f, 0.0f, 0.0f);
        x3_njPlaneSetLevel(&plane.plane, 64.0f);
        x3_njPlaneSubmitGsRecords(&plane.plane);
    }
}

/* Stores (x, y) into vec. Same body as vec2SetPosition and vec2SetSize. dbEntryViewerLayoutInit calls the three names. */
void x3_vec2SetOffset(PanelVec2 *vec, f32 x, f32 y) {
    vec->x = x;
    vec->y = y;
}

/* The depth of the box: the original wrote 0xFFFF00 as the z of every vertex. */
#define PANEL_BOX_DEPTH 0xFFFF00u

/* One vertex of the picture box: a point of the box (x, y in pixels), its texel (u, v in pixels) and its colour. */
static void panelBoxVertex(X3DrawVertex *vertex, f32 pointX, f32 pointY, s32 texelX, s32 texelY, u32 colour) {
    x3_ui2d_color(colour);
    x3_ui2d_vertex(vertex, (u32)((pointX + 1792.0f) * 16.0f), (u32)((pointY + 1824.0f) * 16.0f), PANEL_BOX_DEPTH,
                   texelX * 16, texelY * 16);
}

/* Draws the box of the entry picture at the point: 211 x 134 pixels in three bands, the first fading in over 20 rows
 * and the last fading out over the final 20, with the decoded picture as the texture (picture memory block 0x3800, 24-bit
 * texels, the picture's own alpha does not take part) once it is decoded, else a dark box. The original wrote the
 * registers of this draw into the direct queue. */
static void panelBoxDraw(const PanelCellLabel *point) {
    X3DrawVertex bands[3][4];
    u32 solid;
    u32 edge;
    u32 tail;
    s32 flags;
    s32 band;
    f32 pointX = point->x;
    f32 pointY = point->y;
    static const s32 bandTop[3] = {0, 20, 114};
    static const s32 bandBottom[3] = {20, 114, 134};

    x3_ui2d_scissor(0, 0, 0x1FF, 0x1BF);
    x3_ui2d_test(1, 1, 0, 0, 0, 0, 1, 1);
    x3_ui2d_blend(0, 1, 0, 1, 0x80);
    x3_ui2d_clamp(1, 1, 0, 0, 0, 0);
    flags = X3_UI2D_GOURAUD | X3_UI2D_BLEND;
    if (x3_jpegDecodeIsDone() != 0) {
        solid = 128u | (128u << 8) | (128u << 16);
        tail = 128;
        x3_ui2d_texture(0x3800, 4, 1, 0, 0, 0);
        flags |= X3_UI2D_TEXTURED;
    } else {
        solid = 32u | (32u << 8) | (32u << 16);
        tail = 115;
    }
    edge = solid;
    tail = solid | (tail << 24);
    for (band = 0; band < 3; band++) {
        u32 topColour = band == 0 ? edge : tail;
        u32 bottomColour = band == 2 ? edge : tail;

        panelBoxVertex(&bands[band][0], pointX, pointY + (f32)bandTop[band], 0, bandTop[band], topColour);
        panelBoxVertex(&bands[band][1], pointX + 211.0f, pointY + (f32)bandTop[band], 211, bandTop[band], topColour);
        panelBoxVertex(&bands[band][2], pointX, pointY + (f32)bandBottom[band], 0, bandBottom[band], bottomColour);
        panelBoxVertex(&bands[band][3], pointX + 211.0f, pointY + (f32)bandBottom[band], 211, bandBottom[band],
                       bottomColour);
        x3_ui2d_draw(X3_DRAW_TRIANGLE_STRIP, flags, bands[band], 4);
    }
}

/* Draws the picture box of the entry. While a picture is pending it only draws the box (the decoded picture once it is
 * done); otherwise it draws the blended box and the right-aligned label "no picture". */
void x3_panelCellLabelDraw(PanelCellLabel *point) {
    NjPlaneWithTail plane;
    s32 cellY;
    s32 cellX;
    const char *label;

    x3_njPlaneInit(&plane.plane);
    x3_njPlaneSetOffset(&plane.plane, point->x, point->y);
    x3_njPlaneSetSize(&plane.plane, 211.0f, 134.0f);
    x3_njPlaneSetTintWord(&plane.plane, 0x73221E1D);
    if (gPanel.picturePending != 0) {
        if (x3_jpegDecodeIsDone() != 0) {
            x3_jpegDrawDecoded();
            panelBoxDraw(point);
        } else {
            x3_njPlaneDrawBoxBlend(&plane.plane, 0x22, 0x73312A29, 1);
        }
        return;
    }
    x3_njPlaneDrawBoxBlend(&plane.plane, 0x22, 0x73312A29, 1);
    cellX = ((s32)x3_gPanelLayoutValues[14] << 4) + 0x7688;
    cellY = ((s32)x3_gPanelLayoutValues[15] << 4) + 0x7628;
    x3_xglFontBindAtlas();
    x3_fontQueueColorState(0x80562E2D);
    label = x3_databaseTextGet(0xF);
    x3_xglFontDrawRightAlignedHalfCell(cellX & 0xFFF8, cellY & 0xFFF8, (const s8 *)label, 16);
}

/* Initialises the entry page, the link list and the picture box position from gPanelLayoutValues. */
void x3_dbEntryViewerLayoutInit(void) {
    x3_panelRecordInit(&gPanel.head);
    x3_vec2SetPosition((PanelVec2 *)&gPanel.head, x3_gPanelLayoutValues[0], x3_gPanelLayoutValues[1]);
    x3_panelBlockInit(&gPanel.list);
    x3_vec2SetSize((PanelVec2 *)&gPanel.list, x3_gPanelLayoutValues[2], x3_gPanelLayoutValues[3]);
    gPanel.cell.cleared = 0;
    x3_vec2SetOffset((PanelVec2 *)&gPanel.cell, x3_gPanelLayoutValues[14], x3_gPanelLayoutValues[15]);
}

/* Places the planes and strings of the entry page relative to its position, the five link string positions from
 * gPanelLayoutValues, and the line span of the text (11 or 7 lines by the collapsed state). */
void x3_panelFramePlace(void) {
    PanelHead *head = &gPanel.head;
    s32 i;

    x3_njPlaneSetOffset(&head->framePlane.plane, head->x, head->y);
    x3_njPlaneSetOffset(&head->numberPlane.plane, head->x + 413.0f, head->y);
    x3_njPlaneSetOffset(&head->bodyPlane.plane, head->x, head->y + 47.0f);
    x3_njStringSetPosition(&head->titleString, head->x + 9.0f, head->y + 22.0f);
    x3_njStringSetPosition(&head->numberString, head->x + 424.0f, head->y + 13.0f);
    x3_njStringSetPositionB(&head->bodyString, head->x + 8.0f, head->y + 9.0f + 47.0f);
    x3_linedPanelSetOffset(&gPanel.list.frame, gPanel.list.x, gPanel.list.y);
    x3_listFrameSetPlane(&gPanel.list.frame);
    for (i = 0; i < 5; i++) {
        x3_njStringSetPosition(&gPanel.list.entries[i], x3_gPanelLayoutValues[2 * i + 4],
                               x3_gPanelLayoutValues[2 * i + 5]);
    }
    if (gPanel.collapsed != 0) {
        x3_njPlaneSetSize(&head->bodyPlane.plane, 471.0f, 315.0f);
        x3_njStringSetVisibleLineSpan(&head->bodyString, 11);
        return;
    }
    x3_njPlaneSetSize(&head->bodyPlane.plane, 471.0f, 194.0f);
    x3_njStringSetVisibleLineSpan(&head->bodyString, 7);
}

/* Draws the frame of the entry page: its two boxes and the title rectangle, then the page; unless it is collapsed,
 * also the link list and the picture box. */
void x3_dbEntryViewerDrawFrame(void) {
    PanelHead *head = &gPanel.head;
    FontRect rect;
    f32 y;
    f32 x;
    s32 right;
    s32 bottom;

    x3_njPlaneDrawBoxBlend(&head->framePlane.plane, 0x22, 0x73201C1B, 0);
    x3_njPlaneDrawBoxBlend(&head->numberPlane.plane, 0x22, 0x73201C1B, 0);
    x = head->x + 4.0f;
    y = head->y + 4.0f;
    right = (((s32)(x + 406.0f)) * 0x10) + 0x6FF8;
    bottom = (((s32)(y + 18.0f)) * 0x10) + 0x71F8;
    rect.left = (((s32)x) * 0x10) + 0x6FF8;
    rect.top = (((s32)y) * 0x10) + 0x71F8;
    rect.right = right;
    rect.bottom = bottom;
    x3_fontQueueRectTwoColors(&rect, 0x5A402C2C, 0x402C2C, 0x101);
    if (gPanel.collapsed != 0) {
        x3_panelSlotDraw(head);
        return;
    }
    x3_panelSlotDraw(head);
    x3_panelBlockDraw(&gPanel.list);
    x3_panelCellLabelDraw(&gPanel.cell);
}

/* Builds the jpeg path of the current entry image into the buffer: the path prefix, the language code, the image name
 * prefix, the number of the tier's image value and the .jpg suffix. */
void x3_dbEntryViewerPicturePath(char *pathBuffer) {
    const char *pathPrefix;
    const char *middlePath = x3_gPanelJpegBaseName;
    char languageCode[4];
    char numberText[10];
    u8 panelStateBits;
    s32 imageValue;

    pathPrefix = x3_gPanelJpegDir;
    memset(languageCode, 0, 4);
    memset(numberText, 0, 10);
    x3_xglGetLanguageCode(languageCode);
    panelStateBits = x3_gDatabaseEntryFlags[gPanel.record.entryNumber];
    imageValue = gPanel.record.unk_18;
    if ((panelStateBits & 4) != 0) {
        imageValue = gPanel.record.unk_1C;
    }
    if ((panelStateBits & 8) != 0) {
        imageValue = gPanel.record.unk_20;
    }
    sprintf(numberText, x3_gPanelImageNumberFormat, imageValue);
    strcpy(pathBuffer, pathPrefix);
    strcat(pathBuffer, languageCode);
    strcat(pathBuffer, middlePath);
    strcat(pathBuffer, numberText);
    strcat(pathBuffer, x3_gPanelJpegSuffix);
}

float x3_gPanelLayoutValues[16] = {16.0f, 47.0f,  13.0f, 301.0f, 20.0f, 315.0f, 20.0f,  333.0f,
                                   20.0f, 351.0f, 20.0f, 369.0f, 20.0f, 387.0f, 289.0f, 288.0f};

const float x3_gPanelZoomDefault[1] = {1.7f};

/* TEXT: cells of the tables of this file that x3_text_mount fills. */
static const X3TextCell x3_text_cells[] = {
    X3_TEXT_ARRAY_CELL(x3_gPanelNoLabel, X3_TEXT_MAIN_G_PANEL_NO_LABEL),
};
X3_TEXT_CELLS(x3_text_cells)
