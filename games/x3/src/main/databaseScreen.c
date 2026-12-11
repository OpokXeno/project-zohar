#include "common.h"
#include "shared.h"
#include "main/menuStatusWindows.h"
#include "main/keyGuide.h"
#include "main/padStatus.h"
#include "main/menuPad.h"
void x3_menuPadUpdate(void);
#include "main/njPlane.h"
#include "main/njString.h"
#include "main/noticeBox.h"
#include "main/xglFontDraw.h"
void x3_xglDirectQueueLineFlat(NjLinePoint startPoint, NjLinePoint endPoint, u64 color);
#include "main/systemMessageTable.h"
#include "main/databaseContext.h"
#include "x3_original_defect.h"
#include "main/categoryList.h"
#include "main/jpegLoad.h"

/* The Database screen state: the one object that the original reached through several overlapping declarations. */
DatabaseScreenState x3_gDatabaseScreen;
/* Sets the flag byte of Database entry entryNumber (gDatabaseEntryFlags) to tier stage (behind the database.setFlag
   native): stage 0 clears it, stage 1 needs an idle byte,
   stage 2 needs bit 0x2 and not 0x8, stage 3 needs bit 0x4. Each step sets its bit (0x2, 0x4, 0x8) and 0x1.
   Returns 1 when the step was taken. */
s32 x3_databaseEntrySetStage(s32 entryNumber, s32 stage) {
    s32 stepTaken = 0;

    switch (stage) {
    case 1:
        if (x3_gDatabaseEntryFlags[entryNumber] == 0) {
            x3_gDatabaseEntryFlags[entryNumber] |= 0x2;
            if (!(x3_gDatabaseEntryFlags[entryNumber] & 0x1)) {
                x3_gDatabaseEntryFlags[entryNumber] |= 0x1;
            }
            stepTaken = 1;
        }
        break;
    case 2:
        if ((x3_gDatabaseEntryFlags[entryNumber] & 0x2) && !(x3_gDatabaseEntryFlags[entryNumber] & 0x8)) {
            x3_gDatabaseEntryFlags[entryNumber] |= 0x4;
            if (!(x3_gDatabaseEntryFlags[entryNumber] & 0x1)) {
                x3_gDatabaseEntryFlags[entryNumber] |= 0x1;
            }
            stepTaken = 1;
        }
        break;
    case 3:
        if (x3_gDatabaseEntryFlags[entryNumber] & 0x4) {
            x3_gDatabaseEntryFlags[entryNumber] |= 0x8;
            if (!(x3_gDatabaseEntryFlags[entryNumber] & 0x1)) {
                x3_gDatabaseEntryFlags[entryNumber] |= 0x1;
            }
            stepTaken = 1;
        }
        break;
    case 0:
        x3_gDatabaseEntryFlags[entryNumber] = 0;
        stepTaken = 1;
        break;
    }
    return stepTaken;
}


void x3_noticeBoxInit(NoticeBox *box);
void x3_noticeBoxLayout(NoticeBox *box, const char *body);

/* Resets a notice box: box origin and size, colour word, both planes and the body njString record
   (style flags 12, zoom 15 x 15, word20 22). */
void x3_noticeBoxInit(NoticeBox *box) {
    box->colourWord = 0x00FFFF00;
    box->boxHeight = 0;
    box->boxWidth = 0;
    box->boxY = 0;
    box->boxX = 0;
    x3_njPlaneInit(&box->plane0.plane);
    x3_njPlaneSetTintWord(&box->plane0.plane, 0x734F4240);
    x3_njPlaneInit(&box->plane1.plane);
    x3_njPlaneSetTintWord(&box->plane1.plane, 0x73AA8D87);
    x3_njStringReset(&box->textRecord);
    x3_njStringSetFlags(&box->textRecord, 12);
    x3_njStringSetZoom(&box->textRecord, 15, 15);
    x3_njStringSetWord20(&box->textRecord, 22);
    box->lineCount = 0;
    box->title = 0;
}

s32 x3_njStringCountLines(unsigned char *text);
s32 x3_njStringLayoutAll(NjString *string);

unsigned int x3_gNoticeBoxDefaults[8] = {65, 195, 385, 56, 65, 185, 385, 77};

/* Lays out a notice box for a non-null body text: counts the lines, sizes the box from the text width and the
   line count, centres it on the 512x448 screen and places both planes and the body. */
void x3_noticeBoxLayout(NoticeBox *box, const char *body) {
    if (body == 0) {
        return;
    }
    x3_njStringSetLineText(&box->textRecord, body);
    box->lineCount = x3_njStringCountLines((unsigned char *)body);
    if (box->lineCount >= 2) {
        box->boxX = x3_gNoticeBoxDefaults[4];
        box->boxY = x3_gNoticeBoxDefaults[5];
        box->boxWidth = x3_gNoticeBoxDefaults[6];
        box->boxHeight = x3_gNoticeBoxDefaults[7];
    } else {
        box->boxX = x3_gNoticeBoxDefaults[0];
        box->boxY = x3_gNoticeBoxDefaults[1];
        box->boxWidth = x3_gNoticeBoxDefaults[2];
        box->boxHeight = x3_gNoticeBoxDefaults[3];
    }
    box->boxWidth = x3_njStringLayoutAll(&box->textRecord) + 32;
    box->boxX = (512 - box->boxWidth) / 2;
    box->boxHeight = 22 * box->lineCount + 26;
    box->boxY = (448 - box->boxHeight) / 2;
    x3_njPlaneSetOffset(&box->plane0.plane, box->boxX, box->boxY);
    x3_njPlaneSetOffset(&box->plane1.plane, (box->boxX + 4), (box->boxY + 4));
    x3_njStringSetPosition(&box->textRecord, (box->boxX + 17), (box->boxY + 24));
    x3_njPlaneSetSize(&box->plane0.plane, box->boxWidth, box->boxHeight);
    x3_njPlaneSetSize(&box->plane1.plane, (box->boxWidth - 7), 18.0f);
}

/* Stores newTitle as the title of the notice box when it is not null, a null value keeps the stored title. */
void x3_noticeBoxSetTitle(NoticeBox *box, const char *newTitle) {
    if (newTitle != 0) {
        box->title = newTitle;
    }
}

void x3_xglFontFlush(void);
void x3_fontQueueColorState(s32 mask);
void x3_xglFontBindAtlas(void);
void x3_noticeBoxDraw(NoticeBox *box);

/* Draws a notice box: the two planes, one rule per body line (lineCount rows, 22 px apart), the title and the body
 * text. */
void x3_noticeBoxDraw(NoticeBox *box) {
    NjLinePoint barStart;
    NjLinePoint barEnd;
    f32 rowScreenY;
    s32 rowsDrawn;
    s32 rowOffset;
    s32 fontCellY;

    x3_xglFontFlush();
    rowsDrawn = 0;
    x3_njPlaneDrawBoxBlend(&box->plane0.plane, 34, 0x734F4240, 0);
    x3_njPlaneSubmitGsRecords(&box->plane1.plane);
    barStart.x = (box->boxX + 4);
    barEnd.x = (box->boxX + 4) + (f32)box->boxWidth - 8.0f;
    if (box->lineCount > 0) {
        rowOffset = 0;
        do {
            rowScreenY = box->boxY + rowOffset + 24;
            rowsDrawn++;
            rowOffset += 22;
            barEnd.y = rowScreenY;
            barStart.y = rowScreenY;
            x3_xglDirectQueueLineFlat(barStart, barEnd, 0x8078635F);
        } while (rowsDrawn < box->lineCount);
    }
    x3_fontQueueColorState(0x80562E2D);
    fontCellY = box->boxY << 4;
    x3_xglFontBindAtlas();
    fontCellY = (fontCellY + 29288) & 0xFFF8;
    if (box->title != 0) {
        x3_xglFontDrawRightAlignedHalfCell(32760, fontCellY, (const s8 *)box->title, 16);
    }
    x3_njStringDraw(&box->textRecord);
}

/* Copies labelText into labelBuffer, then appends Database text 53 + index with strcat.
   index is clamped to 4, a negative one copies only. */
void x3_databaseLabelBuild(char *labelBuffer, const char *labelText, s32 index) {
    if (index >= 5) {
        index = 4;
    }
    strcpy(labelBuffer, labelText);
    if (index < 0) {
        return;
    }
    strcat(labelBuffer, x3_databaseTextGet(index + 53));
}

/* Clears the 0x200-byte Database entry flag table gDatabaseEntryFlags. */
void x3_databaseEntryFlagsClear(void) {
    memset(x3_gDatabaseEntryFlags, 0, 0x200);
}

/* Returns nonzero when the screen's enabled flag (cleared when circle or cross leaves the top choice) is set. */
s32 x3_databaseTopChoiceShown(void) {
    return x3_gDatabaseScreen.context.enabled != 0;
}

/* Returns 0. */
s32 x3_databaseReturnFalse(void) {
    return 0;
}

/* Empty function: no body, nothing to do. */
void x3_databaseNoop(void) {}

s32 x3_storyProgressOrClearGet(void);

/* Refreshes the flag bytes gDatabaseEntryFlags[1..entryCount] from the story progress and each entry's thresholds: at
   the high or mid threshold it sets 0x8 or 0x4 (and 0x1), at the base it sets 0x2, and an entry without a record clears
   its byte. This is the threshold refresh that nothing calls. */
void x3_databaseEntryFlagsRefresh(void) {
    DatabaseRecord record;
    DatabaseContext *context = &x3_gDatabaseScreen.context;
    s32 progress;
    s32 entryNumber;

    progress = x3_storyProgressOrClearGet();
    for (entryNumber = 1; entryNumber < context->scriptRecordTotal + 1 && entryNumber < DATABASE_ENTRY_MAX; entryNumber++) {
        if (x3_databaseRecordLoad(&record, context->recordPlacements[entryNumber].slot,
                               context->recordPlacements[entryNumber].index) != 0) {
            if (record.thresholdBase >= 0) {
                if (record.thresholdHigh > 0 && progress >= record.thresholdHigh) {
                    s32 entryFlags = x3_gDatabaseEntryFlags[entryNumber] | 8;
                    x3_gDatabaseEntryFlags[entryNumber] = entryFlags;
                    if (!(entryFlags & 1)) {
                        x3_gDatabaseEntryFlags[entryNumber] = entryFlags | 1;
                    }
                } else if (record.thresholdMid > 0 && progress >= record.thresholdMid) {
                    s32 entryFlags = x3_gDatabaseEntryFlags[entryNumber] | 4;
                    x3_gDatabaseEntryFlags[entryNumber] = entryFlags;
                    if (!(entryFlags & 1)) {
                        x3_gDatabaseEntryFlags[entryNumber] = entryFlags | 1;
                    }
                } else if (!(progress < record.thresholdBase)) {
                    s32 entryFlags = x3_gDatabaseEntryFlags[entryNumber];
                    if (!(entryFlags & 2)) {
                        if (!(entryFlags & 1)) {
                            x3_gDatabaseEntryFlags[entryNumber] = entryFlags | 1;
                        }
                    }
                    x3_gDatabaseEntryFlags[entryNumber] |= 2;
                }
            }
        } else {
            x3_gDatabaseEntryFlags[entryNumber] = 0;
        }
    }
}


void x3_databaseKeyGuideInit(void);
void x3_databaseTopChoiceEnter(void);
void x3_databaseTextLoad(void);
void x3_databaseDataAlloc(void);
void x3_databaseContextClear(DatabaseContext *context);
void x3_databaseDataFree(void);
void x3_databaseDataLoad(DatabaseContext *context);
void x3_databaseBanksRescan(DatabaseContext *context);
void x3_sineWavesReset(void);
void x3_xglPadSetRepeat(int port, unsigned short mask, int delay, int interval);

/* Database screen init: sets the pad repeat, resets the menu pad and the buffers, clears the state words, fills the key
   guide table (databaseKeyGuideInit) and opens the top choice (databaseTopChoiceEnter). */
void x3_databaseScreenInit(void) {
    DatabaseScreenState *screen;

    x3_xglPadSetRepeat(0, 0xF00C, 0xA, 3);
    x3_menuPadReset();
    x3_jpegBuffersAlloc();
    x3_databaseTextLoad();
    x3_databaseDataAlloc();
    screen = &x3_gDatabaseScreen;
    x3_databaseContextClear(&screen->context);
    x3_sineWavesReset();
    screen->context.cursors.categoryRow = 0;
    screen->exitRequest = 0;
    screen->r2Latch = 0;
    screen->l2Latch = 0;
    screen->context.cursors.categoryWindowStart = 0;
    screen->context.cursors.categoryPosition = 0;
    x3_databaseKeyGuideInit();
    x3_databaseTopChoiceEnter();
}

/* Fills the 11 entries of the key guide table with a button mask and a text. Texts come from the Database text table
   (databaseTextGet), entry 9 from messageTextGet, entries 4, 6 and 10 get no text. */
void x3_databaseKeyGuideInit(void) {
    DatabaseKeyGuidePair *pairs = x3_gDatabaseScreen.pairs;

    pairs[0].button = 0x10;
    pairs[0].text = x3_databaseTextGet(0x1D);
    pairs[1].button = 0x40;
    pairs[1].text = x3_databaseTextGet(0x1C);
    pairs[2].button = 0x20;
    pairs[2].text = x3_databaseTextGet(0x1B);
    pairs[3].button = 8;
    pairs[3].text = x3_databaseTextGet(0x21);
    pairs[4].button = 4;
    pairs[4].text = 0;
    pairs[5].button = 8;
    pairs[5].text = x3_databaseTextGet(0x22);
    pairs[6].button = 4;
    pairs[6].text = 0;
    pairs[7].button = 0x20;
    pairs[7].text = x3_databaseTextGet(0x1F);
    pairs[8].button = 0x80;
    pairs[8].text = x3_databaseTextGet(0x1E);
    pairs[9].button = 2;
    pairs[9].text = x3_messageTextGet(0x23);
    pairs[10].button = 1;
    pairs[10].text = 0;
}

/* Reloads the Database data file (databaseDataLoad) and rescans the banks (databaseBanksRescan) of the context.
   Called by databaseCategoryListEnter. */
void x3_databaseDataRefresh(void) {
    x3_databaseDataLoad(&x3_gDatabaseScreen.context);
    x3_databaseBanksRescan(&x3_gDatabaseScreen.context);
}

void x3_sineWavesAdvance(void);

/* Per-frame update of the Database screen: copies the pad, advances the sine waves, runs the state update callback,
   latches triangle (0x10), R2 (0x2) and L2 (0x1) into the exit request and the two latches, and sets the help bar text.
 */
void x3_databaseScreenFrame(void) {
    DatabaseScreenState *screen = &x3_gDatabaseScreen;

    x3_menuPadUpdate();
    x3_sineWavesAdvance();
    screen->update();
    if (x3_menuPadStatusGet()->repeated & 0x10) {
        screen->exitRequest = 1;
    }
    if (x3_menuPadStatusGet()->repeated & 0x2) {
        screen->r2Latch = 1;
    }
    if (x3_menuPadStatusGet()->repeated & 0x1) {
        screen->l2Latch = 1;
    }
    x3_helpBarTextSet(screen->helpBarText);
}

void x3_databaseNoticeDraw(void);

/* Runs the draw callback of the current state and, when bit 0x1 of gDatabaseEntryFlags[0] is set, draws the completion
   notice box. */
void x3_databaseScreenDraw(void) {
    x3_gDatabaseScreen.draw();
    if (x3_gDatabaseEntryFlags[0] & 1) {
        x3_databaseNoticeDraw();
    }
}

/* Database screen shutdown: frees the jpeg buffers and the data block, then clears the help bar text
 * (helpBarTextSet(0)). */
void x3_databaseScreenShutdown(void) {
    x3_jpegBuffersFree();
    x3_databaseDataFree();
    x3_helpBarTextSet(0);
}

void x3_keyGuideClearEntries(void);

/* Adds the entries of the key guide table with the given numbers to a cleared key guide and commits it. */
static void databaseKeyGuideSet(const int *numbers, int count) {
    int i;

    x3_keyGuideClearEntries();
    for (i = 0; i < count; i++) {
        x3_keyGuideAddEntry(x3_gDatabaseScreen.pairs[numbers[i]].button, x3_gDatabaseScreen.pairs[numbers[i]].text);
    }
    x3_keyGuideCommit();
}

/* Clears the key guide, adds entries 0, 1, 2, 9 and 10 of the key guide table and commits it. Used when the top choice
 * opens. */
void x3_databaseKeyGuideTopChoice(void) {
    static const int numbers[5] = {0, 1, 2, 9, 10};

    databaseKeyGuideSet(numbers, 5);
}

void x3_categoryListBindContext(DatabaseContext *context);
void x3_topChoiceOpen(void);
void x3_topChoiceCursorUpdate(void);
void x3_databaseTopChoiceUpdate(void);
void x3_databaseTopChoiceDraw(void);

/* Opens the top choice (state 1): sets its key guide, binds the context, opens the two-line choice and its cursor,
   installs databaseTopChoiceUpdate and databaseTopChoiceDraw as the update and draw callbacks, and sets enabled. */
void x3_databaseTopChoiceEnter(void) {
    DatabaseScreenState *screen;

    x3_databaseKeyGuideTopChoice();
    x3_categoryListBindContext(&x3_gDatabaseScreen.context);
    x3_topChoiceOpen();
    x3_topChoiceCursorUpdate();
    screen = &x3_gDatabaseScreen;
    screen->update = x3_databaseTopChoiceUpdate;
    screen->draw = x3_databaseTopChoiceDraw;
    screen->context.enabled = 1;
}

void x3_seVoiceStartDefault(unsigned int soundId);
s32 x3_topChoiceCountRead(void);
void x3_categoryListWindowReset(void);
void x3_databaseCategoryListEnter(void);

/* Update callback of the top choice: moves its cursor, then circle (0x20, system sound 2) stores the row as the list
   mode and opens the category list, cross (0x40, system sound 8) sets the exit request, both clear enabled. */
void x3_databaseTopChoiceUpdate(void) {
    DatabaseScreenState *screen = &x3_gDatabaseScreen;

    x3_topChoiceCursorUpdate();
    screen->helpBarText = x3_databaseTextGet(16);
    if (x3_menuPadStatusGet()->repeated & 0x20) {
        x3_seVoiceStartDefault(2);
        screen->context.workAreaSelector = x3_topChoiceCountRead();
        x3_databaseCategoryListEnter();
        x3_categoryListWindowReset();
        x3_categoryListUpdate();
        screen->context.enabled = 0;
    } else if (x3_menuPadStatusGet()->repeated & 0x40) {
        x3_seVoiceStartDefault(8);
        screen->exitRequest = 1;
        screen->context.enabled = 0;
    }
}

void x3_topChoiceDraw(void);

/* Draw callback of the top choice: draws its two lines (topChoiceDraw). */
void x3_databaseTopChoiceDraw(void) {
    x3_topChoiceDraw();
}

/* Clears the key guide, adds entries 0 to 2 of the key guide table and commits it. Used when the category list opens.
 */
void x3_databaseKeyGuideCategoryList(void) {
    static const int numbers[3] = {0, 1, 2};

    databaseKeyGuideSet(numbers, 3);
}

void x3_categoryListSetup(void);
void x3_categoryListWindowRestore(void);
void x3_databaseCategoryListUpdate(void);
void x3_databaseCategoryListDraw(void);

/* Opens the category list (state 2): reloads and rescans the data, sets its key guide, binds the context, sets up the
   list cursor and installs databaseCategoryListUpdate and databaseCategoryListDraw as the update and draw callbacks. */
void x3_databaseCategoryListEnter(void) {
    x3_databaseDataRefresh();
    x3_databaseKeyGuideCategoryList();
    x3_categoryListBindContext(&x3_gDatabaseScreen.context);
    x3_categoryListSetup();
    x3_categoryListWindowRestore();
    x3_categoryListUpdate();
    x3_gDatabaseScreen.update = x3_databaseCategoryListUpdate;
    x3_gDatabaseScreen.draw = x3_databaseCategoryListDraw;
}

void x3_databaseEntryListEnter(void);

/* Update callback of the category list: refreshes the list, sets the help text (Database text 0x10), then circle (0x20)
   either clears the notice bit 0x1 of gDatabaseEntryFlags[0] or opens the entry list when the category has entries, and
   cross (0x40) goes back to the top choice. */
void x3_databaseCategoryListUpdate(void) {
    x3_categoryListUpdate();
    x3_gDatabaseScreen.context.helpText = x3_databaseTextGet(0x10);
    if (x3_gDatabaseEntryFlags[0] & 1) {
        if (x3_menuPadStatusGet()->repeated & 0x20) {
            x3_seVoiceStartDefault(2);
            x3_gDatabaseEntryFlags[0] &= 0xFE;
        }
    } else if (x3_menuPadStatusGet()->repeated & 0x20) {
        x3_seVoiceStartDefault(2);
        if (x3_categoryListHasEntries() != 0) {
            x3_databaseEntryListEnter();
        }
    } else if (x3_menuPadStatusGet()->repeated & 0x40) {
        x3_seVoiceStartDefault(8);
        x3_databaseTopChoiceEnter();
    }
}

void x3_categoryListDraw(void);

/* Draw callback of the category list: draws it (categoryListDraw). */
void x3_databaseCategoryListDraw(void) {
    x3_categoryListDraw();
}

/* Clears the key guide, adds entries 0 to 4 of the key guide table and commits it. Used when the entry list opens. */
void x3_databaseKeyGuideEntryList(void) {
    static const int numbers[5] = {0, 1, 2, 3, 4};

    databaseKeyGuideSet(numbers, 5);
}

void x3_dbEntryListContextSet(DatabaseContext *context);
void x3_dbEntryListInit(void);
void x3_dbEntryListRefresh(void);
void x3_dbEntryListUpdate(void);
void x3_databaseEntryListUpdate(void);
void x3_databaseEntryListDraw(void);

/* Opens the entry list (state 3): sets its key guide, binds the context to the list, builds and refreshes it and
   installs databaseEntryListUpdate and databaseEntryListDraw as the update and draw callbacks. */
void x3_databaseEntryListEnter(void) {
    x3_databaseKeyGuideEntryList();
    x3_dbEntryListContextSet(&x3_gDatabaseScreen.context);
    x3_dbEntryListInit();
    x3_dbEntryListRefresh();
    x3_dbEntryListUpdate();
    x3_gDatabaseScreen.update = x3_databaseEntryListUpdate;
    x3_gDatabaseScreen.draw = x3_databaseEntryListDraw;
}

void x3_databaseEntryViewerEnter(void);

/* Update callback of the entry list: runs the list, copies the help text, circle (0x20) opens the entry viewer and
   cross (0x40) goes back to the category list. */
void x3_databaseEntryListUpdate(void) {
    x3_dbEntryListUpdate();
    x3_gDatabaseScreen.helpBarText = x3_gDatabaseScreen.context.helpText;
    if (x3_menuPadStatusGet()->repeated & 0x20) {
        x3_seVoiceStartDefault(2);
        x3_databaseEntryViewerEnter();
    } else if (x3_menuPadStatusGet()->repeated & 0x40) {
        x3_seVoiceStartDefault(8);
        x3_databaseCategoryListEnter();
    }
}

void x3_dbEntryListDraw(void);

/* Draw callback of the entry list: draws it (dbEntryListDraw). */
void x3_databaseEntryListDraw(void) {
    x3_dbEntryListDraw();
}

void x3_panelStateWordSet(DatabaseContext *context);
void x3_panelStateReset(void);
void x3_dbEntryViewerRefresh(void);
void x3_dbEntryViewerUpdate(void);
void x3_databaseEntryViewerUpdate(void);
void x3_databaseEntryViewerDraw(void);

/* Opens the entry viewer (state 4): binds the context to the viewer, resets and refreshes it and installs
   databaseEntryViewerUpdate and databaseEntryViewerDraw as the update and draw callbacks. */
void x3_databaseEntryViewerEnter(void) {
    x3_panelStateWordSet(&x3_gDatabaseScreen.context);
    x3_panelStateReset();
    x3_dbEntryViewerRefresh();
    x3_dbEntryViewerUpdate();
    x3_gDatabaseScreen.update = x3_databaseEntryViewerUpdate;
    x3_gDatabaseScreen.draw = x3_databaseEntryViewerDraw;
}

s32 x3_panelStatusByteGet(void);
s32 x3_dbEntryViewerFollowLink(void);

/* Update callback of the entry viewer: when the viewer reports status 1 and a page may follow, circle (0x20) turns the
   page (system sound 2) or is refused (system sound 3), cross (0x40) goes back to the entry list. */
void x3_databaseEntryViewerUpdate(void) {
    s32 pageMayFollow;
    DatabaseScreenState *screen = &x3_gDatabaseScreen;

    pageMayFollow = 0;
    x3_dbEntryViewerUpdate();
    screen->helpBarText = screen->context.helpText;
    if (x3_panelStatusByteGet() == 1) {
        if (screen->context.workAreaSelector != 0 || screen->context.cursors.currentBank != 8) {
            pageMayFollow = 1;
        }
    }
    if (x3_menuPadStatusGet()->repeated & 0x20) {
        if (pageMayFollow != 0) {
            if (x3_dbEntryViewerFollowLink() != 0) {
                x3_seVoiceStartDefault(2);
                x3_dbEntryViewerRefresh();
                x3_dbEntryViewerUpdate();
            } else {
                x3_seVoiceStartDefault(3);
            }
        }
    } else if (x3_menuPadStatusGet()->repeated & 0x40) {
        x3_seVoiceStartDefault(8);
        x3_databaseEntryListEnter();
    }
}

void x3_panelDrawKeepFontColor(void);

/* Draw callback of the entry viewer: draws it with its font colour kept (panelDrawKeepFontColor). */
void x3_databaseEntryViewerDraw(void) {
    x3_panelDrawKeepFontColor();
}

/* Returns the exit request (word 0 of the screen state): set by triangle in any state and by cross on the top choice.
 */
s32 x3_databaseExitRequested(void) {
    return x3_gDatabaseScreen.exitRequest != 0;
}

/* Returns nonzero when the R2 latch is set. No caller. */
s32 x3_databaseR2Latched(void) {
    return x3_gDatabaseScreen.r2Latch != 0;
}

/* Returns nonzero when the L2 latch is set. No caller. */
s32 x3_databaseL2Latched(void) {
    return x3_gDatabaseScreen.l2Latch != 0;
}

/* Builds and draws the completion notice box: init, title = Database text 0x31, body = Database text 0x32 laid out and
   drawn. Called by databaseScreenDraw. */
void x3_databaseNoticeDraw(void) {
    NoticeBox box;

    x3_noticeBoxInit(&box);
    x3_noticeBoxSetTitle(&box, x3_databaseTextGet(0x31));
    x3_noticeBoxLayout(&box, x3_databaseTextGet(0x32));
    x3_noticeBoxDraw(&box);
}
