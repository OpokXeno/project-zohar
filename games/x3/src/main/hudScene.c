#include "common.h"
#include "main/helpLine.h"
#include "main/keyGuide.h"

void x3_battleHudBenchOpen(void);

typedef int s32;
#include "main/hudPanels.h"

s32 x3_databaseReturnFalse(void);
void x3_databaseNoop(void);
void x3_xglSleep(void);
extern void (*x3_gRenderCallback)(void);

/* Installs battleHudBenchOpen as the pending-step hook and runs it until it returns non-zero,
   calling databaseReturnFalse/databaseNoop and xglSleep between tries. */
void x3_sceneBattleHudBenchRun(void) {
    s32 hookResult;

    x3_gRenderCallback = x3_battleHudBenchOpen;
    do {
        /* kept: the slot is declared void (*)(void) but the hook returns s32 */
        hookResult = ((s32 (*)(void))x3_gRenderCallback)();
        if (x3_databaseReturnFalse()) {
            x3_databaseNoop();
        }
        x3_xglSleep();
    } while (hookResult == 0);
}

typedef signed char s8;

typedef unsigned char u8;

typedef float f32;

typedef struct SceneWordQuad {
    s32 word0;
    s32 word1;
    s32 word2;
    s32 word3;
} SceneWordQuad;

typedef struct BattleSpoils {
    s32 headWord; /* 0x0000, cleared by sceneSystemsInit */
    u8 unmodeled_0004[0xE2C];
    f32 sceneFloatE30;
    f32 sceneFloatE34;
    f32 sceneFloatE38;
    SceneWordQuad quadPair[2]; /* 0xE3C, written by sceneQuadPairSet */
    u8 unmodeled_0E5C[0xF4];
    s32 sceneWordF50;
    s32 counterA; /* 0xF54, cleared by sceneStateCountersClear */
    s32 sceneWordF58;
    s32 sceneWordF5C;
    s32 sceneWordF60;
    s32 counterB; /* 0xF64, cleared by sceneStateCountersClear */
    u8 unmodeled_0F68[0x04];
    s32 mask;       /* 0xF6C, set to 0xFFFF by sceneSystemsInit */
    s32 sceneFlags; /* 0xF70, bit set/clear pairs below */
} BattleSpoils;

typedef struct KeyGuidePairs {
    s32 firstSelector;
    s32 firstTextId;
    s32 secondSelector;
    s32 secondTextId;
} KeyGuidePairs;

extern void (*gGameLoopCallbacks[])(void);
static unsigned char sceneLinkPairBlock[16];
extern unsigned char x3_gHudSceneStorage[];
extern f32 x3_gHudTimer;

#define gSceneState (*(BattleSpoils *)x3_gHudSceneStorage)
#define gKeyGuidePairs (*(KeyGuidePairs *)sceneLinkPairBlock)

void x3_sceneFrameUpdate(void);
void x3_keyGuideClearEntries(void);
void x3_sceneWordBlockReset(void);
void x3_sceneDrawLayers(void);
void x3_sceneFlagsClearSlots(void);
void x3_boostGaugePlanesReset(void);
void x3_boostGaugeGroupsReset(void);
void x3_sceneCellPlaneReset(void);
void x3_sceneSharedModeSet(s8 mode);
void x3_slotSystemReset(void);
void x3_slotLayoutPlaceAll(s32 mode);
void x3_commandListSystemInit(void);
void x3_sceneStateBlockClear(void);
void x3_reticlesInit(void);
void x3_damageMarkerAClear(void);
void x3_damageMarkerBClear(void);
void x3_damageNumbersReset(void);
void x3_actionBannerInit(void);
void x3_hitReadoutInit(s32 mode);
void x3_battleMessageReset(void);
void x3_unitMarkersClear(void);
void x3_analysisPanelReset(void);
void x3_pointerRingInit(void);
void x3_bannerStateClear(void);
void x3_bannerSetPhase(s32 mode);
s32 x3_hudTextLookup(s32 index);
void x3_sineWavesReset(void);

/* Initialises the scene: the key guide pairs (selectors 8 and 4 with the HUD text keys 0x29 and 0x28), the slot,
   layout, state, menu, effect, key guide, sheet, plane, sound and link subsystems, then clears the flags and sets
   gGameLoopCallbacks[0] to sceneDrawLayers. */
void x3_sceneSystemsInit(void) {
    s32 firstTextId;
    s32 secondTextId;
    x3_commandListSystemInit();
    gKeyGuidePairs.firstSelector = 8;
    firstTextId = x3_hudTextLookup(0x29);
    gKeyGuidePairs.firstTextId = firstTextId;
    gKeyGuidePairs.secondSelector = 4;
    secondTextId = x3_hudTextLookup(0x28);
    gKeyGuidePairs.secondTextId = secondTextId;
    x3_slotSystemReset();
    x3_slotLayoutPlaceAll(0);
    x3_sceneStateBlockClear();
    gSceneState.headWord = 0;
    x3_boostGaugePlanesReset();
    x3_boostGaugeGroupsReset();
    x3_reticlesInit();
    x3_keyGuideReset();
    x3_keyGuideClearEntries();
    x3_keyGuideAddEntry(gKeyGuidePairs.firstSelector, gKeyGuidePairs.firstTextId);
    firstTextId = gKeyGuidePairs.secondSelector;
    x3_keyGuideAddEntry(firstTextId, gKeyGuidePairs.secondTextId);
    x3_keyGuideCommit();
    x3_helpLineReset();
    x3_damageNumbersReset();
    x3_damageMarkerAClear();
    x3_damageMarkerBClear();
    x3_hitReadoutInit(0);
    x3_actionBannerInit();
    x3_unitMarkersClear();
    x3_sceneCellPlaneReset();
    x3_analysisPanelReset();
    x3_battleMessageReset();
    x3_pointerRingInit();
    x3_bannerStateClear();
    x3_bannerSetPhase(0);
    x3_gHudTimer = 0.0f;
    x3_sceneFlagsClearSlots();
    gSceneState.mask = 0xFFFF;
    gSceneState.sceneFlags = 0x4100;
    x3_sceneSharedModeSet(0);
    x3_sineWavesReset();
    x3_sceneFrameUpdate();
    x3_sceneWordBlockReset();
    gGameLoopCallbacks[0] = x3_sceneDrawLayers;
}

/* Clears the scene draw hook gGameLoopCallbacks[0]. */
void x3_sceneHookClear(void) {
    gGameLoopCallbacks[0] = 0;
}

void x3_effectPoolClearTails(void);

/* Runs effectPoolClearTails as the scene hook step. */
void x3_sceneHookRunStep(void) {
    x3_effectPoolClearTails();
}

/* Resets the scene word block at 0xF50..0xF70 to its start-of-scene values. */
void x3_sceneWordBlockReset(void) {
    gSceneState.sceneWordF5C = 1;
    gSceneState.counterB = 0;
    gSceneState.sceneWordF50 = 0;
    gSceneState.sceneWordF60 = 0;
    gSceneState.sceneWordF58 = 0;
    /* kept: the empty do/while(0) is a scheduling barrier; removing it changes the emitted order */
    do {
    } while (0);
    gSceneState.counterA = 0;
}

extern s32 gSceneWordPairFirst[];

/* Returns the word at gSceneWordPairFirst. */
s32 x3_sceneFirstWordGet(void) {
    return gSceneWordPairFirst[0];
}

/* Clears counterA and counterB. */
void x3_sceneStateCountersClear(void) {
    gSceneState.counterA = 0;
    gSceneState.counterB = 0;
}

extern s32 x3_gSceneSecondWord[];

/* Returns the word at gSceneSecondWord. */
s32 x3_sceneSecondWordGet(void) {
    return x3_gSceneSecondWord[0];
}

s32 x3_counterGetValue(void);
void x3_commandListUpdateModes(void);
void x3_sceneCountersResetAndUpdatePacks(void);

/* When counterGetValue is non-zero, resets both scene counters and updates the pack modes. */
void x3_sceneCountersResetAndUpdatePacks(void) {
    if (x3_counterGetValue() != 0) {
        gSceneState.counterA = 0;
        gSceneState.counterB = 0;
        x3_sceneSlotPairsUpdate(0);
        x3_commandListUpdateModes();
    }
}

void x3_slotLayoutUpdate(s32 slot, s32 value);
void x3_boostPromptRowSet(s32 index, f32 value);
extern f32 x3_gBoostPromptRowMinimum[];
void x3_sceneLevelStep(void);

/* Advances the level counters by one step: the level (sceneWordF50) rises while the
   layout is open, three floats are clamped to 0..128, and the slots take clamped levels. */
void x3_sceneLevelStep(void) {
    BattleSpoils *scene = &gSceneState;
    f32 level;
    f32 levelMinusTwo;
    s32 raise = 0;
    f32 levelScale;

    if (scene->sceneWordF5C != 0) {
        scene->sceneWordF50 += 1;
    }
    scene->counterA += 1;
    if (scene->counterA >= 101) {
        scene->counterA = 100;
    }
    x3_slotLayoutUpdate(scene->sceneWordF50, 0);
    scene->counterB = x3_sceneSlotPairsUpdate(scene->counterA);

    level = (f32)scene->sceneWordF50;
    if (6.0f < level) {
        scene->sceneWordF58 = (s32)((level - 6.0f) * 19.166666f);
    }
    if (scene->sceneWordF58 >= 129) {
        scene->sceneWordF58 = 128;
        raise = 1;
    }

    levelScale = 19.166666f;
    scene->sceneFloatE30 = level * levelScale;
    if (128.0f < scene->sceneFloatE30) {
        scene->sceneFloatE30 = 128.0f;
    }
    if (scene->sceneFloatE30 < 0.0f) {
        scene->sceneFloatE30 = 0.0f;
    }
    levelMinusTwo = level - 2.0f;
    scene->sceneFloatE34 = levelMinusTwo * levelScale;
    if (128.0f < scene->sceneFloatE34) {
        scene->sceneFloatE34 = 128.0f;
    }
    if (scene->sceneFloatE34 < 0.0f) {
        scene->sceneFloatE34 = 0.0f;
    }
    scene->sceneFloatE38 = (level - 4.0f) * levelScale;
    if (128.0f < scene->sceneFloatE38) {
        scene->sceneFloatE38 = 128.0f;
    }
    if (scene->sceneFloatE38 < 0.0f) {
        scene->sceneFloatE38 = 0.0f;
    }

    x3_boostPromptRowSet(0, x3_gBoostPromptRowMinimum[0] - levelMinusTwo * 10.0f);
    x3_boostPromptRowSet(1, x3_gBoostPromptRowMinimum[0] - ((f32)scene->sceneWordF50 - 4.0f) * 10.0f);
    x3_boostPromptRowSet(2, x3_gBoostPromptRowMinimum[0] - ((f32)scene->sceneWordF50 - 6.0f) * 10.0f);

    if (raise != 0) {
        if (128.0f <= scene->sceneFloatE38) {
            scene->sceneWordF5C = 0;
            scene->sceneWordF60 = 1;
        }
    }
}

void x3_boostGaugeAnimate(void);
void x3_boostGaugeBarsUpdate(void);
void x3_sceneCellPlaneFollow(void);
void x3_slotPulseUpdate(s32 mode);
void x3_sceneSlotPairUpdate(s32 mode);
void x3_reticlesTick(void);
void x3_damageMarkerATick(void);
void x3_damageMarkerBTick(void);
void x3_damageNumbersStep(s32 mode);
void x3_actionBannerFadeUpdate(void);
void x3_hitReadoutUpdate(void);
void x3_battleMessageStep(void);
void x3_unitMarkersStep(void);
void x3_analysisPanelStep(void);
void x3_pointerRingStep(void);
void x3_bannerSlideUpdate(void);
void x3_sineWavesAdvance(void);

/* Advances the scene timer (wrapping at 2*pi) and runs the per-frame update chain. */
void x3_sceneFrameUpdate(void) {
    f32 timer;

    timer = x3_gHudTimer + 0.2f;
    if (6.2831855f < timer) {
        x3_gHudTimer = 0.0f;
    } else {
        x3_gHudTimer = timer;
    }
    x3_sineWavesAdvance();
    x3_sceneLevelStep();
    x3_commandListUpdateModes();
    x3_reticlesTick();
    x3_slotPulseUpdate(0);
    x3_sceneSlotPairUpdate(0);
    x3_boostGaugeAnimate();
    x3_boostGaugeBarsUpdate();
    x3_actionBannerFadeUpdate();
    x3_damageNumbersStep(1);
    x3_damageMarkerATick();
    x3_hitReadoutUpdate();
    x3_damageMarkerBTick();
    x3_unitMarkersStep();
    x3_sceneCellPlaneFollow();
    x3_analysisPanelStep();
    x3_battleMessageStep();
    x3_keyGuideUpdate();
    x3_helpLineSetText(x3_commandListCurrentValue());
    x3_helpLineUpdate();
    x3_bannerSlideUpdate();
    x3_pointerRingStep();
    x3_sceneCountersResetAndUpdatePacks();
}

void x3_xglFontBindAtlas(void);
void x3_xglFontFlush(void);
void x3_hudSheetFrameDraw(void);
void x3_hudKeyGuideDraw(s32 value);
s32 x3_xglFontGetAlphaScale(void);
void x3_xglFontSetAlphaScale(s32 alphaScale);
void x3_slotSetWordA(s32 slot, s32 value);
s32 x3_slotGetWordA(s32 slot);
void x3_sceneDispatchGroupUpdate(void);
void x3_wavePlaneDraw(void);
void x3_boostGaugeDraw(void);
void x3_effectPoolPlanePass(void);
void x3_targetPanelDraw(s32 mode);
void x3_reticlesClearActors(void);
void x3_commandListTickModeBOff(void);
void x3_hudSlotPanelsDraw(s32 mode);
void x3_boostPromptDraw(void);
void x3_breakGlowDraw(s32 slot);
void x3_commandListModeBDraw(void);
void x3_sceneCellUpdateIfEnabled(void);
void x3_actionBannerDraw(void);
void x3_damageMarkerATexts(void);
void x3_damageNumbersDraw(void);
void x3_damageMarkerBTexts(void);
void x3_hitReadoutDraw(void);
void x3_unitMarkersDraw(void);
void x3_analysisPanelDraw(s32 mode);
void x3_battleMessageDraw(void);
void x3_pointerRingDraw(void);
void x3_bannerDraw(void);
void x3_sceneHookRunStep(void);

/* Runs the per-frame scene layers; most are gated by a sceneFlags bit and a non-zero mask. */
void x3_sceneDrawLayers(void) {
    x3_xglFontBindAtlas();
    if ((gSceneState.sceneFlags & 0x200) != 0 && gSceneState.mask != 0) {
        x3_slotSetWordA(0, 1);
    } else {
        x3_slotSetWordA(0, 0);
    }
    if ((gSceneState.sceneFlags & 0x400) != 0 && gSceneState.mask != 0) {
        x3_slotSetWordA(1, 1);
    } else {
        x3_slotSetWordA(1, 0);
    }
    if ((gSceneState.sceneFlags & 0x800) != 0 && gSceneState.mask != 0) {
        x3_slotSetWordA(2, 1);
    } else {
        x3_slotSetWordA(2, 0);
    }
    if ((gSceneState.sceneFlags & 0x1000) != 0 && gSceneState.mask != 0) {
        x3_slotSetWordA(3, 1);
    } else {
        x3_slotSetWordA(3, 0);
    }
    x3_xglFontBindAtlas();
    if ((gSceneState.sceneFlags & 0x8) != 0 && gSceneState.mask != 0) {
        x3_sceneDispatchGroupUpdate();
        x3_wavePlaneDraw();
    }
    if ((gSceneState.sceneFlags & 0x20) != 0 && gSceneState.mask != 0) {
        x3_boostGaugeDraw();
    }
    if ((gSceneState.sceneFlags & 0x40) != 0 && gSceneState.mask != 0) {
        x3_effectPoolPlanePass();
        x3_targetPanelDraw(0);
    } else {
        x3_reticlesClearActors();
    }
    if ((gSceneState.sceneFlags & 0x1) != 0 && gSceneState.mask != 0) {
        x3_commandListTickModeBOff();
    }
    x3_hudSlotPanelsDraw(0);
    if ((gSceneState.sceneFlags & 0x2000) != 0 && gSceneState.mask != 0) {
        x3_boostPromptDraw();
    }
    if (x3_slotGetWordA(0) != 0) {
        x3_breakGlowDraw(0);
    }
    if (x3_slotGetWordA(1) != 0) {
        x3_breakGlowDraw(1);
    }
    if (x3_slotGetWordA(2) != 0) {
        x3_breakGlowDraw(2);
    }
    if (x3_slotGetWordA(3) != 0) {
        x3_breakGlowDraw(3);
    }
    if ((gSceneState.sceneFlags & 0x2) != 0 && gSceneState.mask != 0) {
        x3_commandListModeBDraw();
        x3_hudSheetFrameDraw();
    } else if ((gSceneState.sceneFlags & 0x1) != 0 && gSceneState.mask != 0) {
        x3_sceneCellUpdateIfEnabled();
    }
    if ((gSceneState.sceneFlags & 0x4000) != 0 && gSceneState.mask != 0) {
        x3_actionBannerDraw();
    }
    if ((gSceneState.sceneFlags & 0x100) != 0 && gSceneState.mask != 0) {
        x3_damageMarkerATexts();
        x3_damageNumbersDraw();
        x3_damageMarkerBTexts();
    }
    x3_hitReadoutDraw();
    if ((gSceneState.sceneFlags & 0x10) != 0 && gSceneState.mask != 0) {
        s32 savedAlpha = x3_xglFontGetAlphaScale();
        x3_xglFontSetAlphaScale((u8)gSceneState.sceneWordF58);
        x3_hudKeyGuideDraw(0xB);
        x3_xglFontSetAlphaScale(savedAlpha & 0xFF);
    }
    if ((gSceneState.sceneFlags & 0x80) != 0 && gSceneState.mask != 0) {
        x3_hudSheetFrameDraw();
    }
    x3_unitMarkersDraw();
    x3_analysisPanelDraw(0);
    x3_battleMessageDraw();
    x3_pointerRingDraw();
    x3_bannerDraw();
    x3_sceneHookRunStep();
    x3_xglFontFlush();
}

extern s32 x3_sceneMaskBits[];

/* Sets sceneMaskBits[0] to 0xFFFF when maskOn is non-zero, to 0 otherwise. */
void x3_sceneMaskSet(s32 maskOn) {
    if (maskOn != 0) {
        x3_sceneMaskBits[0] = 0xFFFF;
        return;
    }
    x3_sceneMaskBits[0] = 0;
}

s32 x3_commandListGetCurrentField(void);

/* Returns the current pack field from commandListGetCurrentField. */
s32 x3_sceneStateTick(void) {
    return x3_commandListGetCurrentField();
}

typedef struct PackQuad {
    s32 w0;
    s32 w4;
    s32 w8;
    s32 w12;
} PackQuad;

typedef struct PackCall {
    s32 w0;
    s32 w4;
    s32 w8;
    u8 unmodeled_0C[4];
    s32 w16;
    s32 index;
} PackCall;

void x3_commandListClearPendingFlag(void);
void x3_commandListModeAAppendEntry(PackCall *call);

/* Calls commandListModeAAppendEntry for each PackQuad record, passing a PackCall built from it. */
void x3_mrPackModeAAppendRecords(PackQuad *records, s32 count) {
    PackCall call;
    s32 i;

    x3_commandListClearPendingFlag();
    for (i = 0; i < count; i++) {
        call.index = i;
        call.w0 = records[i].w0;
        call.w4 = records[i].w4;
        call.w8 = records[i].w8;
        call.w16 = records[i].w12;
        x3_commandListModeAAppendEntry(&call);
    }
}

void x3_njPlanePendingSet(s32 plane);
void x3_commandListArmModeB(void);

/* Opens a B command list: sets HUD flag 0x2; modes 2..5 and 7 pick a plane through njPlanePendingSet and call
 * commandListArmModeB, modes 1 and 6 only set the flag. */
void x3_hudCommandListOpen(s32 mode) {
    gSceneState.sceneFlags |= 2;
    switch (mode - 1) {
    case 0:
    case 5: break;
    case 1:
        x3_njPlanePendingSet(4);
        x3_commandListArmModeB();
        return;
    case 2:
        x3_njPlanePendingSet(3);
        x3_commandListArmModeB();
        return;
    case 4:
        x3_njPlanePendingSet(2);
        x3_commandListArmModeB();
        return;
    case 3:
        x3_njPlanePendingSet(6);
        x3_commandListArmModeB();
        return;
    case 6:
        x3_njPlanePendingSet(5);
        x3_commandListArmModeB();
        break;
    }
}

void x3_commandListArmModeA(void);

/* Clears scene flag 0x2 and arms pack mode A through commandListArmModeA. */
void x3_hudCommandListClose(void) {
    gSceneState.sceneFlags &= 0xFFFD;
    x3_commandListArmModeA();
}

typedef struct PackLatchRecord {
    void *w0;
    s32 w4;
    s32 w8;
    void *w12;
} PackLatchRecord;

typedef struct PackCallLatch {
    void *w0;
    s32 w4;
    s32 w8;
    s32 statusLatch;
    void *w16;
    s32 index;
} PackCallLatch;

void x3_commandListClearStatusLatch(void);
void x3_commandListModeBAppendEntry(void *call);

/* Calls commandListModeBAppendEntry for each record, passing a PackCallLatch built from it with a cleared status latch.
 */
void x3_mrPackModeBAppendLatchRecords(PackLatchRecord *records, s32 count) {
    PackCallLatch call;
    s32 i;

    x3_commandListClearStatusLatch();
    for (i = 0; i < count; i++) {
        call.index = i;
        call.w0 = records[i].w0;
        call.w4 = records[i].w4;
        call.w8 = records[i].w8;
        call.w16 = records[i].w12;
        call.statusLatch = 0;
        x3_commandListModeBAppendEntry(&call);
    }
}

typedef struct PackRecord5 {
    void *w0;
    s32 w4;
    s32 w8;
    s32 w12;
    void *w16;
} PackRecord5;

typedef struct PackCallWide {
    void *w0;
    s32 w4;
    s32 w8;
    s32 w12;
    void *w16;
    s32 index;
} PackCallWide;

/* Calls commandListModeBAppendEntry for each PackRecord5, passing a PackCallWide built from it. */
void x3_mrPackModeBAppendWideRecords(PackRecord5 *records, s32 count) {
    PackCallWide call;
    s32 i;

    x3_commandListClearStatusLatch();
    for (i = 0; i < count; i++) {
        call.index = i;
        call.w0 = records[i].w0;
        call.w4 = records[i].w4;
        call.w8 = records[i].w8;
        call.w12 = records[i].w12;
        call.w16 = records[i].w16;
        x3_commandListModeBAppendEntry(&call);
    }
}

void x3_commandListClearStates(void);

/* Clears the pack state blocks through commandListClearStates. */
void x3_sceneStateBlocksClear(void) {
    x3_commandListClearStates();
}

void x3_commandListTickStateA(void);

/* Ticks pack state A through commandListTickStateA. */
void x3_sceneStateRelease(void) {
    x3_commandListTickStateA();
}

void x3_commandListStepCurrent(void);

/* Steps the current pack state through commandListStepCurrent. */
void x3_sceneStateDispatch(void) {
    x3_commandListStepCurrent();
}

void x3_commandListUpdateByState(void);
void x3_commandListCheckCurrentEntry(void);
void x3_commandListRefreshModeB(void);
void x3_commandListUpdateModeB(void);
void x3_commandListFinishCurrent(void);
void x3_commandListFlushCurrent(void);

/* Dispatches the pack update for mode 1..6. */
void x3_mrPackDispatchMode(s32 mode) {
    switch (mode) {
    case 1: x3_commandListUpdateByState(); return;
    case 2: x3_commandListCheckCurrentEntry(); return;
    case 4: x3_commandListRefreshModeB(); return;
    case 3: x3_commandListUpdateModeB(); return;
    case 5: x3_commandListFinishCurrent(); return;
    case 6: x3_commandListFlushCurrent(); break;
    }
}

typedef struct SlotTail {
    s32 field2C;
    s32 field30;
} SlotTail;

typedef struct SlotParam {
    s32 field00;
    s32 field04;
    s32 field08;
    s32 field0C;
    s32 field10;
    s32 field14;
    s32 field18;
    s32 field1C;
    s32 field20;
    s32 field24;
    s32 field28;
    SlotTail tail;
} SlotParam;

void x3_slotSetWordB(s32 slot, s32 value);
void x3_slotSetPairA(s32 slot, s32 a, s32 b);
void x3_slotSetCounterPairs(s32 slot, s32 a, s32 b);
void x3_slotSetPairB(s32 slot, s32 a, s32 b);
void x3_slotSetWordE(s32 slot, s32 value);
void x3_slotSetWordH(s32 slot, s32 value);
void x3_slotSetWordMaskedF(s32 slot, s32 value);
void x3_slotSetWordG(s32 slot, s32 value);
void x3_slotSetStyleBytes(s32 slot, SlotTail *tail);
void x3_reservePanelSetName(s32 slot, s32 value);
void x3_reservePanelSetHp(s32 slot, s32 a, s32 b);
void x3_reservePanelSetEp(s32 slot, s32 a, s32 b);
void x3_reservePanelSetBreak(s32 slot, s32 a, s32 b);

/* Copies the parameter record and passes its fields to the setters of slot slotIndex: 1..3 and 5 set scene slots 0..3,
   6..9 set the draw tables of slots 0..3. */
void x3_sceneSlotParamApply(s32 slotIndex, SlotParam *params) {
    SlotParam slotParams;
    SlotParam *record;

    slotParams = *params;
    record = &slotParams;
    switch (slotIndex) {
    case 1:
        x3_slotSetWordB(0, record->field00);
        x3_slotSetPairA(0, record->field04, record->field08);
        x3_slotSetCounterPairs(0, record->field0C, record->field10);
        x3_slotSetPairB(0, record->field14, record->field18);
        x3_slotSetWordE(0, record->field1C);
        x3_slotSetWordMaskedF(0, record->field24);
        x3_slotSetWordG(0, record->field28);
        x3_slotSetStyleBytes(0, &record->tail);
        x3_slotSetWordH(0, record->field20);
        break;
    case 2:
        x3_slotSetWordB(1, record->field00);
        x3_slotSetPairA(1, record->field04, record->field08);
        x3_slotSetCounterPairs(1, record->field0C, record->field10);
        x3_slotSetPairB(1, record->field14, record->field18);
        x3_slotSetWordE(1, record->field1C);
        x3_slotSetWordMaskedF(1, record->field24);
        x3_slotSetWordG(1, record->field28);
        x3_slotSetStyleBytes(1, &record->tail);
        x3_slotSetWordH(1, record->field20);
        break;
    case 3:
        x3_slotSetWordB(2, record->field00);
        x3_slotSetPairA(2, record->field04, record->field08);
        x3_slotSetCounterPairs(2, record->field0C, record->field10);
        x3_slotSetPairB(2, record->field14, record->field18);
        x3_slotSetWordE(2, record->field1C);
        x3_slotSetWordMaskedF(2, record->field24);
        x3_slotSetWordG(2, record->field28);
        x3_slotSetStyleBytes(2, &record->tail);
        x3_slotSetWordH(2, record->field20);
        break;
    case 5:
        x3_slotSetWordB(3, record->field00);
        x3_slotSetPairA(3, record->field04, record->field08);
        x3_slotSetCounterPairs(3, record->field0C, record->field10);
        x3_slotSetPairB(3, record->field14, record->field18);
        x3_slotSetWordE(3, record->field1C);
        x3_slotSetWordMaskedF(3, record->field24);
        x3_slotSetWordG(3, record->field28);
        x3_slotSetStyleBytes(3, &record->tail);
        x3_slotSetWordH(3, record->field20);
        break;
    case 6:
        x3_reservePanelSetName(0, record->field00);
        x3_reservePanelSetHp(0, record->field04, record->field08);
        x3_reservePanelSetEp(0, record->field0C, record->field10);
        x3_reservePanelSetBreak(0, record->field14, record->field18);
        break;
    case 7:
        x3_reservePanelSetName(1, record->field00);
        x3_reservePanelSetHp(1, record->field04, record->field08);
        x3_reservePanelSetEp(1, record->field0C, record->field10);
        x3_reservePanelSetBreak(1, record->field14, record->field18);
        break;
    case 8:
        x3_reservePanelSetName(2, record->field00);
        x3_reservePanelSetHp(2, record->field04, record->field08);
        x3_reservePanelSetEp(2, record->field0C, record->field10);
        x3_reservePanelSetBreak(2, record->field14, record->field18);
        break;
    case 9:
        x3_reservePanelSetName(3, record->field00);
        x3_reservePanelSetHp(3, record->field04, record->field08);
        x3_reservePanelSetEp(3, record->field0C, record->field10);
        x3_reservePanelSetBreak(3, record->field14, record->field18);
        break;
    }
}

void x3_targetPanelSetInfoLevel(s8 value);

/* Passes infoLevel to targetPanelSetInfoLevel. */
void x3_sceneDataByteSet(s8 infoLevel) {
    x3_targetPanelSetInfoLevel(infoLevel);
}

void x3_slotSetDisplayModeAll(s8 value);

/* Passes displayMode to slotSetDisplayModeAll. */
void x3_sceneCellBytesSet(s8 displayMode) {
    x3_slotSetDisplayModeAll(displayMode);
}

void x3_counterSet(s32 value);

/* Passes counterAmount to counterSet, clamped to 0 when it is negative. */
void x3_counterSetNonNegative(s32 counterAmount) {
    x3_counterSet((counterAmount < 0) ? 0 : counterAmount);
}

/* Opens or closes the boost prompts: sets or clears flag 0x2000 and stores bitOn in headWord. */
void x3_hudBoostPromptsSetOpen(s32 bitOn) {
    if (bitOn != 0) {
        gSceneState.sceneFlags |= 0x2000;
    } else {
        gSceneState.sceneFlags &= 0xDFFF;
    }
    gSceneState.headWord = bitOn;
}

/* Sets or clears flag 0x1: the command menu of a unit is open. */
void x3_hudCommandMenuSetOpen(s32 bitOn) {
    if (bitOn != 0) {
        gSceneState.sceneFlags |= 0x1;
        return;
    }
    gSceneState.sceneFlags &= 0xFFFE;
}

/* Shows or hides party panel 1..3: sets or clears the 0x200/0x400/0x800 flag for mode 1..3; mode 4 sets or clears all
 * three. */
void x3_hudPartyPanelSetVisible(s32 mode, s32 bitOn) {
    if (mode == 4) {
        if (bitOn != 0) {
            gSceneState.sceneFlags |= 0xE00;
            return;
        }
        gSceneState.sceneFlags &= 0xF1FF;
        return;
    }
    if (mode == 1) {
        if (bitOn != 0) {
            gSceneState.sceneFlags |= 0x200;
            return;
        }
        gSceneState.sceneFlags &= 0xFDFF;
        return;
    }
    if (mode == 2) {
        if (bitOn != 0) {
            gSceneState.sceneFlags |= 0x400;
            return;
        }
        gSceneState.sceneFlags &= 0xFBFF;
        return;
    }
    if (mode == 3) {
        if (bitOn != 0) {
            gSceneState.sceneFlags |= 0x800;
            return;
        }
        gSceneState.sceneFlags &= 0xF7FF;
    }
}

/* Sets or clears scene flag 0x1000 from bitOn. */
void x3_hudTargetPanelSetVisible(s32 bitOn) {
    if (bitOn != 0) {
        gSceneState.sceneFlags |= 0x1000;
        return;
    }
    gSceneState.sceneFlags &= 0xEFFF;
}

/* Sets or clears scene flag 0x8 from bitOn. */
void x3_hudTurnLaneSetVisible(s32 bitOn) {
    if (bitOn != 0) {
        gSceneState.sceneFlags |= 8;
        return;
    }
    gSceneState.sceneFlags &= 0xFFF7;
}

/* Sets or clears scene flag 0x10 from bitOn. */
void x3_hudFadingTextSetVisible(s32 bitOn) {
    if (bitOn != 0) {
        gSceneState.sceneFlags |= 0x10;
        return;
    }
    gSceneState.sceneFlags &= 0xFFEF;
}

/* Sets or clears scene flag 0x20 from bitOn. */
void x3_hudBoostGaugesSetVisible(s32 bitOn) {
    if (bitOn != 0) {
        gSceneState.sceneFlags |= 0x20;
        return;
    }
    gSceneState.sceneFlags &= 0xFFDF;
}

void x3_reticleAssignActor(s32 enable);

/* Sets or clears scene flag 0x40 from bitOn; clearing it also calls reticleAssignActor. */
void x3_hudReticlesSetVisible(s32 bitOn) {
    if (bitOn != 0) {
        gSceneState.sceneFlags |= 0x40;
        return;
    }
    gSceneState.sceneFlags &= 0xFFBF;
    x3_reticleAssignActor(bitOn);
}

/* Sets or clears scene flag 0x80 from bitOn. */
void x3_hudQueuedTextSetVisible(s32 bitOn) {
    if (bitOn != 0) {
        gSceneState.sceneFlags |= 0x80;
        return;
    }
    gSceneState.sceneFlags &= 0xFF7F;
}

/* Shows or hides the damage markers: sets or clears flag 0x100; clearing it also runs damageNumbersReset. */
void x3_hudDamageMarkersSetVisible(s32 bitOn) {
    if (bitOn != 0) {
        gSceneState.sceneFlags |= 0x100;
        return;
    }
    gSceneState.sceneFlags &= 0xFEFF;
    x3_damageNumbersReset();
}

void x3_slotUsedFlagSet(s32 index, s32 value);

/* Sets the slot-used flag of slotNumber. */
void x3_sceneIndexFlagSet(s32 slotNumber) {
    x3_slotUsedFlagSet(slotNumber, 1);
}

void x3_sceneRecordFlagWordSet(s32 index, s32 value);

/* Sets the record flag word of recordNumber to 1. */
void x3_sceneRecordFlagSet(s32 recordNumber) {
    x3_sceneRecordFlagWordSet(recordNumber, 1);
}

/* Clears the 32 slot-used flags and the two record flag words. */
void x3_sceneFlagsClearSlots(void) {
    s32 i;

    for (i = 0; i < 32; i++) {
        x3_slotUsedFlagSet(i, 0);
    }
    x3_sceneRecordFlagWordSet(0, 0);
    x3_sceneRecordFlagWordSet(1, 0);
}

void x3_turnLaneIsOpening(void);

/* Polls the status flag through turnLaneIsOpening. */
void x3_scenePollStatus(void) {
    x3_turnLaneIsOpening();
}

/* Copies a SceneWordQuad from source into quadPair[0] (mode 0) or quadPair[1] (mode 1). */
void x3_sceneQuadPairSet(s32 mode, SceneWordQuad *source) {
    SceneWordQuad sourceQuad;

    sourceQuad = *source;
    if (mode == 0) {
        gSceneState.quadPair[0].word0 = sourceQuad.word0;
        gSceneState.quadPair[0].word1 = sourceQuad.word1;
        gSceneState.quadPair[0].word2 = sourceQuad.word2;
        gSceneState.quadPair[0].word3 = sourceQuad.word3;
    } else if (mode == 1) {
        gSceneState.quadPair[1].word0 = sourceQuad.word0;
        gSceneState.quadPair[1].word1 = sourceQuad.word1;
        gSceneState.quadPair[1].word2 = sourceQuad.word2;
        gSceneState.quadPair[1].word3 = sourceQuad.word3;
    }
}

/* The HUD scene block. This file reads it as BattleSpoils up to 0xF74, although the object is declared 0xE60 bytes here
   (the symbol continues into the next object); boostGauge.c reads it as the slot menu state with its plane records
   and level table inside. */
unsigned char x3_gHudSceneStorage[0xE60];

const s32 x3_gBoostSparkOffsets[18] = {
    -2, 0, -1, -1, 0, -2, 1, -1, 2, 0, 1, 1, 0, 2, -1, 1, 0, 0,
};