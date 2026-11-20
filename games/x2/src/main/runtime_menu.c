#include "common.h"
#include "ov01/sb_vm.h"
#include "ov01/sb_natives.h"
#include "shared.h"
#include "main/runtime_menu.h"
#include "main/pt_member.h"
#include "main/talk_natives.h"
#include "main/menu_selection.h"
#include "main/runtime_math.h"
#include "main/save_party_init.h"
#include "ov01/calc.h"

int x2_ptInit(SbThread *context) {
    if (x2_VM_PLUGIN_CNT_GET(context) != 0) {
        x2_sbSlotJumpRequest(context, 2);
        return 0;
    }
    x2_ptStateInit();
    return 1;
}

/* Script native "ptClear": takes no arguments; calls ptResetSlots and returns 1. */
int x2_ptClear(SbThread *context) {
    if (x2_VM_PLUGIN_CNT_GET(context) != 0) {
        x2_sbSlotJumpRequest(context, 2);
        return 0;
    }
    x2_ptResetSlots();
    return 1;
}

/* Script native "ptJoin": one argument; its handle (argument 1) goes to ptAddMember, then the refresh calls. */
int x2_ptJoin(SbThread *context) {
    int handle;

    if (x2_VM_PLUGIN_CNT_GET(context) != 1) {
        x2_sbSlotJumpRequest(context, 2);
        return 0;
    }
    handle = x2_vmArgGet(context, 1);
    x2_ptAddMember(handle);
    x2_ptLoadPartyModels();
    x2_ptRefreshCurrent();
    return 1;
}

/* Script native "ptLeave": one argument; its handle (argument 1) goes to ptRemoveMember, then the refresh calls. */
int x2_ptLeave(SbThread *context) {
    int handle;

    if (x2_VM_PLUGIN_CNT_GET(context) != 1) {
        x2_sbSlotJumpRequest(context, 2);
        return 0;
    }
    handle = x2_vmArgGet(context, 1);
    x2_ptRemoveMember(handle);
    x2_ptLoadPartyModels();
    x2_ptRefreshCurrent();
    return 1;
}

extern unsigned char x2_playerSlotSkipHeaderFlag;

int x2_ptChangeMode(SbThread *context) {
    int argCount;
    int requested;
    enum PartySplitState splitMode;

    argCount = x2_VM_PLUGIN_CNT_GET(context);
    if (argCount != 1) {
        x2_sbSlotJumpRequest(context, 2);
        return 0;
    }
    requested = x2_vmArgGet(context, 1);
    switch (requested) {
    case PARTY_SPLIT_OFF: x2_ptLeaveSplit(); break;
    case PARTY_SPLIT_ON: x2_ptEnterSplit(); break;
    default:
        splitMode = x2_ptState.splitMode;
        switch (splitMode) {
        case PARTY_SPLIT_OFF: x2_ptEnterSplit(); break;
        case PARTY_SPLIT_ON: x2_ptLeaveSplit(); break;
        }
        break;
    }
    x2_playerSlotSkipHeaderFlag = 1;
    x2_ptLoadPartyModels();
    x2_ptRefreshCurrent();
    return 1;
}

int x2_ptSet(SbThread *context) {
    int memberSlot;

    if (x2_VM_PLUGIN_CNT_GET(context) <= 0 || x2_VM_PLUGIN_CNT_GET(context) >= 8) {
        x2_sbSlotJumpRequest(context, 2);
        return 0;
    }
    for (memberSlot = 0; memberSlot < 7; memberSlot++) {
        x2_ptRemoveMember(memberSlot + 1);
    }
    memberSlot = 0;
    while (memberSlot < x2_VM_PLUGIN_CNT_GET(context)) {
        x2_ptAddMember(x2_vmArgGet(context, memberSlot + 1));
        memberSlot++;
    }
    x2_ptLoadPartyModels();
    x2_ptRefreshCurrent();
    x2_VM_PLUGIN_CNT_GET(context);
    return 1;
}

int x2_ptSetPilot(SbThread *context) {
    int pilotId;
    int rosterId;
    int slot;
    int rosterIndex;
    int candidate;

    if (x2_VM_PLUGIN_CNT_GET(context) != 2) {
        x2_sbSlotJumpRequest(context, 2);
        return 0;
    }
    if (x2_ptState.splitMode != PARTY_SPLIT_ON) {
        return 0;
    }
    pilotId = x2_vmArgGet(context, 1);
    rosterId = x2_vmArgGet(context, 2);
    slot = x2_ptFindSlot(pilotId);
    if (slot == -1) {
        return 0;
    }
    slot -= 4;
    rosterIndex = -1;
    for (candidate = 3; candidate < 10; candidate++) {
        if (x2_ptState.roster[candidate] != 0 && x2_ptState.roster[candidate]->id == rosterId) {
            rosterIndex = candidate;
            break;
        }
    }
    if (rosterIndex == -1) {
        return 0;
    }
    x2_ptSwapRosterEntries(slot, rosterIndex);
    x2_ptRefresh();
    return 1;
}

int x2_ptGetLeader(SbThread *context) {
    PartyMember *member;
    int id;

    if (x2_VM_PLUGIN_CNT_GET(context) != 1) {
        x2_sbSlotJumpRequest(context, 2);
        return 0;
    }
    if (x2_vmArgGet(context, 1) != 0) {
        PartyState *backParty = &x2_ptState;
        PartyMember *backMember = backParty->slots[backParty->backIndex + 7];
        id = 0;
        if (backMember != 0) {
            id = backMember->id;
        }
        return id;
    }
    member = x2_ptState.slots[x2_ptState.frontIndex];
    if (member == 0) {
        id = 0;
    } else {
        id = member->id;
    }
    return id;
}

/* Script native "umnReturn": takes no arguments; calls uwamonoDetachCurrent and returns 1. */
int x2_umnReturn(SbThread *context) {
    if (x2_VM_PLUGIN_CNT_GET(context) != 0) {
        x2_sbSlotJumpRequest(context, 2);
        return 0;
    }
    x2_uwamonoDetachCurrent();
    return 1;
}

int x2_ptSetArray(SbThread *context) {
    int memberId;
    int destSlot;
    int srcSlot;

    if (x2_VM_PLUGIN_CNT_GET(context) != 2) {
        x2_sbSlotJumpRequest(context, 2);
        return 0;
    }
    memberId = x2_vmArgGet(context, 1);
    destSlot = x2_vmArgGet(context, 2);
    srcSlot = x2_ptFindSlot(memberId);
    if (srcSlot == -1) {
        return 0;
    }
    if (srcSlot >= 7) {
        return 0;
    }
    if (destSlot < x2_ptState.counts[0]) {
        if (destSlot >= 0) {
            if (destSlot == srcSlot) {
                return 1;
            }
            x2_ptSwapSlots(destSlot, srcSlot);
            x2_ptRefresh();
            x2_ptLoadPartyModels();
            x2_ptRefreshCurrent();
            return 1;
        }
    }
    return 0;
}

int x2_ptTent(SbThread *context) {
    if (x2_VM_PLUGIN_CNT_GET(context) != 0) {
        x2_sbSlotJumpRequest(context, 2);
        return 0;
    }
    x2_battleSlotsRestoreAll();
    return 1;
}

extern SbNativeMethod x2_menuNativeTable[12];
extern unsigned char x2_menuModuleName[];

/* Registers the menu native table menuNativeTable (ptInit ... umnReturn) under the module descriptor menuModuleName
 * ("menu"). */
void x2_menuRegisterNatives(void) {
    x2_sbNativeOwnerAdd(x2_menuModuleName, x2_menuNativeTable);
}

/* Terminated by a zero entry. Passed to sbNativeOwnerAdd by menuRegisterNatives. */

SbNativeMethod x2_menuNativeTable[12] = {
    {"ptInit", x2_ptInit},         {"ptClear", x2_ptClear},           {"ptJoin", x2_ptJoin},
    {"ptLeave", x2_ptLeave},       {"ptChangeMode", x2_ptChangeMode}, {"ptSet", x2_ptSet},
    {"ptSetPilot", x2_ptSetPilot}, {"ptGetLeader", x2_ptGetLeader},   {"ptSetArray", x2_ptSetArray},
    {"ptTent", x2_ptTent},         {"umnReturn", x2_umnReturn},       {0, 0},
};

unsigned char x2_menuModuleName[8] = "menu";
