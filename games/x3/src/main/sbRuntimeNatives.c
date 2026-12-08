#include "common.h"
#include "shared.h"
#include "main/sb_vm.h"
#include "main/xenoActor.h"
#include "main/xgl_pad.h"
#include "main/gameLoopRuntime.h"
#include "main/gameLoop.h"
#include "main/sb_natives.h"
#include "main/rg_dispmodel.h"
#include "main/stageState.h"
#include "main/messageControl.h"

#include "main/game_movie.h"
extern const char x3_gSpaceSceneNames[7][16];
extern const char x3_gRuntimeNameSetNumber[16];

extern PadRecord x3_PadData[];

/* Script native "padRead": argument 1 picks the pad 0 state: 0 held, 1 pressed, 2 repeated (other keys read 0). Needs
 * exactly one argument. */
int x3_scriptPadRead(SbThread *thread, int *status) {
    int key;
    int autoSelectFlags;

    autoSelectFlags = 0;
    if (x3_VM_PLUGIN_CNT_GET(thread) != 1) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    key = x3_vmArgGet(thread, 1);
    switch (key) {
    case 0: autoSelectFlags = x3_PadData[0].held; break;
    case 1: autoSelectFlags = x3_PadData[0].pressed; break;
    case 2: autoSelectFlags = x3_PadData[0].repeated; break;
    }
    return autoSelectFlags;
}

/* Script native "analogRead": argument 1 picks analog axis 0 to 3 of pad 0 (0 for other keys). Needs exactly one
 * argument. */
int x3_scriptAnalogRead(SbThread *thread, int *status) {
    int key;
    int axisValue;

    axisValue = 0;
    if (x3_VM_PLUGIN_CNT_GET(thread) != 1) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    key = x3_vmArgGet(thread, 1);
    switch (key) {
    case 0: axisValue = x3_PadData[0].axis[0]; break;
    case 1: axisValue = x3_PadData[0].axis[1]; break;
    case 2: axisValue = x3_PadData[0].axis[2]; break;
    case 3: axisValue = x3_PadData[0].axis[3]; break;
    }
    return axisValue;
}

typedef int s32;

/* Script native "setNextMap": takes one or two arguments (else a slot jump). Stores the scene number (argument 1) and
 * the entry index (argument 2, -1 when absent) in gGameLoopRuntimeStorage for the later "jumpToNext"
 * (scriptNextMapJump). */
int x3_scriptNextMapSet(SbThread *thread, int *status) {
    s16 firstVmArg;
    s16 secondVmArg;
    s16 storedSecondVmArg;

    if ((x3_VM_PLUGIN_CNT_GET(thread) <= 0) || (x3_VM_PLUGIN_CNT_GET(thread) >= 3)) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    firstVmArg = x3_vmArgGet(thread, 1);
    if (x3_vmArgTagIsZero(thread, 2) == 0) {
        secondVmArg = x3_vmArgGet(thread, 2);
        storedSecondVmArg = secondVmArg;
    } else {
        storedSecondVmArg = -1;
    }
    GAME_LOOP_BLOCK->nextPlaceNumber = firstVmArg;
    GAME_LOOP_BLOCK->nextEntryMarker = storedSecondVmArg;
    return 1;
}

void x3_placeChangeRequest(s16 slotId, s16 slotIndex);

/* Script native "jumpToNext": when the stored scene number is positive, requests the change of place to it with the
 * stored entry index (placeChangeRequest) and returns 1; otherwise returns 0. */
int x3_scriptNextMapJump(SbThread *thread, int *status) {
    GameLoopBlock *deferredCall;
    s16 secondVmArg;

    deferredCall = GAME_LOOP_BLOCK;
    secondVmArg = deferredCall->nextEntryMarker;
    if (((deferredCall->nextPlaceNumber) > 0) == 0U) {
        return 0;
    }
    x3_placeChangeRequest(deferredCall->nextPlaceNumber, secondVmArg);
    return 1;
}

/* Script native "getItem": two arguments, the category and the item id; returns the item's inventory count. */
int x3_scriptGetItem(SbThread *thread, int *status) {
    int category;
    int itemId;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    category = x3_vmArgGet(thread, 1);
    itemId = x3_vmArgGet(thread, 2);
    return x3_itemCountGet(category, itemId);
}

/* The item text: pickupNameGet and pickupModelClassGet take the group and the entry (the group selects the record
 * table), pickupLabelGet a model class. The texts are addresses of the message data. */
const char *x3_pickupNameGet(s32 groupId, s32 entryId);

s32 x3_pickupModelClassGet(s32 groupId, s32 entryId);

const char *x3_pickupLabelGet(s32 entryIndex);

void x3_seVoiceStartDefault(unsigned int handle);

/* Script native "setItem": three or four arguments (group, entry, score bias, optional voice flag; else a slot jump).
 * Adds the bias to the item count of group/entry, updates the indexed tables and, unless argument 4 is zero, starts
 * voice 12 (group 10 builds the money notice through moneyNotice, others the item notice through itemNotice). Returns
 * the status from itemCountSet. */
int x3_scriptSetItem(SbThread *thread, int *status) {
    s32 groupId;
    s32 entryId;
    s32 scoreBias;
    s32 groupStatus;
    s32 playsVoice;
    s32 itemCount;
    const char *itemName;
    s32 entryTally;
    const char *itemLabel;

    if ((x3_VM_PLUGIN_CNT_GET(thread) < 3) || (x3_VM_PLUGIN_CNT_GET(thread) >= 5)) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    groupId = x3_vmArgGet(thread, 1);
    entryId = x3_vmArgGet(thread, 2);
    scoreBias = x3_vmArgGet(thread, 3);
    if (x3_vmArgTagIsZero(thread, 4) == 0) {
        playsVoice = x3_vmArgGet(thread, 4) != 0;
    } else {
        playsVoice = 1;
    }
    itemCount = x3_itemCountGet(groupId, entryId);
    groupStatus = x3_itemCountSet(groupId, entryId, itemCount + scoreBias);
    itemName = x3_pickupNameGet(groupId, entryId);
    entryTally = x3_pickupModelClassGet(groupId, entryId);
    itemLabel = x3_pickupLabelGet(entryTally);
    if (playsVoice != 0) {
        if (groupId == 10) {
            x3_moneyNotice(itemLabel, scoreBias);
        } else {
            x3_itemNotice(itemLabel, itemName, scoreBias);
        }
        x3_seVoiceStartDefault(12);
    }
    return groupStatus;
}

s32 x3_partyCostumeSet(s32, s32);

/* Script native "kisekae": two arguments (slot, value; else a slot jump). Stores the value in game over slot value
 * `slot` (partyCostumeSet, characterResourceTable.c) and returns 1 when it accepts the slot. Nothing in it tests maths;
 * the name scriptKisekae is a leftover. */
int x3_scriptKisekae(SbThread *thread, int *status) {
    s32 firstVmArg;
    int secondVmArg;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    firstVmArg = x3_vmArgGet(thread, 1);
    secondVmArg = x3_vmArgGet(thread, 2);
    return x3_partyCostumeSet(firstVmArg, secondVmArg) != 0;
}

/* Script native "chgTarget": one argument. Stores it as the talk entry (+0x210) of the record of key 0 (the player)
 * when it names an existing display model; returns 0 otherwise. */
int x3_scriptDispModelValueStore(SbThread *thread, int *status) {
    RgDispModel *dispModelRecord;
    s32 recordedValue;

    dispModelRecord = x3_RgDispModelFindByKey(0);
    if (x3_VM_PLUGIN_CNT_GET(thread) != 1) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    recordedValue = x3_vmArgGet(thread, 1);
    if (x3_RgDispModelFindByKey(recordedValue) == 0) {
        return 0;
    }
    dispModelRecord->talkEntry = recordedValue;
    return 1;
}

s32 x3_trapSetStart(float x, float y, float z);

/* Argument vmArgPosition as a percentage: its integer value times 0.01. */
static inline f32 argScaled(SbThread *thread, int vmArgPosition) {
    return (f32)x3_vmArgGet(thread, vmArgPosition) * 0.01f;
}

/* Script native "setTrap": three arguments (else a slot jump), each scaled by 0.01 (argScaled), passed to trapSetStart
 * as the aim point. Returns 1. */
int x3_scriptSetTrap(SbThread *thread, int *status) {
    f32 x;
    f32 y;
    f32 z;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 3) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    x = argScaled(thread, 1);
    y = argScaled(thread, 2);
    z = argScaled(thread, 3);
    x3_trapSetStart(x, y, z);
    return 1;
}

s32 x3_trapShootAim(void);

/* Script native "shootTrap": aims the spawner at the first kind-0x10000 model (trapShootAim). Returns 1. */
int x3_vmShootTrap(SbThread *thread, int *status) {
    x3_trapShootAim();
    return 1;
}

s32 x3_trapClearAll(void);

/* Script native "clearTrap": flags the kind-0x10000 models whose handler is trapStageStun (trapClearAll). Returns 1. */
int x3_vmClearTrap(SbThread *thread, int *status) {
    x3_trapClearAll();
    return 1;
}

void x3_minigameRun(void);
__attribute__((weak)) int x3_debug_minigame_return(void);

/* Script native "minigame": resets the scene overlays (minigameRun). Returns 1. */
int x3_vmMinigame(SbThread *thread, int *status) {
    x3_minigameRun();
    if (x3_debug_minigame_return)
        x3_debug_minigame_return();
    return 1;
}


/* Script native "setIntermis": argument 1 (default 0) is stored as the number of the pending intermission picture
 * (pendingMovie of the game loop block); a nonzero argument 2 (default 0) shows the intermission screen now
 * (intermissionScreenRun). Returns 1. */
int x3_scriptIntermisSet(SbThread *thread, int *status) {
    s32 storedHalfword;
    s32 applyImmediately;

    storedHalfword = x3_vmArgGetOrDefault(thread, 1, 0);
    applyImmediately = x3_vmArgGetOrDefault(thread, 2, 0);
    GAME_LOOP_BLOCK->pendingMovie = storedHalfword;
    if (applyImmediately != 0) {
        x3_intermissionScreenRun();
    }
    return 1;
}

void x3_padVibrationSmallStart(s32 holdFrames);

void x3_Vibration_Set_Strong(unsigned char startValue, unsigned char endValue, int framesTotal);

void x3_Vibration_Stop(void);

/* Script native "vibration": pad value, duration, start strength (default 255) and end strength (default 0). When the
 * pad value or the duration is nonzero it latches the pad value and starts Vibration_Set_Strong; otherwise it stops the
 * vibration. Returns 1. */
int x3_sbNativeVibrationStart(SbThread *thread, int *status) {
    s32 latchedPadValue;
    s32 durationFrames;
    s32 startStrength;
    s32 endStrength;

    if (x3_vmArgTagIsZero(thread, 1) == 0) {
        latchedPadValue = x3_vmArgGet(thread, 1);
    } else {
        latchedPadValue = 0;
    }
    if (x3_vmArgTagIsZero(thread, 2) == 0) {
        durationFrames = x3_vmArgGet(thread, 2);
    } else {
        durationFrames = 0;
    }
    if (x3_vmArgTagIsZero(thread, 3) == 0) {
        startStrength = x3_vmArgGet(thread, 3);
    } else {
        startStrength = 255;
    }
    if (x3_vmArgTagIsZero(thread, 4) == 0) {
        endStrength = x3_vmArgGet(thread, 4);
    } else {
        endStrength = 0;
    }
    if ((latchedPadValue | durationFrames) != 0) {
        x3_padVibrationSmallStart(latchedPadValue);
        x3_Vibration_Set_Strong(startStrength, endStrength, durationFrames);
    } else {
        x3_Vibration_Stop();
    }
    return 1;
}

void x3_gameAbortRequest(void);

/* Script native "abort": sets loop flag bit 26 (gameAbortRequest: the game loop soft reset bit), which ends the
 * intermission screen at once. Returns 1. */
int x3_scriptAbort(SbThread *thread, int *status) {
    x3_gameAbortRequest();
    return 1;
}

/* Script native "exist": returns 1 when a display model with the key of argument 1 exists (RgDispModelFindByKey), else
 * 0. */
int x3_scriptExist(SbThread *thread, int *status) {
    s32 stateSourceId;
    stateSourceId = x3_vmArgGet(thread, 1);
    return x3_RgDispModelFindByKey(stateSourceId) != 0;
}


/* Script native "shadowRange": two arguments, the first and second loop scale in percent, stored as floats in the loop
 * runtime. Needs exactly two arguments. */
int x3_scriptShadowRange(SbThread *thread, int *status) {
    s32 loopScaleFirstPercent;
    s32 loopScaleSecondPercent;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    loopScaleFirstPercent = x3_vmArgGet(thread, 1);
    loopScaleSecondPercent = x3_vmArgGet(thread, 2);
    GAME_LOOP_BLOCK->shadowPlaneBottom = (float)loopScaleSecondPercent / 100.0f;
    GAME_LOOP_BLOCK->shadowPlaneTop = (float)loopScaleFirstPercent / 100.0f;
    return 1;
}

typedef struct HidePartNames {
    const char *names[8];
} HidePartNames;

const HidePartNames x3_gActorHidePartNames[] = {
    {x3_gSpaceSceneNames[0], x3_gSpaceSceneNames[1], x3_gSpaceSceneNames[2], x3_gSpaceSceneNames[3],
     x3_gSpaceSceneNames[4], x3_gSpaceSceneNames[5], x3_gSpaceSceneNames[6], 0},
};

int x3_XenoActorHidePart(XenoActor *actor, const char *partName);

void x3_XenoActorSetFadeDistanceScale(float scale);

/* Script native "setKonishi": seven optional arguments (default 0). Arguments 1 to 5 set bits 0x1 to 0x10 of
 * partHideFlags; argument 6 is a scale in percent passed to XenoActorSetFadeDistanceScale; a nonzero argument 7 hides
 * every part named in gActorHidePartNames on the state block actor. Returns 1. */
int x3_sbNativeActorPartsHide(SbThread *thread, int *status) {
    s32 hideFirst;
    s32 hideSecond;
    s32 hideThird;
    s32 hideFourth;
    s32 hideFifth;
    s32 modelScalePercent;
    s32 hideNamedParts;
    HidePartNames partNames;
    GameStateBlock *ownerBlock;
    s32 i;

    if (x3_vmArgTagIsZero(thread, 1) == 0) {
        hideFirst = x3_vmArgGet(thread, 1);
    } else {
        hideFirst = 0;
    }
    if (x3_vmArgTagIsZero(thread, 2) == 0) {
        hideSecond = x3_vmArgGet(thread, 2);
    } else {
        hideSecond = 0;
    }
    if (x3_vmArgTagIsZero(thread, 3) == 0) {
        hideThird = x3_vmArgGet(thread, 3);
    } else {
        hideThird = 0;
    }
    if (x3_vmArgTagIsZero(thread, 4) == 0) {
        hideFourth = x3_vmArgGet(thread, 4);
    } else {
        hideFourth = 0;
    }
    if (x3_vmArgTagIsZero(thread, 5) == 0) {
        hideFifth = x3_vmArgGet(thread, 5);
    } else {
        hideFifth = 0;
    }
    if (x3_vmArgTagIsZero(thread, 6) == 0) {
        modelScalePercent = x3_vmArgGet(thread, 6);
    } else {
        modelScalePercent = 0;
    }
    if (x3_vmArgTagIsZero(thread, 7) == 0) {
        hideNamedParts = x3_vmArgGet(thread, 7);
    } else {
        hideNamedParts = 0;
    }

    if (hideFirst != 0) {
        GAME_LOOP_BLOCK->displayFlags |= 0x1;
    }
    if (hideSecond != 0) {
        GAME_LOOP_BLOCK->displayFlags |= 0x2;
    }
    if (hideThird != 0) {
        GAME_LOOP_BLOCK->displayFlags |= 0x4;
    }
    if (hideFourth != 0) {
        GAME_LOOP_BLOCK->displayFlags |= 0x8;
    }
    if (hideFifth != 0) {
        GAME_LOOP_BLOCK->displayFlags |= 0x10;
    }
    if (modelScalePercent != 0) {
        x3_XenoActorSetFadeDistanceScale((float)modelScalePercent * 0.01f);
    }
    if (hideNamedParts != 0) {
        partNames = x3_gActorHidePartNames[0];
        ownerBlock = x3_stateBlockGet();
        for (i = 0; partNames.names[i] != 0; i++) {
            x3_XenoActorHidePart(ownerBlock->stageModel, partNames.names[i]);
        }
    }
    return 1;
}

void x3_XenoActorSetSolverPasses(XenoActor *actor, int value);

/* Script native "dynamaki": argument 1 is a timeout in frames (default 30), set on every kind-7 display model that has
 * an actor id (XenoActorSetSolverPasses). Returns 1. */
int x3_sbNativeModelsTimeoutSet(SbThread *thread, int *status) {
    RgDispModel *model;
    s32 timeoutFrames;

    model = 0;
    if (x3_vmArgTagIsZero(thread, 1) == 0) {
        timeoutFrames = x3_vmArgGet(thread, 1);
    } else {
        timeoutFrames = 30;
    }
    for (;;) {
        model = x3_RgDispModelNextByKind(7, model);
        if (model == 0) {
            break;
        }
        if (model->actor != 0) {
            x3_XenoActorSetSolverPasses(model->actor, timeoutFrames);
        }
    }
    return 1;
}

void x3_warningEffectRelease(void);

void x3_warningOffFramesSet(s32 pendingCount);

/* Script native "warningOff": argument 1 (default 0) is the pending count. Releases the scene effect handle
 * (warningEffectRelease), then sets the pending count when it is positive. Returns 1. */
int x3_scriptWarningOff(SbThread *thread, int *status) {
    s32 pendingCount;

    if (x3_vmArgTagIsZero(thread, 1) == 0) {
        pendingCount = x3_vmArgGet(thread, 1);
    } else {
        pendingCount = 0;
    }
    x3_warningEffectRelease();
    if (pendingCount > 0) {
        x3_warningOffFramesSet(pendingCount);
    }
    return 1;
}

int x3_slotCreateBySelector(SbThread *thread, int *status);
int x3_scriptJumpPos(SbThread *thread, int *status);
int x3_sbNativeAlwaysSucceed(SbThread *thread, int *status);
int x3_scriptMoviePlay(SbThread *thread, int *status);
int x3_sbNativeCdUpdateMaxByte(SbThread *thread, int *status);
int x3_scriptProgressGet(SbThread *thread, int *status);
int x3_scriptEventPlay(SbThread *thread, int *status);
int x3_sbNativeNoop(SbThread *thread, int *status);
int x3_scriptJumpLocator(SbThread *thread, int *status);
int x3_scriptFlagSet(SbThread *thread, int *status);
int x3_scriptProgressSet(SbThread *thread, int *status);
int x3_scriptEventHandlerSet(SbThread *thread, int *status);
int x3_scriptFlagGet(SbThread *thread, int *status);
int x3_scriptMapPreload(SbThread *thread, int *status);
int x3_scriptMapJump(SbThread *thread, int *status);
int x3_scriptDoorClose(SbThread *thread, int *status);
int x3_scriptDoorOpen(SbThread *thread, int *status);
int x3_scriptEncountBoss(SbThread *thread, int *status);
int x3_scriptEncount(SbThread *thread, int *status);
int x3_scriptFogOverrideSet(SbThread *thread, int *status);
int x3_scriptSysParamGet(SbThread *thread, int *status);
int x3_scriptMovingActorCreate(SbThread *thread, int *status);
int x3_scriptSysParamSet(SbThread *thread, int *status);
int x3_scriptColorFilterSet(SbThread *thread, int *status);
int x3_scriptDoorFlagBitsSet(SbThread *thread, int *status);
int x3_scriptDoorParamSet(SbThread *thread, int *status);
int x3_scriptSlotPlace(SbThread *thread, int *status);
int x3_scriptPlayerSpeedSet(SbThread *thread, int *status);
int x3_scriptMapColorSet(SbThread *thread, int *status);
int x3_scriptMapAlphaInvertSet(SbThread *thread, int *status);
int x3_scriptFadeColorSet(SbThread *thread, int *status);
int x3_scriptBattleMapSet(SbThread *thread, int *status);

SbNativeMethod x3_gSbRuntimeNativeTable[] = {
    {x3_gRuntimeNameSetNumber, x3_slotCreateBySelector, 2},
    {"setPos", x3_scriptSlotPlace, 1},
    {"setLocator", x3_scriptMovingActorCreate, 8},
    {"setPcSpeed", x3_scriptPlayerSpeedSet, 1},
    {"setFog", x3_scriptFogOverrideSet, 8},
    {"setColorFilter", x3_scriptColorFilterSet, 1},
    {"setMapAlphaInvert", x3_scriptMapAlphaInvertSet, 1},
    {"setMapColor", x3_scriptMapColorSet, 3},
    {"setFadeColor", x3_scriptFadeColorSet, 3},
    {"setBattleMap", x3_scriptBattleMapSet, 1},
    {"setDoorAttr", x3_scriptDoorFlagBitsSet, 3},
    {"setDoorParam", x3_scriptDoorParamSet, 2},
    {"openDoor", x3_scriptDoorOpen, 1},
    {"closeDoor", x3_scriptDoorClose, 1},
    {"loadEnemy", x3_sbNativeNoop, 1},
    {"encount", x3_scriptEncount, 1},
    {"encountBoss", x3_scriptEncountBoss, 1},
    {"message", x3_scriptEventHandlerSet, 2},
    {"jumpPos", x3_scriptJumpPos, 3},
    {"jumpLocator", x3_scriptJumpLocator, 1},
    {"mapPreload", x3_scriptMapPreload, 1},
    {"mapJump", x3_scriptMapJump, 1},
    {"getSceneFlag", x3_scriptProgressGet, 0},
    {"setSceneFlag", x3_scriptProgressSet, 1},
    {"getFlag", x3_scriptFlagGet, 1},
    {"setFlag", x3_scriptFlagSet, 2},
    {"getSysParam", x3_scriptSysParamGet, 1},
    {"setSysParam", x3_scriptSysParamSet, 2},
    {"event", x3_scriptEventPlay, 1},
    {"openingNarr", x3_sbNativeAlwaysSucceed, 0},
    {"mpeg2", x3_scriptMoviePlay, 1},
    {"padRead", x3_scriptPadRead, 1},
    {"analogRead", x3_scriptAnalogRead, 1},
    {"setNextMap", x3_scriptNextMapSet, 1},
    {"jumpToNext", x3_scriptNextMapJump, 0},
    {"getItem", x3_scriptGetItem, 2},
    {"setItem", x3_scriptSetItem, 3},
    {"kisekae", x3_scriptKisekae, 2},
    {"chgTarget", x3_scriptDispModelValueStore, 1},
    {"setTrap", x3_scriptSetTrap, 3},
    {"shootTrap", x3_vmShootTrap, 0},
    {"clearTrap", x3_vmClearTrap, 0},
    {"minigame", x3_vmMinigame, 0},
    {"setIntermis", x3_scriptIntermisSet, 1},
    {"vibration", x3_sbNativeVibrationStart, 0},
    {"abort", x3_scriptAbort, 0},
    {"exist", x3_scriptExist, 0},
    {"shadowRange", x3_scriptShadowRange, 2},
    {"setKonishi", x3_sbNativeActorPartsHide, 0},
    {"dynamaki", x3_sbNativeModelsTimeoutSet, 0},
    {"warningOff", x3_scriptWarningOff, 0},
    {"waitRead", x3_sbNativeCdUpdateMaxByte, 0},
    {0, 0, 0},
};

const char x3_gRuntimeNameSetNumber[16] = "setNumber";
