#include "common.h"
#include "main/menuStatusWindows.h"
#include "main/messageRuntime.h"
#include "shared.h"

#include "main/saveScreen.h"
#include "main/xgl_render.h"
#include "main/xgl_cd.h"
#include "main/optionsSceneReturn.h"
#include "main/screenMonitor.h"
#include "gs.h"
#include "main/xgl_dma.h"
#include "main/xglDebugFile.h"
#include "main/partyRoster.h"
#include "main/pagedTable.h"
#include "main/mcSaveImage.h"
#include "main/padStatus.h"
#include "main/fontQueue.h"
#include "main/fontWidth.h"
#include "ov02/battle_unit_slots.h"
#include "main/helpLine.h"
#include "main/keyGuide.h"
#include "main/systemMessageTable.h"
#include "main/xglFontDraw.h"
#include "main/runtime.h"

u8 *x3_resCmdFormatText(u8 *cursor, const char *format, int value, int flag);

/* A menu step: setup != 0 prepares it, 0 runs one frame. */
typedef void (*SaveMenuCallback)(int setup);
/* Draws one screen at the given alpha. */
typedef void (*SaveDrawCallback)(unsigned char alpha);

void x3_saveScreenShowSheet(const char *sheetText, int withSetup, SaveMenuCallback nextMenu, SaveDrawCallback nextDraw);

struct SaveScreenRecordRow {
    unsigned short key;
    unsigned short extra;
};

/* Text id of each record kind (key = record id / 10); the row { 0, 0xFFFF } ends the table. The three zero rows after
 * it keep the next object, the quadword-aligned thumbnail DMA packet, on its 16-byte boundary. */
struct SaveScreenRecordRow x3_saveScreenRecordTable[60] = {
    {0x324, 0x302},  {0x2BF, 0x303}, {0x2C5, 0x304}, {0x346, 0x305}, {0x34F, 0x306}, {0x358, 0x307}, {0x35F, 0x308},
    {0x2DA, 0x309},  {0x2E3, 0x30A}, {0x2F8, 0x30B}, {0x065, 0x2BC}, {0x068, 0x2BC}, {0x06B, 0x2BC}, {0x06F, 0x2BD},
    {0x07C, 0x2BE},  {0x083, 0x2BE}, {0x07E, 0x2BE}, {0x086, 0x2BE}, {0x0A4, 0x2BF}, {0x0AF, 0x2BF}, {0x0B5, 0x2BF},
    {0x0B8, 0x2BF},  {0x0BE, 0x2BF}, {0x0C3, 0x2BF}, {0x0C9, 0x2BF}, {0x090, 0x2C0}, {0x0D5, 0x2C1}, {0x0D8, 0x2C1},
    {0x0E2, 0x2C1},  {0x0F1, 0x2C2}, {0x0F5, 0x2C2}, {0x10F, 0x2C3}, {0x113, 0x2C3}, {0x123, 0x2C4}, {0x137, 0x2C5},
    {0x157, 0x2C6},  {0x161, 0x2C6}, {0x163, 0x2C6}, {0x167, 0x2C6}, {0x127, 0x2C4}, {0x13F, 0x2C5}, {0x143, 0x2C5},
    {0x174, 0x2C7},  {0x182, 0x2C8}, {0x194, 0x2C9}, {0x1B1, 0x2CA}, {0x1B3, 0x2CB}, {0x1B6, 0x2CC}, {0x1BC, 0x2CD},
    {0x1BE, 0x2CE},  {0x1C2, 0x2CE}, {0x197, 0x2C9}, {0x19B, 0x2C9}, {0x19F, 0x2C9}, {0x1A3, 0x2C9}, {0x1C4, 0x2CE},
    {0x000, 0xFFFF}, {0x000, 0x000}, {0x000, 0x000}, {0x000, 0x000},
};

/*
 * Looks up the row of saveScreenRecordTable whose key is recordId / 10 (row 0 when none matches). Returns the row's
 * text id (rows 10 and up, id = row + 0x2C6) or else its extra value; when outPair is set, the record words +0x08 and
 * +0x0C get the extra value and the text id.
 */
int x3_saveScreenRecordLookup(int *outPair, int recordId) {
    int rowExtra = 0;
    int rowTextId;
    int rowIndex;

    if (outPair != 0) {
        outPair[2] = 0;
        outPair[3] = 0;
    }
    rowTextId = 0;
    rowIndex = 0;
    while (1) {
        if (recordId / 10 == x3_saveScreenRecordTable[rowIndex].key) {
            rowExtra = x3_saveScreenRecordTable[rowIndex].extra;
            rowTextId = (rowIndex >= 10) ? rowIndex + 0x2C6 : 0;
            break;
        }
        if (x3_saveScreenRecordTable[rowIndex].key == 0 && x3_saveScreenRecordTable[rowIndex].extra == 0xFFFF) {
            rowIndex = 0;
            break;
        }
        rowIndex++;
    }
    if (outPair != 0) {
        outPair[2] = rowExtra;
        outPair[3] = rowTextId;
    }
    return (rowTextId != 0) ? rowTextId : rowExtra;
}

struct McSlots {
    unsigned char fileIndexes[5];     /* file entry index per slot */
    unsigned char fileStatusBytes[5]; /* cleared by saveScreenClearStatusBytes */
};

/* The save screen state block at gSaveScreen (0x5BB40 bytes). */
struct McScreen {
    unsigned char fileUsed[100]; /* +0x000: card directory, nonzero = the file exists */
    unsigned char lastSavedFile; /* +0x064 */
    unsigned char unmodeled_065[0x2000 - 0x65];
    SaveImage picture;                   /* +0x2000: file being loaded */
    unsigned char scanBuffer[0x10];      /* +0x150B0: buffer xglMcRequest fills */
    unsigned char thumbnails[5][0xE000]; /* +0x150C0: one decoded picture per slot */
    signed char message[0x80];           /* +0x5B0C0 */
    unsigned char fields[0x340];         /* +0x5B140 */
    SaveDrawCallback draw;               /* +0x5B480 */
    SaveDrawCallback drawFading;         /* +0x5B484 */
    SaveMenuCallback menu;               /* +0x5B488 */
    SaveDrawCallback nextDraw;           /* +0x5B48C */
    SaveMenuCallback nextMenu;           /* +0x5B490 */
    char textBuffer[0x100];              /* +0x5B494: the formatted text of messageText */
    const char *messageText;             /* +0x5B594 */
    PagedTable portTable;                /* +0x5B598: menu of the two card ports */
    PagedTable fileTable;                /* +0x5B5D4: menu of the files */
    ChoicePrompt gauge;                  /* +0x5B610 */
    McFileList fileList;                 /* +0x5B61C */
    signed char lastFile;                /* +0x5BB0C */
    signed char cursorRow;               /* +0x5BB0D */
    signed char fileCount;               /* +0x5BB0E */
    unsigned char ringAlpha[3];          /* +0x5BB0F: one level per ring slot */
    struct McSlots slots;                /* +0x5BB12 */
    short fade;                          /* +0x5BB1C: fade step, full at 16 */
    short fadeLevel;                     /* +0x5BB1E: the level value saveScreenBeginLevelFade sets */
    unsigned char port;                  /* +0x5BB20 */
    unsigned char levelIndex[1];         /* +0x5BB21 */
    unsigned char mode;                  /* +0x5BB22 */
    unsigned char uiState;               /* +0x5BB23 */
    unsigned char requestBits[1];        /* +0x5BB24 */
    signed char messagePending;          /* +0x5BB25 */
    signed char cardBusy;                /* +0x5BB26 */
    signed char fadeStage;               /* +0x5BB27 */
    unsigned char fadeProgress[1];       /* +0x5BB28 */
    signed char cardReadPending;         /* +0x5BB29 */
    unsigned char loadingSlot;           /* +0x5BB2A */
    signed char fileImageReady;          /* +0x5BB2B */
    signed char clearDataFound;          /* +0x5BB2C */
    signed char unmodeled_5BB2D;
    signed char displayState; /* +0x5BB2E: set to 2 by saveScreenConfirmNewGame */
    signed char fileLoaded;   /* +0x5BB2F */
    unsigned char unmodeled_5BB30[0x10];
};
extern struct McScreen *x3_gSaveScreen;

/* Formats text (a messageTextGet result) with value into the screen message; clears the message when text is 0. */
void x3_saveScreenSetFormattedMessage(const char *text, int value) {
    if (text != 0) {
        sprintf(&x3_gSaveScreen->message[0], text, value);
        return;
    }
    x3_gSaveScreen->message[0] = 0;
}

void x3_seVoiceStartDefault(unsigned int handle);

/*
 * Sets the menu step: a nonzero menu is set up and stored as screen->menu. With none, the display state is set to 1
 * (after the default voice when the screen mode is not 2).
 */
void x3_saveScreenSetMenu(SaveMenuCallback menu, SaveDrawCallback draw) {
    struct McScreen *screen;

    if (menu != 0) {
        menu(1);
    }
    screen = x3_gSaveScreen;
    screen->menu = menu;
    if (menu != 0) {
        return;
    }
    if (screen->mode != 2) {
        x3_seVoiceStartDefault(7);
        screen = x3_gSaveScreen;
    }
    screen->displayState = 1;
}

/*
 * Makes draw the current screen when it changed (the old one fades out), and steps the file list
 * alpha values. Falls through without a return value.
 */
int x3_saveScreenSetDraw(SaveDrawCallback draw) { /* declared int, returns nothing */
    struct McScreen *screen;
    struct McScreen *last;
    SaveDrawCallback previousDraw;

    screen = x3_gSaveScreen;
    if (draw != screen->draw) {
        x3_setSteppedValue(&screen->fileList.fadingAlpha, screen->fileList.drawAlpha.level, 0);
        x3_setSteppedValue(&x3_gSaveScreen->fileList.drawAlpha, 0, 0x80);
        last = x3_gSaveScreen;
        previousDraw = last->draw;
        last->draw = draw;
        last->drawFading = previousDraw;
    }
}

/* Sets the menu step, then the screen. */
int x3_saveScreenSetMenuAndDraw(SaveMenuCallback menu, SaveDrawCallback draw) {
    x3_saveScreenSetMenu(menu, draw);
    return x3_saveScreenSetDraw(draw);
}

struct McCardRequest {
    unsigned char unmodeled_00[4];
    void *screen;
    unsigned char unmodeled_08[4];
    void (*callback)(void);
};

/* Selects the message sheet: resets the sheet to 0, then sets it to sheetIndex. */
void x3_saveScreenSetMessage(const char *sheetText) {
    x3_helpLineSetText(0);
    x3_helpLineSetText(sheetText);
}

/* Formats format with value and flag into the buffer at cursor and returns the buffer (a plain sprintf helper; the
   name comes from the script command ";mpeg2" whose resCommandTable entry holds its address, it has nothing to do
   with MPEG). */
u8 *x3_resCmdFormatText(u8 *cursor, const char *format, int value, int flag) {
    sprintf(cursor, format, value, flag);
    return cursor;
}

/* Formats text into the screen's text buffer with value and flag; returns the buffer. */
u8 *x3_saveScreenFormatText(const char *text, int value, int flag) {
    return x3_resCmdFormatText(&x3_gSaveScreen->textBuffer[0], text, value, flag);
}

/* Stores the message text id and marks the message pending. */
void x3_saveScreenSetMessageText(const char *text) {
    struct McScreen *screen = x3_gSaveScreen;

    screen->messageText = text;
    screen->messagePending = 1;
}

void x3_saveScreenPortMenuUpdate(s32 setup);
void x3_saveScreenDrawMenu(u8 alpha);
void x3_saveScreenHandleError(struct McScreen *screen, unsigned short cardResult);
void x3_xglMcReset(void);

/*
 * Handles a card error: card results 1, 2 and 255 are not errors. Otherwise clears the file state, shows the
 * error message and resets the card.
 */
void x3_saveScreenHandleCardResult(void) {
    u16 result = x3_gSaveScreen->fileList.portResult[x3_gSaveScreen->port];

    if ((u16)(result - 1) < 2 || result == 255) {
        return;
    }
    x3_gSaveScreen->messagePending = 0;
    x3_gSaveScreen->cardBusy = 0;
    x3_gSaveScreen->fadeStage = 0;
    ((void (*)(void))x3_saveScreenHandleError)();
    x3_gSaveScreen->cardReadPending = 0;
    x3_xglMcReset();
    x3_saveScreenShowSheet(x3_saveScreenFormatText(x3_gSaveScreen->messageText, x3_gSaveScreen->port + 1, 0), 1,
                        (void *)x3_saveScreenPortMenuUpdate, (void *)x3_saveScreenDrawMenu);
    x3_seVoiceStartDefault(3);
}

void x3_saveScreenSetupMenuHandler(int arg0);
void x3_saveScreenPlainMenuHandler(int arg0);

/* Shows the sheet text sheetText with its cancel and done callbacks; withSetup picks the setup or the plain menu
   handler. */
void x3_saveScreenShowSheet(const char *sheetText, int withSetup, SaveMenuCallback nextMenu, SaveDrawCallback nextDraw) {
    struct McScreen *screen;

    x3_saveScreenSetMessage(sheetText);
    screen = x3_gSaveScreen;
    screen->nextMenu = nextMenu;
    screen->nextDraw = nextDraw;
    x3_saveScreenSetMenuAndDraw(withSetup != 0 ? x3_saveScreenSetupMenuHandler : x3_saveScreenPlainMenuHandler, 0);
}

int x3_menuPadConfirmPressed(void);
void x3_keyGuideClearEntries(void);
s32 x3_menuPadCancelPressed(void);

/* Menu handler: setup != 0 clears the setup status; otherwise, in ready mode 0x20 or 0x40, runs the stored event. */
void x3_saveScreenSetupMenuHandler(int setup) {
    struct McScreen *screen;

    if (setup != 0) {
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry(0x40, x3_messageTextGet(0x1F));
        x3_keyGuideAddEntry(0x20, 0);
        x3_keyGuideCommit();
        return;
    }
    if (x3_menuPadConfirmPressed() || x3_menuPadCancelPressed()) {
        SaveMenuCallback menu;
        SaveDrawCallback draw;

        screen = x3_gSaveScreen;
        menu = screen->nextMenu;
        do {
            draw = x3_gSaveScreen->nextDraw;
        } while (0);
        x3_saveScreenSetMenuAndDraw(menu, draw);
        x3_seVoiceStartDefault(8);
        screen = x3_gSaveScreen;
        screen->nextMenu = 0;
        screen->nextDraw = 0;
    }
}

/* Menu handler: setup != 0 clears the setup status; otherwise, in ready mode 0x20, runs the stored event. */
void x3_saveScreenPlainMenuHandler(int setup) {
    struct McScreen *screen;
    struct McScreen *after;

    if (setup != 0) {
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry(0x20, 0);
        x3_keyGuideCommit();
        return;
    }
    if (x3_menuPadConfirmPressed()) {
        SaveMenuCallback menu;
        SaveDrawCallback draw;

        screen = x3_gSaveScreen;
        menu = screen->nextMenu;
        do {
            draw = x3_gSaveScreen->nextDraw;
        } while (0);
        x3_saveScreenSetMenuAndDraw(menu, draw);
        x3_seVoiceStartDefault(8);
        after = x3_gSaveScreen;
        after->nextMenu = 0;
        after->nextDraw = 0;
    }
}

/* Opens the Yes/No prompt with text (startOnSecond != 0 highlights the second answer) and stores nextMenu and nextDraw,
   which become the menu and draw callbacks when the first answer is chosen (the second answer returns to the active
   menu). Requests state 6. */
void x3_saveScreenStartGauge(const char *text, int startOnSecond, SaveMenuCallback nextMenu, SaveDrawCallback nextDraw) {
    struct McScreen *screen;

    x3_choicePromptInit(&x3_gSaveScreen->gauge, text, startOnSecond, 0);
    screen = x3_gSaveScreen;
    screen->nextMenu = nextMenu;
    screen->nextDraw = nextDraw;
    x3_keyGuideSetStandard(6, 0);
    x3_gSaveScreen->requestBits[0] = 1;
}

/* Per-frame step of the prompt request: when it finishes, the first answer installs the stored nextMenu and nextDraw,
   the other answer returns to the active menu; the stored callbacks are cleared. */
void x3_saveScreenGaugeStep(void) {
    if (x3_choicePromptUpdate(&x3_gSaveScreen->gauge, 1)) {
        if (x3_gSaveScreen->gauge.state == 0) {
            x3_saveScreenSetMenuAndDraw(x3_gSaveScreen->nextMenu, x3_gSaveScreen->nextDraw);
            x3_seVoiceStartDefault(2);
        } else {
            if (x3_gSaveScreen->draw == 0) {
                x3_saveScreenSetDraw(x3_gSaveScreen->drawFading);
            }
            if (x3_gSaveScreen->menu != 0) {
                x3_gSaveScreen->menu(1);
            }
            x3_seVoiceStartDefault(8);
        }
        x3_gSaveScreen->requestBits[0] &= 0xFE;
        x3_gSaveScreen->nextMenu = 0;
        x3_gSaveScreen->nextDraw = 0;
    }
}

/* Card error step: clears request bit 0x01 and advances the gauge phase (choicePromptClose). */
void x3_saveScreenHandleError(struct McScreen *screen, unsigned short cardResult) {
    x3_gSaveScreen->requestBits[0] &= 0xFE;
    x3_choicePromptClose(&x3_gSaveScreen->gauge);
}

/* Sets the gauge flag 0x80 and request bit 0x02 (a request is pending). */
void x3_saveScreenSetRequestFlag(void) {
    x3_gSaveScreen->gauge.fadeOut = 0x80;
    x3_gSaveScreen->requestBits[0] |= 2;
}

/* Starts the level fade: stage 1 at progress 0x80, level = levelIndex * 0x670 - fileList.fadeBase. */
void x3_saveScreenBeginLevelFade(void) {
    x3_gSaveScreen->fadeStage = 1;
    x3_gSaveScreen->fadeProgress[0] = 0x80;
    x3_gSaveScreen->fadeLevel = (x3_gSaveScreen->levelIndex[0] * 0x670) - x3_gSaveScreen->fileList.fadeBase;
}

/* Moves fade stage 1 to stage 2 while the fade byte is not negative; otherwise the stage returns to 0. */
void x3_saveScreenStepFlagB(void) {
    if (((s8)x3_gSaveScreen->fadeProgress[0] >= 0) && (x3_gSaveScreen->fadeStage == 1)) {
        x3_gSaveScreen->fadeStage = 2;
        return;
    }
    x3_gSaveScreen->fadeStage = 0;
}

extern signed char x3_gVsyncsPerFrame;

/* Steps the fade byte of gSaveScreen once per frame: stage 1 fades out to zero, stage 2 fades in until it turns
 * negative and returns to stage 0. */
void x3_saveScreenStepFade(void) {
    if (x3_gSaveScreen->fadeStage == 1) {
        if (x3_gSaveScreen->fadeProgress[0] != 0) {
            x3_gSaveScreen->fadeProgress[0] = x3_gSaveScreen->fadeProgress[0] - ((u8)x3_gVsyncsPerFrame << 4);
            return;
        }
    }
    if (x3_gSaveScreen->fadeStage == 2) {
        if ((signed char)x3_gSaveScreen->fadeProgress[0] >= 0) {
            x3_gSaveScreen->fadeProgress[0] = x3_gSaveScreen->fadeProgress[0] + ((u8)x3_gVsyncsPerFrame << 4);
        } else {
            x3_gSaveScreen->fadeStage = 0;
        }
    }
}

/* Clears the five slot file status bytes. */
void x3_saveScreenClearStatusBytes(void) {
    s32 slot;

    slot = 0;
    do {
        x3_gSaveScreen->slots.fileStatusBytes[slot] = 0;
        slot++;
    } while (slot < 5);
}

/* Clears the file state and picture state of all 50 file entries, then the slot status bytes. */
void x3_saveScreenClearRecords(void) {
    s32 fileEntryIndex;

    for (fileEntryIndex = 0; fileEntryIndex < 50; fileEntryIndex++) {
        x3_gSaveScreen->fileList.fileEntries[fileEntryIndex].fileState = 0;
        x3_gSaveScreen->fileList.fileEntries[fileEntryIndex].pictureState = 0;
    }
    x3_saveScreenClearStatusBytes();
}

struct McSlotRecord {
    unsigned int playTime; /* +0x00 */
    int unmodeled04;       /* +0x04 */
    unsigned char unmodeled_08[0x10 - 0x08];
    short row;             /* +0x10 */
    short rowSecond;       /* +0x12 */
    signed char rowFlag;   /* +0x14 */
    signed char fileState; /* +0x15: the entry's fileState */
    unsigned char unmodeled_16[0x18 - 0x16];
};

/* The McSlotRecord of slotIndex: a view over the file entries of the file list. */
static inline struct McSlotRecord *saveScreenSlotRecord(int slotIndex) {
    return &((struct McSlotRecord *)x3_gSaveScreen->fileList.fileEntries)[slotIndex];
}

/* Reads one card file from saveFile (the picture buffer): a file that fails the check gets fileState 4, a loaded one
 * fileState 2 and the play time, row and row flag of its slot record. */
int x3_saveScreenLoadFileRecord(int slotIndex, SaveImage *saveFile) {
    struct McSlotRecord *record = saveScreenSlotRecord(slotIndex);

    if (x3_xglMcImageChecksum(saveFile, 0) == 0) {
        x3_gSaveScreen->fileList.fileEntries[slotIndex].fileState = 4;
        return 0;
    }
    x3_gSaveScreen->fileList.fileEntries[slotIndex].fileState = 2;
    record->playTime = x3_xglClockDayTime2UInt(&saveFile->playTime);
    record->unmodeled04 = saveFile->savedState.money;
    record->row = saveFile->rosterTable.rosterPair.rosters[0].cursor;
    /* The pointer sum: entryIds[row] swaps the operands of the address addition. */
    record->row = *(saveFile->rosterTable.rosterPair.rosters[0].entryIds + (unsigned short)record->row);
    record->rowSecond = saveFile->battle.keySlots[(unsigned short)record->row - 1].expLevel;
    record->rowFlag = saveFile->clearMark;
    x3_saveScreenRecordLookup(saveScreenSlotRecord(slotIndex), saveFile->savedState.saveTag);
    return 1;
}

/* The tail of a McFileEntry, reached from +4 of the entry; kept apart: the address form decides the emitted order. */
struct McFileFlags {
    unsigned char unmodeled_00[0x11];
    unsigned char fileState;
    unsigned char pictureState;
};

/* Gives every free file entry (fileState 0) a state: 1 while the card's free space holds another 95 blocks, else 3.
 * Returns how many entries got state 1. */
s32 x3_saveScreenGrantFileStates(void) {
    s32 cardFreeBlocks;
    s32 i;
    s32 grantedCount;
    s32 fileEntryOffset;
    struct McFileFlags *fileEntryFlags;
    unsigned char grantedFileState;

    grantedCount = 0;
    cardFreeBlocks = x3_gSaveScreen->fileList.freeSize;
    for (i = 0; i < 50; i++) {
        fileEntryOffset = 0x5B650 + i * 24;
        fileEntryFlags = (struct McFileFlags *)&((unsigned char *)x3_gSaveScreen)[fileEntryOffset];
        if (fileEntryFlags->fileState == 0) {
            if (cardFreeBlocks >= 95) {
                grantedFileState = 1;
                cardFreeBlocks -= 95;
                grantedCount++;
            } else {
                grantedFileState = 3;
            }
            fileEntryFlags->fileState = grantedFileState;
        }
    }
    return grantedCount;
}

void cacheWritebackRange(void *start, void *end);
int sceGsSyncPath(int mode, int timeout);
int x3_xglJpegEncode(JpegEncodeRequest *request);
extern XglRenderState sRender;
/* The GS packet that copies the frame to the thumbnail buffer (BITBLTBUF, TRXPOS, TRXREG, TRXDIR words); entries 8 and
 * 10 are filled in before each transfer. */
unsigned long long x3_gSaveThumbnailDmaPacket[24] = {
    0,
    0x5100000B00000000ULL,
    0xA08B400000008001ULL,
    0xE53531EEEEULL,
    0x30000ULL,
    0x47ULL,
    0x60ULL,
    0x14ULL,
    0,
    0x4CULL,
    0,
    0x6ULL,
    0x8000000080ULL,
    0x8000000080ULL,
    0,
    0,
    0x71F700006FF8ULL,
    0xFFFFFFFFULL,
    0x1C0000002000ULL,
    0,
    0x78F7000077F8ULL,
    0xFFFFFFFFULL,
    0,
    0x3FULL,
};

/* Encodes the save icon (the 128 x 112 picture at GS block 0x3800, 8 blocks wide) into jpegBuffer at the given quality
 * (10 when quality is 0 or less). The bitblt packet gSaveThumbnailDmaPacket is sent first. Returns the encoded size. */
int x3_saveThumbnailEncode(int quality, unsigned char *jpegBuffer) {
    JpegEncodeRequest encodeRequest;
    unsigned long long bitbltWord;

    bitbltWord = 0x24020000 | (sRender.vram.draw_base << 5);
    x3_gSaveThumbnailDmaPacket[10] = bitbltWord | (0xC800ULL << 19);
    x3_gSaveThumbnailDmaPacket[8] = 0x801C0;
    cacheWritebackRange(x3_gSaveThumbnailDmaPacket, x3_gSaveThumbnailDmaPacket + 24);
    sceGsSyncPath(0, 0);
    x3_xglDmaDirectNormal(2, (unsigned int)x3_gSaveThumbnailDmaPacket, 12);
    sceGsSyncPath(0, 0);

    memset(&encodeRequest, 0, sizeof(encodeRequest));
    encodeRequest.outputBuffer = jpegBuffer;
    encodeRequest.frameBufferBase = 0x3800;
    encodeRequest.frameBufferWidth = 8;
    encodeRequest.width = 128;
    encodeRequest.height = 112;
    encodeRequest.originX = 0;
    encodeRequest.originY = 0;
    if (quality <= 0) {
        encodeRequest.luminanceQuality = 10;
        encodeRequest.chrominanceQuality = 10;
    } else {
        encodeRequest.luminanceQuality = quality;
        encodeRequest.chrominanceQuality = quality;
    }
    encodeRequest.samplingMode = 0;
    x3_xglJpegEncode(&encodeRequest);
    return encodeRequest.outputSize;
}

typedef struct GifPacketData {
    u64 value;
    u64 address;
} GifPacketData;

#define GIF_PUT(gifCursor, registerValue, registerAddress)                                                             \
    (gifCursor)->value = (registerValue);                                                                              \
    (gifCursor)->address = (registerAddress);                                                                          \
    (gifCursor)++

typedef struct SaveIconUpload {
    u64 header[8];
    u64 transferSize; /* +0x40: TRXREG value */
    u64 registers[3];
    unsigned int loopCount; /* +0x60: GIFtag NLOOP */
    unsigned int tagFlags;  /* +0x64: high word of the GIFtag: FLG = IMAGE */
    u64 tagRegisters;       /* +0x68: GIFtag REGS (unused by IMAGE) */
} SaveIconUpload;

XglPacket *x3_xglPacketGetCurrent(void);
void sceVif1PkCnt(XglPacket *packet, unsigned int count);
void sceVif1PkAddDataN(XglPacket *packet, const void *data, unsigned int qwc);
void sceVif1PkRef(XglPacket *packet, const void *data, unsigned int qwc, unsigned int a, unsigned int b,
                  unsigned int c);
void x3_nmlPacketGsInit(void);
int x3_xglFontGetDepthIndex(void);
void x3_xglDirectQueueSubmitRef(void);
extern int x3_xglDirectQueueCount;
extern GifPacketData *x3_xglDirectQueueBuffer;
/* The icon upload packet: GS registers, the TRXREG size, then the image GIFtag (loopCount is set before each send). */
SaveIconUpload x3_gSaveIconUpload = {
    {0, 0x5100000600000000ULL, 0x1000000000000004ULL, 0xE, 0x8380000000000ULL, 0x50, 0, 0x51},
    0,
    {0x52, 0, 0x53},
    0x7000,
    0x08000000,
    0,
};

/* Screen x to GS primitive x: x * 16 plus the 0x7000 origin. */
static inline int gsPrimitiveX(int x) {
    x <<= 4;
    x += 0x7000;
    return x;
}

/* Screen y to GS primitive y: y * 16 plus the 0x7200 origin. */
static inline int gsPrimitiveY(int y) {
    y <<= 4;
    y += 0x7200;
    return y;
}

/* Queues the 128 x 112 save-icon sprite of pictureData at (screenX, screenY): the DMA packet of the picture, then
 * a GIF packet that sets the texture state and the two corners of the sprite. */
void x3_saveScreenDrawIcon(int screenX, int screenY, void *pictureData, unsigned char alpha) {
    XglPacket *packet;
    GifPacketData *gifCursor;
    GifPacketData *gifStart;
    int depth;

    packet = x3_xglPacketGetCurrent();
    x3_gSaveIconUpload.transferSize = GS_SET_TRXREG(0x80, 0x70);
    x3_gSaveIconUpload.loopCount = 0xE00;
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, &x3_gSaveIconUpload, 28);
    sceVif1PkRef(packet, pictureData, 0xE00, 0, 0x51000E00, 0);
    x3_fontQueueColorState(GS_SET_RGBAQ(0, 0, 0, alpha, 0));
    x3_fontQueueSprite((gsPrimitiveX(screenX) - 0x28) & 0xFFF8, (gsPrimitiveY(screenY) - 0x28) & 0xFFF8,
                    (gsPrimitiveX(screenX) + 0x518) & 0xFFF8, (gsPrimitiveY(screenY) + 0x478) & 0xFFF8);
    x3_fontQueueColorState(GS_SET_RGBAQ(0x80, 0x80, 0x80, alpha, 0));
    x3_nmlPacketGsInit();
    gifStart = gifCursor = &x3_xglDirectQueueBuffer[x3_xglDirectQueueCount];
    GIF_PUT(gifCursor, 0, GS_TEXFLUSH);
    GIF_PUT(gifCursor, 0x264023800UL, GS_TEX0_1);
    GIF_PUT(gifCursor, (u64)0x80 | ((u64)0x80 << 32), GS_TEXA);
    GIF_PUT(gifCursor, GS_SET_CLAMP(1, 1, 0, 0, 0, 0), GS_CLAMP_1);
    GIF_PUT(gifCursor, 0x60, GS_TEX1_1);
    GIF_PUT(gifCursor, 0x156, GS_PRIM);
    GIF_PUT(gifCursor, GS_SET_UV(0, 0), GS_UV);
    depth = x3_xglFontGetDepthIndex();
    GIF_PUT(gifCursor, GS_SET_XYZ(gsPrimitiveX(screenX), gsPrimitiveY(screenY), (unsigned int)depth), GS_XYZ2);
    GIF_PUT(gifCursor, GS_SET_UV(0x800, 0x700), GS_UV);
    depth = x3_xglFontGetDepthIndex();
    GIF_PUT(gifCursor, GS_SET_XYZ(gsPrimitiveX(screenX) + 0x500, gsPrimitiveY(screenY) + 0x460, (unsigned int)depth),
            GS_XYZ2);
    x3_xglDirectQueueCount += ((unsigned int)gifCursor - (unsigned int)gifStart) >> 4;
    x3_xglDirectQueueSubmitRef();
}

s32 x3_xglJpegDecode();

/* Decodes the thumbnail JPEG stored at +0x58 of the save image saveImage into the slot buffer decodedDestination:
   xglJpegDecode gets the words saveImage + 0x58 (source) and decodedDestination (picture buffer). */
void x3_saveThumbnailDecode(s32 decodedDestination, s32 saveImage) {
    s32 decodeRequest[8];

    memset(&decodeRequest[0], 0, 0x20U);
    decodeRequest[0] = saveImage + 0x58;
    decodeRequest[1] = decodedDestination;
    x3_xglJpegDecode(&decodeRequest[0]);
}

/* Returns 1 when fileIndex is one of the five file indexes that start at fileTable.scrollLimit - cursorRow + 49 (mod
 * 50). */
int x3_saveScreenFileInWindow(s32 fileIndex) {
    s32 windowFile;
    s32 i;

    windowFile = x3_gSaveScreen->fileTable.cursor - x3_gSaveScreen->cursorRow + 49;
    for (i = 0; i < 5; i++) {
        windowFile %= 50;
        if (fileIndex == windowFile) {
            return 1;
        }
        windowFile++;
    }
    return 0;
}

struct McCardRequestView {
    s32 fileIndex;
    void *screen;
    s32 size;
    void (*callback)(void);
};

int x3_xglMcRequest(int port, int command, struct McCardRequest *cardRequest, void *buffer);

/* Starts loading file fileIndex of the card into slot: the slot's previous file loses its pictureState, the file's
 * picture buffer is cleared and an xglMcRequest read (command 4) fills it. */
void x3_saveScreenStartSlotLoad(s32 loadSlot, s32 fileIndex) {
    struct McCardRequestView cardRequest;
    s32 pictureSize;

    if (x3_gSaveScreen->cardReadPending == 0) {
        if (x3_gSaveScreen->slots.fileStatusBytes[loadSlot] == 2) {
            x3_gSaveScreen->fileList.fileEntries[x3_gSaveScreen->slots.fileIndexes[loadSlot]].pictureState = 0;
        }
        pictureSize = sizeof(SaveImage);
        x3_gSaveScreen->slots.fileStatusBytes[loadSlot] = 1;
        x3_gSaveScreen->slots.fileIndexes[loadSlot] = fileIndex;
        x3_gSaveScreen->fileList.fileEntries[fileIndex].thumbnailSlot = loadSlot;
        x3_gSaveScreen->fileList.fileEntries[fileIndex].pictureState = 1;
        memset(&x3_gSaveScreen->picture, 0, pictureSize);
        cardRequest.fileIndex = fileIndex;
        cardRequest.size = pictureSize;
        cardRequest.screen = &x3_gSaveScreen->picture;
        x3_xglMcRequest(x3_gSaveScreen->port, 4, &cardRequest, x3_gSaveScreen->scanBuffer);
        x3_gSaveScreen->loadingSlot = loadSlot;
        x3_gSaveScreen->cardReadPending = 1;
    }
}

void x3_saveThumbnailDecode(s32 decodedDestination, s32 saveImage);

/* Finishes the card read of the loading slot: marks the slot loaded (status 2), then decodes the file's header
 * (saveScreenLoadFileRecord, only for fileState 5) and its thumbnail, unless that header read fails. */
void x3_saveScreenFinishSlotLoad(void) {
    signed char slotIndex;
    s32 fileIndex;

    if (x3_gSaveScreen->fileList.portResult[x3_gSaveScreen->port] == 255) {
        return;
    }
    slotIndex = (signed char)x3_gSaveScreen->loadingSlot;
    fileIndex = x3_gSaveScreen->slots.fileIndexes[slotIndex];
    x3_gSaveScreen->slots.fileStatusBytes[slotIndex] = 2;
    x3_gSaveScreen->fileList.fileEntries[fileIndex].pictureState = 2;
    if (!(x3_gSaveScreen->fileList.fileEntries[fileIndex].fileState == 5 &&
          x3_saveScreenLoadFileRecord(fileIndex, &x3_gSaveScreen->picture) == 0)) {
        x3_saveThumbnailDecode((s32)x3_gSaveScreen->thumbnails[slotIndex], (s32)&x3_gSaveScreen->picture);
    }
    x3_gSaveScreen->cardReadPending = 0;
}

/* Loads fileIndex into the first slot that is empty or holds a file outside the window (saveScreenFileInWindow). */
void x3_saveScreenLoadFileIntoFreeSlot(s32 fileIndex) {
    s32 i;

    for (i = 0; i < 5; i++) {
        if (x3_gSaveScreen->slots.fileStatusBytes[i] == 0 ||
            (x3_gSaveScreen->slots.fileStatusBytes[i] == 2 &&
             !x3_saveScreenFileInWindow(x3_gSaveScreen->slots.fileIndexes[i]))) {
            x3_saveScreenStartSlotLoad(i, fileIndex);
            return;
        }
    }
}

/* The five files around the cursor whose pictures are loaded, as offsets from the window start. */
signed char x3_gSaveWindowOffsets[5] = {0, 1, 2, -1, 3};

/* Once no card read is pending, starts the load of every file of the five-file window that is marked 2 or 5 and
 * not loaded yet. */
void x3_saveScreenStartPendingLoads(void) {
    s32 windowStart;
    s32 i;
    s32 fileIndex;
    s32 fileEntryOffset;
    struct McFileFlags *fileEntryFlags;

    if (x3_gSaveScreen->cardReadPending != 0) {
        x3_saveScreenFinishSlotLoad();
    }
    if (x3_gSaveScreen->cardReadPending != 0) {
        return;
    }
    windowStart = x3_gSaveScreen->fileTable.cursor - x3_gSaveScreen->cursorRow + 50;
    windowStart %= 50;
    for (i = 0; i < 5; i++) {
        fileIndex = (windowStart + x3_gSaveWindowOffsets[i] + 50) % 50;
        fileEntryOffset = 0x5B650 + fileIndex * 24;
        fileEntryFlags = (struct McFileFlags *)((unsigned char *)x3_gSaveScreen + fileEntryOffset);
        if ((fileEntryFlags->fileState == 2 || fileEntryFlags->fileState == 5) && fileEntryFlags->pictureState == 0) {
            x3_saveScreenLoadFileIntoFreeSlot(fileIndex);
        }
    }
}

extern s16 x3_gGameBootMode;
void x3_dataModeSaveAnswerSet(s32 index);
void x3_saveScreenFileListUpdate(s32 setup);
void x3_saveScreenFormatCardUpdate(int formatRequested);

/* Clears keyBits in the key flags of row menuRowIndex of menu, when the menu has entries. */
static inline void saveMenuKeyClear(PagedTable *menu, s32 menuRowIndex, unsigned short keyBits) {
    if (menu->capacity != 0) {
        menu->entryKeys[menuRowIndex].flags &= ~keyBits;
    }
}

/* Sets keyBits in the key flags of row menuRowIndex of menu, when the menu has entries. */
static inline void saveMenuKeySet(PagedTable *menu, s32 menuRowIndex, unsigned short keyBits) {
    if (menu->capacity != 0) {
        menu->entryKeys[menuRowIndex].flags |= keyBits;
    }
}

/* Port menu. Key bit 0x100 of each port entry is cleared when its card result is 1 or 2, else set. setup builds
 * the port menu texts; otherwise the port menu runs (pagedTableUpdate) and its selection picks a port. */
void x3_saveScreenPortMenuUpdate(s32 setup) {
    s32 selection;
    s32 port;
    PagedTable *table = &x3_gSaveScreen->portTable;

    for (port = 0; port < 2; port++) {
        if (x3_gSaveScreen->fileList.portResult[port] == 1 || x3_gSaveScreen->fileList.portResult[port] == 2) {
            saveMenuKeyClear(table, port, 0x100);
        } else {
            saveMenuKeySet(table, port, 0x100);
        }
    }
    if (setup != 0) {
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry(0x10, x3_messageTextGet(0x20));
        x3_keyGuideAddEntry(0x40, x3_messageTextGet(x3_gGameBootMode == 2 ? 0x9E : 0x1F));
        x3_keyGuideAddEntry(0x20, x3_messageTextGet(0x1E));
        x3_keyGuideCommit();
        x3_saveScreenSetMessage(x3_messageTextGet(x3_gSaveScreen->mode + 0x28A));
        x3_gSaveScreen->messagePending = 0;
        x3_saveScreenSetFormattedMessage(x3_messageTextGet(x3_gSaveScreen->mode + 0x258), 0);
        return;
    }
    x3_pagedTableAnimateSlots(table);
    if (x3_pagedTableUpdate(table, &selection)) {
        if (selection >= 3) {
            if (x3_gGameBootMode == 2) {
                x3_dataModeSaveAnswerSet(0);
            }
            x3_saveScreenSetMenuAndDraw(0, 0);
        } else if (selection != 0) {
            x3_seVoiceStartDefault(2);
            x3_gSaveScreen->port = selection - 1;
            switch (x3_gSaveScreen->fileList.portResult[selection - 1]) {
            case 1: x3_saveScreenSetMenuAndDraw(x3_saveScreenFileListUpdate, x3_saveScreenDrawMenu); break;
            case 2:
                x3_saveScreenSetMessage(x3_saveScreenFormatText(x3_messageTextGet(0x28E), selection, 0));
                if (x3_gSaveScreen->mode == 1) {
                    x3_saveScreenSetMenuAndDraw(x3_saveScreenFileListUpdate, x3_saveScreenDrawMenu);
                } else {
                    x3_saveScreenSetDraw(0);
                    x3_saveScreenStartGauge(x3_messageTextGet(0x260), 1, x3_saveScreenFormatCardUpdate, 0);
                    x3_saveScreenSetMessageText(x3_messageTextGet(0x28C));
                }
                break;
            }
        } else {
            if (x3_menuPadConfirmPressed()) {
                x3_saveScreenShowSheet(x3_saveScreenFormatText(x3_messageTextGet(0x28C), x3_gSaveScreen->portTable.cursor + 1, 0),
                                    1, x3_saveScreenPortMenuUpdate, x3_saveScreenDrawMenu);
            }
        }
    } else {
        if (x3_menuPadStatusGet()->pressed & 0x50) {
            if (x3_gGameBootMode == 2) {
                if (x3_menuPadStatusGet()->pressed & 0x40) {
                    x3_seVoiceStartDefault(2);
                    x3_dataModeSaveAnswerSet(2);
                } else {
                    x3_seVoiceStartDefault(7);
                    x3_dataModeSaveAnswerSet(1);
                }
                x3_gSaveScreen->displayState = 1;
            } else {
                x3_saveScreenSetMenuAndDraw(0, 0);
            }
        }
    }
}

void x3_xglFontPrintTitle(void);
void x3_xglFontPrintShadowEffect(s32 a, s32 b, s32 c);
void x3_xglFontSetColor(s32 red, s32 green, s32 blue);

/* Draws the save menu panel: the title bar, the three rows of the file list (or of the port list) and the three
 * text rows of the portMenu, each row's brightness taken from its flag byte. */
void x3_saveScreenDrawMenu(u8 alpha) {
    s32 i;
    FontRect rect;
    PagedTable *portMenu = &x3_gSaveScreen->portTable;

    x3_xglFontSetAlphaScale(alpha);
    rect.left = 0x79C8;
    rect.top = 0x7CF8;
    rect.right = 0x8668;
    rect.bottom = 0x8268;
    x3_fontQueueColorState(0x73221E1D);
    x3_xglFontDrawBoxBlend(&rect, 2, 0, 0);
    x3_fontQueueColorState(0x80562E2D);
    x3_xglFontDrawStringScaled(0x7A48, 0x7D18, x3_messageTextGet(0x25F), 0xD);
    rect.top = 0x7DE8;
    x3_fontQueueColorState(0x73423732);
    for (i = 3; i >= 0; i--) {
        x3_fontQueueLine(0x79E8, rect.top, 0x8648, rect.top);
        rect.top += 0x160;
    }
    if (x3_gSaveScreen->menu == x3_saveScreenFileListUpdate) {
        x3_fontQueueColorState(0x5AF98980);
        x3_highlightBarDraw(0x79E8, (0x7DE8 + x3_gSaveScreen->port * 0x160) & 0xFFF8, 0xC60, 0x160);
    } else {
        rect.top = 0x7DE8;
        for (i = 0; i < 3; i++) {
            x3_fontQueueColorState(((u64)(u8)((u32)x3_pagedTableGetSlotByte(portMenu, i) >> 1) << 24) | 0xE3FF5F);
            x3_highlightBarDraw(0x79E8, rect.top, 0xC60, 0x160);
            rect.top += 0x160;
        }
    }
    rect.top = 0xBF;
    x3_xglFontPrintTitle();
    x3_xglFontPrintShadowEffect(0, 0, 0);
    for (i = 0; i < 3; i++) {
        s32 brightness = x3_pagedTableGetFlagByte(portMenu, i);
        const char *text = x3_pagedTableGetEntryAt(portMenu, i);
        s32 width = x3_xglFontGetFormattedWidth(text);
        u32 color = 0x80626262;

        if (i == portMenu->cursor) {
            color = x3_gSaveScreen->menu == x3_saveScreenFileListUpdate ? 0x807C4440 : 0x80767B5D;
        }
        x3_xglFontSetColor((u8)(((color & 0xFF) * brightness) >> 7), (u8)((((color >> 8) & 0xFF) * brightness) >> 7),
                        (u8)((((color >> 16) & 0xFF) * brightness) >> 7));
        x3_xglFontPrintIndexed(0x100 - (width >> 1), rect.top, text);
        rect.top += 0x16;
    }
}

void x3_saveScreenSetRequestFlag(void);
void x3_menuFrameStep(void);
s32 x3_xglMcMain(s32 mode, struct McScreen *screen);

typedef struct PortResultWord {
    s32 value;
} PortResultWord;

/* Card format and check screen. formatRequested starts the format request (command 7); otherwise polls the card
 * (xglMcMain, at most 101 times while it stays busy) and shows the result of the port. */
void x3_saveScreenFormatCardUpdate(int formatRequested) {
    int pollCount;

    if (formatRequested != 0) {
        x3_keyGuideSetStandard(0, 0);
        x3_saveScreenSetMessage(x3_saveScreenFormatText(x3_messageTextGet(0x28F), x3_gSaveScreen->port + 1, 0));
        x3_saveScreenSetMessageText(x3_messageTextGet(0x290));
        x3_saveScreenSetRequestFlag();
        x3_xglMcRequest(x3_gSaveScreen->port, 7, 0, x3_gSaveScreen->scanBuffer);
        return;
    }
    pollCount = 0;
    if (x3_gSaveScreen->fileList.portResult[x3_gSaveScreen->port] != 0xFF) {
    poll:
        if (x3_gSaveScreen->fileList.portResult[x3_gSaveScreen->port] == 2) {
            ((PortResultWord *)x3_gSaveScreen->fileList.portResult)->value = x3_xglMcMain(2, x3_gSaveScreen);
            pollCount++;
            x3_menuFrameStep();
            if (pollCount < 101) {
                goto poll;
            }
        }
        x3_gSaveScreen->messagePending = 0;
        if (x3_gSaveScreen->fileList.portResult[x3_gSaveScreen->port] == 1) {
            x3_saveScreenSetMenuAndDraw(x3_saveScreenFileListUpdate, x3_saveScreenDrawMenu);
        } else {
            x3_saveScreenShowSheet(x3_saveScreenFormatText(x3_messageTextGet(0x290), x3_gSaveScreen->port + 1, 0), 1,
                                x3_saveScreenPortMenuUpdate, x3_saveScreenDrawMenu);
        }
        ((void (*)())x3_saveScreenHandleError)();
    }
}

struct McCardRequestAlt {
    s32 fileIndex;
    void *screen;
    s32 size;
    void (*callback)(void);
};

void x3_saveScreenClearRecords(void);

void x3_saveScreenMenuStep(s32 setup);
void x3_saveScreenDrawFileList(u8 alpha);

/* Save-file list screen. setup starts the card directory read (command 2) and builds the file table; otherwise
 * the uiState machine reads the free space, then counts the saved files and grants the file entries. */
void x3_saveScreenFileListUpdate(s32 setup) {
    struct McCardRequestAlt cardRequest;
    s32 i;
    s32 fileIndex;
    s32 grantedCount;
    PagedTable *fileMenu;

    if (setup != 0) {
        x3_gSaveScreen->uiState = 0;
        x3_saveScreenSetMessage(x3_saveScreenFormatText(x3_messageTextGet(0x291), x3_gSaveScreen->port + 1, 0));
        x3_saveScreenSetMessageText(x3_messageTextGet(0x28C));
        x3_keyGuideSetStandard(0, 0);
        x3_gSaveScreen->cardBusy = 0;
        x3_mcFileListScrollInit(&x3_gSaveScreen->fileList, 0xC6, 4);
        x3_mcFileListScrollAdd(&x3_gSaveScreen->fileList, x3_gSaveScreen->fileList.scrollLimit);
        fileMenu = &x3_gSaveScreen->fileTable;
        x3_pagedTableSetPageSizes(fileMenu, 3, 0);
        for (i = 0; i < 50; i++) {
            x3_pagedTableAppend(fileMenu, (void *)i, 2);
        }
        fileMenu->flags |= 0x16;
        x3_gSaveScreen->cursorRow = 0;
        x3_gSaveScreen->ringAlpha[0] = -0x80;
        x3_gSaveScreen->ringAlpha[1] = 0;
        x3_gSaveScreen->ringAlpha[2] = 0;
        x3_saveScreenClearRecords();
        x3_xglMcReset();
        cardRequest.fileIndex = -1;
        cardRequest.screen = x3_gSaveScreen;
        x3_xglMcRequest(x3_gSaveScreen->port, 2, &cardRequest, x3_gSaveScreen->scanBuffer);
        return;
    }
    switch (x3_gSaveScreen->uiState) {
    case 0:
        if (x3_gSaveScreen->fileList.portResult[x3_gSaveScreen->port] != 0xFF) {
            x3_gSaveScreen->fileCount = 0;
            for (fileIndex = 0; fileIndex < 50; fileIndex++) {
                if (x3_gSaveScreen->fileUsed[fileIndex] != 0) {
                    x3_gSaveScreen->fileList.fileEntries[fileIndex].fileState = 5;
                    x3_gSaveScreen->fileCount++;
                }
            }
            x3_gSaveScreen->lastFile = x3_gSaveScreen->lastSavedFile;
            if (x3_gSaveGameHeader.port != x3_gSaveScreen->port) {
                x3_gSaveGameHeader.fileIndex = -1;
            }
            if (x3_gSaveGameHeader.fileIndex == 0xFF) {
                x3_pagedTableSeek(&x3_gSaveScreen->fileTable, (u16)x3_gSaveScreen->lastFile);
            } else {
                x3_pagedTableSeek(&x3_gSaveScreen->fileTable, x3_gSaveGameHeader.fileIndex);
            }
            x3_gSaveScreen->uiState = 1;
        }
        break;
    case 1:
        x3_xglMcRequest(x3_gSaveScreen->port, 1, 0, &x3_gSaveScreen->fileList.freeSize);
        x3_gSaveScreen->uiState = 10;
        break;
    case 10:
        if (x3_gSaveScreen->fileList.portResult[x3_gSaveScreen->port] != 0xFF) {
            if (x3_gSaveScreen->fileList.portResult[x3_gSaveScreen->port] == 2) {
                x3_gSaveScreen->fileList.freeSize = 0x2000;
            }
            x3_gSaveScreen->uiState = 11;
        }
        break;
    default: x3_gSaveScreen->uiState++; break;
    case 16:
        grantedCount = x3_saveScreenGrantFileStates();
        x3_gSaveScreen->cardBusy = 0;
        if (x3_gSaveScreen->fileCount == 0 && grantedCount == 0 && x3_gSaveScreen->mode == 0) {
            x3_saveScreenShowSheet(x3_saveScreenFormatText(x3_messageTextGet(0x28D), x3_gSaveScreen->port + 1, 0x5F), 1,
                                x3_saveScreenPortMenuUpdate, x3_saveScreenDrawMenu);
            return;
        }
        x3_gSaveScreen->fileList.scroll = x3_gSaveScreen->fileList.fadeBase = x3_gSaveScreen->fileList.scrollTarget =
            x3_gSaveScreen->fileTable.cursor * 0x670 - 0x3F0;
        x3_saveScreenSetMenuAndDraw(x3_saveScreenMenuStep, x3_saveScreenDrawFileList);
        break;
    }
    x3_mcFileListScrollStep(&x3_gSaveScreen->fileList, 1);
}

void x3_saveScreenLoadState(s32 setup);
void x3_saveScreenSaveState(s32 setup);

typedef struct SaveScreenRef {
    struct McScreen *screen;
} SaveScreenRef;

/* Reads gSaveScreen through a struct view: the plain global read compiles differently. */
static inline struct McScreen *saveScreen(void) {
    return ((SaveScreenRef *)&x3_gSaveScreen)->screen;
}

/* Save screen step. setup != 0 enters the screen. Otherwise the cursor moves over
   the file list with the up and down pad state, the three cursor rings fade, and
   the chosen file starts its message and its load or save screen. */
void x3_saveScreenMenuStep(s32 setup) {
    s32 ringIndex;
    PagedTable *fileTable;

    if (setup != 0) {
        x3_saveScreenSetMessage(x3_messageTextGet(saveScreen()->mode + 0x292));
        x3_saveScreenSetMessageText(x3_messageTextGet(0x28C));
        x3_keyGuideSetStandard(7, 0);
        x3_saveScreenStepFlagB();
        x3_saveScreenSetFormattedMessage(x3_messageTextGet(saveScreen()->mode + 0x25D), saveScreen()->port + 1);
        saveScreen()->fileList.scroll = saveScreen()->fileList.scrollTarget = saveScreen()->fileList.fadeBase;
        return;
    }
    fileTable = &saveScreen()->fileTable;
    x3_pagedTableAnimateSlots(fileTable);
    if ((x3_menuPadStatusGet()->repeated & 0x1000) && !(x3_menuPadStatusGet()->held & 0x4000) &&
        (fileTable->cursor != 0 || (x3_menuPadStatusGet()->pressed & 0x1000))) {
        x3_pagedTableMoveCursor(fileTable, -1);
        if (saveScreen()->cursorRow > 0) {
            saveScreen()->cursorRow--;
        } else {
            saveScreen()->fileList.fadeBase -= 0x670;
        }
        fileTable->firstVisible = (fileTable->cursor - saveScreen()->cursorRow + 50) % 50;
        if (fileTable->cursor == 49) {
            saveScreen()->fileList.scroll += 50 * 0x670;
            saveScreen()->fileList.scrollTarget += 50 * 0x670;
            saveScreen()->fileList.fadeBase += 50 * 0x670;
        }
        x3_seVoiceStartDefault(1);
    }
    if ((x3_menuPadStatusGet()->repeated & 0x4000) && !(x3_menuPadStatusGet()->held & 0x1000) &&
        (fileTable->cursor != 49 || (x3_menuPadStatusGet()->pressed & 0x4000))) {
        x3_pagedTableMoveCursor(fileTable, 1);
        if (saveScreen()->cursorRow < 2) {
            saveScreen()->cursorRow++;
        } else {
            saveScreen()->fileList.fadeBase += 0x670;
        }
        fileTable->firstVisible = (fileTable->cursor - saveScreen()->cursorRow + 50) % 50;
        if (fileTable->cursor == 0) {
            saveScreen()->fileList.scroll -= 50 * 0x670;
            saveScreen()->fileList.scrollTarget -= 50 * 0x670;
            saveScreen()->fileList.fadeBase -= 50 * 0x670;
        }
        x3_seVoiceStartDefault(1);
    }
    for (ringIndex = 0; ringIndex < 3; ringIndex++) {
        if (saveScreen()->cursorRow == ringIndex) {
            if (saveScreen()->ringAlpha[ringIndex] < 0x80) {
                saveScreen()->ringAlpha[ringIndex] += (u8)x3_gVsyncsPerFrame * 16;
            }
        } else if (saveScreen()->ringAlpha[ringIndex] > 0) {
            saveScreen()->ringAlpha[ringIndex] -= (u8)x3_gVsyncsPerFrame * 16;
        }
    }
    x3_saveScreenStartPendingLoads();
    if (x3_menuPadConfirmPressed() && (saveScreen()->mode != 0 || saveScreen()->fileImageReady != 0)) {
        saveScreen()->levelIndex[0] = saveScreen()->fileTable.cursor;
        switch (saveScreen()->fileList.fileEntries[saveScreen()->levelIndex[0]].fileState) {
        case 0:
        case 5:
        default: x3_seVoiceStartDefault(3); break;
        case 1:
            if (saveScreen()->mode != 0) {
                x3_seVoiceStartDefault(3);
                x3_saveScreenShowSheet(x3_messageTextGet(0x29F), 1, x3_saveScreenMenuStep, x3_saveScreenDrawFileList);
                x3_saveScreenBeginLevelFade();
                break;
            }
        case 2:
            x3_seVoiceStartDefault(2);
            x3_saveScreenSetDraw(0);
            x3_saveScreenBeginLevelFade();
            if (saveScreen()->fileList.fileEntries[saveScreen()->levelIndex[0]].fileState == 1) {
                x3_saveScreenSetMessage(x3_saveScreenFormatText(x3_messageTextGet(0x294), saveScreen()->port + 1, 0));
            } else {
                x3_saveScreenSetMessage(
                    x3_saveScreenFormatText(x3_messageTextGet(saveScreen()->mode + 0x295), saveScreen()->port + 1, 0));
            }
            x3_saveScreenStartGauge(x3_messageTextGet(saveScreen()->mode + 0x26F), saveScreen()->mode == 0,
                                 saveScreen()->mode != 0 ? x3_saveScreenLoadState : x3_saveScreenSaveState, 0);
            break;
        case 3:
            x3_seVoiceStartDefault(3);
            if (saveScreen()->mode != 0) {
                x3_saveScreenShowSheet(x3_messageTextGet(0x29F), 1, x3_saveScreenMenuStep, x3_saveScreenDrawFileList);
                x3_saveScreenBeginLevelFade();
            } else {
                x3_saveScreenShowSheet(x3_saveScreenFormatText(x3_messageTextGet(0x28D), saveScreen()->port + 1, 0x5F), 1,
                                    x3_saveScreenMenuStep, x3_saveScreenDrawFileList);
                x3_saveScreenBeginLevelFade();
            }
            break;
        case 4:
            x3_seVoiceStartDefault(3);
            x3_saveScreenShowSheet(x3_messageTextGet(saveScreen()->mode + 0x29D), 1, x3_saveScreenMenuStep,
                                x3_saveScreenDrawFileList);
            x3_saveScreenBeginLevelFade();
            break;
        }
    } else if (x3_menuPadCancelPressed() && saveScreen()->cardReadPending == 0) {
        x3_seVoiceStartDefault(8);
        x3_saveScreenSetMenuAndDraw(x3_saveScreenPortMenuUpdate, x3_saveScreenDrawMenu);
    } else if ((x3_menuPadStatusGet()->pressed & 0x10) && saveScreen()->cardReadPending == 0) {
        x3_saveScreenSetMenuAndDraw(0, 0);
    }
}

/* Draws one column of the save file list. packedGlyphs holds the glyph index above
   bit 8 and the glyph count in its low byte (the register is reused after the first sprite).
   The glyph kinds are the message ids from firstTextId on. */
void x3_saveScreenDrawGlyphColumn(s32 column, s32 firstTextId, s32 packedGlyphs, s32 colour) {
    s32 drawn;
    s32 cellPosition;
    s32 cellX;
    char *lineText;
    s32 glyphIndex;
    u8 alpha;

    drawn = 0;
    glyphIndex = packedGlyphs >> 8;
    alpha = colour >> 24;
    x3_fontQueueColorState(alpha << 24);
    x3_fontQueueSprite(29480, (((column + 1848) << 4) + 8) & 0xfff8, 30824, (((column + 1922) << 4) + 8) & 0xfff8);
    packedGlyphs &= 0xff;
    x3_fontQueueColorState(((u64)alpha << 24) | 0x404040);
    x3_fontQueueSprite(29512, (((column + 1850) << 4) + 8) & 0xfff8, 30792, (((column + 1920) << 4) + 8) & 0xfff8);
    x3_fontQueueColorState(colour);
    column = column - packedGlyphs * 8 + 64;
    if (packedGlyphs != 0) {
        cellPosition = column * 16 + 29176;
        do {
            cellX = cellPosition & 0xffff;
            cellPosition += 256;
            lineText = x3_messageTextGet(firstTextId + drawn);
            drawn++;
            x3_xglFontDrawRightAlignedHalfCell(30152, cellX, lineText, glyphIndex);
        } while (drawn < packedGlyphs);
    }
}

void x3_xglFontPrintAlphaCommand();
void x3_xglFontPrintScaleEscape();

/* Fade product alpha * scale shifted down by 7, so a scale of 128 is full strength. */
static inline unsigned long long alphaMul(s32 scale, s32 alpha) {
    return (unsigned long long)(alpha * scale) >> 7;
}

void x3_saveScreenDrawFileRow(s32 fileIndex, s32 row, u8 alpha);

/* Draws one save file row: the frame, the file number and the details of the file
   state (record->fileState). row is the screen row, alpha the fade. */
void x3_saveScreenDrawFileRow(s32 fileIndex, s32 row, u8 alpha) {
    FontRect rect;
    char numberText[16];
    McFileEntry *record = &x3_gSaveScreen->fileList.fileEntries[fileIndex];
    unsigned long long shade = (unsigned long long)alphaMul(alpha, 115) << 24;
    u16 rowY = ((row + 0x71F) << 4) + 8;
    u32 playSeconds;

    rect.left = 0x7288;
    rect.top = rowY;
    rect.right = 0x8D78;
    rect.bottom = rowY + 0x670;
    x3_fontQueueColorState(shade | 0x221E1D);
    x3_xglFontDrawBoxBlend(&rect, 2, 0, 0);
    rect.left = 0x72C8;
    rect.top = rowY + 0x40;
    rect.right = rect.left + 0x1A80;
    rect.bottom = rect.top + 0x120;
    x3_fontQueueRectTwoColors(&rect, ((unsigned long long)alpha << 24) | 0x3A2827, 0x3A2827, 0x101);
    x3_fontQueueColorState(((unsigned long long)alpha << 24) | 0x804443);
    x3_xglFontDrawCharScaled(0x7348, rowY + 0x60, 42, 16);
    x3_xglFontPrintTitle();
    x3_xglFontPrintAlphaCommand(0x44, 0, alpha);
    x3_xglFontPrintShadowEffect(0, 0, 0);
    x3_xglFontPrintScaleEscape(14);
    x3_xglFontPrintIndexed(69, row + 3, x3_resCmdFormatText(numberText, x3_messageTextGet(609), fileIndex + 1, 0));
    switch (record->fileState) {
    case 2:
        x3_xglFontSetColor(90, 91, 172);
        x3_xglFontPrintScaleEscape(13);
        x3_xglFontPrintIndexed(151, row + 3, x3_messageTextGet((u16)record->row + 679));
        x3_fontQueueColorState(((unsigned long long)alpha << 24) | 0x545934);
        x3_xglFontDrawStringScaled(0x7ED8, rowY + 0x70, x3_messageTextGet(60), 13);
        x3_xglFontDrawStringScaled(0x8348, rowY + 0x70, x3_messageTextGet(610), 13);
        x3_xglFontDrawStringScaled(0x8348, rowY + 0x1A0, x3_messageTextGet(87), 13);
        x3_fontQueueColorState(((unsigned long long)alpha << 24) | 0xAC5B5A);
        x3_xglFontDrawDigits(0x8158, rowY + 0x40, (u16)record->rowSecond, 16);
        x3_fontQueueColorState(((unsigned long long)alpha << 24) | 0x626262);
        /* Play time in seconds, clamped to 999:59:59 (0x36EE7F). */
        playSeconds = record->playTime > 0x36EE7F ? 0x36EE7F : record->playTime;
        x3_xglFontDrawDigitsMinTwo(0x8CB8, rowY + 0x40, playSeconds % 60, 16);
        playSeconds /= 60;
        x3_xglFontDrawDigitsMinTwo(0x8AB8, rowY + 0x40, playSeconds % 60, 16);
        playSeconds /= 60;
        x3_xglFontDrawDigits(0x88A8, rowY + 0x40, playSeconds, 16);
        x3_xglFontDrawCharScaled(0x88D8, rowY + 0x50, 58, 16);
        x3_xglFontDrawCharScaled(0x8AE8, rowY + 0x50, 58, 16);
        x3_xglFontDrawDigits(0x8BC8, rowY + 0x160, record->unmodeled04, 16);
        x3_xglFontDrawStringScaled(0x8C08, rowY + 0x180, x3_messageTextGet(92), 16);
        x3_fontQueueColorState(shade | 0x423732);
        x3_fontQueueLine(0x7938, rowY + 0x310, 0x8C38, rowY + 0x310);
        x3_fontQueueLine(0x7938, rowY + 0x470, 0x8C38, rowY + 0x470);
        x3_fontQueueLine(0x7938, rowY + 0x5D0, 0x8C38, rowY + 0x5D0);
        x3_xglFontPrintScaleEscape(16);
        x3_xglFontSetColor(128, 128, 128);
        if (record->textIds[0] != 0) {
            x3_xglFontPrintIndexed(150, row + 49, x3_messageTextGet(record->textIds[0]));
        }
        if (record->textIds[1] != 0) {
            x3_xglFontPrintIndexed(150, row + 71, x3_messageTextGet(record->textIds[1]));
        }
        if ((u8)record->rowFlag != 0) {
            x3_xglFontPrintScaleEscape(14);
            x3_xglFontPrintIndexed(169, row + 26, x3_messageTextGet(642));
        }
        if (record->pictureState == 2) {
            x3_saveScreenDrawIcon(53, row + 27, x3_gSaveScreen->thumbnails[record->thumbnailSlot], alpha);
            x3_xglFontBindAtlas();
        } else {
            x3_saveScreenDrawGlyphColumn(row, 612, 0xC02, ((unsigned long long)alpha << 24) | 0x562E2D);
        }
        break;
    case 1:
        x3_xglFontPrintScaleEscape(16);
        x3_xglFontPrintIndexed(149, row + 50, x3_messageTextGet(x3_gSaveScreen->mode + 618));
        x3_saveScreenDrawGlyphColumn(row, 611, 0xC01, ((unsigned long long)alpha << 24) | 0x545934);
        break;
    case 3:
        x3_xglFontPrintScaleEscape(16);
        x3_xglFontPrintIndexed(149, row + 50, x3_messageTextGet(x3_gSaveScreen->mode + 620));
        x3_saveScreenDrawGlyphColumn(row, 614, 0xC02, ((unsigned long long)alpha << 24) | 0x562E2D);
        break;
    case 4:
        x3_xglFontPrintScaleEscape(16);
        x3_xglFontPrintIndexed(149, row + 50, x3_messageTextGet(622));
        x3_saveScreenDrawGlyphColumn(row, 616, 0xB02, ((unsigned long long)alpha << 24) | 0x16164A);
        break;
    default: x3_saveScreenDrawGlyphColumn(row, 612, 0xC02, ((unsigned long long)alpha << 24) | 0x562E2D); break;
    }
}

void x3_fontDrawPanelFrame(u16 *pos, s32 a, s32 b);
void x3_fontDrawRotatedSpriteU143(u16 *pos, s32 index, s32 w, s32 h);

/* Draws the whole save file list (rows at the scroll position), the three cursor
   rings and the two picture frames. alpha is the fade of the screen. */
void x3_saveScreenDrawFileList(u8 alpha) {
    s32 rowY;
    s32 loopIndex;
    s32 scroll;
    s32 fadeBase;
    s32 scrollTarget;
    s32 scrollPosition;
    s32 nextRowY;
    s32 rowFade;
    s32 tableRow;
    u16 queuePos[2];
    PagedTable *fileTable = &x3_gSaveScreen->fileTable;

    x3_xglFontSetAlphaScale(alpha);
    scroll = x3_gSaveScreen->fileList.scroll;
    fadeBase = x3_gSaveScreen->fileList.fadeBase;
    scrollTarget = x3_gSaveScreen->fileList.scrollTarget;
    scrollPosition = scroll + (scroll - scrollTarget + ((fadeBase - scroll) >> 3));
    x3_gSaveScreen->fileList.scroll = scrollPosition;
    rowY = -82400 - scrollPosition;
    x3_gSaveScreen->fileList.scrollTarget = scrollPosition;
    for (loopIndex = -50; loopIndex < 100; loopIndex++) {
        nextRowY = rowY + 1648;
        if ((u32)nextRowY < 8816) {
            if (rowY < 1008) {
                rowFade = 128 - ((1008 - rowY) >> 3);
            } else if (rowY >= 4305) {
                rowFade = 128 - ((rowY - 4304) >> 3);
            } else {
                rowFade = 128;
            }
            tableRow = (loopIndex + 50) % 50;
            x3_xglFontSetColorScale((u8)(((u32)x3_pagedTableGetSlotByte(fileTable, tableRow) >> 1) + 96));
            if (rowFade > 0) {
                if (x3_gSaveScreen->fadeStage == 0 || tableRow != x3_gSaveScreen->levelIndex[0]) {
                    x3_saveScreenDrawFileRow(tableRow, rowY >> 4, (u8)rowFade);
                }
            }
        }
        rowY = nextRowY;
    }
    x3_xglFontSetColorScale(128);
    x3_xglFontResetState();
    queuePos[0] = 29320;
    queuePos[1] = 30184;
    for (loopIndex = 0; loopIndex < 3; loopIndex++) {
        x3_fontQueueColorState((alphaMul(x3_menuPulseFastGet() / 2 + 64, x3_gSaveScreen->ringAlpha[loopIndex]) << 24) |
                            0x71802F);
        x3_fontDrawPanelFrame(queuePos, 6896, 1648);
        queuePos[1] += 1648;
    }
    x3_xglFontSetColorScale((u8)(x3_menuPulseMidGet() + 64));
    x3_fontQueueColorState(0x80562E2D);
    queuePos[0] = 32632;
    queuePos[1] = 29896;
    x3_fontDrawRotatedSpriteU143(queuePos, 0, 272, 272);
    queuePos[1] = -30392;
    x3_fontDrawRotatedSpriteU143(queuePos, 2, 272, 272);
    x3_xglFontSetColorScale(128);
}

/* Draws the fading level row (levelIndex[0]) at the position that fadeLevel and fadeProgress give, at full alpha. */
void x3_saveScreenDrawLevel(void) {
    s32 scaled;
    s32 level;

    scaled = (x3_gSaveScreen->fadeLevel - 0x3F0) * x3_gSaveScreen->fadeProgress[0];
    level = (scaled >> 7) + 0x3F0;
    x3_saveScreenDrawFileRow(x3_gSaveScreen->levelIndex[0], level >> 4, 0x80);
}

extern char *x3_gFontEscapeBuffer;
extern char x3_gSaveIconEmptyTitleText[];
extern u8 x3_gSaveClearMark[];
extern s32 x3_xglMcSetIconTitle(s32 a, s32 b, s32 c);

typedef struct LoopStatusView {
    u32 flags;
    u8 unmodeled_04[4];
    s16 placeNumber;
} LoopStatusView;

extern LoopStatusView x3_gGameLoopRuntimeStorage;

/* Builds the title text of the save icon shown in the memory card browser (the leader's name, the level as two digits,
   and the clear word when the place is 7600, loop flag 0x08000000 or the image clear mark is set).
   fileBuffer and fileNumber are handed on unchanged to xglMcSetIconTitle. */
s32 x3_saveScreenBuildIconTitle(s32 fileBuffer, s32 fileNumber) {
    char *iconTitleText;
    char *titleText;
    char *tensText;
    char *onesText;
    char *labelText;
    BattleStats *rosterEntry;
    LoopStatusView *status;
    s32 level;

    iconTitleText = x3_gFontEscapeBuffer;
    titleText = x3_gSaveIconEmptyTitleText;
    tensText = titleText;
    rosterEntry = x3_unitGetValueById(x3_battleRosterCursorEntryIdGet(0));
    level = rosterEntry->expLevel;
    onesText = x3_messageTextGet(level % 10 + 631);
    if (level >= 10) {
        tensText = x3_messageTextGet((level / 10) % 10 + 631);
    }
    status = &x3_gGameLoopRuntimeStorage;
    if (status->placeNumber == 7600 || (status->flags & 0x08000000) != 0 || x3_gSaveClearMark[0] != 0) {
        titleText = x3_messageTextGet(641);
    }
    labelText = x3_messageTextGet(630);
    sprintf(iconTitleText, labelText, x3_messageTextGet(x3_battleRosterCursorEntryIdGet(0) + 679), tensText, onesText,
            titleText);
    return x3_xglMcSetIconTitle(fileBuffer, fileNumber, iconTitleText);
}

struct McCardRequestSave {
    s32 fileIndex;
    void *screen;
    s32 size;
    void (*callback)(void);
};

extern u8 *x3_gSaveFileBuffer;

/* Card state machine of the save: setup != 0 enters it. Builds the icon title, sends CREATE and
   then SAVE of the packed image, shows the result and waits for the menu. */
void x3_saveScreenSaveState(s32 setup) {
    struct McCardRequestSave cardRequest;
    McFileList *list;

    if (setup != 0) {
        x3_gSaveScreen->uiState = 0;
        x3_mcFileListScrollInit(&x3_gSaveScreen->fileList, 0xC6, 0x160);
        x3_saveScreenSetMessage(x3_saveScreenFormatText(x3_messageTextGet(0x297), x3_gSaveScreen->port + 1, 0));
        x3_gSaveScreen->cardBusy = 3;
        x3_saveScreenSetMessageText(x3_messageTextGet(0x299));
        x3_keyGuideSetStandard(0, 0);
        x3_saveScreenSetRequestFlag();
        return;
    }
    switch (x3_gSaveScreen->uiState) {
    case 0:
        if (x3_gSaveScreen->cardReadPending != 0) {
            x3_saveScreenStartPendingLoads();
            break;
        }
        {
            u8 *file = x3_gSaveFileBuffer;

            cardRequest.fileIndex = x3_gSaveScreen->levelIndex[0];
            cardRequest.screen = file;
            x3_saveScreenBuildIconTitle(file, cardRequest.fileIndex + 1);
            x3_xglMcRequest(x3_gSaveScreen->port, 6, &cardRequest, x3_gSaveScreen->scanBuffer);
            x3_gSaveScreen->uiState = 1;
        }
        break;
    case 1:
        list = &x3_gSaveScreen->fileList;
        list->position = 0x50;
        if (list->portResult[x3_gSaveScreen->port] == 0xFF) {
            break;
        }
        x3_gSaveScreen->uiState = 10;
    case 10:
        if (x3_gSaveScreen->cardReadPending != 0) {
            x3_saveScreenStartPendingLoads();
            break;
        }
        cardRequest.fileIndex = x3_gSaveScreen->levelIndex[0];
        cardRequest.screen = &x3_gSaveImage;
        cardRequest.size = sizeof(x3_gSaveImage);
        x3_xglMcImagePack();
        x3_xglMcRequest(x3_gSaveScreen->port, 5, &cardRequest, x3_gSaveScreen->scanBuffer);
        x3_gSaveScreen->uiState = 11;
        x3_mcFileListScrollAdd(&x3_gSaveScreen->fileList, x3_gSaveScreen->fileList.scrollLimit);
        break;
    case 11:
        if (x3_gSaveScreen->fileList.portResult[x3_gSaveScreen->port] != 0xFF) {
            x3_gSaveScreen->uiState = 12;
        }
        break;
    case 12:
        if (x3_gSaveScreen->fileList.scrollLimit == x3_gSaveScreen->fileList.shownPosition) {
            x3_gSaveScreen->fileList.fileEntries[x3_gSaveScreen->levelIndex[0]].fileState = 2;
            if (x3_gSaveScreen->fileList.fileEntries[x3_gSaveScreen->levelIndex[0]].pictureState == 2) {
                x3_saveThumbnailDecode(
                    x3_gSaveScreen
                        ->thumbnails[x3_gSaveScreen->fileList.fileEntries[x3_gSaveScreen->levelIndex[0]].thumbnailSlot],
                    &x3_gSaveImage);
            } else {
                x3_saveScreenStartPendingLoads();
            }
            x3_saveScreenLoadFileRecord(x3_gSaveScreen->levelIndex[0], &x3_gSaveImage);
            x3_saveScreenSetMessageText(x3_messageTextGet(0x28C));
            x3_gSaveScreen->cardBusy = 0;
            ((void (*)(void))x3_saveScreenHandleError)();
            x3_saveScreenSetMessage(x3_messageTextGet(0x29B));
            x3_keyGuideClearEntries();
            x3_keyGuideAddEntry(0x10, x3_messageTextGet(0x20));
            x3_keyGuideAddEntry(0x40, x3_messageTextGet(0x1F));
            x3_keyGuideAddEntry(0x20, 0);
            x3_keyGuideCommit();
            x3_gSaveScreen->uiState = 20;
            x3_gSaveGameHeader.port = x3_gSaveScreen->port;
            x3_gSaveGameHeader.fileIndex = x3_gSaveScreen->levelIndex[0];
            x3_gSaveScreen->fileLoaded = 1;
            x3_seVoiceStartDefault(0x1C);
        }
        break;
    case 20:
        if (x3_gSaveScreen->cardReadPending != 0) {
            x3_saveScreenStartPendingLoads();
            break;
        }
        if (x3_menuPadConfirmPressed() || x3_menuPadCancelPressed()) {
            if (x3_menuPadConfirmPressed()) {
                x3_seVoiceStartDefault(2);
            } else {
                x3_seVoiceStartDefault(8);
            }
            x3_saveScreenSetMenuAndDraw(x3_saveScreenMenuStep, x3_saveScreenDrawFileList);
        } else if (x3_menuPadStatusGet()->pressed & 0x10) {
            x3_saveScreenSetMenuAndDraw(0, 0);
        }
        break;
    }
    x3_mcFileListScrollStep(&x3_gSaveScreen->fileList, 2);
}

struct McCardRequestLoad {
    s32 fileIndex;
    void *screen;
    s32 size;
    void (*callback)(void);
};

/* Card state machine of the load: setup != 0 enters it. One LOAD request (command 4) straight into
   the save image, then the same wait for the menu. */
void x3_saveScreenLoadState(s32 setup) {
    struct McCardRequestLoad cardRequest;

    if (setup != 0) {
        x3_gSaveScreen->uiState = 0;
        x3_mcFileListScrollInit(&x3_gSaveScreen->fileList, 0xC6, 0xA);
        x3_saveScreenSetMessage(x3_saveScreenFormatText(x3_messageTextGet(0x298), x3_gSaveScreen->port + 1, 0));
        x3_gSaveScreen->cardBusy = 3;
        x3_mcFileListScrollAdd(&x3_gSaveScreen->fileList, x3_gSaveScreen->fileList.scrollLimit);
        x3_saveScreenSetMessageText(x3_messageTextGet(0x29A));
        x3_keyGuideSetStandard(0, 0);
        x3_saveScreenSetRequestFlag();
        return;
    }
    switch (x3_gSaveScreen->uiState) {
    case 0:
        if (x3_gSaveScreen->cardReadPending != 0) {
            x3_saveScreenStartPendingLoads();
            break;
        }
        cardRequest.fileIndex = x3_gSaveScreen->levelIndex[0];
        cardRequest.screen = &x3_gSaveImage;
        cardRequest.size = sizeof(x3_gSaveImage);
        x3_xglMcRequest(x3_gSaveScreen->port, 4, &cardRequest, x3_gSaveScreen->scanBuffer);
        x3_gSaveScreen->uiState = 1;
        break;
    case 1:
        if (x3_gSaveScreen->fileList.portResult[x3_gSaveScreen->port] != 0xFF) {
            x3_gSaveScreen->uiState = 2;
        }
        break;
    case 2:
        if (x3_gSaveScreen->fileList.scrollLimit == x3_gSaveScreen->fileList.shownPosition) {
            x3_gSaveScreen->cardBusy = 0;
            ((void (*)(void))x3_saveScreenHandleError)();
            x3_saveScreenSetMessage(x3_messageTextGet(0x29C));
            x3_keyGuideClearEntries();
            x3_keyGuideAddEntry(0x40, x3_messageTextGet(0x9F));
            x3_keyGuideAddEntry(0x20, 0);
            x3_keyGuideCommit();
            x3_gSaveScreen->uiState = 20;
            x3_gSaveScreen->messagePending = 0;
            x3_gSaveGameHeader.port = x3_gSaveScreen->port;
            x3_gSaveGameHeader.fileIndex = x3_gSaveScreen->levelIndex[0];
            x3_monitorSetupRun(0);
            x3_seVoiceStartDefault(0x1C);
        }
        break;
    default:
        if (x3_gSaveScreen->uiState >= 0x3D || x3_menuPadConfirmPressed() || x3_menuPadCancelPressed()) {
            x3_saveScreenSetMenuAndDraw(0, 0);
            x3_gSaveScreen->displayState = 2;
        } else {
            x3_gSaveScreen->uiState++;
        }
        break;
    }
    x3_mcFileListScrollStep(&x3_gSaveScreen->fileList, 1);
}

void x3_xglFontFlush(void);
void x3_fontQueueSpriteReset(void);
void x3_shardFieldUpdate(void *fields);
void x3_gaugeBarDrawAt(void *list, s32 a, s32 b);
void x3_xglFontPrintOutlineEffect(s32 a, s32 b, s32 c, s32 d);

/* The fade alpha: fade * 8 while fade is below 16, otherwise full (0x80). */
static inline s32 saveScreenFadeAlpha(void) {
    if (x3_gSaveScreen->fade < 16) {
        return (u8)(x3_gSaveScreen->fade << 3);
    }
    return 0x80;
}

/* Draws the save screen each frame: the file list and rings, the level and the card
   busy text, the clock, the frame sheet and the status message. */
void x3_saveScreenDraw(void) {
    XglClock clock;
    const char *text;

    x3_xglFontFlush();
    x3_xglFontSetDigitStep(10);
    x3_xglFontSetAlphaScale(0x80);
    x3_fontQueueSpriteReset();
    x3_xglFontSetAlphaScale(saveScreenFadeAlpha());
    x3_shardFieldUpdate(x3_gSaveScreen->fields);
    x3_xglFontBindAtlas();
    if (x3_gSaveScreen->drawFading != 0 && x3_gSaveScreen->fileList.fadingAlpha.level != 0) {
        x3_gSaveScreen->drawFading(x3_gSaveScreen->fileList.fadingAlpha.level);
        x3_xglFontResetState();
    }
    if (x3_gSaveScreen->draw != 0 && x3_gSaveScreen->fileList.drawAlpha.level != 0) {
        x3_gSaveScreen->draw(x3_gSaveScreen->fileList.drawAlpha.level);
        x3_xglFontResetState();
    }
    x3_xglFontSetAlphaScale(0x80);
    if (x3_gSaveScreen->fadeStage != 0) {
        x3_saveScreenDrawLevel();
        x3_xglFontResetState();
    }
    x3_xglFontSetAlphaScale(0x80);
    x3_choicePromptDraw(&x3_gSaveScreen->gauge, x3_gSaveScreen->requestBits[0] & 2, x3_gSaveScreen->mode >= 2 ? 0x10C : 0xAE);
    if (x3_gSaveScreen->cardBusy != 0) {
        x3_gaugeBarDrawAt(&x3_gSaveScreen->fileList, 0x9F, 0x111);
        if (x3_gSaveScreen->cardBusy & 2) {
            text = x3_messageTextGet(x3_gSaveScreen->mode + 0x271);
            x3_xglFontPrintTitle();
            x3_xglFontPrintScaleEscape(12);
            x3_xglFontSetColor(0x34, 0x59, 0x54);
            x3_xglFontPrintOutlineEffect(0, 0, 0, 2);
            x3_xglFontPrintIndexed(0x100 - ((x3_xglFontGetFormattedWidth((const char *)text) * 12) >> 5), 0x100, text);
        }
    }
    x3_xglClockReadBcd(&clock);
    x3_playTimeBoxDraw(0x200, 0x1C0, x3_xglClockDayTime2UInt(&clock) - x3_gSaveGameHeader.startTime);
    x3_xglFontSetAlphaScale(saveScreenFadeAlpha());
    x3_helpLineDrawRow(0x19F);
    x3_xglFontSetAlphaScale(0x80);
    x3_xglFontSetAlphaScale(saveScreenFadeAlpha());
    x3_keyGuideDrawAt(0x18E - x3_helpLineGetOffset());
    if (x3_gSaveScreen->message[0] != 0) {
        x3_helpBarDraw(0, 11, x3_gSaveScreen->message, 0);
    }
    x3_xglFontSetAlphaScale(0x80);
}

struct McScreen *x3_memPoolAlloc();

/* Allocates the save screen state block (0x5BB40 bytes) from the pool, zeroes it and makes it gSaveScreen. Returns 1.
 */
s32 x3_saveScreenCreate(void) {
    struct McScreen *screen;

    x3_menuDrawListInit();
    x3_pagedTablePoolInit();
    screen = x3_memPoolAlloc(0x5BB40);
    x3_gSaveScreen = screen;
    memset(screen, 0, 0x5BB40U);
    x3_systemMessageTableEnable();
    return 1;
}

extern const char *x3_gSaveImagePath;

const char x3_gSaveIconPathTemplateText[24] = "mnu\\xx\\icon.bin";

/* Completion callback of the save file read: 4 marks the file image ready, -2 and -1 read it again. */
void x3_saveFileReadCallback(s32 fileReadState, s32 unusedA, s32 unusedB) {
    switch (fileReadState) {
    case 4: x3_gSaveScreen->fileImageReady = 1; break;
    case 0:
    case 1:
    case 2:
    case 3: break;
    case -2:
    case -1: do { x3_xglCdReadFile(x3_gSaveImagePath, x3_gSaveFileBuffer, 1, x3_saveFileReadCallback);
        } while (0);
        break;
    }
}

typedef struct EncodedThumbnail {
    unsigned char bytes[0x1000];
} EncodedThumbnail;

/* The five-word command block filterGlobalFadeAwayStart and Mode1 send. */
typedef struct ScratchpadCommand {
    s32 words[5];
} ScratchpadCommand;

typedef struct GameLoopRuntime {
    s32 flags;
    unsigned char unmodeled_04[0x170];
    unsigned char slotState[4]; /* +0x174 */
} GameLoopRuntime;

extern EncodedThumbnail x3_gSaveThumbnailEncoded;
void x3_memPoolFree(void *block);
s32 x3_xglCdServiceIfPending(void);
void x3_filterGlobalFadeInStart(ScratchpadCommand *command);
void x3_filterGlobalFadeAwayStart(ScratchpadCommand *command);
void x3_slotSetupMode0(s32 a, s32 b, void *c);
unsigned char *x3_stateBlockGet(void);
void x3_pxySetColorScale(void *colorScale);
void x3_pxyEnableFlag8(void);
void x3_messageSystemStep(void);
void x3_XenoActorDisp(void);
void x3_xglPadSetRepeat(s32 a, s32 b, s32 c, s32 d);

/* Builds the save screen menus, the first thumbnail and the file read for the current mode, then waits for the CD read.
 */
void x3_saveScreenSetup(void) {
    PagedTable *portMenu = &x3_gSaveScreen->portTable;
    unsigned char *thumbnailBuffer;
    s32 thumbnailQuality;

    x3_pagedTableInit(portMenu, 3);
    x3_pagedTableSetPageSizes(portMenu, 3, 0);
    x3_pagedTableAppend(portMenu, (void *)x3_messageTextGet(0x25A), 0x101);
    x3_pagedTableAppend(portMenu, (void *)x3_messageTextGet(0x25B), 0x101);
    x3_pagedTableAppend(portMenu, (void *)x3_messageTextGet(x3_gGameBootMode == 2 ? 0x9E : 0x25C), 1);
    portMenu->flags |= 0x48;
    portMenu->navOptions |= 0x100;
    if (x3_gSaveScreen->mode == 0) {
        x3_pagedTableSeek(portMenu, x3_gSaveGameHeader.port & 1);
    } else {
        x3_pagedTableSeek(portMenu, 0);
    }
    x3_pagedTableInit(&x3_gSaveScreen->fileTable, 50);
    x3_gSaveScreen->fileList.portResult[0] = x3_gSaveScreen->fileList.portResult[1] = 0;
    x3_gSaveScreen->fade = 0;
    x3_choicePromptInit(&x3_gSaveScreen->gauge, 0, 0, 0);
    x3_keyGuideReset();
    x3_helpLineReset();
    if (x3_gSaveScreen->mode == 0) {
        thumbnailBuffer = (unsigned char *)x3_memPoolAlloc(0xE000);
        memset(thumbnailBuffer, 0, 0xE000);
        thumbnailQuality = 75;
        while (x3_saveThumbnailEncode(thumbnailQuality, thumbnailBuffer) > 0x1000) {
            thumbnailQuality -= 25;
        }
        x3_gSaveThumbnailEncoded = *(EncodedThumbnail *)thumbnailBuffer;
        x3_memPoolFree(thumbnailBuffer);
        x3_gSaveFileBuffer = x3_memPoolAlloc(0x4000);
        x3_gSaveScreen->fileImageReady = 0;
        x3_xglGetLanguageCode(x3_gSaveImagePath + 4);
        x3_xglCdReadFile(x3_gSaveImagePath, x3_gSaveFileBuffer, 1, x3_saveFileReadCallback);
        if (x3_gSaveScreen->unmodeled_5BB2D != 0) {
            while (x3_xglCdServiceIfPending()) {
                x3_menuFrameStep();
            }
        } else {
            ScratchpadCommand command = {{10, 0, 0, 0, 0x80}};

            x3_filterGlobalFadeInStart(&command);
            while (x3_xglCdServiceIfPending()) {
                if (x3_gGameLoopRuntimeStorage.flags & 0x40) {
                    x3_slotSetupMode0(0xA0, 0x22, ((GameLoopRuntime *)&x3_gGameLoopRuntimeStorage)->slotState);
                }
                x3_pxySetColorScale(x3_stateBlockGet() + 0x850);
                x3_pxyEnableFlag8();
                x3_messageSystemStep();
                x3_XenoActorDisp();
                x3_menuFrameStep();
            }
            x3_filterGlobalFadeAwayStart(&command);
        }
    } else {
        x3_gSaveFileBuffer = 0;
    }
    x3_saveScreenSetMenuAndDraw(x3_saveScreenPortMenuUpdate, x3_saveScreenDrawMenu);
    x3_xglPadSetRepeat(0, 0xF000, 10, 3);
}

void x3_xglPadSetDefaults(void);
void x3_Vibration_Stop(void);
void x3_shardFieldRelease(void *block);

/* Tears the save screen down: stops the pad and the vibration, waits for the card, frees the buffers and the screen. */
void x3_saveScreenDestroy(void) {
    x3_xglPadSetDefaults();
    x3_xglMcReset();
    x3_Vibration_Stop();
    while (x3_xglCdServiceIfPending() != 0) {
        x3_menuFrameStep();
    }
    x3_shardFieldRelease(x3_gSaveScreen->fields);
    if (x3_gSaveFileBuffer != 0) {
        x3_memPoolFree(x3_gSaveFileBuffer);
    }
    x3_gSaveFileBuffer = 0;
    x3_memPoolFree(x3_gSaveScreen);
    x3_gSaveScreen = 0;
}

int sceMcSync(s32 mode, s32 *cmd, s32 *result);
int x3_slotTransitionFramesLeft(void);
void x3_memPoolInit(void *block, s32 size);
void x3_memPoolReset(void);
s32 x3_saveScreenSession(s32 mode);

/* One save screen session: syncs the card, optionally runs a frame, then runs the screen with its own pool. */
s32 x3_saveScreenRun(s32 mode) {
    s32 syncCmd;
    s32 syncResult;
    s32 savedVsyncsPerFrame;
    s32 screenResult;

    savedVsyncsPerFrame = x3_gVsyncsPerFrame;
    sceMcSync(0, &syncCmd, &syncResult);
    ((void (*)(void))x3_xglMcMain)();
    sceMcSync(0, &syncCmd, &syncResult);
    ((void (*)(void))x3_xglMcMain)();
    sceMcSync(0, &syncCmd, &syncResult);
    if (mode == 0) {
        if (x3_slotTransitionFramesLeft() != 0) {
            return 0;
        }
        if (x3_gGameLoopRuntimeStorage.flags & 0x40) {
            x3_slotSetupMode0(0xA0, 0x22, ((GameLoopRuntime *)&x3_gGameLoopRuntimeStorage)->slotState);
        }
        x3_pxySetColorScale(x3_stateBlockGet() + 0x850);
        x3_pxyEnableFlag8();
        x3_messageSystemStep();
        x3_XenoActorDisp();
        x3_menuFrameStep();
    }
    x3_gVsyncsPerFrame = 1;
    x3_memPoolInit((void *)0x980000, 0x100000);
    screenResult = x3_saveScreenSession(mode);
    x3_pagedTablePoolShutdown();
    x3_memPoolReset();
    x3_gVsyncsPerFrame = savedVsyncsPerFrame;
    return screenResult;
}

extern u8 x3_gEpisodeTwoBonusFlag;
void x3_shardFieldInit(unsigned char *field);
int x3_saveConfirmMenu(int param);
void x3_saveChoiceBoxDraw(unsigned char alpha);
void x3_saveFileMenuUpdate(s32 setup);
void x3_saveScreenDrawLabel(s32 alpha);

/* Runs the save screen for mode: creates it, builds its menus, runs the loop and frees it again. */
s32 x3_saveScreenSession(s32 mode) {
    PagedTable *fileMenu;
    s32 sessionResult;
    s32 abortRequested;

    x3_gEpisodeTwoBonusFlag = 0;
    if (x3_saveScreenCreate() == 0) {
        return 0;
    }
    if (mode == 4) {
        mode = 0;
        x3_gSaveScreen->unmodeled_5BB2D = 1;
    }
    x3_gSaveScreen->mode = mode;
    x3_saveScreenSetup();
    x3_shardFieldInit(x3_gSaveScreen->fields);
    if (mode == 2) {
        fileMenu = &x3_gSaveScreen->fileTable;
        x3_pagedTableSetPageSizes(fileMenu, 10, 0);
        x3_pagedTableAppend(fileMenu, (void *)0, 2);
        x3_pagedTableAppend(fileMenu, (void *)1, 2);
        x3_pagedTableAppend(fileMenu, (void *)2, 2);
        x3_pagedTableAppend(fileMenu, (void *)4, 2);
        x3_pagedTableSetTextBox(fileMenu, 0, 192, 22);
        abortRequested = x3_gEpisodeTwoBonusFlag;
        fileMenu->navOptions |= 0x180;
        if (abortRequested != 0) {
            x3_saveScreenSetMenuAndDraw(x3_saveFileMenuUpdate, x3_saveScreenDrawLabel);
        } else {
            x3_saveScreenSetMenuAndDraw(x3_saveConfirmMenu, x3_saveChoiceBoxDraw);
        }
    } else {
        x3_seVoiceStartDefault(11);
    }
    sessionResult = x3_saveScreenLoop();
    x3_saveScreenDestroy();
    return sessionResult;
}

typedef struct CardResultWord {
    s32 result;
} CardResultWord;

/* One frame of the save screen: the card result, the list alphas and the fade, then the menu callback. */
void x3_saveScreenStepFrame(void) {
    ((CardResultWord *)&x3_gSaveScreen->fileList.portResult[0])->result = ((int (*)(void))x3_xglMcMain)();
    x3_stepValueTowardTarget(&x3_gSaveScreen->fileList.fadingAlpha);
    x3_stepValueTowardTarget(&x3_gSaveScreen->fileList.drawAlpha);
    if ((short)x3_gSaveScreen->fade < 255) {
        x3_gSaveScreen->fade = x3_gSaveScreen->fade + (((s32)((u32)(u8)x3_gVsyncsPerFrame << 24)) >> 23);
    }
    if (x3_gSaveScreen->messagePending != 0) {
        x3_saveScreenHandleCardResult();
    }
    if ((signed char)x3_gSaveScreen->requestBits[0] & 1) {
        x3_saveScreenGaugeStep();
    } else {
        if (x3_gSaveScreen->menu != 0) {
            x3_gSaveScreen->menu(0);
        }
        x3_choicePromptUpdate(&x3_gSaveScreen->gauge, 0);
    }
    if (x3_gSaveScreen->fadeStage != 0) {
        x3_saveScreenStepFade();
    }
    x3_keyGuideUpdate();
    x3_helpLineUpdate();
}

s32 x3_menuPadSoftReset(void);
void x3_gameAbortRequest(void);
void x3_menuTransitionBegin(s32 command);
void x3_menuTransitionEnd(void);

/* Runs the save screen frames until a menu leaves; returns 1 when a file was loaded or the screen ends in state 2. */
s32 x3_saveScreenLoop(void) {
    ScratchpadCommand cmd;
    s32 result;

    for (;;) {
        x3_saveScreenStepFrame();
        if (x3_gSaveScreen->messagePending == 0) {
            if (x3_menuPadSoftReset() != 0 || (x3_gGameLoopRuntimeStorage.flags & 0x4000000) != 0) {
                x3_gameAbortRequest();
                x3_gSaveScreen->displayState = 3;
            }
        }
        if (x3_gSaveScreen->displayState != 0) {
            if (x3_gSaveScreen->mode == 0 || x3_gSaveScreen->displayState == 2) {
                x3_menuTransitionBegin(5);
            }
        }
        x3_pxyEnableFlag8();
        if (x3_gSaveScreen->displayState != 3) {
            x3_menuDrawListAdd(x3_saveScreenDraw);
        }
        x3_menuFrameStep();
        if (x3_gSaveScreen->displayState != 0) {
            if (x3_gSaveScreen->mode == 0 || x3_gSaveScreen->displayState == 2) {
                x3_menuTransitionEnd();
            }
            break;
        }
    }
    if (x3_gSaveScreen->displayState == 3) {
        memset(&cmd, 0, sizeof(cmd));
        cmd.words[4] = 0x80;
        x3_filterGlobalFadeAwayStart(&cmd);
    }
    result = 0;
    if (x3_gSaveScreen->displayState == 2 || x3_gSaveScreen->fileLoaded == 1) {
        result = 1;
    }
    return result;
}

void x3_savePortMenuUpdate(s32 setup);
void x3_saveDialogAnswer(s32 value);

/* The confirm dialog of the save screen: a nonzero setup opens it, otherwise it waits for the answer. */
int x3_saveConfirmMenu(int setup) {
    if (setup != 0) {
        x3_saveScreenSetMessage(x3_messageTextGet(825));
        x3_saveScreenSetFormattedMessage(0, 0);
        x3_saveScreenStartGauge(x3_messageTextGet(824), 0, x3_savePortMenuUpdate, x3_saveDialogAnswer);
        x3_keyGuideClearEntries();
        if (x3_gSaveScreen->mode == 2) {
            x3_keyGuideAddEntry(64, x3_messageTextGet(158));
        } else {
            x3_keyGuideAddEntry(64, x3_messageTextGet(31));
        }
        x3_keyGuideAddEntry(32, x3_messageTextGet(30));
        /* keyGuideCommit returns nothing; the original tail-calls it from this int function (j, not jal + return). */
        return ((int (*)(void))x3_keyGuideCommit)();
    } else {
        struct McScreen *screen = x3_gSaveScreen;
        int answer = (signed char)screen->requestBits[0];

        if (answer == 0) {
            if (screen->mode == 3) {
                answer = x3_saveScreenSetMenuAndDraw(0, 0);
            } else {
                answer = x3_saveScreenSetMenuAndDraw(x3_saveFileMenuUpdate, x3_saveScreenDrawLabel);
            }
        }
        return answer;
    }
}

/* Draws the save options box: one row for each message from 820 up to a blank one (at most four), then their text. */
void x3_saveChoiceBoxDraw(unsigned char alpha) {
    FontRect box;
    s32 lineCount;
    s32 i;
    s32 textWidth;
    s32 x;

    lineCount = 0;
    for (i = 0; i < 4; i++) {
        if (*(char *)x3_messageTextGet(820 + i) == ' ') {
            break;
        }
        lineCount++;
    }
    x3_xglFontSetAlphaScale(alpha);
    box.left = 29688;
    box.top = 30856;
    box.right = -29688;
    box.bottom = 31112 + lineCount * 352;
    x3_fontQueueColorState(0x73221E1D);
    x3_xglFontDrawBoxBlend(&box, 2, 0, 0);
    box.top = 30968;
    x3_fontQueueColorState(0x73423732);
    if (lineCount + 1 > 0) {
        i = lineCount + 1;
        do {
            x3_fontQueueLine(29720, box.top, 35816, box.top);
            box.top += 352;
        } while (--i != 0);
    }
    x3_xglFontPrintTitle();
    x3_xglFontPrintShadowEffect(0, 0, 0);
    box.top = 112;
    for (i = 0; i < lineCount; i++) {
        textWidth = x3_xglFontGetFormattedWidth((const char *)x3_messageTextGet(820 + i));
        x = 256 - (textWidth >> 1);
        x3_xglFontPrintIndexed(x, box.top, (const char *)x3_messageTextGet(820 + i));
        box.top += 22;
    }
}

extern s32 gSavedStoryProgress[];

/* Clears the story progress word of the saved state (gSavedStoryProgress[0] is savedState.storyProgress of the
   image) and sets displayState to 2: the answer of the new game configuration. */
void x3_saveScreenConfirmNewGame(void) {
    gSavedStoryProgress[0] = 0;
    x3_gSaveScreen->displayState = 2;
}

/* Clears flags in the key flags of row index of table, when the table has entries. */
static inline void saveMenuKeyClearView(PagedTable *table, s32 index, unsigned short flags) {
    if (table->capacity != 0) {
        table->entryKeys[index].flags &= ~flags;
    }
}

/* Sets flags in the key flags of row index of table, when the table has entries. */
static inline void saveMenuKeySetView(PagedTable *table, s32 index, unsigned short flags) {
    if (table->capacity != 0) {
        table->entryKeys[index].flags |= flags;
    }
}

void x3_saveSlotListUpdate(int listLoadRequested);

/* The port and file menu callback: a setup call shows the port message; otherwise it runs the chosen action. */
void x3_savePortMenuUpdate(s32 setup) {
    s32 selection;
    s32 i;
    PagedTable *portMenu = &x3_gSaveScreen->portTable;

    for (i = 0; i < 2; i++) {
        if ((u16)(x3_gSaveScreen->fileList.portResult[i] - 1) < 2) {
            saveMenuKeyClearView(portMenu, i, 0x100);
        } else {
            saveMenuKeySetView(portMenu, i, 0x100);
        }
    }
    if (setup != 0) {
        x3_keyGuideSetStandard(6, 0);
        x3_gSaveScreen->messagePending = 0;
        x3_saveScreenSetMessage(x3_messageTextGet(0x33A));
        x3_saveScreenSetFormattedMessage(x3_messageTextGet(0x33B), 0);
        return;
    }
    x3_pagedTableAnimateSlots(portMenu);
    if (x3_pagedTableUpdate(portMenu, &selection)) {
        if ((u32)selection >= 3) {
            x3_seVoiceStartDefault(8);
            x3_saveScreenSetMenuAndDraw(x3_saveConfirmMenu, x3_saveChoiceBoxDraw);
        } else if (selection != 0) {
            x3_seVoiceStartDefault(2);
            x3_gSaveScreen->port = selection - 1;
            switch (x3_gSaveScreen->fileList.portResult[selection - 1]) {
            case 1:
            case 2: x3_saveScreenSetMenuAndDraw(x3_saveSlotListUpdate, x3_saveDialogAnswer); break;
            }
        } else {
            if (x3_menuPadConfirmPressed()) {
                x3_saveScreenShowSheet(x3_saveScreenFormatText(x3_messageTextGet(0x28C), x3_gSaveScreen->portTable.cursor + 1, 0),
                                    1, x3_savePortMenuUpdate, x3_saveDialogAnswer);
            }
        }
    } else {
        if (x3_menuPadStatusGet()->pressed & 0x50) {
            x3_seVoiceStartDefault(8);
            x3_saveScreenSetMenuAndDraw(x3_saveConfirmMenu, x3_saveChoiceBoxDraw);
        }
    }
}

/* Dialog answer callback: forwards the low byte of the answer to saveScreenDrawMenu. */
void x3_saveDialogAnswer(s32 dialogResult) {
    x3_saveScreenDrawMenu(dialogResult & 0xFF);
}

/* Clears flags in the key flags of row index of table, when the table has entries. */
static inline void saveMenuKeyClearAlt(PagedTable *table, s32 index, unsigned short flags) {
    if (table->capacity != 0) {
        table->entryKeys[index].flags &= ~flags;
    }
}

/* Sets flags in the key flags of row index of table, when the table has entries. */
static inline void saveMenuKeySetAlt(PagedTable *table, s32 index, unsigned short flags) {
    if (table->capacity != 0) {
        table->entryKeys[index].flags |= flags;
    }
}

void x3_padVibrationSmallStart(s32 value);
void x3_Vibration_Set_Strong(s32 a, s32 b, s32 c);
void x3_soundDriverSetStreamMode(s32 mode);

/* The file list menu callback: a setup call shows its messages; otherwise it handles the buttons on the selected row.
 */
void x3_saveFileMenuUpdate(s32 setup) {
    s32 selection;

    if (setup != 0) {
        x3_saveScreenSetFormattedMessage(x3_messageTextGet(0x341), 0);
        saveMenuKeyClearAlt(&x3_gSaveScreen->fileTable, x3_gSaveScreen->fileTable.cursor, 0x800);
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry(0x40, x3_messageTextGet(0x2B));
        x3_keyGuideAddEntry(0x20, x3_messageTextGet(0x1E));
        x3_keyGuideCommit();
        return;
    }
    x3_pagedTableAnimateSlots(&x3_gSaveScreen->fileTable);
    x3_helpLineSetText(x3_messageTextGet((s32)x3_pagedTableGetCurrentEntry(&x3_gSaveScreen->fileTable) + 0x1A4));
    if (x3_pagedTableUpdate(&x3_gSaveScreen->fileTable, &selection)) {
        x3_seVoiceStartDefault(1);
    } else if (x3_menuPadConfirmPressed() && (s32)x3_pagedTableGetCurrentEntry(&x3_gSaveScreen->fileTable) == 4) {
        void *saveFileBuffer = ((struct McScreen * (*)()) x3_memPoolAlloc)(0x2800);
        x3_seVoiceStartDefault(2);
        x3_menuFrameStep();
        x3_monitorSetupRun(saveFileBuffer);
        x3_memPoolFree(saveFileBuffer);
    } else if (x3_menuPadCancelPressed()) {
        saveMenuKeySetAlt(&x3_gSaveScreen->fileTable, x3_gSaveScreen->fileTable.cursor, 0x800);
        x3_helpLineSetText(x3_messageTextGet(0x340));
        x3_saveScreenStartGauge(x3_messageTextGet(0x33F), 0, x3_saveScreenConfirmNewGame, 0);
        x3_seVoiceStartDefault(6);
    } else if (x3_menuPadStatusGet()->pressed & 0xA000) {
        switch ((s32)x3_pagedTableGetCurrentEntry(&x3_gSaveScreen->fileTable)) {
        case 0:
            x3_gSaveImage.soundMode ^= 1;
            x3_soundDriverSetStreamMode(x3_gSaveImage.soundMode);
            x3_seVoiceStartDefault(1);
            break;
        case 1:
            x3_gSaveImage.subtitlesOn ^= 1;
            x3_seVoiceStartDefault(1);
            break;
        case 8:
            x3_gSaveImage.messageSkip ^= 1;
            x3_seVoiceStartDefault(1);
            break;
        case 2:
            x3_gSaveImage.vibrationOff ^= 1;
            if (x3_gSaveImage.vibrationOff == 0) {
                x3_Vibration_Stop();
                x3_padVibrationSmallStart(10);
                x3_Vibration_Set_Strong(0x80, 0x10, 0x3C);
            }
            x3_seVoiceStartDefault(1);
            break;
        case 5:
            x3_xglMcLanguageCycle(x3_menuPadStatusGet()->pressed & 0x8000 ? -1 : 1);
            x3_seVoiceStartDefault(1);
            break;
        }
    }
}

/* Draws the file table at 0x30, 0x78 with the low byte of alpha as the font alpha. */
void x3_saveScreenDrawLabel(s32 alpha) {
    x3_xglFontSetAlphaScale(alpha & 0xFF);
    x3_optionListDraw(0x30, 0x78, &x3_gSaveScreen->fileTable, 0);
}

void x3_saveBonusNoticeMenu(s32 setup);

/* Menu of the Episode II notice (no write is confirmed here): a setup call shows message 0x342 (the clear data was
   accepted) and sets gEpisodeTwoBonusFlag, the Episode II bonus flag; otherwise it opens the file list. */
void x3_saveBonusNoticeMenu(s32 setup) {
    if (setup != 0) {
        x3_saveScreenSetMessage(x3_messageTextGet(0x342));
        x3_gEpisodeTwoBonusFlag = 1;
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry(0x40, x3_messageTextGet(0x9F));
        x3_keyGuideAddEntry(0x20, 0);
        x3_keyGuideCommit();
        return;
    }
    if (x3_menuPadConfirmPressed() || x3_menuPadCancelPressed()) {
        x3_seVoiceStartDefault(2);
        x3_gSaveScreen->mode == 3 ? x3_saveScreenSetMenuAndDraw(0, 0)
                               : x3_saveScreenSetMenuAndDraw(x3_saveFileMenuUpdate, x3_saveScreenDrawLabel);
    }
}

void x3_saveBonusNoticeDraw(unsigned char alpha);

const char x3_gSaveWriteConfirmEscapeText[8] = {0x15, 0x02, 0x01, 0x16};

/* Draws the Episode II data notice box: the save options box, then the two lines of messages 829 and 830. */
void x3_saveBonusNoticeDraw(unsigned char alpha) {
    FontRect box;
    s32 i;

    x3_saveChoiceBoxDraw(alpha);
    x3_xglFontSetAlphaScale(alpha);
    box.left = 29688;
    box.top = -32072;
    box.right = -29688;
    box.bottom = -30792;
    x3_fontQueueColorState(0x73272120);
    x3_xglFontDrawBoxBlend(&box, 2, 0, 0);
    x3_fontQueueColorState(0x73554643);
    x3_fontQueueSprite(box.left + 64, box.top + 64, box.right + 0xFFC0, box.top + 432);
    box.top = -31592;
    x3_fontQueueColorState(0x73423732);
    for (i = 0; i < 3; i++) {
        x3_fontQueueLine(29720, box.top, 35816, box.top);
        box.top += 352;
    }
    x3_fontQueueColorState(0x80562E2D);
    x3_xglFontDrawStringScaled(29816, 0x8338, (u8 *)x3_messageTextGet(829), 16);
    x3_xglFontPrintTitle();
    x3_xglFontPrintShadowEffect(0, 0, 0);
    x3_xglFontPrintScaleEscape(15);
    x3_xglFontPrintIndexed(0, 0, x3_gSaveWriteConfirmEscapeText);
    x3_xglFontPrintIndexed(72, 298, (const char *)x3_messageTextGet(830));
}

s32 x3_saveCardRequestCallback(s32 mode, unsigned char *flagPtr);

/* Card request callback: -2 and -3 set the ui state; mode 3 records that Episode II clear data was found when its
   answer byte is nonzero (the field clearDataFound). */
s32 x3_saveCardRequestCallback(s32 mode, unsigned char *clearDataByte) {
    if (mode == -2) {
        x3_gSaveScreen->uiState = 1;
    } else if (mode == -3) {
        x3_gSaveScreen->uiState = 2;
    } else if (mode == 3) {
        if (*clearDataByte != 0) {
            x3_gSaveScreen->clearDataFound = 1;
        }
    }
    return 0;
}

/* Save slot list callback. A load request starts the card directory read (command 8), or goes to state 1 when the
 * port result is 2. Otherwise the uiState machine reports a card error (state 0), waits for the write confirm (state 1)
 * and shows the port sheet (state 2). */
void x3_saveSlotListUpdate(int listLoadRequested) {
    struct McCardRequest cardRequest;

    if (listLoadRequested != 0) {
        x3_gSaveScreen->uiState = 0;
        x3_saveScreenSetMessage(x3_saveScreenFormatText(x3_messageTextGet(0x291), x3_gSaveScreen->port + 1, 0));
        x3_keyGuideSetStandard(0, 0);
        x3_gSaveScreen->cardBusy = 1;
        x3_mcFileListScrollInit(&x3_gSaveScreen->fileList, 198, 8);
        x3_mcFileListScrollAdd(&x3_gSaveScreen->fileList, x3_gSaveScreen->fileList.scrollLimit);
        x3_gSaveScreen->clearDataFound = 0;
        if (x3_gSaveScreen->fileList.portResult[x3_gSaveScreen->port] == 2) {
            x3_gSaveScreen->uiState = 1;
            return;
        }
        cardRequest.screen = x3_gSaveScreen;
        cardRequest.callback = x3_saveCardRequestCallback;
        x3_xglMcRequest(x3_gSaveScreen->port, 8, &cardRequest, x3_gSaveScreen->scanBuffer);
        return;
    }
    switch (x3_gSaveScreen->uiState) {
    case 0: {
        struct McScreen *screen = x3_gSaveScreen;
        unsigned short cardResult = screen->fileList.portResult[screen->port];

        if ((unsigned short)(cardResult - 1) >= 2 && cardResult != 0xFF) {
            screen->messagePending = 0;
            x3_gSaveScreen->cardBusy = 0;
            x3_gSaveScreen->fadeStage = 0;
            x3_saveScreenHandleError(screen, cardResult);
            x3_gSaveScreen->cardReadPending = 0;
            x3_xglMcReset();
            x3_saveScreenShowSheet(x3_saveScreenFormatText(x3_messageTextGet(0x28C), x3_gSaveScreen->port + 1, 0), 1,
                                x3_savePortMenuUpdate, x3_saveDialogAnswer);
        }
        break;
    }
    case 1:
        if (x3_gSaveScreen->fileList.scrollLimit == x3_gSaveScreen->fileList.shownPosition) {
            x3_gSaveScreen->cardBusy = 0;
            if (x3_gSaveScreen->clearDataFound != 0) {
                x3_seVoiceStartDefault(9);
                x3_saveScreenSetMenuAndDraw(x3_saveBonusNoticeMenu, x3_saveBonusNoticeDraw);
            } else {
                x3_saveScreenShowSheet(x3_messageTextGet(0x33C), 1, x3_savePortMenuUpdate, x3_saveDialogAnswer);
            }
        }
        break;
    case 2:
        x3_gSaveScreen->cardBusy = 0;
        x3_saveScreenShowSheet(x3_saveScreenFormatText(x3_messageTextGet(0x28C), x3_gSaveScreen->port + 1, 0), 1,
                            x3_savePortMenuUpdate, x3_saveDialogAnswer);
        break;
    }
    x3_mcFileListScrollStep(&x3_gSaveScreen->fileList, 1);
}

struct McScreen *x3_gSaveScreen = 0;
u8 *x3_gSaveFileBuffer = 0;
char x3_gSaveIconEmptyTitleText[4] = {0};
const char *x3_gSaveImagePath = x3_gSaveIconPathTemplateText;
