#include "common.h"
#include "main/partyRoster.h"
#include "main/pagedTable.h"
#include "main/mainMenu.h"

/* Script native "ptIn": calls battleRosterEntryIdAdd with each script argument, from the first to the last. Returns 1.
 */
s32 x3_scriptPartyIn(s32 vmThread) {
    extern s32 x3_VM_PLUGIN_CNT_GET(s32);
    extern s32 x3_vmArgGet(s32, s32);
    s32 vmArgCount;
    s32 vmArgIndex;

    vmArgIndex = 0;
    vmArgCount = x3_VM_PLUGIN_CNT_GET(vmThread);
    if (vmArgCount > 0) {
        do {
            vmArgIndex += 1;
            x3_battleRosterEntryIdAdd(x3_vmArgGet(vmThread, vmArgIndex));
        } while (vmArgIndex < vmArgCount);
    }
    return 1;
}

s32 x3_partyResourcesUpdate();

/* Script native "ptIn_Load": load variant of "ptIn": runs partyResourcesUpdate when the thread has arguments. */
s32 x3_scriptPartyInLoad(s32 vmThread) {
    extern s32 x3_VM_PLUGIN_CNT_GET(s32);
    s32 nativeResult;

    nativeResult = x3_scriptPartyIn(vmThread);
    if (x3_VM_PLUGIN_CNT_GET(vmThread) != 0) {
        x3_partyResourcesUpdate();
    }
    return nativeResult;
}

/* Script native "ptInTo" (with two arguments): battleRosterEntryIdAdd(first) then a loop of battleRosterEntrySwap over
   the battleRosterEntryIdIndexGet kind count. */
s32 x3_scriptPartyInTo(s32 vmThread) {
    extern s32 x3_VM_PLUGIN_CNT_GET(s32);
    extern s32 x3_vmArgGet(s32, s32);
    s32 vmArgCount;
    s32 vmFirstArg;
    s32 vmSecondArg;
    s32 vmKind;
    s32 vmKindFlag;

    vmArgCount = x3_VM_PLUGIN_CNT_GET(vmThread);
    if (vmArgCount != 2) {
        return 0;
    }
    vmFirstArg = x3_vmArgGet(vmThread, 1);
    vmSecondArg = x3_vmArgGet(vmThread, 2);
    vmKindFlag = vmFirstArg >= 13;
    x3_battleRosterEntryIdAdd(vmFirstArg);
    vmKind = x3_battleRosterEntryIdIndexGet(vmFirstArg);
    if (vmKind != -1 && vmSecondArg >= 0 && vmSecondArg < vmKind) {
        do {
            x3_battleRosterEntrySwap(vmKind, vmKind - 1, vmKindFlag);
            vmKind = x3_battleRosterEntryIdIndexGet(vmFirstArg);
        } while (vmSecondArg < vmKind);
    }
    return 1;
}

/* Script native "ptInTo_Load": load variant of "ptInTo": runs partyResourcesUpdate when the thread has arguments. */
s32 x3_scriptPartyInToLoad(s32 vmThread) {
    extern s32 x3_VM_PLUGIN_CNT_GET(s32);
    s32 secondNativeResult;

    secondNativeResult = x3_scriptPartyInTo(vmThread);
    if (x3_VM_PLUGIN_CNT_GET(vmThread) != 0) {
        x3_partyResourcesUpdate();
    }
    return secondNativeResult;
}

/* Script native "ptOut": removes the entry id of every argument from the roster; without arguments it resets the roster
 * pair. */
s32 x3_scriptPartyOut(s32 vmThread) {
    extern s32 x3_VM_PLUGIN_CNT_GET();
    extern s32 x3_vmArgGet(s32, s32);
    s32 vmArgCount;
    s32 vmArgIndex;
    s32 vmArgValue;

    vmArgCount = x3_VM_PLUGIN_CNT_GET();
    if (vmArgCount != 0) {
        vmArgIndex = 0;
        if (vmArgCount > 0) {
            do {
                vmArgIndex += 1;
                vmArgValue = x3_vmArgGet(vmThread, vmArgIndex);
                x3_battleRosterEntryIdRemove(vmArgValue);
            } while (vmArgIndex < vmArgCount);
        }
    } else {
        x3_battleRosterPairReset();
    }
    return 1;
}

s32 x3_scriptPartyOut(s32 context);

/* Script native "ptOut_Load": load variant of "ptOut": runs partyResourcesUpdate when the current roster still has
 * entries. */
s32 x3_scriptPartyOutLoad(void) {
    extern s32 x3_scriptPartyOut();
    s32 vmForEachResult;

    vmForEachResult = x3_scriptPartyOut();
    if (x3_battleCurrentRosterEntryCountGet() > 0) {
        x3_partyResourcesUpdate();
    }
    return vmForEachResult;
}

/* Script native "ptSetAtk" (with three arguments): all nonzero arguments must share one kind class (value >= 13), then
 * battleUpdateEntryKinds runs. */
s32 x3_scriptPartySetFront(s32 vmThread) {
    extern s32 x3_VM_PLUGIN_CNT_GET(s32);
    extern s32 x3_vmArgGet(s32, s32);
    s32 vmArgCount;
    s32 vmArgIndex;
    s32 vmArgValue;
    s32 vmHaveKindClass;
    s32 vmKindClass;
    s32 vmFirstArg;
    s32 vmSecondArg;
    s32 vmThirdArg;

    vmArgCount = x3_VM_PLUGIN_CNT_GET(vmThread);
    if (vmArgCount != 3) {
        return 0;
    }
    vmHaveKindClass = 0;
    vmKindClass = -1;
    vmArgIndex = 0;
    do {
        vmArgIndex += 1;
        vmArgValue = x3_vmArgGet(vmThread, vmArgIndex);
        if (vmHaveKindClass != 0) {
            if (vmArgValue == 0) {
                continue;
            }
            if (vmKindClass != (vmArgValue >= 13)) {
                return 0;
            }
            continue;
        }
        if (vmArgValue == 0) {
            continue;
        }
        vmHaveKindClass = 1;
        vmKindClass = vmArgValue >= 13;
    } while (vmArgIndex < 3);
    vmFirstArg = x3_vmArgGet(vmThread, 1);
    vmSecondArg = x3_vmArgGet(vmThread, 2);
    vmThirdArg = x3_vmArgGet(vmThread, 3);
    x3_battleUpdateEntryKinds(vmFirstArg, vmSecondArg, vmThirdArg);
    return 1;
}

/* Script native "ptSetAtk_Load": load variant of "ptSetAtk": runs partyResourcesUpdate when that native returned
 * nonzero. */
s32 x3_scriptPartySetFrontLoad(s32 vmThread) {
    s32 nativeResult;

    nativeResult = x3_scriptPartySetFront(vmThread);
    if (nativeResult != 0) {
        x3_partyResourcesUpdate();
    }
    return nativeResult;
}

/* Script native "ptChangeMode": sets the current roster index to 1 when the first argument is above 0, else 0; without
 * arguments it stores whether the current roster index is 0. */
s32 x3_scriptPartyChangeMode(s32 vmThread) {
    extern s32 x3_VM_PLUGIN_CNT_GET();
    extern s32 x3_vmArgGet(s32, s32);
    s32 vmArgValue;

    if (x3_VM_PLUGIN_CNT_GET() > 0) {
        vmArgValue = x3_vmArgGet(vmThread, 1);
        x3_battleCurrentRosterIndexSet(vmArgValue > 0);
    } else {
        x3_battleCurrentRosterIndexSet(x3_gBattleRosterTable.currentRosterIndex == 0);
    }
    return 1;
}

s32 x3_scriptPartyChangeMode(s32 context);

/* Script native "ptChangeMode_Load": load variant of "ptChangeMode": always runs partyResourcesUpdate after it. */
s32 x3_scriptPartyChangeModeLoad(void) {
    extern s32 x3_scriptPartyChangeMode();
    s32 vmSetFlagResult;

    vmSetFlagResult = x3_scriptPartyChangeMode();
    x3_partyResourcesUpdate();
    return vmSetFlagResult;
}

/* Script native "ptGetMode" (without arguments): returns 1 when the current roster index is nonzero. */
s32 x3_scriptPartyGetMode(void) {
    return x3_gBattleRosterTable.currentRosterIndex != 0;
}

/* Script native "ptSetLeader" (with one argument): for a roster entry at index 3 or more, swaps it to index 0 first;
 * then sets the roster cursor to that index, with the flag (index < 13) inverted. Returns 0 without an argument. */
s32 x3_scriptPartySetLeader(s32 vmThread) {
    extern s32 x3_VM_PLUGIN_CNT_GET(s32);
    extern s32 x3_vmArgGet(s32, s32);
    s32 vmTargetIndex;
    s32 vmTargetKind;

    if (x3_VM_PLUGIN_CNT_GET(vmThread) > 0) {
        vmTargetIndex = x3_vmArgGet(vmThread, 1);
        vmTargetKind = x3_battleRosterEntryIdIndexGet(vmTargetIndex);
        if (vmTargetKind >= 3) {
            x3_battleRosterEntrySwap(0, vmTargetKind, vmTargetIndex >= 0xD);
            vmTargetKind = 0;
        }
        x3_battleRosterCursorSet(vmTargetKind, (vmTargetIndex < 0xD) ^ 1);
        return 1;
    }
    return 0;
}

s32 x3_scriptPartySetLeader(s32 context);

/* Script native "ptSetLeader_Load": load variant of "ptSetLeader": runs partyResourcesUpdate when that native returned
 * nonzero. */
s32 x3_scriptPartySetLeaderLoad(void) {
    extern s32 x3_scriptPartySetLeader();
    s32 vmApplyKindResult;

    vmApplyKindResult = x3_scriptPartySetLeader();
    if (vmApplyKindResult != 0) {
        x3_partyResourcesUpdate();
    }
    return vmApplyKindResult;
}

/* Script native "ptGetLeader" (without a return value): calls battleRosterCursorEntryIdGet with (first argument > 0),
 * or battleCurrentRosterCursorEntryIdGet without arguments. */
void x3_scriptPartyGetLeader(s32 vmThread) {
    extern s32 x3_VM_PLUGIN_CNT_GET();
    extern s32 x3_vmArgGet(s32, s32);
    s32 vmArgValue;

    if (x3_VM_PLUGIN_CNT_GET() > 0) {
        vmArgValue = x3_vmArgGet(vmThread, 1);
        x3_battleRosterCursorEntryIdGet(vmArgValue > 0);
        return;
    }
    x3_battleCurrentRosterCursorEntryIdGet();
}

/* Script native "ptGetNum" (without a return value): calls battleRosterEntryIdCountGet with (first argument > 0), or
 * battleCurrentRosterEntryCountGet without arguments. */
void x3_scriptPartyGetCount(s32 vmThread) {
    extern s32 x3_VM_PLUGIN_CNT_GET();
    extern s32 x3_vmArgGet(s32, s32);
    s32 vmArgValue;

    if (x3_VM_PLUGIN_CNT_GET() > 0) {
        vmArgValue = x3_vmArgGet(vmThread, 1);
        x3_battleRosterEntryIdCountGet(vmArgValue > 0);
        return;
    }
    x3_battleCurrentRosterEntryCountGet();
}

/* Script native "ptGetMember": returns the roster entry id at the index given by the first argument, in the roster
 * selected by the second argument (or the current roster); 0 when the index is out of range. */
s32 x3_scriptPartyGetMember(s32 vmThread) {
    extern s32 x3_VM_PLUGIN_CNT_GET();
    extern s32 x3_vmArgGet();
    s32 vmRecordIndex;
    s32 vmSelectFlag;

    vmRecordIndex = x3_vmArgGet(vmThread, 1);
    vmSelectFlag = x3_gBattleRosterTable.currentRosterIndex;
    if (x3_VM_PLUGIN_CNT_GET(vmThread) >= 2) {
        vmSelectFlag = x3_vmArgGet(vmThread, 2) > 0;
    }
    if (vmRecordIndex < x3_battleRosterEntryIdCountGet(vmSelectFlag)) {
        return x3_battleRosterEntryIdGet(vmRecordIndex, vmSelectFlag);
    }
    return 0;
}

/* Script native "ptSaveUMNParty": copies the roster pair into the save header and sets bit 1 of snapshotFlags. */
s32 x3_scriptPartySnapshotSave(void) {
    x3_gSaveGameHeader.snapshotFlags |= 2;
    x3_gSaveGameHeader.roster = x3_gBattleRosterTable.rosterPair;
    return 1;
}

/* Script native "ptSetGuest" (with two arguments): passes both to battleRosterHeaderPairSet and returns 1. */
s32 x3_scriptPartySetGuest(s32 vmThread) {
    extern s32 x3_vmArgGet();
    s32 vmFirstHeaderValue;
    s32 vmSecondHeaderValue;

    vmFirstHeaderValue = x3_vmArgGet(vmThread, 1);
    vmSecondHeaderValue = x3_vmArgGet(vmThread, 2);
    x3_battleRosterHeaderPairSet(vmFirstHeaderValue, vmSecondHeaderValue);
    return 1;
}

/* Script native "EnSeg": sets bit 0 of the roster table's unlock flags when its argument is nonzero (default 1), clears
   it otherwise. */
s32 x3_scriptRosterUnlockSet(s32 vmThread) {
    extern s32 x3_VM_PLUGIN_CNT_GET(s32);
    extern s32 x3_vmArgGet(s32, s32);
    s32 vmArgCount;
    s32 vmArgValue;

    vmArgCount = x3_VM_PLUGIN_CNT_GET(vmThread);
    vmArgValue = 1;
    if (vmArgCount > 0) {
        vmArgValue = x3_vmArgGet(vmThread, 1);
    }
    if (vmArgValue != 0) {
        x3_gBattleRosterTable.unlockFlags |= 1;
    } else {
        x3_gBattleRosterTable.unlockFlags &= 0xFE;
    }
    return 1;
}

s32 x3_cameraCaptureOrRestoreSlots(s32);

/* Script native "OpenMenu": opens the main menu from a script. Builds the menu flags (bit 0 when the current roster
   index is 1, and bit 1 shifted by a nonzero argument 1), then calls mainMenuRun between cameraCaptureOrRestoreSlots(1)
   and cameraCaptureOrRestoreSlots(0). */
s32 x3_scriptOpenMenu(s32 vmThread) {
    extern s32 x3_VM_PLUGIN_CNT_GET(s32);
    extern s32 x3_vmArgGet(s32, s32);
    s32 menuBit;
    s32 vmArgCount;
    s32 vmArgValue;
    s32 menuFlags;

    menuBit = 1;
    menuFlags = x3_gBattleRosterTable.currentRosterIndex == menuBit;
    vmArgCount = x3_VM_PLUGIN_CNT_GET(vmThread);
    if (vmArgCount > 0) {
        vmArgValue = x3_vmArgGet(vmThread, 1);
        if (vmArgValue != 0) {
            menuFlags |= menuBit << vmArgValue;
        }
    }
    x3_cameraCaptureOrRestoreSlots(1);
    x3_mainMenuRun(menuFlags);
    x3_cameraCaptureOrRestoreSlots(0);
    return 1;
}

s32 x3_shopOpenGuarded(s32);

/* Script native "OpenShop" (with one argument): opens the shop of argument 1 (shopOpenGuarded), between
 * cameraCaptureOrRestoreSlots(1) and (0), and returns its result. */
s32 x3_scriptOpenShop(s32 vmThread) {
    extern s32 x3_vmArgGet(s32, s32);
    s32 shopResult;
    s32 shopId;

    x3_cameraCaptureOrRestoreSlots(1);
    shopId = x3_vmArgGet(vmThread, 1);
    shopResult = x3_shopOpenGuarded(shopId);
    x3_cameraCaptureOrRestoreSlots(0);
    return shopResult;
}

typedef struct NativeMethod {
    const char *name;
    s32 (*handler)();
    s32 minimumArguments;
} NativeMethod;

NativeMethod x3_gPartyNativeMethods[22] = {
    {"ptInit", x3_sbNativePartyInit, 0},
    {"ptIn", x3_scriptPartyIn, 1},
    {"ptInTo", x3_scriptPartyInTo, 2},
    {"ptOut", x3_scriptPartyOut, 0},
    {"ptSetAtk", x3_scriptPartySetFront, 3},
    {"ptSetLeader", x3_scriptPartySetLeader, 1},
    {"ptGetLeader", x3_scriptPartyGetLeader, 0},
    {"ptChangeMode", x3_scriptPartyChangeMode, 0},
    {"ptGetNum", x3_scriptPartyGetCount, 0},
    {"ptGetMember", x3_scriptPartyGetMember, 1},
    {"ptGetMode", x3_scriptPartyGetMode, 0},
    {"ptIn_Load", x3_scriptPartyInLoad, 1},
    {"ptInTo_Load", x3_scriptPartyInToLoad, 2},
    {"ptOut_Load", x3_scriptPartyOutLoad, 0},
    {"ptSetAtk_Load", x3_scriptPartySetFrontLoad, 3},
    {"ptSetLeader_Load", x3_scriptPartySetLeaderLoad, 1},
    {"ptChangeMode_Load", x3_scriptPartyChangeModeLoad, 0},
    {"ptSaveUMNParty", x3_scriptPartySnapshotSave, 0},
    {"ptSetGuest", x3_scriptPartySetGuest, 2},
    {"EnSeg", x3_scriptRosterUnlockSet, 0},
    {"OpenMenu", x3_scriptOpenMenu, 0},
    {"OpenShop", x3_scriptOpenShop, 1},
};

s32 x3_sbNativeOwnerAdd(const char *name, NativeMethod *methods);

/* Registers the default native module "mm". */
void x3_addDefaultNativeOwner(void) {
    x3_sbNativeOwnerAdd("mm", x3_gPartyNativeMethods);
}
