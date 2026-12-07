#include "common.h"
#include "main/messageRuntime.h"
#include "main/sefEffectRuntime.h"
#include "main/gameLoop.h"
#include "main/gameLoopRuntime.h"
#include "main/sb_natives.h"
#include "main/rg_dispmodel.h"
#include "main/mapUnitKinds.h"
#include "main/stageState.h"

#include "main/game_movie.h"
typedef int s32;

typedef short s16;

/* The door motion of a door leaf unit (main/doorSpawner.c). */
s32 x3_doorMotionStart(RgDispModel *slot, unsigned int mode, s32 startVoice);
s32 x3_doorMotionFinish(RgDispModel *slot);

/* Script native behind openDoor: starts the entry motion of a display model slot and of its pair (partnerModel);
 * a nonzero second argument finishes the motion instead. */
int x3_scriptDoorOpen(SbThread *scriptThread, int *status) {
    s32 slotKindSelector;
    s32 slotOptionFlag;
    RgDispModel *dispModelSlot;
    if (x3_VM_PLUGIN_CNT_GET(scriptThread) <= 0) {
        x3_sbSlotJumpRequest(scriptThread, 2);
        return 0;
    }
    slotKindSelector = x3_vmArgGet(scriptThread, 1);
    slotOptionFlag = x3_vmArgTagIsZero(scriptThread, 2) != 0 ? 0 : x3_vmArgGet(scriptThread, 2);
    dispModelSlot = x3_RgDispModelFindByKey(slotKindSelector);
    if (dispModelSlot == 0) {
        return 0;
    }
    if (slotOptionFlag != 0) {
        x3_doorMotionFinish(dispModelSlot);
        x3_doorMotionFinish(dispModelSlot->partnerModel);
    } else {
        x3_doorMotionStart(dispModelSlot, 0, 1);
        x3_doorMotionStart(dispModelSlot->partnerModel, 0, 0);
    }
    return 1;
}


/* Script native behind closeDoor: starts the entry motion of a display model slot with arguments (1, 1) and of its pair
 * (partnerModel) with (1, 0). */
int x3_scriptDoorClose(SbThread *scriptThread, int *status) {
    RgDispModel *dispModelSlot;
    if (x3_VM_PLUGIN_CNT_GET(scriptThread) != 1) {
        x3_sbSlotJumpRequest(scriptThread, 2);
        return 0;
    }
    dispModelSlot = x3_RgDispModelFindByKey(x3_vmArgGet(scriptThread, 1));
    if (dispModelSlot == 0) {
        return 0;
    }
    x3_doorMotionStart(dispModelSlot, 1, 1);
    x3_doorMotionStart(dispModelSlot->partnerModel, 1, 0);
    return 1;
}

/* Script native behind loadEnemy: does nothing and returns 0. */
int x3_sbNativeNoop(SbThread *scriptThread, int *status) {
    return 0;
}


void x3_battleRequestSet(s32 effectIndex, s32 effectPrimaryArg, s32 effectSecondaryArg, s32 effectTertiaryArg,
                      s32 effectOption);

/* Script native behind encount: requests a battle. Stores the scripted battle parameters (battleRequestSet, index 0)
   from argument 1 with the option from argument 2 (1 when its tag is empty). */
int x3_scriptEncount(SbThread *scriptThread, int *status) {
    s32 effectPrimaryArg;
    s32 effectOption;
    s32 argTwoTagIsZero;
    if (x3_VM_PLUGIN_CNT_GET(scriptThread) <= 0 || x3_VM_PLUGIN_CNT_GET(scriptThread) >= 3) {
        x3_sbSlotJumpRequest(scriptThread, 2);
        return 0;
    }
    effectPrimaryArg = x3_vmArgGet(scriptThread, 1);
    argTwoTagIsZero = x3_vmArgTagIsZero(scriptThread, 2);
    effectOption = argTwoTagIsZero == 0 ? x3_vmArgGet(scriptThread, 2) : 1;
    x3_battleRequestSet(0, effectPrimaryArg, 0, 0, effectOption);
    return 1;
}

/* Script native behind encountBoss: requests a boss battle. Stores the scripted battle parameters (battleRequestSet)
   with an index from 1 to 3 chosen by the nonzero arguments 2 and 3; argument 4 is the final option (1 when its tag is
   empty). */
int x3_scriptEncountBoss(SbThread *scriptThread, int *status) {
    s32 effectIndex;
    s32 effectPrimaryArg;
    s32 effectSecondaryArg;
    s32 effectTertiaryArg;
    s32 effectFinalArg;
    if (x3_VM_PLUGIN_CNT_GET(scriptThread) <= 0 || x3_VM_PLUGIN_CNT_GET(scriptThread) >= 5) {
        x3_sbSlotJumpRequest(scriptThread, 2);
        return 0;
    }
    effectPrimaryArg = x3_vmArgGet(scriptThread, 1);
    effectIndex = 1;
    effectTertiaryArg = 0;
    effectSecondaryArg = 0;
    effectFinalArg = x3_vmArgTagIsZero(scriptThread, 4) != 0 ? 1 : x3_vmArgGet(scriptThread, 4);
    if (x3_vmArgTagIsZero(scriptThread, 2) == 0) {
        effectSecondaryArg = x3_vmArgGet(scriptThread, 2);
        if (effectSecondaryArg != 0) {
            effectIndex = 2;
            if (x3_vmArgTagIsZero(scriptThread, 3) == 0) {
                effectTertiaryArg = x3_vmArgGet(scriptThread, 3);
                if (effectTertiaryArg != 0) {
                    effectIndex = 3;
                }
            }
        }
    }
    x3_battleRequestSet(effectIndex, effectPrimaryArg, effectSecondaryArg, effectTertiaryArg, effectFinalArg);
    return 1;
}

s32 x3_sbEventHandlerSet(s32 index, s32 value);

/* Script native behind message: stores argument 2 as the place script handler entry position of the event kind given by
   argument 1 (sbEventHandlerSet). */
int x3_scriptEventHandlerSet(SbThread *scriptThread, int *status) {
    s32 nativeSlotIndex;
    s32 nativeSlotValue;

    if (x3_VM_PLUGIN_CNT_GET(scriptThread) != 2) {
        x3_sbSlotJumpRequest(scriptThread, 2);
        return 0;
    }
    nativeSlotIndex = x3_vmArgGet(scriptThread, 1);
    nativeSlotValue = x3_vmArgGet(scriptThread, 2);
    x3_sbEventHandlerSet(nativeSlotIndex, nativeSlotValue);
    return 1;
}

/* Script native behind jumpPos (3 to 6 arguments): passes arguments 1 to 3 to jumpPointAdd with an offset vector from
 * arguments 4 to 6 (scaled by 0.01), or with NULL when argument 4 is empty. The offset starts as (0, 0, 0, 1), the
 * constant vector register of the console. */
int x3_scriptJumpPos(SbThread *scriptThread, int *status) {
    s16 effectPrimaryArg;
    s16 effectSecondaryArg;
    s16 effectTertiaryArg;
    AlignedVector4 modelPositionOffset;
    if (x3_VM_PLUGIN_CNT_GET(scriptThread) < 3 || x3_VM_PLUGIN_CNT_GET(scriptThread) >= 7) {
        x3_sbSlotJumpRequest(scriptThread, 2);
        return 0;
    }
    modelPositionOffset.x = 0.0f;
    modelPositionOffset.y = 0.0f;
    modelPositionOffset.z = 0.0f;
    modelPositionOffset.w = 1.0f;
    effectPrimaryArg = x3_vmArgGet(scriptThread, 1);
    effectSecondaryArg = x3_vmArgGet(scriptThread, 2);
    effectTertiaryArg = x3_vmArgGet(scriptThread, 3);
    if (x3_vmArgTagIsZero(scriptThread, 4) != 0) {
        return x3_jumpPointAdd(effectPrimaryArg, effectSecondaryArg, effectTertiaryArg, 0);
    }
    modelPositionOffset.x = x3_vmArgGet(scriptThread, 4) * 0.01f;
    modelPositionOffset.y = x3_vmArgGet(scriptThread, 5) * 0.01f;
    modelPositionOffset.z = x3_vmArgGet(scriptThread, 6) * 0.01f;
    return x3_jumpPointAdd(effectPrimaryArg, effectSecondaryArg, effectTertiaryArg, &modelPositionOffset);
}

void x3_XenoActorSetSolverPasses(XenoActor *actor, int value);

/* Script native behind jumpLocator: builds a marker position from argument 1, moves the slot 0 object there, then sets
 * the solver passes of its actor to 0x1E. */
int x3_scriptJumpLocator(SbThread *scriptThread, int *status) {
    AlignedVector4 markerPosition;
    s32 queuedRequestValue;
    XenoActor *subobjectHandle;
    RgDispModel *positionObject;
    if (x3_VM_PLUGIN_CNT_GET(scriptThread) != 1) {
        x3_sbSlotJumpRequest(scriptThread, 2);
        return 0;
    }
    positionObject = x3_RgDispModelFindByKey(0);
    if (positionObject != 0) {
        queuedRequestValue = x3_vmArgGet(scriptThread, 1);
        x3_markerPositionGet((DoublewordVector4 *)&markerPosition, queuedRequestValue);
        x3_mapUnitSetPosition(positionObject, &markerPosition);
        subobjectHandle = positionObject->actor;
        if (subobjectHandle != 0) {
            x3_XenoActorSetSolverPasses(subobjectHandle, 0x1E);
        }
    }
    return 1;
}

/* Script native behind mapPreload: for a nonnegative argument sets game flag 0x400000 and requests the CD record of
 * that id (gameIdFileLoad); otherwise clears the flag. */
int x3_scriptMapPreload(SbThread *scriptThread, int *status) {
    s16 cameraValue;
    if (x3_VM_PLUGIN_CNT_GET(scriptThread) != 1) {
        x3_sbSlotJumpRequest(scriptThread, 2);
        return 0;
    }
    cameraValue = x3_vmArgGet(scriptThread, 1);
    if (cameraValue >= 0) {
        x3_gGameLoopRuntimeStorage.loopFlags |= 0x400000;
        x3_gameIdFileLoad(cameraValue, 1);
    } else {
        x3_gGameLoopRuntimeStorage.loopFlags &= 0xffbfffff;
    }
    return 1;
}

void x3_placeChangeRequest(s16 slotId, s16 slotIndex);

/* Script native behind mapJump: requests the change of place to the positive argument 1, with argument 2 (-1 when its
   tag is empty) as the entry index. */
int x3_scriptMapJump(SbThread *scriptThread, int *status) {
    s16 changeValue;
    s16 changeOption;
    if (x3_VM_PLUGIN_CNT_GET(scriptThread) <= 0 || x3_VM_PLUGIN_CNT_GET(scriptThread) >= 4) {
        x3_sbSlotJumpRequest(scriptThread, 2);
        return 0;
    }
    changeValue = x3_vmArgGet(scriptThread, 1);
    changeOption = x3_vmArgTagIsZero(scriptThread, 2) != 0 ? -1 : x3_vmArgGet(scriptThread, 2);
    if (changeValue <= 0) {
        return 0;
    }
    x3_placeChangeRequest(changeValue, changeOption);
    return 1;
}


/* Script native behind getSceneFlag: takes no argument and returns the story progress number (storyProgressGet). */
int x3_scriptProgressGet(SbThread *scriptThread, int *status) {
    if (x3_VM_PLUGIN_CNT_GET(scriptThread) != 0) {
        x3_sbSlotJumpRequest(scriptThread, 2);
        return 0;
    }
    return x3_storyProgressGet();
}


/* Script native behind setSceneFlag: stores argument 1 as the story progress number (storyProgressSet). */
int x3_scriptProgressSet(SbThread *scriptThread, int *status) {
    s32 storedValue;
    if (x3_VM_PLUGIN_CNT_GET(scriptThread) >= 2) {
        x3_sbSlotJumpRequest(scriptThread, 2);
        return 0;
    }
    storedValue = x3_vmArgGet(scriptThread, 1);
    return x3_storyProgressSet(storedValue);
}



/* Index bit that selects the save flag bytes (saveFlagByteGet and saveFlagByteSet) instead of the bitmap. */
#define SCRIPT_BIT_SAVE_FLAG 0x1000

/* Script native behind getFlag: returns the flag of argument 1 from the save flag bytes when SCRIPT_BIT_SAVE_FLAG is
 * set in the index, from the bitmap otherwise. */
int x3_scriptFlagGet(SbThread *scriptThread, int *status) {
    s32 bitIndex;
    int *flagSelectRef;
    int flagSelect;
    if (x3_VM_PLUGIN_CNT_GET(scriptThread) >= 2) {
        x3_sbSlotJumpRequest(scriptThread, 2);
        return 0;
    }
    bitIndex = x3_vmArgGet(scriptThread, 1);
    /* kept: the flagSelectRef alias decides the emitted test; a direct test does not match. */
    flagSelectRef = &flagSelect;
    flagSelect = bitIndex & SCRIPT_BIT_SAVE_FLAG;
    if (*flagSelectRef) {
        return x3_saveFlagByteGet(bitIndex);
    }
    return x3_bitmapTestBit(bitIndex);
}



/* Script native behind setFlag: stores argument 2 as the flag of argument 1, in the save flag bytes when
 * SCRIPT_BIT_SAVE_FLAG is set in the index, in the bitmap otherwise. */
int x3_scriptFlagSet(SbThread *scriptThread, int *status) {
    s32 bitIndex;
    s32 bitValue;
    s32 *bitValueRef;
    s32 bitValueCopy;
    if (x3_VM_PLUGIN_CNT_GET(scriptThread) >= 3) {
        x3_sbSlotJumpRequest(scriptThread, 2);
        return 0;
    }
    bitIndex = x3_vmArgGet(scriptThread, 1);
    bitValue = x3_vmArgGet(scriptThread, 2);
    /* kept: the bitValueRef alias decides the emitted copy; a direct copy does not match. */
    bitValueRef = &bitValue;
    bitValueCopy = *bitValueRef;
    if (bitIndex & SCRIPT_BIT_SAVE_FLAG) {
        return x3_saveFlagByteSet(bitIndex, bitValueCopy);
    }
    return x3_bitmapSetBit(bitIndex, bitValue);
}

/* Script native behind getSysParam: returns the system parameter of argument 1: the current place number (0), its
 * entry marker (1), the place left last (2), bit 21 of the game flags (3), or whether the boot mode is 2 (4). */
int x3_scriptSysParamGet(SbThread *scriptThread, int *status) {
    if (x3_VM_PLUGIN_CNT_GET(scriptThread) != 1) {
        x3_sbSlotJumpRequest(scriptThread, 2);
        return 0;
    }
    switch (x3_vmArgGet(scriptThread, 1)) {
    case 0: return (s16)x3_gGameLoopRuntimeStorage.placeNumber;
    case 1: return (s16)x3_gGameLoopRuntimeStorage.entryMarker;
    case 2: return x3_gGameLoopRuntimeStorage.previousPlaceNumber;
    case 3: return (x3_gGameLoopRuntimeStorage.loopFlags >> 21) & 1;
    case 4: return x3_gGameBootMode == 2;
    default: return 0;
    }
}

/* Names of the seven entries of the scene table: space0000 to space0006. */
const char x3_gSpaceSceneNames[7][16] = {"space0000", "space0001", "space0002", "space0003",
                                      "space0004", "space0005", "space0006"};

/* Script native behind setSysParam: sets or clears game flag 0x20 (kind 0, which also sets or clears 0x100000 of
 * display model slot 0), 0x40000 (kind 1) or 0x80000 (kind 2). */
int x3_scriptSysParamSet(SbThread *scriptThread, int *status) {
    RgDispModel *dispModelSlot;
    s32 flagToggleKind;
    s32 flagToggleOn;
    dispModelSlot = x3_RgDispModelFindByKey(0);
    if (x3_VM_PLUGIN_CNT_GET(scriptThread) != 2) {
        x3_sbSlotJumpRequest(scriptThread, 2);
        return 0;
    }
    flagToggleKind = x3_vmArgGet(scriptThread, 1);
    flagToggleOn = x3_vmArgGet(scriptThread, 2);
    switch (flagToggleKind) {
    case 0:
        if (flagToggleOn != 0) {
            x3_gGameLoopRuntimeStorage.loopFlags |= 0x20;
            if (dispModelSlot != 0) {
                dispModelSlot->modelFlags |= 0x100000;
            }
        } else {
            x3_gGameLoopRuntimeStorage.loopFlags &= 0xffffffdf;
            if (dispModelSlot != 0) {
                dispModelSlot->modelFlags &= 0xffefffff;
            }
        }
        break;
    case 1:
        if (flagToggleOn != 0) {
            x3_gGameLoopRuntimeStorage.loopFlags |= 0x40000;
        } else {
            x3_gGameLoopRuntimeStorage.loopFlags &= 0xfffbffff;
        }
        break;
    case 2:
        if (flagToggleOn != 0) {
            x3_gGameLoopRuntimeStorage.loopFlags |= 0x80000;
        } else {
            x3_gGameLoopRuntimeStorage.loopFlags &= 0xfff7ffff;
        }
        break;
    default: return 0;
    }
    return 1;
}

void x3_eventViewerRunEvent(const char *eventName);

void x3_xevAddModeBits(s32 bitsToSet);

/* Script native behind event: for a type-2 tag in argument 1, looks up the keyed entry text, calls xevAddModeBits(1)
 * and runs the event; returns 0 when the tag is not type 2. */
int x3_scriptEventPlay(SbThread *scriptThread, int *status) {
    s32 keyedEntryKey;
    char *keyedEntryText;

    if (x3_VM_PLUGIN_CNT_GET(scriptThread) >= 2) {
        x3_sbSlotJumpRequest(scriptThread, 2);
        return 0;
    }
    if (!((x3_vmArgTagGet(scriptThread, 1) & 0xFF) == 2)) {
        return 0;
    }
    keyedEntryKey = x3_vmArgGet(scriptThread, 1);
    keyedEntryText = x3_vmStringGet(scriptThread, keyedEntryKey);
    x3_xevAddModeBits(1);
    x3_eventViewerRunEvent(keyedEntryText);
    return 1;
}

/* Script native behind openingNarr: does nothing and returns 1. */
int x3_sbNativeAlwaysSucceed(SbThread *scriptThread, int *status) {
    return 1;
}


/* Script native behind mpeg2: for a type-2 tag in argument 1, looks up the keyed entry text and plays it as a movie
 * with moviePlayWithCaptions; returns 0 when the tag is not type 2. */
int x3_scriptMoviePlay(SbThread *scriptThread, int *status) {
    s32 keyedEntryKey;
    char *keyedEntryText;

    if (x3_VM_PLUGIN_CNT_GET(scriptThread) >= 2) {
        x3_sbSlotJumpRequest(scriptThread, 2);
        return 0;
    }
    if (!((x3_vmArgTagGet(scriptThread, 1) & 0xFF) == 2)) {
        return 0;
    }
    keyedEntryKey = x3_vmArgGet(scriptThread, 1);
    keyedEntryText = x3_vmStringGet(scriptThread, keyedEntryKey);
    x3_moviePlayWithCaptions(keyedEntryText);
    return 1;
}


