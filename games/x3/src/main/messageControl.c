#include "common.h"
#include "main/gameLoop.h"
#include "main/messageControl.h"
#include "main/messageRuntime.h"
#include "main/textStep.h"
#include "main/buttonPicture.h"
#include "main/xgl_font.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "main/gs_packet_setup.h"
#include "x3_frame.h"
#include "zohar/zstep.h"

/* Port: the original queued a function and an argument word for a scratch packet batch (xglPacketScratchBegin, the
 * batch pointers, xglPacketScratchFlush). The packet batch is gone. A queued call draws through the 2D interface when
 * the queue runs, in queue order, and takes a pointer where the original took a word. */

void x3_scratchBatchQueueClear(void);

WindowParams x3_gWindowParams[1];

/* Stores the window origin and display mode in gWindowParams[0], after clearing the queued deferred calls. */
void x3_messageParamsSet(s32 displayMode, f32 originX, f32 originY) {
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

#define DEFERRED_CALL_COUNT 7

typedef struct DeferredCallEntry {
    X3DeferredCall callback;
    void *arg;
} DeferredCallEntry;

static DeferredCallEntry sDeferredCallQueue[DEFERRED_CALL_COUNT];
static s32 sDeferredCallCount;

/* Queues callback with its arg for the end of the window being drawn. A full queue (7 entries) drops it. */
void x3_scratchBatchQueueCallback(X3DeferredCall callback, void *arg) {
    s32 queueIndex = sDeferredCallCount;

    if (queueIndex < DEFERRED_CALL_COUNT) {
        sDeferredCallCount = queueIndex + 1;
        sDeferredCallQueue[queueIndex].callback = callback;
        sDeferredCallQueue[queueIndex].arg = arg;
    }
}

/* Runs the queued calls in order, then empties the queue. */
void x3_scratchBatchRunCallbacks(void) {
    s32 queuedIndex;

    if (sDeferredCallCount != 0) {
        for (queuedIndex = 0; queuedIndex < sDeferredCallCount; queuedIndex++) {
            sDeferredCallQueue[queuedIndex].callback(sDeferredCallQueue[queuedIndex].arg);
        }
        sDeferredCallCount = 0;
    }
}

extern f32 x3_gMessageDimAlpha;

/* Empties the queue of deferred calls. */
void x3_scratchBatchQueueClear(void) {
    sDeferredCallCount = 0;
}

/* Bit 0x4000 of the game loop's flags (LOOP_FLAG_START_MENU_OPEN) holds the windows while the pause menu is open. */
#define GAME_LOOP_FLAGS (x3_gGameLoopRuntimeStorage.loopFlags)

void x3_messageFrameDraw(XglPacket *packet);
/* Draw list of the message windows: 40 entries, each a text step or a selection box. */
#define DRAW_LIST_COUNT 40
static void *sMessageDrawList[DRAW_LIST_COUNT];
/* PORT: sorted snapshot of the draw list and dim alpha from the logic frame for high-FPS draw runs. */
static void *sDrawListSnapshot[DRAW_LIST_COUNT];
static s32 sDrawListSnapshotCount;
static uint64_t sDrawListSnapshotLogic = ~(uint64_t)0;
static f32 sMessageDimAlphaPrev;
static f32 sMessageDimAlphaCurr;
/* The hook slot of the message windows: slot X3_RENDER_HOOK_FRAME_UPDATE of the final packet callbacks (the original
 * named it gFrameUpdateHooks). */
#define gFrameUpdateHook (x3_gRenderStateBlock.finalPacketCallbacks[X3_RENDER_HOOK_FRAME_UPDATE])
void x3_talkPartnerReset(void);
void x3_followSlotsClearAll(void);
void x3_messageBlockReset(void);
void x3_faceCacheClear(void);
void x3_eventPictureReset(void);
void x3_nameplateResetInactive(void);

/* Starts the message system for a place: resets the effects, follow slots, talk partner, text tags,
   draw list and face cache, registers the talk and extalk natives; clears the frame alpha and the minigame flag
   gMessageMinigameFlag, and installs messageFrameDraw as the frame update hook. */
void x3_messageSystemInit(void) {
    x3_messageBlockReset();
    x3_followSlotsClearAll();
    x3_talkPartnerReset();
    x3_buttonPictureTableInit();
    x3_nameplateResetInactive();
    x3_faceCacheClear();
    x3_eventPictureReset();
    x3_messageNativesRegister();
    memset(sMessageDrawList, 0, sizeof(sMessageDrawList));
    memset(sDrawListSnapshot, 0, sizeof(sDrawListSnapshot));
    sDrawListSnapshotCount = 0;
    sDrawListSnapshotLogic = ~(uint64_t)0;
    sMessageDimAlphaPrev = 0.0f;
    sMessageDimAlphaCurr = 0.0f;
    x3_textStepShowReset();
    x3_gMessageDimAlpha = 0.0f;
    x3_gMessageMinigameFlag = 0;
    gFrameUpdateHook = x3_messageFrameDraw;
}

/* Runs messageSystemInit and then sets the minigame flag gMessageMinigameFlag (the message system then skips the talk
 * partner refresh). */
void x3_messageSystemBegin(void) {
    x3_messageSystemInit();
    x3_gMessageMinigameFlag = 1;
}

void x3_keywordLabelsUpdate(void);

/* Per-frame update of the message system (the "Talk" profile): runs messageUpdateAll; unless bit 0x4000 of
   gGameLoopRuntimeStorage[0] is set, also advances the follow slots and the text step counter. */
void x3_messageSystemStep(void) {
    x3_messageUpdateAll();
    if (!(GAME_LOOP_FLAGS & 0x4000)) {
        x3_keywordLabelsUpdate();
        x3_textStepCounterAdvance();
    }
}

void x3_talkPartnerRefresh(void);
void x3_eventPictureDraw(void);
void x3_messageModeLabelDraw(void);
void x3_drawListSortByKey(void);
void x3_drawListRender(void);

/* Per-frame draw hook (the frame update hook): draws the event picture, sorts and renders the draw list, draws the
   message mode label, and refreshes the talk partner while the minigame flag is not set. */
void x3_messageFrameDraw(XglPacket *packet) {
    (void)packet;
    x3_eventPictureDraw();
    if (!x3_StepDrawRun) {
        x3_drawListSortByKey();
    }
    x3_drawListRender();
    x3_messageModeLabelDraw();
    if (!x3_StepDrawRun && x3_gMessageMinigameFlag == 0) {
        x3_talkPartnerRefresh();
    }
}

/* The darkening of the whole picture behind the first window that needs it (windowFrame.c). The fade covers the whole
 * picture, wide pictures included. */
void x3_fadeLayerAppend(f32 fadeAmount);

static void dimFrameDrawShown(f32 *dimAlpha) {
    if (*dimAlpha != 0.0f) {
        x3_fadeLayerAppend(*dimAlpha);
        *dimAlpha = 0.0f;
    }
}

/* Draws the dark frame behind the first window that needs it when gMessageDimAlpha is nonzero, then clears the alpha.
 * The original selected the frame page of the packet batch (gsMakeFrame(0)) before the fade layer: the fade now draws
 * into the frame being built. */
void x3_dimFrameDraw(void) {
    if (x3_gMessageDimAlpha != 0.0f) {
        x3_fadeLayerAppend(x3_gMessageDimAlpha);
        x3_gMessageDimAlpha = 0.0f;
    }
}

void x3_messageBlockShutdown(void);

/* Removes the frame hook, clears the message block and the next-window settings (messageBlockShutdown) and empties the
 * face cache. */
void x3_messageSystemShutdown(void) {
    gFrameUpdateHook = 0;
    sDrawListSnapshotCount = 0;
    sDrawListSnapshotLogic = ~(uint64_t)0;
    sMessageDimAlphaPrev = 0.0f;
    sMessageDimAlphaCurr = 0.0f;
    x3_textStepShowReset();
    x3_messageBlockShutdown();
    x3_faceCacheClear();
}

/* Puts an active draw list entry (bit 0 of its first word) into the first free draw-list slot; a full list ignores it.
 */
void x3_drawListInsert(void *drawObject) {
    s32 firstFreeDrawSlot;

    firstFreeDrawSlot = 0;
    if (((TextStepHead *)drawObject)->flags & 1) {
        for (;;) {
            if (firstFreeDrawSlot >= DRAW_LIST_COUNT) {
                return;
            }
            if (sMessageDrawList[firstFreeDrawSlot] == 0) {
                break;
            }
            firstFreeDrawSlot++;
        }
        sMessageDrawList[firstFreeDrawSlot] = drawObject;
    }
}

f32 x3_gMessageDimAlpha = 0.0f;

/* Sets the alpha of the dark frame drawn by dimFrameDraw. */
void x3_messageFrameDimSet(f32 alpha) {
    x3_gMessageDimAlpha = alpha;
}

/* Native helper behind a formatted message: formats the text into the talk buffer with snprintf (format,
 * formatArg) and shows it in the talk window with talkWindowStart. */
static char sTalkPrintfBuffer[256];

s32 x3_talkWindowPrintf(const char *format, s32 formatArg) {
    /* The original buffer held 72 bytes and sprintf could run past it. */
    snprintf(sTalkPrintfBuffer, sizeof(sTalkPrintfBuffer), format, formatArg);
    return x3_talkWindowStart(sTalkPrintfBuffer, 0, 0, 0);
}

void x3_itemNoticeBuild(const char *label, const char *itemName, u8 amount);

/* Shows the item notice in the top-left corner: passes the label text, the item name and the low byte of amount to
 * itemNoticeBuild. */
void x3_itemNotice(const char *label, const char *itemName, s32 amount) {
    x3_itemNoticeBuild(label, itemName, amount & 0xFF);
}

void x3_moneyNoticeBuild(const char *label, s32 amount);

/* Shows the money notice: the body is one call to moneyNoticeBuild. */
void x3_moneyNotice(const char *label, s32 amount) {
    x3_moneyNoticeBuild(label, amount);
}

/* Sorts the draw list by sortKey, largest first (selection sort over the 40 slots). */
void x3_drawListSortByKey(void) {
    TextStepHead *leadingEntry;
    TextStepHead *laterEntry;
    TextStepHead *swapEntry;
    s32 i;
    s32 k;

    for (i = 0; i < DRAW_LIST_COUNT - 1; i++) {
        leadingEntry = sMessageDrawList[i];
        if (leadingEntry != 0) {
            for (k = i + 1; k < DRAW_LIST_COUNT; k++) {
                laterEntry = sMessageDrawList[k];
                if (laterEntry != 0 && leadingEntry->sortKey < laterEntry->sortKey) {
                    swapEntry = sMessageDrawList[i];
                    sMessageDrawList[i] = laterEntry;
                    sMessageDrawList[k] = swapEntry;
                }
            }
        }
    }
}

void x3_balloonBatchPendingClear(void);
s32 x3_fontTexturePrepare(void);
void x3_balloonBatchFlushIfPending(void);
void x3_selectBoxDrawEntry(void *drawEntry);

/* Renders the draw list: kind 1 entries (text steps) go to textStepDrawIfVisible and kind 2 entries (selection boxes)
 * to selectBoxDrawEntry; the dark frame (dimFrameDraw) is drawn once before the first entry that needs it, then the
 * list is cleared. */
void x3_drawListRender(void) {
    const uint64_t logic = x3_xglStepPictureLogicFrame();
    TextStepHead *drawEntry;
    s32 i;
    s32 dimFrameDrawn;
    f32 dimAlpha;

    dimFrameDrawn = 0;
    if (x3_StepDrawRun) {
        x3_frame_keep_replay(X3_KEEP_MSG_TEXT);
    } else {
        x3_frame_keep_begin();
        x3_xglFontFlush();
        x3_frame_keep_end(X3_KEEP_MSG_TEXT);
    }
    x3_balloonBatchPendingClear();
    if (!x3_StepDrawRun) {
        sDrawListSnapshotCount = 0;
        for (i = 0; i < DRAW_LIST_COUNT; i++) {
            if (sMessageDrawList[i] != 0) {
                sDrawListSnapshot[sDrawListSnapshotCount++] = sMessageDrawList[i];
            }
        }
        if (sDrawListSnapshotLogic != ~(uint64_t)0 && sDrawListSnapshotLogic + 1 == logic) {
            sMessageDimAlphaPrev = sMessageDimAlphaCurr;
        } else {
            sMessageDimAlphaPrev = x3_gMessageDimAlpha;
        }
        sMessageDimAlphaCurr = x3_gMessageDimAlpha;
        sDrawListSnapshotLogic = logic;
    } else if (sDrawListSnapshotLogic != logic) {
        return;
    }
    dimAlpha = sMessageDimAlphaCurr;
    if (zstep_active() && x3_StepShown < 1.0f) {
        dimAlpha = sMessageDimAlphaPrev + (sMessageDimAlphaCurr - sMessageDimAlphaPrev) * x3_StepShown;
    }
    if (sDrawListSnapshotCount > 0) {
        x3_fontTexturePrepare();
    }
    for (i = 0; i < sDrawListSnapshotCount; i++) {
        drawEntry = sDrawListSnapshot[i];
        if (drawEntry != 0) {
            if (dimFrameDrawn == 0 && (drawEntry->drawKind != 1 || (((TextStep *)drawEntry)->textFlags & 1) == 0)) {
                x3_balloonBatchFlushIfPending();
                dimFrameDrawn = 1;
                dimFrameDrawShown(&dimAlpha);
            }
            switch (drawEntry->drawKind) {
            case 1:
                x3_textStepShowBegin((TextStep *)drawEntry, x3_StepShown);
                x3_npcBalloonShowBegin((TextStep *)drawEntry, x3_StepShown);
                x3_textStepDrawIfVisible((TextStep *)drawEntry);
                x3_xglFontFlush();
                /* Port: the balloon's text has been drawn into the work page by the flush above, so the balloon is
                 * pasted now. The original pasted it when the next balloon began or at the end, and the draws of a
                 * window between them set the picture as the target themselves. */
                x3_balloonBatchFlushIfPending();
                x3_npcBalloonShowEnd();
                x3_textStepShowEnd();
                break;
            case 2:
                x3_selectBoxDrawEntry(drawEntry);
                x3_xglFontFlush();
                x3_balloonBatchFlushIfPending();
                break;
            default:
                x3_xglFontFlush();
                x3_balloonBatchFlushIfPending();
                break;
            }
        }
    }
    x3_balloonBatchFlushIfPending();
    dimFrameDrawShown(&dimAlpha);
    if (!x3_StepDrawRun) {
        x3_gMessageDimAlpha = 0.0f;
        memset(sMessageDrawList, 0, sizeof(sMessageDrawList));
    }
}

/* The default text speed and the minigame flag, the data the text steps read. */
u8 x3_gTextDefaults = 4;

u8 x3_gMessageMinigameFlag = 0;
