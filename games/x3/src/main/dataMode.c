#include "common.h"
#include "main/helpLine.h"
#include "main/keyGuide.h"
typedef signed char s8;

typedef unsigned char u8;

typedef int s32;

#include "main/xc_decode.h"
#include "main/xgl_render.h"
#include "main/sound_driver.h"
#include "main/njString.h"
#include "main/fontQueue.h"
#include "main/menuStatusWindows.h"
#include "main/xglCdReadQueue.h"
#include "main/messageRuntime.h"
#include "main/mcSaveImage.h"

extern u8 *x3_gRenderCallback;
extern s8 x3_gVsyncsPerFrame;
s32 x3_dataModeStateMachine();
void x3_dataModeEnter(void);
void x3_dataModeLeave(void);
extern unsigned char x3_battleHudBenchOpen[];

/* Runs the Data mode like dataModeRun (entry from the debug menu) and returns 0; a nonzero step result points
 * gRenderCallback at battleHudBenchOpen instead. */
s32 x3_dataModeRunFromDebugMenu(void) {
    s32 guardedStepResult;
    s32 savedFlag;

    savedFlag = x3_gVsyncsPerFrame;
    x3_gVsyncsPerFrame = 1;
    x3_dataModeEnter();
    guardedStepResult = x3_dataModeStateMachine();
    x3_dataModeLeave();
    if (guardedStepResult != 0) {
        guardedStepResult = 0;
        x3_gRenderCallback = x3_battleHudBenchOpen;
    }
    x3_gVsyncsPerFrame = savedFlag;
    return guardedStepResult;
}

extern unsigned char x3_stateKeyTableRoot[];
void x3_xcBlockClear(void *block);

/* Loads the state key table (XC load key 0x0900000A) into stateKeyTableRoot and waits for the queue to drain. */
void x3_tableSubmitRequest(void) {
    XcLoadCommand packet;

    x3_xcBlockClear(&packet);
    packet.key = 0x0900000A;
    packet.buffer = x3_stateKeyTableRoot;
    x3_xcLoadFile(&packet);
    x3_xglCdWaitQueueDrain(0, 0, 0);
}

s32 x3_tableGetWord(u8 *table, s32 offset);
s32 x3_tableResolveEntry(u8 *table, s32 offset);

/* Looks up slotKey in the slot key table, whose offset is word 0x19 of stateKeyTableRoot. */
s32 x3_stateSlotKeyLookup(s32 slotKey) {
    s32 slotKeyTableOffset;
    slotKeyTableOffset = x3_tableGetWord(x3_stateKeyTableRoot, 0x19);
    return x3_tableResolveEntry(&x3_stateKeyTableRoot[slotKeyTableOffset], slotKey);
}

/* Looks up key of group groupId in the group key table (word 1 of stateKeyTableRoot, 8 bytes per group). */
s32 x3_groupKeyLookup(s32 groupId, s32 key) {
    s32 groupKeyTableOffset;
    groupKeyTableOffset = x3_tableGetWord(x3_stateKeyTableRoot, 1);
    return x3_tableResolveEntry(&x3_stateKeyTableRoot[groupKeyTableOffset], key + (groupId * 8));
}

/* Returns the second word (+4) of the key record of group groupId. */
s32 x3_groupKeySecondWordGet(s32 groupId) {
    s32 groupKeyTableOffset;
    groupKeyTableOffset = x3_tableGetWord(x3_stateKeyTableRoot, 1);
    return x3_tableGetWord(&x3_stateKeyTableRoot[groupKeyTableOffset], (groupId * 8) + 4);
}

/* Returns the key of member 0 or 1 of the group pair groupId (table word 3, 4 bytes per group); 0 for any other member.
 */
s32 x3_groupPairKeyValueGet(s32 groupId, s32 pairMember) {
    u8 *groupPairKeyTable;

    groupPairKeyTable = &x3_stateKeyTableRoot[x3_tableGetWord(x3_stateKeyTableRoot, 3)];
    if (pairMember == 0) {
        return x3_tableResolveEntry(groupPairKeyTable, (groupId * 4) + 1);
    }
    if (pairMember == 1) {
        return x3_tableResolveEntry(groupPairKeyTable, (groupId * 4) + 3);
    }
    return 0;
}

/* Returns the auxiliary word (+2) of the group pair record of groupId (table word 3). */
s32 x3_groupPairKeyAuxWordGet(s32 groupId) {
    s32 groupPairKeyTableOffset;
    groupPairKeyTableOffset = x3_tableGetWord(x3_stateKeyTableRoot, 3);
    return x3_tableGetWord(&x3_stateKeyTableRoot[groupPairKeyTableOffset], (groupId * 4) + 2);
}

/* Fills slotAttributes[1..7] with the keys and words of slot slotNumber of group groupId (8 bytes per slot). */
void x3_groupSlotKeyRecordFill(s32 *slotAttributes, s32 groupId, s32 slotNumber) {
    s32 slotKeyOffset;
    u8 *groupSlotKeyTable;

    groupSlotKeyTable = &x3_stateKeyTableRoot[x3_tableGetWord(x3_stateKeyTableRoot, (groupId * 2) + 1)];
    slotKeyOffset = slotNumber * 8;
    slotAttributes[1] = x3_tableResolveEntry(groupSlotKeyTable, slotKeyOffset + 1);
    slotAttributes[2] = x3_tableResolveEntry(groupSlotKeyTable, slotKeyOffset + 2);
    slotAttributes[3] = x3_tableGetWord(groupSlotKeyTable, slotKeyOffset + 3);
    slotAttributes[4] = x3_tableGetWord(groupSlotKeyTable, slotKeyOffset + 4);
    slotAttributes[5] = x3_tableGetWord(groupSlotKeyTable, slotKeyOffset + 5);
    slotAttributes[6] = x3_tableGetWord(groupSlotKeyTable, slotKeyOffset + 6);
    slotAttributes[7] = x3_tableGetWord(groupSlotKeyTable, slotKeyOffset + 7);
}


typedef struct ListCursor {
    /* 0x00 */ s32 unk_00;
    /* 0x04 */ s32 position;
    /* 0x08 */ s32 lastItemIndex;
    /* 0x0C */ s32 windowStart;
    /* 0x10 */ s32 cursorRow;
    /* 0x14 */ s32 lastRowIndex;
    /* 0x18 */ s32 positionSaved;
    /* 0x1C */ s32 flag_a;
    /* 0x20 */ s32 flag_b;
    /* 0x24 */ s8 flag_c;
} ListCursor;

typedef struct DataModeStringSlot {
    u8 bytes[0x100];
} DataModeStringSlot;

typedef struct MemoryCodeEventBlock {
    u8 unk_00[0x28];
    ListCursor eventCursor; /* 0x28 */
    ListCursor sceneCursor; /* 0x50 */
    u8 unk_78[0xA80 - 0x78];
    DataModeStringSlot names[5]; /* 0xA80 */
    u8 rows[14][0x100];          /* 0xF80 */
    s32 peakRowWidth;            /* 0x1D80: widest row */
    s32 previousReady;           /* 0x1D84 */
    s32 slots[20];               /* 0x1D88 */
    u8 unk_1DD8[0x1DE0 - 0x1DD8];
    u8 statusA[0x100];
    u8 statusB[0x100];
    s32 stateA; /* 0x1FE0 */
    s32 stateB; /* 0x1FE4 */
    s32 unk_1FE8;
    s32 unk_1FEC;
    short seedFirst;  /* 0x1FF0 */
    short seedSecond; /* 0x1FF2 */
    u8 unk_1FF4;
    s8 groupByte; /* 0x1FF5 */
    s8 slotCount; /* 0x1FF6 */
    s8 ordinal;   /* 0x1FF7 */
    s8 unk_1FF8;
    s8 unk_1FF9;
    s8 ctlA; /* 0x1FFA */
    s8 ctlB; /* 0x1FFB */
} MemoryCodeEventBlock;

extern unsigned char x3_gMemoryCodeEventBlockSet[];

#define MEMORY_CODE_EVENT_BLOCK ((MemoryCodeEventBlock *)((u8 *)&x3_gMemoryCodeEventBlockSet))

/*
 * Walks the 0x20-byte records of group groupId; each record starts with the "EVE" tag.
 * For every record it stores the running ordinal of the slots that hit into MEMORY_CODE_EVENT_BLOCK->slots.
 */
void x3_memoryCodeBuildEvents(s32 groupId) {
    MemoryCodeEventBlock *block;
    u8 *record;
    u8 *cursor;
    s32 recordOffset;
    s32 recordIndex;
    s32 hitCount;
    s32 slotKeyBase;
    s32 secondHit;

    recordIndex = 0;
    hitCount = 0;
    recordOffset = x3_tableGetWord(x3_stateKeyTableRoot, groupId * 2 + 1);
    MEMORY_CODE_EVENT_BLOCK->slotCount = 0;
    record = &x3_stateKeyTableRoot[recordOffset];
    MEMORY_CODE_EVENT_BLOCK->ordinal = 0;
    memset(MEMORY_CODE_EVENT_BLOCK->slots, -1, 0x50);
    if ((s8)record[0] == 0x45 && (s8)record[1] == 0x56 && (s8)record[2] == 0x45) {
        cursor = record;
        for (;;) {
            slotKeyBase = recordIndex * 8;
            recordIndex++;
            if (x3_tableResolveEntry(record, slotKeyBase + 1)) {
                MEMORY_CODE_EVENT_BLOCK->slots[hitCount] = MEMORY_CODE_EVENT_BLOCK->ordinal;
                hitCount++;
                MEMORY_CODE_EVENT_BLOCK->slotCount++;
            }
            block = MEMORY_CODE_EVENT_BLOCK;
            secondHit = x3_tableResolveEntry(record, slotKeyBase + 2);
            if (secondHit) {
                block->ordinal++;
            }
            cursor += 0x20;
            if (!((s8)cursor[0] == 0x45 && (s8)cursor[1] == 0x56 && (s8)cursor[2] == 0x45)) {
                break;
            }
        }
    }
    MEMORY_CODE_EVENT_BLOCK->slots[hitCount] = MEMORY_CODE_EVENT_BLOCK->ordinal;
}

/* State block of the Data mode (gDataModeScreen); only the offsets read or written by the routines below are named. */
typedef struct DataModeState {
    s32 jpegSource;      /* 0x00 */
    s32 jpegDestination; /* 0x04 */
    s32 keyGuideMask0;   /* 0x08 */
    s32 keyGuideText0;   /* 0x0C */
    s32 keyGuideMask1;   /* 0x10 */
    s32 keyGuideText1;   /* 0x14 */
    s32 keyGuideMask2;   /* 0x18 */
    s32 keyGuideText2;   /* 0x1C */
    s32 keyGuideMask3;   /* 0x20 */
    s32 keyGuideText3;   /* 0x24 */
    s32 keyGuideMask4;   /* 0x28 */
    s32 keyGuideText4;   /* 0x2C */
    s32 keyGuideMask5;   /* 0x30 */
    s32 keyGuideText5;   /* 0x34 */
    s32 keyGuideMask6;   /* 0x38 */
    s32 keyGuideText6;   /* 0x3C */
    s32 keyGuideMask7;   /* 0x40 */
    s32 keyGuideText7;   /* 0x44 */
    s32 keyGuideMask8;   /* 0x48 */
    s32 keyGuideText8;   /* 0x4C */
    s32 keyGuideMask9;   /* 0x50 */
    s32 keyGuideText9;   /* 0x54 */
    s32 keyGuideMask10;  /* 0x58 */
    s32 keyGuideText10;  /* 0x5C */
    s32 keyGuideMask11;  /* 0x60 */
    s32 keyGuideText11;  /* 0x64 */
    s32 keyGuideMask12;  /* 0x68 */
    s32 keyGuideText12;  /* 0x6C */
    s32 keyGuideMask13;  /* 0x70 */
    s32 keyGuideText13;  /* 0x74 */
    u8 unk_78[0x348];
    s32 fadeInFrame; /* 0x3C0 */
    s32 progressValue;
    s32 (*frameCallback)();     /* 0x3C8 */
    void (*drawCallback)(void); /* 0x3CC */
    s32 sheetIndex;             /* 0x3D0 */
    s32 groupOneKeyOneLookup;   /* 0x3D4 */
    s32 stateIndex;
    s32 modelViewerHelpShown;
    s32 unk_3E0;
    s32 unk_3E4;
    s32 unk_3E8;
    s32 unk_3EC;
    s32 unk_3F0;
    s32 unk_3F4;
    s32 unk_3F8;
    s32 unk_3FC;
    s32 unk_400;
    s32 swimsuitAllowed;
    s32 swimsuitOn;
    s32 swimsuitShown;
    s32 discCheck; /* 0x410 */
    s32 discCheckPrevious;
    s8 eventScreenPhase; /* 0x418 */
    u8 unk_419[0x2];
    s8 frameCallbackFlag; /* 0x41B */
    u8 unk_41C[0x4];
} DataModeState;

extern DataModeState x3_gDataModeScreen;
void x3_memoryCodeCountUnlockedEvents();

/*
 * Re-filters the pending slots of the current group against slotKeyLimit and counts the ones that pass.
 */
void x3_memoryCodeCountUnlockedEvents(void) {
    s32 slotAttributes[8];
    s32 slotIndex;
    s32 pendingSlotCount;

    pendingSlotCount = (s8)MEMORY_CODE_EVENT_BLOCK->slotCount;
    MEMORY_CODE_EVENT_BLOCK->slotCount = 0;
    for (slotIndex = 1; slotIndex < pendingSlotCount + 1; slotIndex++) {
        x3_groupSlotKeyRecordFill(slotAttributes, MEMORY_CODE_EVENT_BLOCK->groupByte + 2,
                               MEMORY_CODE_EVENT_BLOCK->slots[slotIndex] - 1);
        if (x3_gDataModeScreen.progressValue >= slotAttributes[6]) {
            MEMORY_CODE_EVENT_BLOCK->slotCount++;
        }
    }
}

/* Runs one Data mode step with gVsyncsPerFrame forced to 1, then restores the previous value. */
void x3_dataModeRun(void) {
    s32 savedFlag;

    savedFlag = x3_gVsyncsPerFrame;
    x3_gVsyncsPerFrame = 1;
    x3_dataModeEnter();
    x3_dataModeStateMachine();
    x3_dataModeLeave();
    x3_gVsyncsPerFrame = savedFlag;
}

void x3_clearSaveTables(void);
void x3_Game(void);
void x3_dataModeRebuild(void);
s32 x3_jpegBuffersRelease(void);
void x3_memoryCodeEventScreenInit(void);
s32 x3_tuSceneSetupPoll(void);
s32 x3_dataModeSwimsuitAllowed(void);
s32 x3_storyProgressOrClearGet(void);
void x3_narrEvPlayEpisode(s32 episode);
void x3_saveScreenRun(s32 mode);
void x3_xglPadSetRepeat();
void x3_xglRenderLockClear(void);
void *x3_xglStudioGetActiveCamera(void);
void x3_xglSleep(void);
void x3_dataModeDraw(void);
void x3_allocateBuffers(void);
extern u8 x3_gRenderStateBlock[];
extern void (*gGameLoopCallbacks[])(void);
extern u8 x3_gGameLoopRuntimeStorage[];
extern unsigned char x3_gModelViewerSeenFlags[256];
extern char x3_gDataModeSheetName[];
s8 x3_runFrameCallbackAndGetFlag(void);

/*
 * State machine of the Data mode: runs the handler of (&gDataModeScreen)->stateIndex, repeating until
 * frameCallbackFlag is set, and returns that flag.
 */
s32 x3_dataModeStateMachine(void) {
    DataModeState *state;
    s8 frameFlag;
    s8 frameFlagByte;

    StateSaveImage *placement = &x3_gSaveImage.savedState;

    do {
        switch ((&x3_gDataModeScreen)->stateIndex - 1) {
        case 2: {
            DataModeState *state = (&x3_gDataModeScreen);
            x3_jpegBuffersRelease();
            x3_xglCdWaitQueueDrain(3, 0, 0);
            x3_gVsyncsPerFrame = 2;
            x3_Game();
            x3_gVsyncsPerFrame = 1;
            x3_xglRenderLockClear();
            *(s32 *)((u8 *)x3_xglStudioGetActiveCamera() + 4) = 4;
            state->stateIndex = 2;
            x3_dataModeRebuild();
            x3_allocateBuffers();
            state->stateIndex = 2;
            state->frameCallback = x3_memoryCodeEventScreenInit;
            x3_helpLineSetText(x3_gDataModeSheetName);
            x3_helpLineUpdate();
            state->frameCallback();
            x3_xglPadSetRepeat(0, 0xF00C, 0xA, 3);
            break;
        }
        case 0: {
            DataModeState *state = (&x3_gDataModeScreen);
            x3_clearSaveTables();
            *(s32 *)x3_gGameLoopRuntimeStorage = 0;
            memset(x3_gModelViewerSeenFlags, 0, 0x100);
            x3_saveScreenRun(1);
            frameFlagByte = *(s8 *)((u8 *)state + 0x41C);
            if (frameFlagByte == 1) {
                state->frameCallbackFlag = frameFlagByte;
            } else if (frameFlagByte >= 0) {
                s32 masterFlagValue = x3_storyProgressOrClearGet();
                state->progressValue = masterFlagValue;
                state->stateIndex = 2;
                gGameLoopCallbacks[0] = x3_dataModeDraw;
            } else {
                x3_dataModeRebuild();
                x3_xglPadSetRepeat(0, 0xF00C, 0xA, 3);
                x3_stateRestore(placement);
                x3_xglMcImageUnpack();
                state->swimsuitAllowed = x3_dataModeSwimsuitAllowed();
                {
                    s32 masterFlagValue = x3_storyProgressOrClearGet();
                    state->progressValue = masterFlagValue;
                    state->stateIndex = 2;
                    gGameLoopCallbacks[0] = x3_dataModeDraw;
                }
            }
            break;
        }
        case 3: {
            void **callbackBlock = (void **)x3_gRenderStateBlock;
            callbackBlock[17] = 0;
            x3_narrEvPlayEpisode(0);
            callbackBlock[17] = (void *)x3_dataModeDraw;
            x3_dataModeRebuild();
            (&x3_gDataModeScreen)->stateIndex = 2;
            x3_xglPadSetRepeat(0, 0xF00C, 0xA, 3);
            /*
             * Polls pad bits 0x40 and 0x10: each one starts the scene setup (dataModeRebuild, frame callback
             * dataMenuInit) and sets gSceneSetupDone, which is returned.
             */
            if (x3_tuSceneSetupPoll() == 0) {
                x3_xglSleep();
            }
            break;
        }
        case 4: {
            void **callbackBlock = (void **)x3_gRenderStateBlock;
            callbackBlock[17] = 0;
            x3_narrEvPlayEpisode(1);
            callbackBlock[17] = (void *)x3_dataModeDraw;
            x3_dataModeRebuild();
            (&x3_gDataModeScreen)->stateIndex = 2;
            x3_xglPadSetRepeat(0, 0xF00C, 0xA, 3);
            if (x3_tuSceneSetupPoll() == 0) {
                x3_xglSleep();
            }
            break;
        }
        case 5: {
            void **callbackBlock = (void **)x3_gRenderStateBlock;
            callbackBlock[17] = 0;
            x3_narrEvPlayEpisode(3);
            callbackBlock[17] = (void *)x3_dataModeDraw;
            (&x3_gDataModeScreen)->stateIndex = 2;
            x3_xglPadSetRepeat(0, 0xF00C, 0xA, 3);
            if (x3_tuSceneSetupPoll() == 0) {
                x3_xglSleep();
            }
            break;
        }
        case 1:
        default:
            x3_runFrameCallbackAndGetFlag();
            x3_xglSleep();
            break;
        }
        frameFlag = (&x3_gDataModeScreen)->frameCallbackFlag;
    } while (frameFlag == 0);
    return frameFlag;
}

void x3_xglRenderClearFrame(void);
void x3_initStateTable(void);
void x3_dataMenuInit(void);
void x3_dataModeKeyGuideSet(s32 sheetIndex);
void x3_sineWavesReset(void);
void x3_xcLoadTablesReset();
void x3_poolInit();
void x3_xglCdReadQueueClear();

/*
 * Rebuilds the Data mode state: pads, render, CD queue, state table, sine waves and the frame callback.
 */
void x3_dataModeRebuild(void) {
    x3_gVsyncsPerFrame = 1;
    x3_xglPadInitial();
    x3_menuPadReset();
    x3_xglRenderClearFrame();
    x3_gEnvFlags.color.red = 0;
    x3_gEnvFlags.color.green = 0;
    x3_gEnvFlags.color.blue = 0;
    x3_gEnvFlags.color.alpha = 0;
    x3_poolInit(0xF00000, 0x1100000);
    x3_xglCdReadQueueClear();
    x3_xcLoadTablesReset();
    x3_tableSubmitRequest();
    (&x3_gDataModeScreen)->sheetIndex = 0;
    (&x3_gDataModeScreen)->groupOneKeyOneLookup = 0;
    x3_xcBlockPointersReload();
    x3_initStateTable();
    x3_dataModeKeyGuideSet(0);
    x3_helpLineReset();
    x3_helpLineSetText(0);
    (&x3_gDataModeScreen)->frameCallback = x3_dataMenuInit;
    (&x3_gDataModeScreen)->modelViewerHelpShown = 0;
    x3_sineWavesReset();
    (&x3_gDataModeScreen)->frameCallbackFlag = 0;
    gGameLoopCallbacks[0] = x3_dataModeDraw;
}

void x3_dataModeSaveAnswerClear(void);

/*
 * Entry setup of the Data mode: runs dataModeRebuild, then clears the per-frame flags of the state block.
 */
void x3_dataModeEnter(void) {
    x3_dataModeRebuild();
    (&x3_gDataModeScreen)->eventScreenPhase = 0;
    (&x3_gDataModeScreen)->stateIndex = 1;
    (&x3_gDataModeScreen)->unk_3F0 = 0;
    (&x3_gDataModeScreen)->unk_3EC = 0;
    (&x3_gDataModeScreen)->unk_3F4 = 0;
    (&x3_gDataModeScreen)->unk_3FC = 0;
    (&x3_gDataModeScreen)->unk_3F8 = 0;
    (&x3_gDataModeScreen)->unk_400 = 0;
    (&x3_gDataModeScreen)->unk_3E4 = 0;
    (&x3_gDataModeScreen)->unk_3E0 = 0;
    (&x3_gDataModeScreen)->unk_3E8 = 0;
    (&x3_gDataModeScreen)->unk_419[0] = 0;
    (&x3_gDataModeScreen)->unk_419[1] = 0;
    (&x3_gDataModeScreen)->swimsuitOn = 0;
    (&x3_gDataModeScreen)->progressValue = 0;
    (&x3_gDataModeScreen)->swimsuitShown = 1;
    x3_dataModeSaveAnswerClear();
}

s32 x3_menuPadUpdate();
s32 x3_sineWavesAdvance();
void x3_advanceCounter();

/*
 * Runs one frame: sine waves, the frame callback, counter and sheet update; returns the frame callback flag.
 */
s8 x3_runFrameCallbackAndGetFlag(void) {
    DataModeState *screenState = (&x3_gDataModeScreen);
    s32 (*frameCallback)();

    x3_sineWavesAdvance();
    x3_menuPadUpdate();
    frameCallback = screenState->frameCallback;
    screenState->frameCallbackFlag = 0;
    frameCallback();
    x3_advanceCounter();
    x3_keyGuideUpdate();
    x3_helpLineSetText(screenState->sheetIndex);
    x3_helpLineUpdate();
    return screenState->frameCallbackFlag;
}

s32 x3_xglFontSetDepthIndex();
s32 x3_xglFontGetDepthIndex();

/*
 * Queues font state entry stateEntryId, then restores the font colour index and state mask that were active before.
 */
void x3_xglFontRunWithSavedColor(s32 stateEntryId) {
    s32 previousStateMask;
    s32 previousColorIndex;

    previousColorIndex = x3_xglFontGetDepthIndex();
    previousStateMask = x3_xglFontGetStateMask();
    x3_xglFontSetDepthIndex(0xFFFF01);
    x3_keyGuideDrawAt(stateEntryId);
    x3_fontQueueColorState(previousStateMask);
    x3_xglFontSetDepthIndex(previousColorIndex);
}

s32 x3_modelViewerStatusGet();
void x3_blockFadeInDraw(void);
s32 x3_helpLineGetOffset();
void x3_xglFontFlush();
void x3_dataModeTitleBoxDraw(void);

/*
 * Per-frame draw of the current Data mode screen: fade-in while no model is shown, the sheet at its latched position,
 * the frame callback of the screen, then the font flush.
 */
void x3_dataModeDraw(void) {
    if (x3_modelViewerStatusGet() == 0) {
        x3_blockFadeInDraw();
    }
    x3_xglFontRunWithSavedColor(398 - x3_helpLineGetOffset());
    x3_helpLineDrawRow(415);
    (&x3_gDataModeScreen)->drawCallback();
    x3_dataModeTitleBoxDraw();
    x3_xglFontFlush();
}

void x3_xcBlockFlagsRefresh(void);

/*
 * Leaves the Data mode: clears the pad repeat and the callback slot, resets the render colour and alpha.
 */
void x3_dataModeLeave(void) {
    x3_xglPadSetRepeat(0, 0xF00C, 5, 1);
    gGameLoopCallbacks[0] = 0;
    x3_xcBlockFlagsRefresh();
    x3_gEnvFlags.color.red = 0;
    x3_gEnvFlags.color.green = 0;
    x3_gEnvFlags.color.blue = 0;
    x3_gEnvFlags.color.alpha = 0x80;
    x3_xglRenderClearFrame();
}

void x3_xglFontBindAtlas(void);
void x3_xglFontQueueHighlightPanel(unsigned short left, unsigned short top, s32 a, s32 b);
void x3_njStringReset(NjString *string);
void x3_njStringDraw(NjString *string);

/*
 * Draws the title box of the Data mode screens with its text (groupOneKeyOneLookup).
 */
void x3_dataModeTitleBoxDraw(void) {
    FontRect rect;
    u8 stringBuffer[0x100];
    s32 savedColorIndex;
    s32 savedStateMask;

    savedColorIndex = x3_xglFontGetDepthIndex();
    savedStateMask = x3_xglFontGetStateMask();
    x3_fontQueueDepthTest(0);
    x3_xglFontSetDepthIndex(0xFFFF01);
    rect.left = 0x6FF8;
    rect.top = 0x72A8;
    rect.right = 0x71A8;
    rect.bottom = 0x7438;
    x3_fontQueueColorState(0x734B3E3E);
    x3_xglFontDrawBoxBlend(&rect, 0x22, 0x73221E1D, 1);
    rect.left = 0x71F8;
    rect.right = 0x7E48;
    x3_xglFontDrawDefault(&rect, 0);
    rect.left = 0x71B8;
    rect.top = 0x72D8;
    rect.right = 0x71E8;
    rect.bottom = 0x7438;
    x3_xglFontBindAtlas();
    x3_xglFontQueueHighlightPanel(rect.left, rect.top, 1, 0x5A);
    x3_njStringReset((NjString *)stringBuffer);
    x3_njStringSetPosition((NjString *)stringBuffer, 44.0f, 13.0f);
    x3_njStringSetColor((NjString *)stringBuffer, 196, 196, 196);
    x3_njStringSetZoom((NjString *)stringBuffer, 14, 14);
    x3_njStringSetLineText((NjString *)stringBuffer, (&x3_gDataModeScreen)->groupOneKeyOneLookup);
    x3_njStringSetFlags((NjString *)stringBuffer, 12);
    x3_njStringDraw((NjString *)stringBuffer);
    x3_fontQueueColorState(savedStateMask);
    x3_xglFontSetDepthIndex(savedColorIndex);
}

extern s32 gXcShardBlock[];
s32 x3_menuBgClearSections();
s32 x3_menuBgLoadSections();
s32 x3_menuPulseCounterSet();
s32 x3_shardFieldInit();

/* Reloads the XC block: clears the block status bits, clears and reloads the payload sections,
 * reinitialises the shard field of gXcShardBlock and clears its word at byte offset 0x340. */
void x3_xcBlockPointersReload(void) {
    x3_menuPulseCounterSet(0);
    x3_menuBgClearSections();
    x3_menuBgLoadSections();
    x3_shardFieldInit(gXcShardBlock);
    gXcShardBlock[0x340 / 4] = 0;
}

s32 x3_menuPulseAdvance();

/*
 * Advances the block status and the fade-in frame counter of the Data mode state.
 */
void x3_advanceCounter(void) {
    DataModeState *screenState;
    s32 nextFadeInFrame;

    x3_menuPulseAdvance();
    screenState = (&x3_gDataModeScreen);
    nextFadeInFrame = screenState->fadeInFrame + 1;
    screenState->fadeInFrame = nextFadeInFrame;
}

s32 x3_shardFieldUpdate();

/*
 * Fade-in overlay of the Data mode background: alpha scales with fadeInFrame until the 16-frame fade is done.
 */
void x3_blockFadeInDraw(void) {
    s32 alphaScale;
    u8 fade;
    x3_xglFontSetDepthIndex(0x64);
    alphaScale = 0x80;
    if ((&x3_gDataModeScreen)->fadeInFrame < 0x10) {
        fade = (&x3_gDataModeScreen)->fadeInFrame;
        alphaScale = (fade * 8) & 0xFF;
    }
    x3_xglFontSetAlphaScale(alphaScale);
    x3_shardFieldUpdate(gXcShardBlock);
    x3_xglFontSetAlphaScale(0x80);
    x3_xglFontSetDepthIndex(0xFFFF01);
}

s32 x3_shardFieldRelease(s32 *);

/* Resets the XC block flags of gXcShardBlock. */
void x3_xcBlockFlagsRefresh(void) {
    x3_shardFieldRelease(gXcShardBlock);
}

s32 x3_stateSlotKeyLookup();

/* Initialises the Data mode state: the init values and the slot keys 1-26 read from the state key table. */
void x3_initStateTable(void) {
    s32 keyGuideText0;
    s32 keyGuideText1;
    s32 keyGuideText2;
    s32 keyGuideText3;
    s32 keyGuideText5;
    s32 keyGuideText6;
    s32 keyGuideText8;
    s32 keyGuideText9;
    s32 keyGuideText10;
    s32 keyGuideText12;

    x3_keyGuideReset();
    (&x3_gDataModeScreen)->keyGuideMask0 = 0x10;
    keyGuideText0 = x3_stateSlotKeyLookup(3);
    (&x3_gDataModeScreen)->keyGuideText0 = keyGuideText0;
    (&x3_gDataModeScreen)->keyGuideMask1 = 0x40;
    keyGuideText1 = x3_stateSlotKeyLookup(2);
    (&x3_gDataModeScreen)->keyGuideText1 = keyGuideText1;
    (&x3_gDataModeScreen)->keyGuideMask2 = 0x20;
    keyGuideText2 = x3_stateSlotKeyLookup(1);
    (&x3_gDataModeScreen)->keyGuideMask3 = 8;
    (&x3_gDataModeScreen)->keyGuideText2 = keyGuideText2;
    keyGuideText3 = x3_stateSlotKeyLookup(4);
    (&x3_gDataModeScreen)->keyGuideMask4 = 4;
    (&x3_gDataModeScreen)->keyGuideMask5 = 0x80;
    (&x3_gDataModeScreen)->keyGuideText3 = keyGuideText3;
    (&x3_gDataModeScreen)->keyGuideText4 = 0;
    keyGuideText5 = x3_stateSlotKeyLookup(0xB);
    (&x3_gDataModeScreen)->keyGuideMask6 = 8;
    (&x3_gDataModeScreen)->keyGuideText5 = keyGuideText5;
    keyGuideText6 = x3_stateSlotKeyLookup(0xD);
    (&x3_gDataModeScreen)->keyGuideMask7 = 4;
    (&x3_gDataModeScreen)->keyGuideMask8 = 0x80;
    (&x3_gDataModeScreen)->keyGuideText6 = keyGuideText6;
    (&x3_gDataModeScreen)->keyGuideText7 = 0;
    keyGuideText8 = x3_stateSlotKeyLookup(0xE);
    (&x3_gDataModeScreen)->keyGuideMask9 = 0x80;
    (&x3_gDataModeScreen)->keyGuideText8 = keyGuideText8;
    keyGuideText9 = x3_stateSlotKeyLookup(0xF);
    (&x3_gDataModeScreen)->keyGuideMask10 = 8;
    (&x3_gDataModeScreen)->keyGuideText9 = keyGuideText9;
    keyGuideText10 = x3_stateSlotKeyLookup(0x10);
    (&x3_gDataModeScreen)->keyGuideMask12 = 8;
    (&x3_gDataModeScreen)->keyGuideMask11 = 4;
    (&x3_gDataModeScreen)->keyGuideText10 = keyGuideText10;
    (&x3_gDataModeScreen)->keyGuideText11 = 0;
    keyGuideText12 = x3_stateSlotKeyLookup(0x1A);
    (&x3_gDataModeScreen)->keyGuideMask13 = 4;
    (&x3_gDataModeScreen)->keyGuideText12 = keyGuideText12;
    (&x3_gDataModeScreen)->keyGuideText13 = 0;
}

void x3_keyGuideClearEntries(void);

/*
 * Sets up the lookup pairs of sheet index: each case passes its (button mask, text) pairs of the key guide to
 * keyGuideAddEntry and then calls keyGuideCommit. kept: each case is a fixed call sequence (order is emitted).
 */
void x3_dataModeKeyGuideSet(s32 sheetIndex) {
    switch (sheetIndex) {
    case 0:
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask1, (&x3_gDataModeScreen)->keyGuideText1);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask2, (&x3_gDataModeScreen)->keyGuideText2);
        x3_keyGuideCommit();
        return;
    case 1:
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask0, (&x3_gDataModeScreen)->keyGuideText0);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask1, (&x3_gDataModeScreen)->keyGuideText1);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask2, (&x3_gDataModeScreen)->keyGuideText2);
        x3_keyGuideCommit();
        return;
    case 2:
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask0, (&x3_gDataModeScreen)->keyGuideText0);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask1, (&x3_gDataModeScreen)->keyGuideText1);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask2, (&x3_gDataModeScreen)->keyGuideText2);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask3, (&x3_gDataModeScreen)->keyGuideText3);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask4, (&x3_gDataModeScreen)->keyGuideText4);
        x3_keyGuideCommit();
        return;
    case 3:
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask0, (&x3_gDataModeScreen)->keyGuideText0);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask1, (&x3_gDataModeScreen)->keyGuideText1);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask2, (&x3_gDataModeScreen)->keyGuideText2);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask10, (&x3_gDataModeScreen)->keyGuideText10);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask11, (&x3_gDataModeScreen)->keyGuideText11);
        x3_keyGuideCommit();
        return;
    case 4:
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask0, (&x3_gDataModeScreen)->keyGuideText0);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask1, (&x3_gDataModeScreen)->keyGuideText1);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask2, (&x3_gDataModeScreen)->keyGuideText2);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask8, (&x3_gDataModeScreen)->keyGuideText8);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask10, (&x3_gDataModeScreen)->keyGuideText10);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask11, (&x3_gDataModeScreen)->keyGuideText11);
        x3_keyGuideCommit();
        return;
    case 5:
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask0, (&x3_gDataModeScreen)->keyGuideText0);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask1, (&x3_gDataModeScreen)->keyGuideText1);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask2, (&x3_gDataModeScreen)->keyGuideText2);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask9, (&x3_gDataModeScreen)->keyGuideText9);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask10, (&x3_gDataModeScreen)->keyGuideText10);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask11, (&x3_gDataModeScreen)->keyGuideText11);
        x3_keyGuideCommit();
        return;
    case 6:
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask1, (&x3_gDataModeScreen)->keyGuideText1);
        x3_keyGuideCommit();
        return;
    case 7:
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask0, (&x3_gDataModeScreen)->keyGuideText0);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask1, (&x3_gDataModeScreen)->keyGuideText1);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask2, (&x3_gDataModeScreen)->keyGuideText2);
        x3_keyGuideCommit();
        return;
    case 8:
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask0, (&x3_gDataModeScreen)->keyGuideText0);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask1, (&x3_gDataModeScreen)->keyGuideText1);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask2, (&x3_gDataModeScreen)->keyGuideText2);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask12, (&x3_gDataModeScreen)->keyGuideText12);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask13, (&x3_gDataModeScreen)->keyGuideText13);
        x3_keyGuideCommit();
        return;
    case 9:
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask0, (&x3_gDataModeScreen)->keyGuideText0);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask1, (&x3_gDataModeScreen)->keyGuideText1);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask5, (&x3_gDataModeScreen)->keyGuideText5);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask6, (&x3_gDataModeScreen)->keyGuideText6);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask7, (&x3_gDataModeScreen)->keyGuideText7);
        x3_keyGuideCommit();
        return;
    case 10:
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask0, (&x3_gDataModeScreen)->keyGuideText0);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask1, (&x3_gDataModeScreen)->keyGuideText1);
        x3_keyGuideAddEntry((&x3_gDataModeScreen)->keyGuideMask2, (&x3_gDataModeScreen)->keyGuideText2);
        x3_keyGuideCommit();
    default: break;
    }
}

s32 x3_stateSlotKeyLookup(s32 slotKey);

typedef struct DataMenuBlockView {
    u8 unk_00[0x6E0];
    s32 maxWidth; /* 0x6E0 */
    s32 litMask;  /* 0x6E4 */
    s32 unk_6E8;
} DataMenuBlockView;

unsigned char x3_gDataMenuBlock[1072];

#define DATA_MENU_VIEW ((DataMenuBlockView *)((u8 *)&x3_gDataMenuBlock))

extern s32 x3_gDataModeLayoutTable[];
void x3_listCursorClear();
void x3_listCursorSetWrapMode();
void x3_listCursorSetItemCount();
void x3_listCursorSet();
void x3_listCursorSetButtonPair();
void x3_noticeBoxInit();
void x3_noticeBoxSetTitle();
void x3_njStringSetTint();
s32 x3_njStringLayoutAll();
void x3_dataMenuFramesDraw(void);
void x3_dataMenuTick(void);
s32 x3_groupKeyLookup();

/*
 * Builds the Data menu (four rows) in the Memory Code event block: their strings, positions and lit flags, then resets
 * the counters and installs the model list callbacks.
 */
void x3_dataMenuInit(void) {
    u8 *dataMenuBlockBase;
    u8 *groupCounter;
    s32 groupIndex;
    NjString *groupString;
    u8 *groupStrings;
    f32 posX;
    f32 posY;
    s32 groupSecondWord;

    dataMenuBlockBase = x3_gDataMenuBlock;
    groupIndex = 0;
    groupStrings = (u8 *)(dataMenuBlockBase + 0x30);
    *(s32 *)(dataMenuBlockBase + 0x6E4) = 0;
    *(s32 *)(dataMenuBlockBase + 0x6E8) = 0;
    *(s32 *)(dataMenuBlockBase + 0x6E0) = 0;
    do {
        groupString = (NjString *)(groupStrings + groupIndex * 0x100);
        x3_njStringReset(groupString);
        x3_njStringSetFlags(groupString, 12);
        x3_njStringSetZoom(groupString, 15, 15);
        posX = (f32)(x3_gDataModeLayoutTable[0] + 0x1C);
        posY = (f32)(x3_gDataModeLayoutTable[1] + groupIndex * 0x19 + 1);
        x3_njStringSetPosition(groupString, posX, posY);
        x3_njStringSetLineText(groupString, x3_groupKeyLookup(groupIndex, 1));
        groupSecondWord = x3_groupKeySecondWordGet(groupIndex);
        if ((&x3_gDataModeScreen)->progressValue >= groupSecondWord) {
            x3_njStringSetTint(groupString, (u64)0x80626262);
            DATA_MENU_VIEW->litMask = DATA_MENU_VIEW->litMask | (1 << groupIndex);
        } else {
            x3_njStringSetTint(groupString, (u64)0x80323232);
        }
        if (DATA_MENU_VIEW->maxWidth < x3_njStringLayoutAll(groupString)) {
            DATA_MENU_VIEW->maxWidth = x3_njStringLayoutAll(groupString);
        }
        groupIndex++;
    } while (groupIndex < 4);
    x3_listCursorClear(x3_gDataMenuBlock);
    x3_listCursorSetWrapMode(x3_gDataMenuBlock, 2);
    groupCounter = x3_gDataMenuBlock + 0x430;
    x3_listCursorSetItemCount(x3_gDataMenuBlock, 4);
    x3_listCursorSet(x3_gDataMenuBlock, 0, (s8)(&x3_gDataModeScreen)->unk_419[0], 4);
    x3_listCursorSetButtonPair(x3_gDataMenuBlock, 0);
    (&x3_gDataModeScreen)->drawCallback = x3_dataMenuFramesDraw;
    (&x3_gDataModeScreen)->frameCallback = x3_dataMenuTick;
    (&x3_gDataModeScreen)->groupOneKeyOneLookup = x3_stateSlotKeyLookup(0);
    x3_noticeBoxInit(groupCounter);
    x3_noticeBoxSetTitle(x3_gDataMenuBlock + 0x430, x3_stateSlotKeyLookup(6));
    x3_dataModeKeyGuideSet(0);
}

#define FRAME_DRAW ((FrameDrawBlock *)x3_gDataMenuBlock)

typedef struct FrameDrawBlock {
    u8 unk_000[0x30];
    DataModeStringSlot slots[4];
    u8 levelPanel[0x2B0];
    u16 frameWidth; /* 0x6E0 */
    u8 unk_6E2[2];
    s32 enabledMask; /* 0x6E4 */
    s32 frameFlag;   /* 0x6E8 */
} FrameDrawBlock;

unsigned char x3_gDataModeNoticeBox[704];
s32 x3_listCursorGetRow();
void x3_listCursorUpdate();
s32 x3_menuPadPressedTest();
void x3_noticeBoxLayout();
void x3_memoryCodeChapterListInit(void);
void x3_modelListMenuInit(void);

/* Returns the Data mode state block gDataModeScreen. */
static inline DataModeState *dataModeStateGet(void) {
    return &x3_gDataModeScreen;
}

/*
 * Per-frame tick of the Data menu: draws the rows, starts the chosen entry (Memory Code, model viewer or an episode)
 * and sets the next frame callback. kept: dataMenuTick is the frame callback of dataMenuInit.
 */
void x3_dataMenuTick(void) {
    s32 groupIndex;
    s32 activeGroup;
    s32 selectedKey;
    DataModeState *state;
    s32 activeSheet;
    s32 lastGroup;
    void (*callback)(void);

    selectedKey = 0;
    if (FRAME_DRAW->frameFlag == 0) {
        x3_listCursorUpdate(FRAME_DRAW);
    }
    activeGroup = x3_listCursorGetRow(FRAME_DRAW);
    for (groupIndex = 0; groupIndex < 4; groupIndex++) {
        if (dataModeStateGet()->progressValue >= x3_groupKeySecondWordGet(groupIndex)) {
            if (groupIndex == activeGroup) {
                x3_njStringSetTint(&FRAME_DRAW->slots[activeGroup], (unsigned long long)0x80767B5D);
            } else {
                x3_njStringSetTint(&FRAME_DRAW->slots[groupIndex], (unsigned long long)0x80626262);
            }
        } else {
            x3_njStringSetTint(&FRAME_DRAW->slots[groupIndex], (unsigned long long)0x80323232);
        }
    }
    activeSheet = x3_groupKeyLookup(activeGroup, 2);
    dataModeStateGet()->sheetIndex = activeSheet;
    if (x3_menuPadPressedTest(0x20) != 0) {
        x3_seVoiceStartDefault(2);
        if (FRAME_DRAW->frameFlag != 0) {
            FRAME_DRAW->frameFlag = 0;
        } else {
            switch (x3_listCursorGetRow(FRAME_DRAW)) {
            case 0:
                if ((FRAME_DRAW->enabledMask & 0x1) != 0) {
                    x3_poolInit(0xF00000, 0x1100000);
                    x3_xglCdReadQueueClear();
                    x3_xcLoadTablesReset();
                    x3_allocateBuffers();
                    dataModeStateGet()->unk_3E0 = 0;
                    dataModeStateGet()->unk_3E8 = 0;
                    dataModeStateGet()->frameCallback = x3_memoryCodeChapterListInit;
                    callback = x3_memoryCodeChapterListInit;
                    callback();
                } else {
                    FRAME_DRAW->frameFlag = 1;
                }
                selectedKey = x3_groupKeyLookup(0, 3);
                break;
            case 1:
                if ((FRAME_DRAW->enabledMask & 0x2) != 0) {
                    x3_poolInit(0xE00000, 0x1200000);
                    x3_xglCdReadQueueClear();
                    x3_xcLoadTablesReset();
                    dataModeStateGet()->frameCallback = x3_modelListMenuInit;
                    callback = x3_modelListMenuInit;
                    callback();
                } else {
                    FRAME_DRAW->frameFlag = 1;
                }
                selectedKey = x3_groupKeyLookup(1, 3);
                break;
            case 2:
                if ((FRAME_DRAW->enabledMask & 0x4) != 0) {
                    x3_poolInit(0xE00000, 0x1200000);
                    x3_xglCdReadQueueClear();
                    x3_xcLoadTablesReset();
                    *(s32 *)gGameLoopCallbacks = 0;
                    dataModeStateGet()->stateIndex = 4;
                } else {
                    FRAME_DRAW->frameFlag = 1;
                }
                selectedKey = x3_groupKeyLookup(2, 3);
                break;
            case 3:
                if ((FRAME_DRAW->enabledMask & 0x8) != 0) {
                    x3_poolInit(0xE00000, 0x1200000);
                    x3_xglCdReadQueueClear();
                    x3_xcLoadTablesReset();
                    *(s32 *)gGameLoopCallbacks = 0;
                    dataModeStateGet()->stateIndex = 5;
                } else {
                    FRAME_DRAW->frameFlag = 1;
                }
                selectedKey = x3_groupKeyLookup(3, 3);
                break;
            case 4:
                if ((FRAME_DRAW->enabledMask & 0x10) != 0) {
                    x3_poolInit(0xE00000, 0x1200000);
                    x3_xglCdReadQueueClear();
                    x3_xcLoadTablesReset();
                    *(s32 *)gGameLoopCallbacks = 0;
                    dataModeStateGet()->stateIndex = 6;
                } else {
                    FRAME_DRAW->frameFlag = 1;
                }
                selectedKey = x3_groupKeyLookup(4, 3);
                break;
            }
        }
        x3_noticeBoxLayout(x3_gDataModeNoticeBox, selectedKey);
    }
    state = dataModeStateGet();
    state->frameCallbackFlag = 0;
    if (x3_menuPadPressedTest(0x40) != 0) {
        x3_seVoiceStartDefault(8);
        if (FRAME_DRAW->frameFlag != 0) {
            FRAME_DRAW->frameFlag = 0;
        } else {
            state->frameCallbackFlag = 1;
        }
    }
    lastGroup = x3_listCursorGetRow(FRAME_DRAW);
    dataModeStateGet()->unk_419[0] = lastGroup;
}

s32 x3_noticeBoxDraw();

/*
 * Draws the four Data menu frames; the active group gets a level bar from
 * menuPulseFastGet, and the level panel is drawn when the frame flag is set.
 */
void x3_dataMenuFramesDraw(void) {
    FontRect rect;
    s32 savedColorIndex;
    s32 savedStateMask;
    s32 groupIndex;
    s32 frameLevel;
    s32 rowTop;

    savedColorIndex = x3_xglFontGetDepthIndex();
    savedStateMask = x3_xglFontGetStateMask();
    x3_xglFontSetDepthIndex(0xFFFF01);
    x3_xglFontBindAtlas();
    for (groupIndex = 0; groupIndex < 4; groupIndex++) {
        rect.left = (((u16)x3_gDataModeLayoutTable[0] + 0x6FF) << 4) + 8;
        rowTop = ((u16)x3_gDataModeLayoutTable[1] + groupIndex * 25) << 4;
        rect.right = rect.left + ((FRAME_DRAW->frameWidth + 0x32) << 4);
        rect.top = rowTop + 0x71F8;
        rect.bottom = rowTop + 0x7388;
        if (x3_listCursorGetRow(FRAME_DRAW) == groupIndex) {
            frameLevel = (0x7F - (x3_menuPulseFastGet() >> 1)) & 0xff;
            x3_rectDrawLevelFrame(&rect, frameLevel, 0);
        } else {
            x3_rectDrawLevelFrame(&rect, 0, 0);
        }
        x3_njStringDraw(&FRAME_DRAW->slots[groupIndex]);
    }
    if (FRAME_DRAW->frameFlag != 0) {
        x3_noticeBoxDraw(FRAME_DRAW->levelPanel);
    }
    x3_fontQueueColorState(savedStateMask);
    x3_xglFontSetDepthIndex(savedColorIndex);
}

unsigned char x3_gModelListMenuState[48];
void x3_modelListMenuTick(void);
void x3_modelListMenuFramesDraw(void);
void x3_modelViewerEnter();
s32 x3_modelViewerTextGet();

#define MODEL_LIST_MENU ((ModelListMenuBlock *)x3_gModelListMenuState)

typedef struct ModelListMenuBlock {
    u8 unk_00[0x30];
    DataModeStringSlot slots[3];
    s32 peakWidth; /* 0x330 */
    s32 unk_334;
} ModelListMenuBlock;

/*
 * Sets up the three rows of the model list menu (strings, colour, position, counter), tracks the
 * peak width and installs the next callbacks.
 */
void x3_modelListMenuInit(void) {
    DataModeState *state;
    s32 slotIndex;
    s32 slotPeakWidth;

    state = (&x3_gDataModeScreen);
    x3_modelViewerEnter(state->progressValue);
    MODEL_LIST_MENU->peakWidth = 0;
    for (slotIndex = 0; slotIndex < 3; slotIndex++) {
        x3_njStringReset(&MODEL_LIST_MENU->slots[slotIndex]);
        x3_njStringSetFlags(&MODEL_LIST_MENU->slots[slotIndex], 12);
        x3_njStringSetZoom(&MODEL_LIST_MENU->slots[slotIndex], 15, 15);
        x3_njStringSetTint(&MODEL_LIST_MENU->slots[slotIndex], (unsigned long long)0x80626262);
        x3_njStringSetPosition(&MODEL_LIST_MENU->slots[slotIndex], (float)(x3_gDataModeLayoutTable[0] + 28),
                            (float)(x3_gDataModeLayoutTable[1] + slotIndex * 25 + 1));
        x3_njStringSetLineText(&MODEL_LIST_MENU->slots[slotIndex], x3_modelViewerTextGet(slotIndex + 3));
        slotPeakWidth = x3_njStringLayoutAll(&MODEL_LIST_MENU->slots[slotIndex]);
        if (MODEL_LIST_MENU->peakWidth < slotPeakWidth) {
            MODEL_LIST_MENU->peakWidth = x3_njStringLayoutAll(&MODEL_LIST_MENU->slots[slotIndex]);
        }
    }
    x3_listCursorClear(x3_gModelListMenuState);
    x3_listCursorSetWrapMode(x3_gModelListMenuState, 2);
    x3_listCursorSetItemCount(x3_gModelListMenuState, 3);
    x3_listCursorSet(x3_gModelListMenuState, 0, (s8)(&x3_gDataModeScreen)->unk_419[1], 3);
    x3_listCursorSetButtonPair(x3_gModelListMenuState, 0);
    (&x3_gDataModeScreen)->groupOneKeyOneLookup = x3_groupKeyLookup(1, 1);
    MODEL_LIST_MENU->unk_334 = 0;
    (&x3_gDataModeScreen)->drawCallback = x3_modelListMenuFramesDraw;
    (&x3_gDataModeScreen)->frameCallback = x3_modelListMenuTick;
    x3_dataModeKeyGuideSet(7);
}

s32 x3_modelViewerListCountGet();
void x3_modelViewerShutdown();
void x3_modelListInit(void);

/*
 * Per-frame tick of the model list menu: paints the three rows (idle, lit, active) and moves on to
 * modelListInit or back to dataMenuInit when the pad bits 0x20, 0x40 or 0x10 are set.
 */
void x3_modelListMenuTick(void) {
    u8 *blockBase;
    u8 *idleSlot;
    u8 *litSlot;
    u8 *activeSlot;
    s32 groupIndex;
    s32 (*nextCallback)();

    blockBase = (u8 *)x3_gModelListMenuState;
    idleSlot = blockBase + 0x30;
    x3_listCursorUpdate(blockBase);
    litSlot = idleSlot;
    activeSlot = idleSlot;
    groupIndex = 0;
    do {
        if (x3_modelViewerListCountGet(groupIndex) != 0) {
            if (groupIndex == x3_listCursorGetRow(x3_gModelListMenuState)) {
                x3_njStringSetTint(activeSlot, (unsigned long long)0x80767B5D);
            } else {
                x3_njStringSetTint(litSlot, (unsigned long long)0x80626262);
            }
        } else {
            x3_njStringSetTint(idleSlot, (unsigned long long)0x80323232);
        }
        groupIndex++;
        idleSlot += 0x100;
        litSlot += 0x100;
        activeSlot += 0x100;
    } while (groupIndex < 3);
    (&x3_gDataModeScreen)->sheetIndex = 0;
    (&x3_gDataModeScreen)->unk_419[1] = x3_listCursorGetRow(x3_gModelListMenuState);
    if (x3_menuPadPressedTest(0x20) != 0) {
        if (x3_modelViewerListCountGet(x3_listCursorGetRow(x3_gModelListMenuState)) != 0) {
            x3_seVoiceStartDefault(2);
            MODEL_LIST_MENU->unk_334 = 1;
            (&x3_gDataModeScreen)->frameCallback = x3_modelListInit;
            nextCallback = x3_modelListInit;
            nextCallback();
        } else {
            x3_seVoiceStartDefault(3);
        }
    }
    if (x3_menuPadPressedTest(0x40) != 0) {
        x3_modelViewerShutdown();
        x3_seVoiceStartDefault(8);
        (&x3_gDataModeScreen)->frameCallback = x3_dataMenuInit;
        nextCallback = x3_dataMenuInit;
        nextCallback();
    }
    if (x3_menuPadPressedTest(0x10) != 0) {
        x3_modelViewerShutdown();
        x3_seVoiceStartDefault(8);
        (&x3_gDataModeScreen)->frameCallback = x3_dataMenuInit;
        nextCallback = x3_dataMenuInit;
        nextCallback();
    }
}

unsigned char x3_gModelListMenuFrameStrings[832];

/*
 * Draws the three frames of the model list menu at the gDataModeLayoutTable positions; the active group gets a
 * level bar from menuPulseFastGet.
 */
void x3_modelListMenuFramesDraw(void) {
    FontRect frameRect;
    s32 groupIndex;
    s32 rowOffset;
    unsigned char *slotString;
    unsigned short *positionTable;

    positionTable = (unsigned short *)x3_gDataModeLayoutTable;
    slotString = x3_gModelListMenuFrameStrings;
    rowOffset = 0;
    for (groupIndex = 0; groupIndex < 3; groupIndex++) {
        s32 frameLeft;
        s32 frameTop;

        frameLeft = positionTable[0] << 4;
        frameTop = (positionTable[2] + rowOffset) << 4;
        frameRect.left = frameLeft + 28664;
        frameRect.top = frameTop + 29176;
        frameRect.right = frameLeft + 32072;
        frameRect.bottom = frameTop + 29576;
        if (x3_listCursorGetRow(x3_gModelListMenuState) == groupIndex) {
            x3_rectDrawLevelFrame(&frameRect, (127 - ((unsigned int)x3_menuPulseFastGet() >> 1)) & 0xff, 0);
        } else {
            x3_rectDrawLevelFrame(&frameRect, 0, 0);
        }
        x3_njStringDraw(slotString);
        slotString += 256;
        rowOffset += 25;
    }
}

void x3_modelViewerScreenDrawTick(void);
void x3_modelListTick(void);
void x3_modelViewerPlanesSetup(void);
void x3_modelViewerCursorReset(void);

typedef struct ModelListMenuResetView {
    u8 unk_000[0x334];
    s32 pendingReset;
} ModelListMenuResetView;

void x3_modelViewerListSet(s32 value);

/*
 * Model list step after the menu choice: clears the pending reset, sets the group-one key lookup and
 * switches the frame callback to modelListTick.
 */
void x3_modelListInit(void) {
    s32 lastGroup;
    s32 groupOneKey;

    x3_modelViewerPlanesSetup();
    lastGroup = x3_listCursorGetRow(x3_gModelListMenuState);
    x3_modelViewerListSet(lastGroup);
    if (((ModelListMenuResetView *)x3_gModelListMenuState)->pendingReset != 0) {
        x3_modelViewerCursorReset();
    }
    ((ModelListMenuResetView *)x3_gModelListMenuState)->pendingReset = 0;
    lastGroup = x3_listCursorGetRow(x3_gModelListMenuState);
    groupOneKey = x3_modelViewerTextGet(lastGroup + 3);
    (&x3_gDataModeScreen)->groupOneKeyOneLookup = groupOneKey;
    (&x3_gDataModeScreen)->drawCallback = x3_modelViewerScreenDrawTick;
    (&x3_gDataModeScreen)->frameCallback = (s32 (*)())x3_modelListTick;
    x3_listCursorSetButtonPair(x3_gModelListMenuState, 2);
    x3_dataModeKeyGuideSet(8);
}

void x3_modelViewerListRefresh(void);
void x3_modelViewerScreenInit(void);

/*
 * Model list tick: the pad bits 0x20, 0x40 and 0x10 pick the next frame
 * callback (modelViewerScreenInit, modelListMenuInit or dataMenuInit).
 */
void x3_modelListTick(void) {
    s32 (*nextCallback)();

    x3_listCursorUpdate(x3_gModelListMenuState);
    x3_modelViewerListSet(x3_listCursorGetRow(x3_gModelListMenuState));
    x3_modelViewerListRefresh();
    (&x3_gDataModeScreen)->groupOneKeyOneLookup = x3_modelViewerTextGet(x3_listCursorGetRow(x3_gModelListMenuState) + 3);
    (&x3_gDataModeScreen)->sheetIndex = 0;
    (&x3_gDataModeScreen)->unk_419[1] = x3_listCursorGetRow(x3_gModelListMenuState);
    if (x3_menuPadPressedTest(32) != 0) {
        s32 (*modelViewerOpenCallback)();

        x3_seVoiceStartDefault(2);
        modelViewerOpenCallback = (s32 (*)())x3_modelViewerScreenInit;
        (&x3_gDataModeScreen)->frameCallback = modelViewerOpenCallback;
        modelViewerOpenCallback();
    }
    if (x3_menuPadPressedTest(64) != 0) {
        x3_seVoiceStartDefault(8);
        x3_modelViewerShutdown();
        nextCallback = (s32 (*)())x3_modelListMenuInit;
        (&x3_gDataModeScreen)->frameCallback = nextCallback;
        nextCallback();
    }
    if (x3_menuPadPressedTest(16) != 0) {
        x3_seVoiceStartDefault(8);
        x3_modelViewerShutdown();
        nextCallback = x3_dataMenuInit;
        (&x3_gDataModeScreen)->frameCallback = nextCallback;
        nextCallback();
    }
}

s32 x3_modelViewerDraw();

/* Per-frame tick of the model viewer state after the model list: draws the viewer. */
void x3_modelViewerScreenDrawTick(void) {
    x3_modelViewerDraw();
}

void x3_modelViewerScreenUpdate(void);
void x3_modelViewerScreenUpdateTick(void);
s32 x3_modelViewerShowInit();
s32 x3_modelViewerTitlesFlagSet();

/* Initialises the model viewer state: stores the group-one key, installs modelViewerScreenUpdateTick and
 * modelViewerScreenUpdate, then sets up sheet 9. */
void x3_modelViewerScreenInit(void) {
    s32 groupOneKeyOneLookup;

    x3_modelViewerShowInit();
    groupOneKeyOneLookup = x3_groupKeyLookup(1, 1);
    (&x3_gDataModeScreen)->groupOneKeyOneLookup = groupOneKeyOneLookup;
    (&x3_gDataModeScreen)->drawCallback = x3_modelViewerScreenUpdateTick;
    (&x3_gDataModeScreen)->frameCallback = x3_modelViewerScreenUpdate;
    (&x3_gDataModeScreen)->modelViewerHelpShown = 0;
    x3_modelViewerTitlesFlagSet(0);
    x3_dataModeKeyGuideSet(9);
}

void x3_modelViewerActorRelease(void);
void x3_modelViewerRefresh(void);

/*
 * Model viewer update: pad bits 0x40 and 0x10 switch to modelListInit or dataMenuInit, bit 0x80 toggles
 * modelViewerHelpShown; then the state is refreshed.
 */
void x3_modelViewerScreenUpdate(void) {
    (&x3_gDataModeScreen)->sheetIndex = 0;
    if (x3_menuPadPressedTest(64) != 0) {
        x3_seVoiceStartDefault(8);
        x3_modelViewerActorRelease();
        (&x3_gDataModeScreen)->frameCallback = (s32 (*)())x3_modelListInit;
        (&x3_gDataModeScreen)->frameCallback();
        return;
    }
    if (x3_menuPadPressedTest(16) != 0) {
        x3_seVoiceStartDefault(8);
        x3_modelViewerActorRelease();
        x3_modelViewerShutdown();
        (&x3_gDataModeScreen)->frameCallback = (s32 (*)())x3_dataMenuInit;
        (&x3_gDataModeScreen)->frameCallback();
        return;
    }
    if (x3_menuPadPressedTest(128) != 0) {
        if ((&x3_gDataModeScreen)->modelViewerHelpShown != 0) {
            x3_seVoiceStartDefault(5);
            (&x3_gDataModeScreen)->modelViewerHelpShown = 0;
        } else {
            x3_seVoiceStartDefault(4);
            (&x3_gDataModeScreen)->modelViewerHelpShown = 1;
        }
    }
    x3_modelViewerRefresh();
    x3_modelViewerTitlesFlagSet((&x3_gDataModeScreen)->modelViewerHelpShown);
}

s32 x3_modelViewerUpdate();

/* Per-frame tick of the model viewer: runs modelViewerUpdate. */
void x3_modelViewerScreenUpdateTick(void) {
    x3_modelViewerUpdate();
}

s32 x3_poolBlockAlloc();

/* Allocates the JPEG source (0x9800 bytes) and destination (0x25000 bytes) pool blocks into the Data mode state. */
void x3_allocateBuffers(void) {
    s32 jpegSource;
    s32 jpegDestination;

    jpegSource = x3_poolBlockAlloc(0x9800);
    (&x3_gDataModeScreen)->jpegSource = jpegSource;
    jpegDestination = x3_poolBlockAlloc(0x25000);
    (&x3_gDataModeScreen)->jpegDestination = jpegDestination;
}

s32 x3_poolBlockFree(void *payload);

/*
 * Clears the JPEG source and destination buffers and frees the destination (and then the source) if set.
 */
s32 x3_jpegBuffersRelease(void) {
    DataModeState *screenState = (&x3_gDataModeScreen);
    s32 freeStatus;
    s32 jpegDestinationPtr;
    s32 clearedDestination;

    memset(screenState->jpegSource, 0, 0x9800);
    clearedDestination = memset(screenState->jpegDestination, 0, 0x25000);
    jpegDestinationPtr = screenState->jpegDestination;
    freeStatus = clearedDestination;
    if (jpegDestinationPtr != 0) {
        x3_poolBlockFree(jpegDestinationPtr);
        freeStatus = screenState->jpegDestination;
        if (freeStatus != 0) {
            return x3_poolBlockFree(screenState->jpegSource);
        }
    }
    return freeStatus;
}

s32 x3_groupKeyLookup(s32 groupId, s32 key);

typedef struct ChapterListBlockView {
    u8 unk_0000[0x80];
    DataModeStringSlot slots[0x1F];
    u8 unk_1F80[0x74];
    s8 frameCount;  /* 0x1FF4 */
    s8 activeFrame; /* 0x1FF5 */
} ChapterListBlockView;

void x3_memoryCodeChapterListFramesDraw(void);
void x3_memoryCodeChapterListTick(void);
s32 x3_groupPairKeyValueGet(s32 groupId, s32 pairMember);

/*
 * Builds the chapter list of the Memory Code (ten rows) in the Memory Code event block: strings for the rows whose aux
 * word passes the state counter, the widest row in 0x1D80 and the counter setup for the next frame callback
 * memoryCodeChapterListTick.
 */
void x3_memoryCodeChapterListInit(void) {
    DataModeState *screenState;
    ChapterListBlockView *block;
    ChapterListBlockView *peakBlock;
    ChapterListBlockView *counterBlock;
    u8 *slotString;
    u8 *firstSlotString;
    s32 groupIndex;
    s32 rowTop;
    s32 stringPeak;

    block = (ChapterListBlockView *)x3_gMemoryCodeEventBlockSet;
    screenState = (&x3_gDataModeScreen);
    ((MemoryCodeEventBlock *)block)->peakRowWidth = 0;
    block->frameCount = 0;
    firstSlotString = (u8 *)block + 0x80;
    rowTop = 0;
    slotString = firstSlotString;
    for (groupIndex = 0; groupIndex < 10; groupIndex++) {
        if (screenState->progressValue >= x3_groupPairKeyAuxWordGet(groupIndex)) {
            peakBlock = (ChapterListBlockView *)(firstSlotString - 0x80);
            x3_njStringReset(slotString);
            x3_njStringSetFlags(slotString, 12);
            x3_njStringSetZoom(slotString, 15, 15);
            x3_njStringSetTint(slotString, (unsigned long long)0x80626262);
            x3_njStringSetPosition(slotString, (float)(x3_gDataModeLayoutTable[0] + 28),
                                (float)(x3_gDataModeLayoutTable[1] + rowTop + 1));
            x3_njStringSetLineText(slotString, x3_groupPairKeyValueGet(groupIndex, 0));
            stringPeak = x3_njStringLayoutAll(slotString);
            if (((MemoryCodeEventBlock *)peakBlock)->peakRowWidth < stringPeak) {
                ((MemoryCodeEventBlock *)peakBlock)->peakRowWidth = x3_njStringLayoutAll(slotString);
            }
            peakBlock->frameCount++;
        }
        rowTop += 25;
        slotString += 0x100;
    }
    counterBlock = (ChapterListBlockView *)x3_gMemoryCodeEventBlockSet;
    peakBlock = (ChapterListBlockView *)(&x3_gDataModeScreen);
    x3_listCursorClear(counterBlock);
    x3_listCursorSetWrapMode(counterBlock, 2);
    x3_listCursorSetItemCount(counterBlock, counterBlock->frameCount);
    x3_listCursorSet(counterBlock, 0, ((DataModeState *)peakBlock)->unk_3E0, counterBlock->frameCount);
    x3_listCursorSetButtonPair(counterBlock, 0);
    ((DataModeState *)peakBlock)->groupOneKeyOneLookup = x3_groupKeyLookup(0, 1);
    ((DataModeState *)peakBlock)->drawCallback = x3_memoryCodeChapterListFramesDraw;
    ((DataModeState *)peakBlock)->frameCallback = x3_memoryCodeChapterListTick;
    ((MemoryCodeEventBlock *)counterBlock)->previousReady = 0;
    counterBlock->activeFrame = 0;
    x3_dataModeKeyGuideSet(1);
}

s32 x3_listCursorGetWindowStart();

/*
 * Chapter list tick: paints the rows (the active one highlighted), sets the sheet index and selects the
 * next callback on pad bits 0x20, 0x40 and 0x10.
 */
void x3_memoryCodeChapterListTick(void) {
    s32 groupIndex;
    s32 (*nextCallback)();

    groupIndex = 0;
    x3_listCursorUpdate((ChapterListBlockView *)x3_gMemoryCodeEventBlockSet);
    ((ChapterListBlockView *)x3_gMemoryCodeEventBlockSet)->activeFrame =
        x3_listCursorGetRow((ChapterListBlockView *)x3_gMemoryCodeEventBlockSet);
    if (((ChapterListBlockView *)x3_gMemoryCodeEventBlockSet)->frameCount > 0) {
        do {
            if (groupIndex == ((ChapterListBlockView *)x3_gMemoryCodeEventBlockSet)->activeFrame) {
                x3_njStringSetTint(&((ChapterListBlockView *)x3_gMemoryCodeEventBlockSet)->slots[groupIndex],
                                (unsigned long long)0x80767B5D);
            } else {
                x3_njStringSetTint(&((ChapterListBlockView *)x3_gMemoryCodeEventBlockSet)->slots[groupIndex],
                                (unsigned long long)0x80626262);
            }
            groupIndex++;
        } while (groupIndex < ((ChapterListBlockView *)x3_gMemoryCodeEventBlockSet)->frameCount);
    }
    (&x3_gDataModeScreen)->sheetIndex =
        x3_groupPairKeyValueGet(((ChapterListBlockView *)x3_gMemoryCodeEventBlockSet)->activeFrame, 1);
    if (x3_menuPadPressedTest(0x20) != 0) {
        x3_seVoiceStartDefault(2);
        x3_gDataModeScreen.unk_3EC = 0;
        x3_gDataModeScreen.unk_3F4 = 0;
        nextCallback = x3_memoryCodeEventScreenInit;
        (&x3_gDataModeScreen)->frameCallback = nextCallback;
        nextCallback();
    }
    if (x3_menuPadPressedTest(0x40) != 0) {
        x3_jpegBuffersRelease();
        x3_seVoiceStartDefault(8);
        nextCallback = x3_dataMenuInit;
        (&x3_gDataModeScreen)->frameCallback = nextCallback;
        nextCallback();
    }
    if (x3_menuPadPressedTest(0x10) != 0) {
        x3_jpegBuffersRelease();
        x3_seVoiceStartDefault(8);
        nextCallback = x3_dataMenuInit;
        (&x3_gDataModeScreen)->frameCallback = nextCallback;
        nextCallback();
    }
    x3_gDataModeScreen.unk_3E8 = x3_listCursorGetWindowStart((ChapterListBlockView *)x3_gMemoryCodeEventBlockSet);
    x3_gDataModeScreen.unk_3E0 = x3_listCursorGetRow((ChapterListBlockView *)x3_gMemoryCodeEventBlockSet);
}

typedef struct {
    unsigned short f_0;
    unsigned char pad_2[0x2];
    unsigned short f_4;
    unsigned char pad_6[0xA];
} RowBase;

typedef struct ChapterListRowTable {
    unsigned char counter[0x80];
    unsigned char rows[31][0x100];
    unsigned char unmodeled_1F80[0x74];
    s8 rowCount;
} ChapterListRowTable;

/*
 * Draws the frames of the chapter list (one per row of ChapterListRowTable), with a level bar on the active row.
 */
void x3_memoryCodeChapterListFramesDraw(void) {
    s32 groupIndex;
    FontRect frameRect;
    s32 levelColor;

    for (groupIndex = 0; groupIndex < ((ChapterListRowTable *)x3_gMemoryCodeEventBlockSet)->rowCount; groupIndex++) {
        frameRect.left = (((RowBase *)x3_gDataModeLayoutTable)->f_0 << 4) + 0x6FF8;
        frameRect.top = ((((RowBase *)x3_gDataModeLayoutTable)->f_4 + groupIndex * 25) << 4) + 0x71F8;
        frameRect.right = (((RowBase *)x3_gDataModeLayoutTable)->f_0 << 4) + 0x7D48;
        frameRect.bottom = ((((RowBase *)x3_gDataModeLayoutTable)->f_4 + groupIndex * 25) << 4) + 0x7388;
        if (x3_listCursorGetRow((s32)x3_gMemoryCodeEventBlockSet) == groupIndex) {
            levelColor = (0x7F - ((unsigned int)x3_menuPulseFastGet() >> 1)) & 0xFF;
            x3_rectDrawLevelFrame(&frameRect, levelColor, 0);
        } else {
            x3_rectDrawLevelFrame(&frameRect, 0, 0);
        }
        x3_njStringDraw((s32)((ChapterListRowTable *)x3_gMemoryCodeEventBlockSet)->rows[groupIndex]);
    }
}

extern unsigned char gMemoryCodeChapterRow[7];

void x3_memoryCodeChapterListTitleDraw();

/*
 * Draws the title box of the chapter list.
 */
void x3_memoryCodeChapterListTitleDraw(void) {
    FontRect panelRect;
    s32 panelString[0x40];
    s32 savedColorIndex;
    s32 savedStateMask;
    s32 panelX;
    s32 panelY;
    s32 panelCounterValue;

    savedColorIndex = x3_xglFontGetDepthIndex();
    panelX = x3_gDataModeLayoutTable[2];
    panelY = x3_gDataModeLayoutTable[3];
    savedStateMask = x3_xglFontGetStateMask();
    ((void (*)())x3_xglFontSetDepthIndex)(0xFFFF01);
    panelRect.left = (((panelX + 0x6FF) << 4) + 8);
    panelRect.top = (((panelY + 0x71F) << 4) + 8);
    panelRect.right = (((panelX + 0x70B) << 4) + 8);
    panelRect.bottom = (((panelY + 0x738) << 4) + 8);
    x3_fontQueueColorState(0x734B3E3E);
    x3_xglFontDrawBoxBlend(&panelRect, 0x22, 0x73221E1D, 1);
    panelRect.left = (((panelX + 0x70F) << 4) + 8);
    panelRect.right = (((panelX + 0x7D4) << 4) + 8);
    x3_xglFontDrawDefault(&panelRect, 0);
    panelRect.left = (((panelX + 0x70B) << 4) + 8);
    panelRect.top = (((panelY + 0x722) << 4) + 8);
    panelRect.bottom = (((panelY + 0x738) << 4) + 8);
    panelRect.right = (((panelX + 0x70E) << 4) + 8);
    panelY += 2;
    panelX += 28;
    x3_xglFontBindAtlas();
    x3_xglFontQueueHighlightPanel(panelRect.left, panelRect.top, 0, 0x5A);
    x3_njStringReset(panelString);
    x3_njStringSetPosition(panelString, (float)panelX, (float)panelY);
    x3_njStringSetColor(panelString, 196, 196, 196);
    x3_njStringSetZoom(panelString, 14, 14);
    panelCounterValue = x3_groupPairKeyValueGet((s8)gMemoryCodeChapterRow[0], 0);
    x3_njStringSetLineText(panelString, panelCounterValue);
    x3_njStringSetFlags(panelString, 12);
    x3_njStringDraw(panelString);
    x3_fontQueueColorState(savedStateMask);
    x3_xglFontSetDepthIndex(savedColorIndex);
}

void x3_linedPanelInit(u8 *plane);
void x3_linedPanelSetTitle(u8 *plane, s32 handle);
void x3_linedPanelSetLastRow(u8 *plane, s32 value);
void x3_linedPanelSetWidth(u8 *plane, float level);
void x3_linedPanelSetMargin(u8 *plane, s32 value);
void x3_linedPanelSetRowSpacing(u8 *plane, s32 value);
void x3_linedPanelSetOffset(u8 *plane, float x, float y);
void x3_listFrameSetPosition(u8 *plane, float x, float y);
void x3_memoryCodeBuildEvents(s32 groupId);
void x3_memoryCodeEventScreenTick(void);
s32 x3_xglCdDiskCheck();
void x3_memoryCodeEventScreenDraw(void);
extern unsigned char gMemoryCodeEventPlane[256];
extern unsigned char gMemoryCodeScenePlane[277];
extern unsigned char gMemoryCodeEventCursor[40];

/*
 * Sets up the event screen of the Memory Code: the two planes (channel handles from stateSlotKeyLookup 7 and 8, their
 * string rows), the event cursors and block state, then installs memoryCodeEventScreenDraw and
 * memoryCodeEventScreenTick and checks the CD disk.
 */
void x3_memoryCodeEventScreenInit(void) {
    ListCursor *counterCursor;
    ListCursor *counterBlock;
    u8 *planeMain;
    u8 *planeSub;
    u8 *planeString;
    s32 channelHandle;
    s32 stringsLeft;
    s32 offsetY;
    s32 *positionTable;
    s32 eventScreenPhaseValue;

    positionTable = x3_gDataModeLayoutTable;
    planeMain = gMemoryCodeEventPlane;
    stringsLeft = 4;
    offsetY = 0;
    x3_linedPanelInit(planeMain);
    channelHandle = x3_stateSlotKeyLookup(7);
    x3_linedPanelSetTitle(planeMain, channelHandle);
    x3_linedPanelSetLastRow(planeMain, 5);
    x3_linedPanelSetWidth(planeMain, 197.0f);
    x3_linedPanelSetMargin(planeMain, 0x10);
    x3_linedPanelSetRowSpacing(planeMain, 0x16);
    x3_linedPanelSetOffset(planeMain, (float)positionTable[4], (float)positionTable[5]);
    x3_listFrameSetPosition(planeMain, 8.0f, 3.0f);
    planeString = planeMain - 0x1360;
    do {
        x3_njStringReset(planeString);
        stringsLeft--;
        x3_njStringSetPosition(planeString, (float)(x3_gDataModeLayoutTable[4] + 8),
                            (float)(x3_gDataModeLayoutTable[5] + offsetY + 0x10));
        offsetY += 0x16;
        x3_njStringSetFlags(planeString, 0x80C);
        x3_njStringSetZoom(planeString, 0xD, 0xF);
        planeString += 0x100;
    } while (stringsLeft >= 0);

    planeSub = gMemoryCodeScenePlane;
    offsetY = 0;
    x3_linedPanelInit(planeSub);
    stringsLeft = 0xD;
    channelHandle = x3_stateSlotKeyLookup(8);
    x3_linedPanelSetTitle(planeSub, channelHandle);
    x3_linedPanelSetLastRow(planeSub, 0xE);
    x3_linedPanelSetWidth(planeSub, 233.0f);
    x3_linedPanelSetMargin(planeSub, 0x10);
    x3_linedPanelSetRowSpacing(planeSub, 0x16);
    x3_linedPanelSetOffset(planeSub, (float)x3_gDataModeLayoutTable[10], (float)x3_gDataModeLayoutTable[11]);
    x3_listFrameSetPosition(planeSub, 8.0f, 3.0f);
    planeString = planeSub - 0xF60;
    do {
        x3_njStringReset(planeString);
        stringsLeft--;
        x3_njStringSetPosition(planeString, (float)(x3_gDataModeLayoutTable[10] + 8),
                            (float)(x3_gDataModeLayoutTable[11] + offsetY + 0x10));
        offsetY += 0x16;
        x3_njStringSetFlags(planeString, 0x80C);
        x3_njStringSetZoom(planeString, 0xD, 0xF);
        planeString += 0x100;
    } while (stringsLeft >= 0);

    counterBlock = (ListCursor *)gMemoryCodeEventCursor;
    x3_listCursorClear((u8 *)counterBlock);
    counterCursor = counterBlock + 1;
    x3_listCursorSetWrapMode((u8 *)counterBlock, 2);
    x3_listCursorSetButtonPair((u8 *)counterBlock, 0);
    x3_listCursorClear((u8 *)counterCursor);
    x3_listCursorSetWrapMode((u8 *)counterCursor, 2);
    x3_listCursorSetButtonPair((u8 *)counterCursor, 0);
    counterCursor = counterBlock - 1;
    x3_listCursorSetButtonPair((u8 *)counterCursor, 2);
    (&x3_gDataModeScreen)->groupOneKeyOneLookup = x3_groupKeyLookup(0, 1);
    (&x3_gDataModeScreen)->drawCallback = x3_memoryCodeEventScreenDraw;
    (&x3_gDataModeScreen)->frameCallback = x3_memoryCodeEventScreenTick;
    x3_dataModeKeyGuideSet(2);
    x3_memoryCodeBuildEvents(((MemoryCodeEventBlock *)counterCursor)->groupByte + 2);
    x3_memoryCodeCountUnlockedEvents();
    if (((MemoryCodeEventBlock *)counterCursor)->slotCount >= 6) {
        x3_listCursorSetItemCount((u8 *)counterBlock, ((MemoryCodeEventBlock *)counterCursor)->slotCount);
        x3_listCursorSet((u8 *)counterBlock, (&x3_gDataModeScreen)->unk_3F4, (&x3_gDataModeScreen)->unk_3EC, 5);
    } else {
        x3_listCursorSetItemCount((u8 *)counterBlock, ((MemoryCodeEventBlock *)counterCursor)->slotCount);
        x3_listCursorSet((u8 *)counterBlock, (&x3_gDataModeScreen)->unk_3F4, (&x3_gDataModeScreen)->unk_3EC,
                      ((MemoryCodeEventBlock *)counterCursor)->slotCount);
    }
    counterCursor = (ListCursor *)x3_gMemoryCodeEventBlockSet;
    eventScreenPhaseValue = (&x3_gDataModeScreen)->eventScreenPhase;
    ((MemoryCodeEventBlock *)counterCursor)->unk_1FF9 = ((MemoryCodeEventBlock *)counterCursor)->unk_1FF8 = -1;
    ((MemoryCodeEventBlock *)counterCursor)->unk_1FEC = -1;
    ((MemoryCodeEventBlock *)counterCursor)->stateA = 1;
    ((MemoryCodeEventBlock *)counterCursor)->stateB = 1;
    ((MemoryCodeEventBlock *)counterCursor)->unk_1FE8 = 0;
    if (eventScreenPhaseValue == 1) {
        x3_memoryCodeEventScreenTick();
        ((MemoryCodeEventBlock *)counterCursor)->stateA = 0;
        ((MemoryCodeEventBlock *)counterCursor)->stateB = eventScreenPhaseValue;
        x3_dataModeKeyGuideSet(3);
    }
    (&x3_gDataModeScreen)->discCheck = x3_xglCdDiskCheck();
}

/* Fills the five name rows of the Memory Code event block (from its eventCursor window): each row gets a group slot
 * label, its colour and a counter. */
void x3_memoryCodeEventRowsFill(void) {
    s32 slotAttributes[8];
    s32 groupId;
    s32 counterStartIndex;
    s32 rowIndex;
    s32 slot;
    s32 slotListIndex;

    groupId = MEMORY_CODE_EVENT_BLOCK->groupByte + 2;
    counterStartIndex = x3_listCursorGetWindowStart(&MEMORY_CODE_EVENT_BLOCK->eventCursor);
    for (rowIndex = 0; rowIndex < 5; rowIndex++) {
        slotListIndex = counterStartIndex + rowIndex;
        if (slotListIndex < MEMORY_CODE_EVENT_BLOCK->slotCount) {
            slot = MEMORY_CODE_EVENT_BLOCK->slots[slotListIndex];
            if (slot >= 0 && slot < MEMORY_CODE_EVENT_BLOCK->ordinal) {
                x3_groupSlotKeyRecordFill(slotAttributes, groupId, slot);
                if (slotListIndex == x3_listCursorGetPosition(&MEMORY_CODE_EVENT_BLOCK->eventCursor)) {
                    if (MEMORY_CODE_EVENT_BLOCK->stateA != 0) {
                        x3_njStringSetTint((u8 *)MEMORY_CODE_EVENT_BLOCK->names + rowIndex * 0x100,
                                        (unsigned long long)0x80767B5D);
                    } else {
                        x3_njStringSetTint((u8 *)MEMORY_CODE_EVENT_BLOCK->names + rowIndex * 0x100,
                                        (unsigned long long)0x80AC5B5A);
                    }
                } else {
                    x3_njStringSetTint((u8 *)MEMORY_CODE_EVENT_BLOCK->names + rowIndex * 0x100,
                                    (unsigned long long)0x80626262);
                }
                x3_njStringSetLineText((NjString *)&MEMORY_CODE_EVENT_BLOCK->names[rowIndex], slotAttributes[1]);
            } else {
                x3_njStringSetLineText((NjString *)&MEMORY_CODE_EVENT_BLOCK->names[rowIndex], 0);
            }
        } else {
            x3_njStringSetLineText((NjString *)&MEMORY_CODE_EVENT_BLOCK->names[rowIndex], 0);
        }
    }
    x3_listFrameSetPlane(gMemoryCodeEventPlane);
}

s32 x3_listCursorGetPosition(ListCursor *cursor);
extern unsigned char gMemoryCodeSceneCursor[7568];

/* Recomputes the seed span of the scene cursor (eventCursor of the Memory Code event block) and resets the event screen
 * phase words. */
void x3_memoryCodeSceneCursorUpdate(void) {
    MemoryCodeEventBlock *block;
    ListCursor *eventCursor;
    s32 eventIndex;
    s32 seedSpan;

    eventCursor = &MEMORY_CODE_EVENT_BLOCK->eventCursor;
    seedSpan = 0;
    eventIndex = x3_listCursorGetPosition(eventCursor);
    if (eventIndex < 19 && eventIndex < ((MemoryCodeEventBlock *)((unsigned char *)eventCursor - 0x28))->slotCount) {
        block = (MemoryCodeEventBlock *)((unsigned char *)eventCursor - 0x28);
        block->seedFirst = block->slots[eventIndex];
        block->seedSecond = block->slots[eventIndex + 1];
        seedSpan = block->seedSecond - block->seedFirst + 1;
    }
    if (x3_gDataModeScreen.eventScreenPhase == 0) {
        x3_gDataModeScreen.unk_3FC = 0;
        x3_gDataModeScreen.unk_3F8 = 0;
        x3_gDataModeScreen.unk_400 = 0;
    } else {
        x3_gDataModeScreen.eventScreenPhase = 0;
    }
    if (seedSpan >= 15) {
        x3_listCursorSetItemCount((ListCursor *)gMemoryCodeSceneCursor, seedSpan);
        x3_listCursorSet((ListCursor *)gMemoryCodeSceneCursor, x3_gDataModeScreen.unk_400, x3_gDataModeScreen.unk_3F8, 14);
    } else {
        x3_listCursorSetItemCount((ListCursor *)gMemoryCodeSceneCursor, seedSpan);
        x3_listCursorSet((ListCursor *)gMemoryCodeSceneCursor, x3_gDataModeScreen.unk_400, x3_gDataModeScreen.unk_3F8, seedSpan);
    }
    if (x3_gDataModeScreen.swimsuitOn != 0) {
        x3_gDataModeScreen.swimsuitShown = 0;
    } else {
        x3_gDataModeScreen.swimsuitShown = 1;
    }
}

/* Writes the 13 detail rows of the Memory Code event block (rows[1] onward, 0x100 bytes apart): colour, label and
 * counter per row, under a header row. */
void x3_memoryCodeSceneRowsFill(void) {
    MemoryCodeEventBlock *block;
    s32 slotAttributes[8];
    u8 *rowPtr;
    u8 *rowDst;
    s32 groupId;
    s32 windowStart;
    s32 windowEnd;
    s32 lastWindowIndex;
    s32 headerLabelKey;
    s32 slotSeed;
    s32 rowIndex;
    s32 rowByteOffset;

    block = MEMORY_CODE_EVENT_BLOCK;
    rowByteOffset = 0;
    rowIndex = 0;
    groupId = block->groupByte + 2;
    windowStart = x3_listCursorGetWindowStart((u8 *)&block->sceneCursor);
    windowEnd = x3_listCursorGetRow((u8 *)&block->sceneCursor);
    rowPtr = block->rows[1];
    lastWindowIndex = windowEnd - 1;
    x3_njStringSetTint(block->rows[0], (unsigned long long)0x80351399);
    headerLabelKey = x3_stateSlotKeyLookup(10);
    x3_njStringSetLineText((NjString *)block->rows[0], headerLabelKey);
    rowDst = rowPtr;
    do {
        slotSeed = MEMORY_CODE_EVENT_BLOCK->seedFirst + rowIndex + windowStart;
        if (slotSeed < MEMORY_CODE_EVENT_BLOCK->seedSecond) {
            x3_groupSlotKeyRecordFill(slotAttributes, groupId, slotSeed);
            switch (slotAttributes[3]) {
            case 0: x3_njStringSetTint((u8 *)(rowByteOffset + (s32)rowDst), (unsigned long long)0x80626262); break;
            case 1: x3_njStringSetTint((u8 *)(rowByteOffset + (s32)rowDst), (unsigned long long)0x8080781A); break;
            case 2: x3_njStringSetTint((u8 *)(rowByteOffset + (s32)rowDst), (unsigned long long)0x80105580); break;
            }
            x3_njStringSetLineText((NjString *)(MEMORY_CODE_EVENT_BLOCK->rows[1] + rowByteOffset), slotAttributes[2]);
            if (lastWindowIndex == -1) {
                MEMORY_CODE_EVENT_BLOCK->ctlA = 0;
            } else if (rowIndex == lastWindowIndex) {
                MEMORY_CODE_EVENT_BLOCK->ctlA = (u8)slotAttributes[3];
            }
        } else {
            x3_njStringSetLineText((NjString *)rowPtr, 0);
        }
        rowIndex++;
        rowPtr += 0x100;
        rowByteOffset += 0x100;
    } while (rowIndex < 13);
    x3_listFrameSetPlane(gMemoryCodeScenePlane);
}

extern unsigned short x3_gReplayRequest[];

typedef struct BootModeView {
    short mode;
} BootModeView;

void x3_memoryCodeStartReplay();

/*
 * Captures the group slot words of the current event screen step into gReplayRequest and the saved counter bounds,
 * then sets the boot mode to 2 and the event screen phase to 1.
 */
void x3_memoryCodeStartReplay(void) {
    s32 slotAttributes[8];
    MemoryCodeEventBlock *groupBlock;
    ListCursor *sceneCursor;
    ListCursor *eventCursor;
    s32 secondSlotIndex;
    s32 groupId;
    s32 counterCount;
    s32 seededSlotIndex;
    s32 eventCursorStart;
    s32 eventCursorEnd;
    s32 sceneCursorEnd;

    sceneCursor = (ListCursor *)gMemoryCodeSceneCursor;
    groupBlock = (MemoryCodeEventBlock *)((unsigned char *)sceneCursor - 0x50);
    eventCursor = sceneCursor - 1;
    counterCount = x3_listCursorGetPosition(sceneCursor);
    groupId = groupBlock->groupByte + 2;
    seededSlotIndex = groupBlock->seedFirst + counterCount - 1;
    eventCursorStart = x3_listCursorGetWindowStart(eventCursor);
    (&x3_gDataModeScreen)->unk_3F4 = eventCursorStart;
    eventCursorEnd = x3_listCursorGetRow(eventCursor);
    (&x3_gDataModeScreen)->unk_3EC = eventCursorEnd;
    sceneCursorEnd = x3_listCursorGetRow(sceneCursor);
    if (sceneCursorEnd == 0) {
        x3_groupSlotKeyRecordFill(slotAttributes, groupId, groupBlock->seedFirst);
        secondSlotIndex = groupBlock->seedSecond - 1;
        x3_gReplayRequest[1] = slotAttributes[4];
        x3_groupSlotKeyRecordFill(slotAttributes, groupId, secondSlotIndex);
        x3_gReplayRequest[2] = slotAttributes[4];
    } else {
        x3_groupSlotKeyRecordFill(slotAttributes, groupId, seededSlotIndex);
        x3_gReplayRequest[1] = slotAttributes[4];
        x3_gReplayRequest[2] = slotAttributes[5];
    }
    if ((&x3_gDataModeScreen)->swimsuitOn != 0) {
        x3_gReplayRequest[0] = 1;
    } else {
        x3_gReplayRequest[0] = 0;
    }
    ((BootModeView *)&x3_gGameBootMode)->mode = 2;
    gGameLoopCallbacks[0] = 0;
    (&x3_gDataModeScreen)->stateIndex = 3;
    (&x3_gDataModeScreen)->eventScreenPhase = 1;
}

void x3_memoryCodeSceneCursorUpdate(void);
void x3_memoryCodePictureSelect(void);
extern s32 gDataModeKeyGuideDone[];
extern s8 gDataModePendingStepCode[];
extern void *gDataModeStepCallbackSlot[];

/*
 * Memory Code event screen step: pad bits 0x20 and 0x40 change stateA of the Memory Code event block, 0x80 toggles the
 * sheet ready flag, 0x10 installs dataMenuInit.
 */
void x3_memoryCodeEventScreenStep(void) {
    MemoryCodeEventBlock *block;
    void (*nextCallback)(void);

    block = (MemoryCodeEventBlock *)x3_gMemoryCodeEventBlockSet;
    if (block->stateA != 0) {
        if (x3_menuPadPressedTest(0x20)) {
            x3_seVoiceStartDefault(2);
            block->stateA = 0;
            x3_memoryCodeSceneCursorUpdate();
            if (gDataModeKeyGuideDone[0] == 0) {
                x3_dataModeKeyGuideSet(3);
            }
        }
        if (x3_menuPadPressedTest(0x40)) {
            x3_seVoiceStartDefault(8);
            gDataModeStepCallbackSlot[0] = nextCallback = x3_memoryCodeChapterListInit;
            nextCallback();
        }
    } else {
        if (x3_menuPadPressedTest(0x20)) {
            x3_seVoiceStartDefault(2);
            gDataModePendingStepCode[0] = 2;
        }
        if (x3_menuPadPressedTest(0x40)) {
            x3_seVoiceStartDefault(8);
            block->stateA = 1;
            block->unk_1FF8 = -1;
            block->unk_1FEC = 0;
            x3_memoryCodePictureSelect();
            if (gDataModeKeyGuideDone[0] == 0) {
                x3_dataModeKeyGuideSet(2);
            }
        }
        if (x3_menuPadPressedTest(0x80) && ((MemoryCodeEventBlock *)x3_gMemoryCodeEventBlockSet)->ctlA != 2) {
            x3_seVoiceStartDefault(7);
            if (x3_gDataModeScreen.swimsuitOn != 0) {
                x3_gDataModeScreen.swimsuitOn = 0;
            } else {
                x3_gDataModeScreen.swimsuitOn = 1;
            }
        }
    }
    if (x3_menuPadPressedTest(0x10)) {
        x3_jpegBuffersRelease();
        x3_seVoiceStartDefault(8);
        gDataModeStepCallbackSlot[0] = nextCallback = x3_dataMenuInit;
        nextCallback();
    }
}

#define BLK ((MemoryCodeEventBlock *)x3_gMemoryCodeEventBlockSet)

/*
 * Memory Code key guide handler: compares the block's stateB with stateA and ctlB with ctlA, then installs the
 * sheet setup dataModeKeyGuideSet that matches the new state.
 */
void x3_memoryCodeKeyGuideUpdate(void) {
    if (x3_gDataModeScreen.swimsuitAllowed != 0) {
        if (BLK->stateB != BLK->stateA) {
            if (BLK->stateA != 0) {
                x3_dataModeKeyGuideSet(2);
            } else if (BLK->ctlB != BLK->ctlA && BLK->ctlA == 2) {
                x3_dataModeKeyGuideSet(3);
            } else {
                x3_dataModeKeyGuideSet(4);
            }
        }
        if (BLK->stateA == 0) {
            if (BLK->ctlB != BLK->ctlA) {
                if (BLK->ctlA == 2) {
                    x3_dataModeKeyGuideSet(3);
                } else if (x3_gDataModeScreen.swimsuitOn != 0) {
                    x3_dataModeKeyGuideSet(5);
                } else {
                    x3_dataModeKeyGuideSet(4);
                }
            } else if (x3_gDataModeScreen.swimsuitOn != x3_gDataModeScreen.swimsuitShown) {
                if (BLK->ctlB == 2) {
                    x3_dataModeKeyGuideSet(3);
                } else if (x3_gDataModeScreen.swimsuitOn != 0) {
                    x3_dataModeKeyGuideSet(5);
                } else {
                    x3_dataModeKeyGuideSet(4);
                }
            }
        }
    }
}

s32 x3_memoryCodePictureRead(s32 a0);

/*
 * Refreshes the slot flag of the Memory Code event block when counter B or counter A moved: it refills the slot words
 * from the seed tables and calls memoryCodePictureRead when the flag changed or the gate is open.
 */
void x3_memoryCodePictureSelect(void) {
    ListCursor *sceneCursor;
    s32 slotAttributes[8];
    s32 groupId;
    s32 eventCountSeen;
    s32 sceneCountSeen;
    s32 sceneCursorStart;
    s32 sceneCursorEnd;
    s32 previousSlotFlag;
    s32 slotFlag;

    groupId = BLK->groupByte + 2;
    if (BLK->stateA != 0) {
        eventCountSeen = BLK->unk_1FF8;
        if (eventCountSeen != x3_listCursorGetPosition(&BLK->eventCursor)) {
            x3_groupSlotKeyRecordFill(slotAttributes, groupId, BLK->slots[x3_listCursorGetPosition(&BLK->eventCursor)]);
            BLK->unk_1FE8 = slotAttributes[7];
        }
    } else {
        eventCountSeen = BLK->unk_1FF8;
        if (eventCountSeen != x3_listCursorGetPosition(&BLK->eventCursor)) {
            x3_groupSlotKeyRecordFill(slotAttributes, groupId, BLK->slots[x3_listCursorGetPosition(&BLK->eventCursor)]);
            BLK->unk_1FE8 = slotAttributes[7];
        }
        sceneCursor = &BLK->sceneCursor;
        sceneCountSeen = BLK->unk_1FF9;
        if (sceneCountSeen != x3_listCursorGetPosition(sceneCursor)) {
            sceneCursorStart = x3_listCursorGetWindowStart(sceneCursor);
            sceneCursorEnd = x3_listCursorGetRow(sceneCursor);
            if (sceneCursorEnd == 0) {
                x3_groupSlotKeyRecordFill(slotAttributes, groupId, BLK->slots[x3_listCursorGetPosition(&BLK->eventCursor)]);
                BLK->unk_1FE8 = slotAttributes[7];
            } else {
                x3_groupSlotKeyRecordFill(slotAttributes, groupId, BLK->seedFirst + sceneCursorEnd + sceneCursorStart - 1);
                BLK->unk_1FE8 = slotAttributes[4];
            }
        }
    }
    slotFlag = BLK->unk_1FE8;
    previousSlotFlag = BLK->unk_1FEC;
    if (slotFlag != previousSlotFlag || (x3_gDataModeScreen.discCheckPrevious <= 0 && (&x3_gDataModeScreen)->discCheck > 0)) {
        x3_memoryCodePictureRead(slotFlag);
    }
}

typedef struct EventScreenBlockView {
    u8 unmodeled_0000[0x28];
    u8 eventCursor[0x28];
    u8 sceneCursor[0xA30];
    u8 slotsA[5][0x100];
    u8 slotsB[14][0x100];
    u8 unmodeled_1D80[0x4];
    s32 previousReady;
    u8 unmodeled_1D88[0x58];
    u8 statusA[0x100];
    u8 statusB[0x100];
    s32 busy;
    s32 busyPrevious;
    s32 flagsNow;
    s32 flagsPrevious;
    s16 rangeStart;
    s16 rangeEnd;
    u8 unmodeled_1FF4[1];
    s8 ready;
    s8 entryCount;
    u8 unmodeled_1FF7[1];
    s8 previousCount;
    s8 secondCount;
    u8 modeNow;
    u8 modePrevious;
} EventScreenBlockView;

void x3_xglCdArcReset();
void x3_memoryCodeEventRowsFill(void);
void x3_memoryCodeSceneRowsFill(void);

#define EVENT_SCREEN_BLOCK (*(EventScreenBlockView *)&x3_gMemoryCodeEventBlockSet)

/*
 * Event screen phase tick: refreshes the ready counts from counters A and B, reloads the slot lists when they
 * change, then dispatches on eventScreenPhase (0/1 normal, 2 waits for pad bit 0x40, 3 resets the CD arc and
 * re-arms the planes).
 */
void x3_memoryCodeEventScreenTick(void) {
    s8 readyCount;
    s32 counterTotal;

    x3_gDataModeScreen.discCheck = x3_xglCdDiskCheck();
    switch (x3_gDataModeScreen.eventScreenPhase) {
    case 0:
    case 1:
        if (EVENT_SCREEN_BLOCK.busy != 0) {
            x3_listCursorUpdate(&x3_gMemoryCodeEventBlockSet);
            if (EVENT_SCREEN_BLOCK.busy != 0) {
                x3_listCursorSetButtonPair(EVENT_SCREEN_BLOCK.eventCursor, 0);
                goto flagSet;
            }
        }
        x3_listCursorSetButtonPair(EVENT_SCREEN_BLOCK.eventCursor, 2);
    flagSet:
        counterTotal = x3_listCursorGetPosition(&x3_gMemoryCodeEventBlockSet);
        EVENT_SCREEN_BLOCK.ready = counterTotal;
        readyCount = counterTotal;
        if (EVENT_SCREEN_BLOCK.previousReady != readyCount) {
            x3_memoryCodeBuildEvents(readyCount + 2);
            x3_memoryCodeCountUnlockedEvents();
            if (EVENT_SCREEN_BLOCK.entryCount >= 6) {
                x3_listCursorSetItemCount(EVENT_SCREEN_BLOCK.eventCursor, EVENT_SCREEN_BLOCK.entryCount);
                x3_listCursorSet(EVENT_SCREEN_BLOCK.eventCursor, 0, 0, 5);
            } else {
                x3_listCursorSetItemCount(EVENT_SCREEN_BLOCK.eventCursor, EVENT_SCREEN_BLOCK.entryCount);
                x3_listCursorSet(EVENT_SCREEN_BLOCK.eventCursor, 0, 0, EVENT_SCREEN_BLOCK.entryCount);
            }
            EVENT_SCREEN_BLOCK.previousCount = -1;
        }
        if (x3_gDataModeScreen.discCheck > 0) {
            x3_listCursorUpdate(EVENT_SCREEN_BLOCK.eventCursor);
        }
        if (EVENT_SCREEN_BLOCK.busy == 0 && x3_gDataModeScreen.discCheck > 0) {
            x3_listCursorUpdate(EVENT_SCREEN_BLOCK.sceneCursor);
        }
        if (EVENT_SCREEN_BLOCK.previousCount != x3_listCursorGetPosition(EVENT_SCREEN_BLOCK.eventCursor)) {
            x3_memoryCodeSceneCursorUpdate();
        }
        x3_memoryCodePictureSelect();
        x3_memoryCodeEventRowsFill();
        x3_memoryCodeSceneRowsFill();
        x3_gDataModeScreen.sheetIndex = 0;
        if (x3_gDataModeScreen.discCheck > 0 && *((s8 *)&x3_gMemoryCodeEventBlockSet + 0x1FFC) != 0) {
            x3_memoryCodeEventScreenStep();
        }
        x3_memoryCodeKeyGuideUpdate();
        x3_gDataModeScreen.unk_400 = x3_listCursorGetWindowStart(EVENT_SCREEN_BLOCK.sceneCursor);
        x3_gDataModeScreen.unk_3F8 = x3_listCursorGetRow(EVENT_SCREEN_BLOCK.sceneCursor);
        EVENT_SCREEN_BLOCK.previousCount = x3_listCursorGetPosition(EVENT_SCREEN_BLOCK.eventCursor);
        EVENT_SCREEN_BLOCK.secondCount = x3_listCursorGetPosition(EVENT_SCREEN_BLOCK.sceneCursor);
        EVENT_SCREEN_BLOCK.previousReady = EVENT_SCREEN_BLOCK.ready;
        EVENT_SCREEN_BLOCK.busyPrevious = EVENT_SCREEN_BLOCK.busy;
        if (EVENT_SCREEN_BLOCK.busy == 0) {
            x3_gDataModeScreen.swimsuitShown = x3_gDataModeScreen.swimsuitOn;
        }
        EVENT_SCREEN_BLOCK.modePrevious = EVENT_SCREEN_BLOCK.modeNow;
        EVENT_SCREEN_BLOCK.flagsPrevious = EVENT_SCREEN_BLOCK.flagsNow;
        break;
    case 2:
        if (x3_gDataModeScreen.discCheck > 0) {
            if (x3_menuPadPressedTest(0x40) != 0) {
                x3_gDataModeScreen.eventScreenPhase = 1;
            }
        }
        break;
    case 3:
        x3_xglCdArcReset();
        x3_gDataModeScreen.eventScreenPhase = 1;
        x3_memoryCodeStartReplay();
        break;
    }
    x3_gDataModeScreen.unk_3E8 = x3_listCursorGetWindowStart(&x3_gMemoryCodeEventBlockSet);
    x3_gDataModeScreen.unk_3E0 = x3_listCursorGetRow(&x3_gMemoryCodeEventBlockSet);
    x3_gDataModeScreen.discCheckPrevious = x3_gDataModeScreen.discCheck;
}

typedef struct GaugeEntry {
    u16 fillX;
    u16 unmodeled_02;
    u16 fillY;
    u16 unmodeled_06;
    u16 boxX;
    u16 unmodeled_0A;
    u16 boxY;
    u16 unmodeled_0E;
    u16 boxWidth;
    u16 unmodeled_12;
    u16 boxHeight;
    u16 unmodeled_16;
} GaugeEntry;

typedef struct GaugeLayout {
    u8 unmodeled_00[0x10];
    GaugeEntry gauges[2];
} GaugeLayout;

typedef struct EventScreenGaugeView {
    u8 unmodeled_0000[0x28];
    u8 eventCursor[0x28];
    u8 sceneCursor[0xA30];
    u8 slotsA[5][0x100];
    u8 slotsB[14][0x100];
    u8 unmodeled_1D80[0x60];
    u8 statusA[0x100];
    u8 statusB[0x100];
    s32 busy;
    u8 unmodeled_1FE4[0xC];
    s16 rangeStart;
    s16 rangeEnd;
    u8 unmodeled_1FF4[1];
    s8 ready;
    s8 entryCount;
    u8 unmodeled_1FF7[5];
} EventScreenGaugeView;

s32 x3_listFrameDraw();
s32 x3_sineWaveMidGet();
void x3_memoryCodeEventBarDraw();

/*
 * Draws the gauge of the Memory Code event block: the status box, the five slot strings and the fill bar of the active
 * group (animated with sineWaveMidGet while busy). kept: the busy and idle branches keep their own call order.
 */
void x3_memoryCodeEventBarDraw(void) {
    FontRect statusBox;
    GaugeLayout *boxLayout;
    s32 slotIndex;

    x3_listFrameDraw((*(EventScreenGaugeView *)&x3_gMemoryCodeEventBlockSet).statusA);
    x3_xglFontBindAtlas();
    boxLayout = (GaugeLayout *)x3_gDataModeLayoutTable;
    statusBox.left = ((boxLayout->gauges[0].boxX + 0x6FF) << 4) + 8;
    statusBox.top = ((boxLayout->gauges[0].boxY + 0x71F) << 4) + 8;
    statusBox.right = ((boxLayout->gauges[0].boxX + boxLayout->gauges[0].boxWidth + 0x6FF) << 4) + 8;
    statusBox.bottom = ((boxLayout->gauges[0].boxY + boxLayout->gauges[0].boxHeight + 0x71F) << 4) + 8;
    x3_scrollBarDraw(&statusBox, (*(EventScreenGaugeView *)&x3_gMemoryCodeEventBlockSet).entryCount, 5,
                  x3_listCursorGetWindowStart((*(EventScreenGaugeView *)&x3_gMemoryCodeEventBlockSet).eventCursor));
    for (slotIndex = 0; slotIndex < 5; slotIndex++) {
        x3_njStringDraw((*(EventScreenGaugeView *)&x3_gMemoryCodeEventBlockSet).slotsA[slotIndex]);
    }
    if ((*(EventScreenGaugeView *)&x3_gMemoryCodeEventBlockSet).busy != 0) {
        FontRect fillBar;
        GaugeLayout *gaugeLayout;
        s32 activeGroup;
        s32 savedColorIndex;

        gaugeLayout = (GaugeLayout *)x3_gDataModeLayoutTable;
        activeGroup = x3_listCursorGetRow((*(EventScreenGaugeView *)&x3_gMemoryCodeEventBlockSet).eventCursor);
        savedColorIndex = x3_xglFontGetDepthIndex();
        x3_fontQueueDepthTest(0);
        fillBar.left = ((gaugeLayout->gauges[0].fillX + 0x6FF) << 4) + 8;
        fillBar.right = ((gaugeLayout->gauges[0].fillX + 0x74D) << 4) + 8;
        fillBar.top = ((gaugeLayout->gauges[0].fillY + activeGroup * 22 + 0x72F) << 4) + 8;
        fillBar.bottom = ((gaugeLayout->gauges[0].fillY + activeGroup * 22 + 0x745) << 4) + 8;
        x3_xglFontSetDepthIndex(0xFFFFF0);
        x3_fontQueueRectTwoColors(&fillBar, 0xE3FF5F,
                               (s32)((u64)(((u32)x3_sineWaveMidGet() >> 1 & 0xFF) + 42) << 24 | 0xE3FF5F), 0x101);
        fillBar.left = ((gaugeLayout->gauges[0].fillX + 0x74D) << 4) + 8;
        fillBar.right = ((gaugeLayout->gauges[0].fillX + 0x7C4) << 4) + 8;
        x3_fontQueueRectTwoColors(&fillBar, (s32)((u64)(((u32)x3_sineWaveMidGet() >> 1 & 0xFF) + 42) << 24 | 0xE3FF5F),
                               0xE3FF5F, 0x101);
        x3_xglFontSetDepthIndex(savedColorIndex);
    } else {
        FontRect fillBar;
        GaugeLayout *gaugeLayout;
        s32 activeGroup;
        s32 savedColorIndex;

        gaugeLayout = (GaugeLayout *)x3_gDataModeLayoutTable;
        activeGroup = x3_listCursorGetRow((*(EventScreenGaugeView *)&x3_gMemoryCodeEventBlockSet).eventCursor);
        savedColorIndex = x3_xglFontGetDepthIndex();
        x3_fontQueueDepthTest(0);
        fillBar.left = ((gaugeLayout->gauges[0].fillX + 0x6FF) << 4) + 8;
        fillBar.right = ((gaugeLayout->gauges[0].fillX + 0x74D) << 4) + 8;
        fillBar.top = ((gaugeLayout->gauges[0].fillY + activeGroup * 22 + 0x72F) << 4) + 8;
        fillBar.bottom = ((gaugeLayout->gauges[0].fillY + activeGroup * 22 + 0x745) << 4) + 8;
        x3_xglFontSetDepthIndex(0xFFFFF0);
        x3_fontQueueRectTwoColors(&fillBar, 0xF98980, 0x4AF98980, 0x101);
        fillBar.left = ((gaugeLayout->gauges[0].fillX + 0x74D) << 4) + 8;
        fillBar.right = ((gaugeLayout->gauges[0].fillX + 0x7C4) << 4) + 8;
        x3_fontQueueRectTwoColors(&fillBar, 0x4AF98980, 0xF98980, 0x101);
        x3_xglFontSetDepthIndex(savedColorIndex);
    }
}

typedef struct GaugeLayoutView {
    u8 unmodeled_00[0x28];
    u16 fillX;
    u16 unmodeled_2A;
    u16 fillY;
    u16 unmodeled_2E;
    u16 boxX;
    u16 unmodeled_32;
    u16 boxY;
    u16 unmodeled_36;
    u16 boxWidth;
    u16 unmodeled_3A;
    u16 boxHeight;
    u16 unmodeled_3E;
} GaugeLayoutView;

void x3_memoryCodeSceneBarDraw();

/*
 * Draws the second highlight gauge (scenes): status box, fourteen slot strings and, when not busy, the fill bar of the
 * active group. kept: the same gauge as memoryCodeEventBarDraw, drawn for the other block.
 */
void x3_memoryCodeSceneBarDraw(void) {
    FontRect statusBox;
    FontRect fillBar;
    GaugeLayoutView *boxLayout;
    GaugeLayoutView *gaugeLayout;
    s32 slotIndex;
    s32 activeGroup;
    s32 savedColorIndex;

    x3_listFrameDraw((*(EventScreenGaugeView *)&x3_gMemoryCodeEventBlockSet).statusB);
    boxLayout = (GaugeLayoutView *)x3_gDataModeLayoutTable;
    statusBox.left = ((boxLayout->boxX + 0x6FF) << 4) + 8;
    statusBox.top = ((boxLayout->boxY + 0x71F) << 4) + 8;
    statusBox.right = ((boxLayout->boxX + boxLayout->boxWidth + 0x6FF) << 4) + 8;
    statusBox.bottom = ((boxLayout->boxY + boxLayout->boxHeight + 0x71F) << 4) + 8;
    x3_scrollBarDraw(&statusBox,
                  (*(EventScreenGaugeView *)&x3_gMemoryCodeEventBlockSet).rangeEnd -
                      (*(EventScreenGaugeView *)&x3_gMemoryCodeEventBlockSet).rangeStart + 1,
                  14, x3_listCursorGetWindowStart((*(EventScreenGaugeView *)&x3_gMemoryCodeEventBlockSet).sceneCursor));
    for (slotIndex = 0; slotIndex < 14; slotIndex++) {
        x3_njStringDraw((*(EventScreenGaugeView *)&x3_gMemoryCodeEventBlockSet).slotsB[slotIndex]);
    }
    if ((*(EventScreenGaugeView *)&x3_gMemoryCodeEventBlockSet).busy != 0) {
        return;
    }
    gaugeLayout = (GaugeLayoutView *)x3_gDataModeLayoutTable;
    activeGroup = x3_listCursorGetRow((*(EventScreenGaugeView *)&x3_gMemoryCodeEventBlockSet).sceneCursor);
    savedColorIndex = x3_xglFontGetDepthIndex();
    x3_fontQueueDepthTest(0);
    fillBar.left = ((gaugeLayout->fillX + 0x6FF) << 4) + 8;
    fillBar.right = ((gaugeLayout->fillX + 0x75C) << 4) + 8;
    fillBar.top = ((gaugeLayout->fillY + activeGroup * 22 + 0x72F) << 4) + 8;
    fillBar.bottom = ((gaugeLayout->fillY + activeGroup * 22 + 0x745) << 4) + 8;
    x3_xglFontSetDepthIndex(0xFFFFF0);
    x3_fontQueueRectTwoColors(&fillBar, 0xE3FF5F, (s32)((u64)(((u32)x3_sineWaveMidGet() >> 1 & 0xFF) + 42) << 24 | 0xE3FF5F),
                           0x101);
    fillBar.left = ((gaugeLayout->fillX + 0x75C) << 4) + 8;
    fillBar.right = ((gaugeLayout->fillX + 0x7E8) << 4) + 8;
    x3_fontQueueRectTwoColors(&fillBar, (s32)((u64)(((u32)x3_sineWaveMidGet() >> 1 & 0xFF) + 42) << 24 | 0xE3FF5F), 0xE3FF5F,
                           0x101);
    x3_xglFontSetDepthIndex(savedColorIndex);
}

s32 x3_memoryCodeDiscMessage(void);
void x3_memoryCodePictureDraw();

/* Draws the row panel, the two gauges and the overlay planes, then moves eventScreenPhase from 2 to 3 once
 * memoryCodeDiscMessage reports done. */
void x3_memoryCodeEventScreenDraw(void) {
    DataModeState *screenState;

    x3_memoryCodeChapterListTitleDraw();
    x3_memoryCodeEventBarDraw();
    x3_memoryCodeSceneBarDraw();
    x3_memoryCodePictureDraw();
    screenState = (&x3_gDataModeScreen);
    if ((screenState->eventScreenPhase == 2) && (x3_memoryCodeDiscMessage() != 0)) {
        screenState->eventScreenPhase = 3;
    }
    x3_memoryCodeDiscMessage();
}

/* Shows the disc check message box for the answer gDataModeScreen.discCheck and draws it when the event screen phase or
 * the answer asks for it; returns the ready flag. */
s32 x3_memoryCodeDiscMessage(void) {
    u8 soundObject[0x2B0];
    s32 ready;
    s32 lookupKey;

    ready = 0;
    x3_noticeBoxInit(soundObject);
    switch (x3_gDataModeScreen.discCheck) {
    case -3:
        x3_noticeBoxSetTitle(soundObject, x3_stateSlotKeyLookup(17));
        ready = 0;
        x3_noticeBoxLayout(soundObject, x3_stateSlotKeyLookup(18));
        break;
    case -2: break;
    case -1:
        x3_noticeBoxSetTitle(soundObject, x3_stateSlotKeyLookup(17));
        if ((s8)gMemoryCodeChapterRow[0] >= 7) {
            ready = 0;
            /* kept: the (u64) argument width decides the cross-jump of cases 21/25. */
            x3_noticeBoxLayout(soundObject, (u64)x3_stateSlotKeyLookup(21));
        } else {
            lookupKey = 20;
            goto loTail;
        }
        break;
    case 1:
        ready = 1;
        if ((s8)gMemoryCodeChapterRow[0] >= 7) {
            x3_noticeBoxSetTitle(soundObject, x3_stateSlotKeyLookup(17));
            ready = 0;
            x3_noticeBoxLayout(soundObject, x3_stateSlotKeyLookup(22));
        }
        break;
    case 2:
        ready = 1;
        if ((s8)gMemoryCodeChapterRow[0] < 7) {
            x3_noticeBoxSetTitle(soundObject, x3_stateSlotKeyLookup(17));
            ready = 0;
            x3_noticeBoxLayout(soundObject, x3_stateSlotKeyLookup(23));
        }
        break;
    case 0:
        x3_noticeBoxSetTitle(soundObject, x3_stateSlotKeyLookup(17));
        if ((s8)gMemoryCodeChapterRow[0] >= 7) {
            ready = 0;
            x3_noticeBoxLayout(soundObject, (u64)x3_stateSlotKeyLookup(25));
        } else {
            lookupKey = 24;
        loTail:
            ready = 0;
            x3_noticeBoxLayout(soundObject, x3_stateSlotKeyLookup(lookupKey));
        }
        break;
    }
    if (x3_gDataModeScreen.eventScreenPhase == 2) {
        x3_noticeBoxDraw(soundObject);
        return ready;
    }
    if (x3_gDataModeScreen.discCheck == -1 || x3_gDataModeScreen.discCheck == -3 || x3_gDataModeScreen.discCheck == 0) {
        x3_noticeBoxDraw(soundObject);
    }
    return ready;
}

static s32 gSceneSetupDone;

/* Polls the menu pad bits 0x40 and 0x10; either one arms the scene (stateIndex 2, group rows
 * init, sheet gDataModeSheetName) and sets gSceneSetupDone. Returns gSceneSetupDone. */
s32 x3_tuSceneSetupPoll(void) {
    gSceneSetupDone = 0;
    x3_menuPadUpdate();
    x3_menuPadPressedTest(0x20);
    if (x3_menuPadPressedTest(0x40) != 0) {
        DataModeState *armState;
        armState = (&x3_gDataModeScreen);
        armState->stateIndex = 2;
        x3_dataModeRebuild();
        armState->stateIndex = 2;
        armState->frameCallback = x3_dataMenuInit;
        x3_helpLineSetText(x3_gDataModeSheetName);
        x3_helpLineUpdate();
        gSceneSetupDone = 1;
    }
    if (x3_menuPadPressedTest(0x10) != 0) {
        DataModeState *armState;
        armState = (&x3_gDataModeScreen);
        armState->stateIndex = 2;
        x3_dataModeRebuild();
        armState->stateIndex = 2;
        armState->frameCallback = x3_dataMenuInit;
        x3_helpLineSetText(x3_gDataModeSheetName);
        x3_helpLineUpdate();
        gSceneSetupDone = 1;
    }
    return gSceneSetupDone;
}

s32 x3_partyOwnsItem(s32 mode, s32 key);
s32 x3_gameClearedTest();

/*
 * Checks the master flag, then the key ranges 65..74 (type 2) and 49 (type 8); returns 0 when the master flag
 * is clear and 1 otherwise.
 */
s32 x3_dataModeSwimsuitAllowed(void) {
    s32 i;

    if (x3_gameClearedTest() == 0) {
        return 0;
    }
    for (i = 0; i < 10; i++) {
        if (x3_partyOwnsItem(2, i + 65) != 0) {
            break;
        }
    }
    for (i = 0; i <= 0; i++) {
        if (x3_partyOwnsItem(8, i + 49) != 0) {
            break;
        }
    }
    return 1;
}

/* Returns 1 when gameClearedTest is nonzero, otherwise 0. */
s32 x3_masterFlagIsSet(void) {
    return x3_gameClearedTest() != 0;
}

extern unsigned char jpegDecodeStatus[];
s32 x3_xglCdReadQueuedCount();
s32 x3_xglJpegDecode();

/* While the disc check answer is positive and the CD read queue reports 1, decodes the Memory Code picture from the
 * source and destination blocks of the Data mode state; jpegDecodeStatus is 0 while nothing is pending. */
void x3_runJpegDecode(void) {
    DataModeState *screenState = (&x3_gDataModeScreen);
    s32 jpegRequest[8];
    s32 pollStatus;
    s32 jpegSource;

    if (screenState->discCheck <= 0) {
        jpegDecodeStatus[0] = 0;
        return;
    }
    pollStatus = x3_xglCdReadQueuedCount(0);
    if (pollStatus == 1) {
        memset(&jpegRequest[0], 0, 0x20);
        jpegSource = screenState->jpegSource;
        jpegRequest[1] = screenState->jpegDestination;
        jpegRequest[0] = jpegSource;
        x3_xglJpegDecode(&jpegRequest[0]);
        jpegDecodeStatus[0] = pollStatus;
    }
}

extern unsigned char x3_gMemoryCodePicturePath[];
extern unsigned char x3_gMemoryCodePictureNumberText[];

typedef struct {
    long long f_0;
    unsigned short f_8 : 16;
    unsigned char f_A;
} PicturePathRecord;

const char x3_gMemoryCodePictureNumberFormat[8] = "%04d";
const PicturePathRecord x3_gMemoryCodePicturePathPrefix = {0x6d69636d5c67706aLL, 0x5f67, 0};
const char x3_gMemoryCodePictureExtension[16] = ".jpg";

/*
 * Builds the CD path of record recordNumber from the format at "%04d", clears the JPEG buffers and starts
 * the record read that feeds runJpegDecode. Returns the read result, or 0 when no pending count is set.
 */
s32 x3_memoryCodePictureRead(s32 recordNumber) {
    CdFileRequest request;
    DataModeState *screenState;
    PicturePathRecord *record;
    s32 result;
    s32 keyValue;

    result = 0;
    screenState = (&x3_gDataModeScreen);
    if (screenState->discCheck > 0) {
        memset(x3_gMemoryCodePicturePath, 0, 0x80);
        memset(x3_gMemoryCodePictureNumberText, 0, 0xA);
        sprintf(x3_gMemoryCodePictureNumberText, x3_gMemoryCodePictureNumberFormat, recordNumber);
        record = (PicturePathRecord *)x3_gMemoryCodePicturePath;
        record->f_0 = x3_gMemoryCodePicturePathPrefix.f_0;
        keyValue = x3_gMemoryCodePicturePathPrefix.f_8;
        record->f_A = x3_gMemoryCodePicturePathPrefix.f_A;
        record->f_8 = keyValue;
        strcat((s32)x3_gMemoryCodePicturePath, (s32)x3_gMemoryCodePictureNumberText);
        strcat((s32)x3_gMemoryCodePicturePath, (s32)x3_gMemoryCodePictureExtension);
        memset(screenState->jpegSource, 0, 0x9800);
        memset(screenState->jpegDestination, 0, 0x25000);
        jpegDecodeStatus[0] = 0;
        x3_xglCdFileRequestClear(&request);
        request.path = (const char *)x3_gMemoryCodePicturePath;
        request.fileBuffer = screenState->jpegSource;
        request.callback = (void (*)(void *))x3_runJpegDecode;
        request.callbackParam = (int)screenState;
        result = x3_xglCdReadRecordPrepare(&request);
        x3_xglCdWaitQueueDrain(0, 0, 0);
    }
    return result;
}

void x3_njPlaneInit(void *plane);
void x3_njPlaneSetOffset(void *plane, float x, float y);
void x3_njPlaneSetSize(void *plane, float x, float y);
void x3_njPlaneSetTintWord(void *plane, unsigned long long color);
void x3_njPlaneSubmitGsRecords(void *plane);
s32 x3_njPlaneDrawJpgQuad();
s32 x3_xglDirectQueueLoadImage();
s32 x3_xglFontDrawRightAlignedHalfCell();
extern s32 gMemoryCodePictureImageData[];

/*
 * Draws the JPEG overlay planes: with jpegDecodeStatus set, two planes at the positions of gDataModeLayoutTable;
 * otherwise three planes and a right-aligned half-cell label at their centre.
 */
void x3_memoryCodePictureDraw(void) {
    u8 planes[3][192];
    s32 savedStateMask;
    s32 *positionTable;
    s32 *positionTableB;
    s32 centerX;
    s32 centerY;
    s32 centerKeySlot;

    savedStateMask = x3_xglFontGetStateMask();
    x3_njPlaneInit(planes[0]);
    x3_njPlaneInit(planes[1]);
    x3_njPlaneInit(planes[2]);
    if (((s8 *)&jpegDecodeStatus)[0] != 0) {
        positionTable = x3_gDataModeLayoutTable;
        x3_xglDirectQueueLoadImage(gMemoryCodePictureImageData[0], positionTable[18], positionTable[19]);
        x3_njPlaneSetOffset(planes[0], (float)positionTable[16], (float)positionTable[17]);
        x3_njPlaneSetSize(planes[0], (float)(positionTable[18] + 2), (float)(positionTable[19] + 2));
        x3_njPlaneSetTintWord(planes[0], 0x80000000ULL);
        x3_njPlaneSetOffset(planes[1], (float)(positionTable[16] + 1), (float)(positionTable[17] + 1));
        x3_njPlaneSetSize(planes[1], (float)positionTable[18], (float)positionTable[19]);
        x3_njPlaneSetTintWord(planes[1], 0x80808080ULL);
        x3_njPlaneSubmitGsRecords(planes[0]);
        x3_njPlaneDrawJpgQuad(planes[1], positionTable[18], positionTable[19]);
    } else {
        positionTableB = x3_gDataModeLayoutTable;
        x3_njPlaneSetOffset(planes[0], (float)positionTableB[16], (float)positionTableB[17]);
        x3_njPlaneSetSize(planes[0], (float)positionTableB[18], (float)positionTableB[19]);
        x3_njPlaneSetTintWord(planes[0], 0x80000000ULL);
        x3_njPlaneSetOffset(planes[1], (float)(positionTableB[16] + 2), (float)(positionTableB[17] + 2));
        x3_njPlaneSetSize(planes[1], (float)(positionTableB[18] - 4), (float)(positionTableB[19] - 4));
        x3_njPlaneSetTintWord(planes[1], 0x80562E2DULL);
        x3_njPlaneSetOffset(planes[2], (float)(positionTableB[16] + 4), (float)(positionTableB[17] + 4));
        x3_njPlaneSetSize(planes[2], (float)(positionTableB[18] - 8), (float)(positionTableB[19] - 8));
        x3_njPlaneSetTintWord(planes[2], 0x80000000ULL);
        x3_njPlaneSubmitGsRecords(planes[0]);
        x3_njPlaneSubmitGsRecords(planes[1]);
        x3_njPlaneSubmitGsRecords(planes[2]);
        centerX = (positionTableB[16] + positionTableB[18] / 2) << 4;
        centerY = (positionTableB[17] + positionTableB[19] / 2) << 4;
        x3_fontQueueColorState(0x80562E2D);
        centerKeySlot = x3_stateSlotKeyLookup(9);
        x3_xglFontDrawRightAlignedHalfCell((centerX + 28664) & 0xfff8, (centerY + 29048) & 0xfff8, centerKeySlot, 16);
    }
    x3_fontQueueColorState(savedStateMask);
}

extern unsigned char gDataModeSaveAnswer[];

/* Clears the save answer of the Data mode (stores -1). */
void x3_dataModeSaveAnswerClear(void) {
    gDataModeSaveAnswer[0] = -1;
}

/* Stores answer as the save answer of the Data mode. */
void x3_dataModeSaveAnswerSet(s32 answer) {
    gDataModeSaveAnswer[0] = answer;
}

/* Starts a CD read of path into *recordBuffer with no callback and waits for the queue to drain. */
void x3_cdFileReadWait(void **recordBuffer, const char *path) {
    CdFileRequest request;

    x3_xglCdFileRequestClear(&request);
    request.path = path;
    request.fileBuffer = *recordBuffer;
    request.callback = 0;
    request.channel = 0;
    x3_xglCdReadRecordPrepare(&request);
    x3_xglCdWaitQueueDrain(0, 0, 0);
}

/* Initialized data, in address order. */
s32 x3_gDataModeLayoutTable[20] = {16, 47, 16, 47, 16, 72, 213, 72, 16, 142, 245, 72, 478, 72, 16, 340, 16, 232, 205, 179};

unsigned char x3_gMemoryCodePicturePath[128] = {0};

unsigned char x3_gMemoryCodePictureNumberText[16] = {0};

unsigned char x3_gModelViewerSeenFlags[256] = {0};

char x3_gDataModeSheetName[4] = "   ";

/* Uninitialized data, in address order. */
unsigned char x3_stateKeyTableRoot[3653];
static u8 sDataModeStateKeyTail[13352];
static u8 sDataModeUnusedA[1014];
static u8 sDataModeUnusedB[15];
static u8 sDataModeUnusedC[14734];
DataModeState x3_gDataModeScreen;
extern unsigned char gMemoryCodeEventBlockHead[32];

/* .bss/.sbss, autobss: the uninitialized data of this file, in address order. */
static s32 gSceneSetupDone;
/* The decode block, 0x2000 bytes: the code reaches all of it through gMemoryCodeEventBlockSet (MemoryCodeEventBlock
   fields up to +0x1FFC). gMemoryCodeEventBlockHead, gMemoryCodeEventCursor, gMemoryCodeSceneCursor,
   gMemoryCodeEventPlane, gMemoryCodeScenePlane, gMemoryCodeChapterRow and jpegDecodeStatus are inner labels of it
   (extern above). */
unsigned char x3_gMemoryCodeEventBlockSet[0x2000];
