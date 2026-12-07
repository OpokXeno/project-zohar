#include "common.h"

typedef signed char s8;

typedef int s32;

typedef float f32;

typedef unsigned char u8;

void x3_scratchBatchQueueClear(void);

/* Origin of the window being drawn and its display mode: the record at gWindowParams. */
typedef struct WindowParams {
    f32 originX;
    f32 originY;
    s32 displayMode;
} WindowParams;

extern WindowParams x3_gWindowParams[];

/* Stores the window origin and display mode in gWindowParams[0], after clearing the queued scratch batch callbacks. */
void x3_messageParamsSet(s32 displayMode, f32 originX, f32 originY) {
    extern void x3_scratchBatchQueueClear();
    f32 storedOriginX;
    f32 storedOriginY;
    s32 storedDisplayMode;

    storedDisplayMode = displayMode;
    storedOriginY = originY;
    storedOriginX = originX;
    x3_scratchBatchQueueClear();
    x3_gWindowParams[0].originX = storedOriginX;
    x3_gWindowParams[0].originY = storedOriginY;
    x3_gWindowParams[0].displayMode = storedDisplayMode;
}

extern s32 x3_gScratchBatchQueueCount;

/* Queues callback with its arg for the scratch batch run by scratchBatchRunCallbacks; a full queue (7 entries) drops
 * it. */
void x3_scratchBatchQueueCallback(void (*callback)(void), s32 queuedArg) {
    extern s32 x3_gScratchBatchQueueCount;
    extern unsigned int x3_gDeferredCallQueue[14];
    s32 queueIndex = x3_gScratchBatchQueueCount;

    if (queueIndex < 7) {
        x3_gScratchBatchQueueCount = queueIndex + 1;
        ((unsigned int *)x3_gDeferredCallQueue)[queueIndex * 2] = (unsigned int)callback;
        ((s32 *)x3_gDeferredCallQueue)[queueIndex * 2 + 1] = queuedArg;
    }
}

void x3_xglPacketScratchBegin();
void x3_xglPacketScratchGetBatch();
void x3_xglPacketScratchFlush();

/* Runs the queued callbacks in order inside one scratch batch, then empties the queue. */
void x3_scratchBatchRunCallbacks(void) {
    extern void x3_xglPacketScratchBegin(void);
    extern void x3_xglPacketScratchGetBatch(void **quadsOut, s32 **countOut);
    extern void x3_xglPacketScratchFlush(void);
    extern s32 x3_gScratchBatchQueueCount;
    extern unsigned int x3_gDeferredCallQueue[14];
    void *batchQuads;
    s32 *batchCount;
    s32 queuedIndex;
    void (*queuedCallback)(void *, s32 *, s32);
    s32 queuedArg;

    if (x3_gScratchBatchQueueCount != 0) {
        x3_xglPacketScratchBegin();
        x3_xglPacketScratchGetBatch(&batchQuads, &batchCount);
        for (queuedIndex = 0; queuedIndex < x3_gScratchBatchQueueCount; queuedIndex++) {
            queuedCallback = (void (*)(void *, s32 *, s32))((unsigned int *)x3_gDeferredCallQueue)[queuedIndex * 2];
            queuedArg = ((s32 *)x3_gDeferredCallQueue)[queuedIndex * 2 + 1];
            queuedCallback(batchQuads, batchCount, queuedArg);
        }
        x3_xglPacketScratchFlush();
        x3_gScratchBatchQueueCount = 0;
    }
}

extern f32 x3_gMessageDimAlpha;

/* Empties the queue of scratch batch callbacks (gScratchBatchQueueCount = 0). */
void x3_scratchBatchQueueClear(void) {
    x3_gScratchBatchQueueCount = 0;
}

void x3_messageFrameDraw(void);
extern unsigned char x3_gMessageDrawList[];
extern void (*gFrameUpdateHooks[])(void);
s32 x3_buttonPictureTableInit();
void x3_talkPartnerReset();
void x3_followSlotsClearAll();
void x3_messageNativesRegister();
void x3_messageBlockReset();
void x3_faceCacheClear();
void x3_eventPictureReset();
void x3_nameplateResetInactive();

/* Starts the message system for a place: resets the effects, follow slots, talk partner, text tags,
   draw list and face cache, registers the talk and extalk natives; clears the frame alpha and the minigame flag
   gMessageMinigameFlag, and installs messageFrameDraw as frame hook 0. */
void x3_messageSystemInit(void) {
    extern s8 x3_gMessageMinigameFlag;
    x3_messageBlockReset();
    x3_followSlotsClearAll();
    x3_talkPartnerReset();
    x3_buttonPictureTableInit();
    x3_nameplateResetInactive();
    x3_faceCacheClear();
    x3_eventPictureReset();
    x3_messageNativesRegister();
    memset(x3_gMessageDrawList, 0, 0xA0);
    x3_gMessageDimAlpha = 0.0f;
    x3_gMessageMinigameFlag = 0;
    gFrameUpdateHooks[0] = x3_messageFrameDraw;
}

void x3_messageSystemInit(void);

/* Runs messageSystemInit and then sets the minigame flag gMessageMinigameFlag (the message system then skips the talk
 * partner refresh). */
void x3_messageSystemBegin(void) {
    extern s8 x3_gMessageMinigameFlag;
    extern void x3_messageSystemInit();
    x3_messageSystemInit();
    x3_gMessageMinigameFlag = 1;
}

extern s32 x3_gGameLoopRuntimeStorage[];
void x3_keywordLabelsUpdate();
void x3_textStepCounterAdvance();
void x3_messageUpdateAll();

/* Per-frame update of the message system (the "Talk" profile): runs messageUpdateAll; unless bit 0x4000 of
   gGameLoopRuntimeStorage[0] is set, also advances the follow slots and the text step counter. */
void x3_messageSystemStep(void) {
    x3_messageUpdateAll();
    if (!(x3_gGameLoopRuntimeStorage[0] & 0x4000)) {
        x3_keywordLabelsUpdate();
        x3_textStepCounterAdvance();
    }
}

void x3_talkPartnerRefresh();
void x3_eventPictureDraw();
void x3_messageModeLabelDraw();
void x3_drawListSortByKey();
void x3_drawListRender();

/* Per-frame draw hook (gFrameUpdateHooks[0]): draws the event picture, sorts and renders the draw list, draws the
   message mode label, and refreshes the talk partner while the minigame flag is not set. */
void x3_messageFrameDraw(void) {
    extern u8 x3_gMessageMinigameFlag;
    x3_eventPictureDraw();
    x3_drawListSortByKey();
    x3_drawListRender();
    x3_messageModeLabelDraw();
    if (x3_gMessageMinigameFlag == 0) {
        x3_talkPartnerRefresh();
    }
}

s32 x3_fadeLayerAppend(s32, s32, f32);
s32 x3_gsMakeFrame();
s32 x3_xglPacketScratchAddQuad();

/* Draws the dark frame behind the first window that needs it through a scratch batch when gMessageDimAlpha is nonzero,
   then clears the alpha. */
void x3_dimFrameDraw(void) {
    extern f32 x3_gMessageDimAlpha;
    s32 frameBatchQuads;
    s32 frameBatchCount;
    s32 framePacket;

    if (x3_gMessageDimAlpha != 0.0f) {
        x3_xglPacketScratchBegin();
        x3_xglPacketScratchGetBatch(&frameBatchQuads, &frameBatchCount);
        framePacket = x3_gsMakeFrame(0);
        x3_xglPacketScratchAddQuad(0x4C, framePacket);
        x3_fadeLayerAppend(frameBatchQuads, frameBatchCount, x3_gMessageDimAlpha);
        x3_xglPacketScratchFlush();
        x3_gMessageDimAlpha = 0.0f;
    }
}

void x3_messageBlockShutdown();

/* Removes the frame hook, clears the message block and the next-window settings (messageBlockShutdown) and empties the
 * face cache. */
void x3_messageSystemShutdown(void) {
    gFrameUpdateHooks[0] = 0;
    x3_messageBlockShutdown();
    x3_faceCacheClear();
}

/* Puts an active window object (bit 0 of its first word) into the first free draw-list slot; a full list ignores it. */
void x3_drawListInsert(s32 *drawObject) {
    s32 firstFreeDrawSlot;

    firstFreeDrawSlot = 0;
    if (drawObject[0] & 1) {
        for (;;) {
            if (firstFreeDrawSlot >= 40) {
                return;
            }
            if (((s32 *)x3_gMessageDrawList)[firstFreeDrawSlot] == 0) {
                break;
            }
            firstFreeDrawSlot++;
        }
        ((s32 *)x3_gMessageDrawList)[firstFreeDrawSlot] = (s32)drawObject;
    }
}

/* Sets the alpha of the dark frame drawn by dimFrameDraw. */
void x3_messageFrameDimSet(f32 alpha) {
    extern f32 x3_gMessageDimAlpha;
    x3_gMessageDimAlpha = alpha;
}

extern unsigned char x3_gTalkPrintfBuffer[];
s32 x3_talkWindowStart();

/* Native helper behind a formatted message: formats the text into gTalkPrintfBuffer with sprintf (format,
   formatArg) and shows it in the talk window with talkWindowStart. */
s32 x3_talkWindowPrintf(s32 format, s32 formatArg) {
    sprintf(x3_gTalkPrintfBuffer, format, formatArg);
    return x3_talkWindowStart(x3_gTalkPrintfBuffer, 0, 0, 0);
}

void x3_itemNoticeBuild();

/* Shows the item notice in the top-left corner: passes the label text, the item name and the low byte of amount to
 * itemNoticeBuild. */
void x3_itemNotice(s32 label, s32 itemName, s32 amount) {
    x3_itemNoticeBuild(label, itemName, amount & 0xFF);
}

void x3_moneyNoticeBuild();

/* Shows the money notice: the body is one call to moneyNoticeBuild. */
void x3_moneyNotice(void) {
    x3_moneyNoticeBuild();
}

typedef struct SortEntry {
    u8 unk_00[0x30];
    f32 sortKey;
} SortEntry;

/* Sorts the draw list by sortKey, largest first (selection sort over the 40 slots).
 * kept apart: the SortEntry view of the slots decides the emitted order, not the s32 view. */
void x3_drawListSortByKey(void) {
    extern unsigned char x3_gMessageDrawList[];
    SortEntry *leadingEntry;
    SortEntry *laterEntry;
    SortEntry *swapEntry;
    s32 i;
    s32 k;

    for (i = 0; i < 39; i++) {
        leadingEntry = ((SortEntry **)x3_gMessageDrawList)[i];
        if (leadingEntry != 0) {
            for (k = i + 1; k < 40; k++) {
                laterEntry = ((SortEntry **)x3_gMessageDrawList)[k];
                if (laterEntry != 0 && leadingEntry->sortKey < laterEntry->sortKey) {
                    swapEntry = ((SortEntry **)x3_gMessageDrawList)[i];
                    ((SortEntry **)x3_gMessageDrawList)[i] = laterEntry;
                    ((SortEntry **)x3_gMessageDrawList)[k] = swapEntry;
                }
            }
        }
    }
}

/* Renders the draw list: kind 1 entries (text steps) go to textStepDrawIfVisible and kind 2 entries (selection boxes)
 * to selectBoxDrawEntry; the dark frame (dimFrameDraw) is drawn once before the first entry that needs it, then the
 * list is cleared. */
void x3_drawListRender(void) {
    extern unsigned char x3_gMessageDrawList[];
    extern void x3_xglFontFlush(void);
    extern void x3_balloonBatchPendingClear(void);
    extern void x3_fontTexturePrepare(void);
    extern void x3_balloonBatchFlushIfPending(void);
    extern void x3_dimFrameDraw(void);
    extern void x3_textStepDrawIfVisible(s32 * drawEntry);
    extern void x3_selectBoxDrawEntry(s32 * drawEntry);
    s32 *drawListSlots;
    s32 *drawEntry;
    s32 i;
    s32 dimFrameDrawn;
    s32 drawKind;

    dimFrameDrawn = 0;
    drawListSlots = (s32 *)x3_gMessageDrawList;
    x3_xglFontFlush();
    x3_balloonBatchPendingClear();
    if (drawListSlots[0] != 0) {
        x3_fontTexturePrepare();
    }
    for (i = 0; i < 40; i++) {
        drawEntry = (s32 *)drawListSlots[i];
        if (drawEntry != 0) {
            if (dimFrameDrawn == 0 && (drawEntry[1] != 1 || (drawEntry[17] & 1) == 0)) {
                x3_balloonBatchFlushIfPending();
                dimFrameDrawn = 1;
                x3_dimFrameDraw();
            }
            drawKind = drawEntry[1];
            switch (drawKind) {
            case 1: x3_textStepDrawIfVisible(drawEntry); break;
            case 2: x3_selectBoxDrawEntry(drawEntry); break;
            }
            x3_xglFontFlush();
        }
    }
    x3_balloonBatchFlushIfPending();
    x3_dimFrameDraw();
    memset(x3_gMessageDrawList, 0, 160);
}

/* .data, .sdata: scaffold items of this file, in address order. */
unsigned int x3_gDeferredCallQueue[14] = {0};

unsigned char x3_gMessageDrawList[168] = {0};

s32 x3_gScratchBatchQueueCount = 0;

s32 x3_gMessageControlUnusedWord = 0;

u8 x3_gTextDefaults = 4;

s8 x3_gMessageMinigameFlag = 0;

f32 x3_gMessageDimAlpha = 0.0f;

/* .bss, autobss: the uninitialized data of this file, in address order. */
unsigned char x3_gTalkPrintfBuffer[72];
