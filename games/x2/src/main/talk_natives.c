#include "common.h"
#include "main/talk_natives.h"
#include "main/msg_state.h"
#include "main/game_data.h"

#include "shared.h"
#include "main/game_camera.h"
#include "ov01/sb_vm.h"
#include "ov01/sb_natives.h"
#include "main/cursor_buffer.h"
#include "main/text_box.h"
#include "main/pad.h"
#include "main/quest_flag_set.h"
#include "main/msg_window_bind.h"
#include "main/ysegf.h"
#include "main/yg2path.h"
#include "main/se_bank_load.h"
#include "ov01/data_box.h"
#include "main/xenoActor.h"
#include "main/xgl_vu1_regs.h"
#include "main/ytachi_test.h"

int x2_talkCheck(void) {
    int previous;

    previous = x2_talkResult;
    x2_talkResult = -1;
    if (x2_msgWindowBusy() != 0) {
        return -1;
    }
    return (x2_gameWork.control & CONTROL_MAP_ATTACK) ? -1 : previous;
}

int x2_talkReset(void) {
    x2_talkResult = -1;
    return 1;
}

/* .sdata of this file (0x69D770-0x69D778): the talk state of the active map object. */
struct UwamonoRecord *x2_mapActiveObject = 0;

int x2_talkResult = -1;


/* vmArgGetHigh's type of a string argument. */
#define SCRIPT_ARG_STRING 3

/* "NULL" is the entry that ends a script string list. */

/* Script native talk.smsg (table 0x3ec878): begins a message. Argument 1 is one
 * string, or a list of strings ended by "NULL", for the window text; arguments 2
 * and up fill the message slots 1 and up. Clears the open slot's flag word and
 * updates the current map object. */
int x2_talkSmsg(SbThread *thread) {
    int index;
    int *list;
    int arg;
    void *object;

    /* The argument type is compared as a byte: without the cast gcc drops the andi 0xFF. */
    if ((unsigned char)x2_vmArgGetHigh(thread, 1) != SCRIPT_ARG_STRING) {
        list = x2_vmEntryGet(thread, x2_vmArgGet(thread, 1));
        x2_msgBegin();
        for (index = 0; strcmp("NULL", x2_vmKeyedEntryGet(thread, list[index])) != 0; index++) {
            x2_msgWindowSetScriptText(x2_vmKeyedEntryGet(thread, list[index]));
        }
    } else {
        x2_msgBegin();
        x2_msgWindowSetScriptText(x2_vmKeyedEntryGet(thread, x2_vmArgGet(thread, 1)));
    }
    for (arg = 2; arg <= x2_VM_PLUGIN_CNT_GET(thread); arg++) {
        x2_msgWindowSetSlot(arg - 1, x2_vmArgGet(thread, arg));
    }
    x2_msgSlotSet(x2_msgSlotCurrent(), 0);
    object = x2_uwamonoCurrentRecord();
    x2_mapObjectBeginMessage(object);
    x2_mapObjectFaceActive(object);
    return 1;
}

/* Store script argument 1 as the flag word of the open message slot (none open:
 * nothing stored). No call or native table entry references it. */
int x2_talkSetSlotFlags(SbThread *thread) {
    int flags = x2_vmArgGet(thread, 1);

    if (x2_msgSlotCurrent() < 0) {
        return 1;
    }
    x2_msgSlotSet(x2_msgSlotCurrent(), flags);
    return 1;
}

/* Script native talk.msgDtl (table 0x3ec880): talk.smsg with a leading argument.
 * Argument 1 is the flag word stored for the open slot, argument 2 the string or
 * "NULL"-ended string list for the window text, arguments 3 and up fill the
 * message slots 1 and up. */
int x2_talkMsgDtl(SbThread *thread) {
    int index;
    int *list;
    int arg;
    int flags;
    void *object;

    /* The argument type is compared as a byte, as in smsg. */
    if ((unsigned char)x2_vmArgGetHigh(thread, 2) != SCRIPT_ARG_STRING) {
        list = x2_vmEntryGet(thread, x2_vmArgGet(thread, 2));
        x2_msgBegin();
        for (index = 0; strcmp("NULL", x2_vmKeyedEntryGet(thread, list[index])) != 0; index++) {
            x2_msgWindowSetScriptText(x2_vmKeyedEntryGet(thread, list[index]));
        }
    } else {
        x2_msgBegin();
        x2_msgWindowSetScriptText(x2_vmKeyedEntryGet(thread, x2_vmArgGet(thread, 2)));
    }
    for (arg = 3; arg <= x2_VM_PLUGIN_CNT_GET(thread); arg++) {
        x2_msgWindowSetSlot(arg - 2, x2_vmArgGet(thread, arg));
    }
    flags = x2_vmArgGet(thread, 1);
    x2_msgSlotSet(x2_msgSlotCurrent(), flags);
    object = x2_uwamonoCurrentRecord();
    x2_mapObjectBeginMessage(object);
    x2_mapObjectFaceActive(object);
    return 1;
}

/* Names of script natives (.sdata, address order). The native tables below point at them;
 * no code of this file does. */
char x2_talkNativeNameWait[8] = "wait";
char x2_talkNativeNameResume[8] = "resume";
char x2_talkNativeNameMsgDtl[8] = "msgDtl";
char x2_talkNativeNameSmsg[8] = "smsg";
char x2_talkNativeNameReset[8] = "reset";
char x2_talkNativeNameCheck[8] = "check";
char x2_segNativeNameAddrOn[8] = "addrOn";

/* Script native talk.winClose (table 0x3ec888): closes the message window. */
int x2_talkWinClose(void) {
    x2_msgWindowCloseForTalk();
    return 1;
}

/* Script native talkResume (table 0x3ec890). */
int x2_talkResume(void) {
    CursorTextRecord *record = x2_cursorBufferGetCurrent();

    if (record != 0) {
        x2_cursorBufferTick(&record->second_step);
    }
    return 1;
}

/* Script native talk.enableFlags (table 0x3ec898): the body only returns 1. */
int x2_talkEnableFlags(void) {
    return 1;
}

/* Script native talk.disableFlags (table 0x3ec8a0): the body only returns 1. */
int x2_talkDisableFlags(void) {
    return 1;
}

/* Script native talk.isDispMsg (table 0x3ec8a8): returns whether the message window is in use (a sibling call, so
 * msgWindowInUse's result is the native's). */
int x2_talkIsDispMsg(void) {
    return x2_msgWindowInUse();
}

/* Script native talk.wait (table 0x3ec8b0): *out is set to 1 when msgWindowInUse returns non-zero. */
int x2_talkWait(SbThread *unused_thread, int *out) {
    if (x2_msgWindowInUse() != 0) {
        *out = 1;
    }
    return 1;
}

extern const char x2_segAddrOnFoundText[40];
extern const char x2_segAddrOnDoorText[56];
extern const char x2_segAddrOnDecodedText[32];

/* Message kinds of seg.addrOn, the native's second argument: the address was found, written on a door, or decoded. */
enum SegAddrMessage { SEG_ADDR_MSG_FOUND = 1, SEG_ADDR_MSG_ON_DOOR = 2, SEG_ADDR_MSG_DECODED = 3 };

/* Entries of the department/quest menu: names and costs are read per entry, and the item counts are set per entry. */
#define MENU_DEPT_ENTRIES 40

/* Script native seg.addrOn (table 0x3ec918): segment address number (1-based) and message kind; sets the address flag
   with segSetAddrOn, then shows the text for the kind (kinds 1 to 3). */
int x2_segAddrOnMessage(SbThread *ctx) {
    int arg_count = x2_VM_PLUGIN_CNT_GET(ctx);
    int messageKind;

    if (arg_count != 2) {
        x2_sbSlotJumpRequest(ctx, 2);
        return 0;
    }
    messageKind = x2_vmArgGet(ctx, 2);
    x2_segSetAddrOn(x2_vmArgGet(ctx, 1) - 1, messageKind);
    x2_mapObjectBeginMessage(x2_uwamonoCurrentRecord());
    x2_msgBegin();
    switch (messageKind) {
    case SEG_ADDR_MSG_FOUND:
        x2_seVoiceStartDefault(0x100000a);
        x2_msgWindowSetScriptText(x2_segAddrOnFoundText);
        break;
    case SEG_ADDR_MSG_ON_DOOR: x2_msgWindowSetScriptText(x2_segAddrOnDoorText); break;
    case SEG_ADDR_MSG_DECODED:
        x2_seVoiceStartDefault(0x200000c);
        x2_msgWindowSetScriptText(x2_segAddrOnDecodedText);
        break;
    }
    x2_msgWindowSetSlot(1, x2_vmArgGet(ctx, 1));
    x2_msgSlotSet(x2_msgSlotCurrent(), 0);
    return 1;
}

/* Script native seg.getAddrOn (table 0x3ec920): argument 1 is the segment address number, 1-based. */
int x2_segAddrOnGetFlag(SbThread *ctx) {
    if (x2_VM_PLUGIN_CNT_GET(ctx) != 1) {
        x2_sbSlotJumpRequest(ctx, 2);
        return 0;
    }
    return x2_segGetAddrOn(x2_vmArgGet(ctx, 1) - 1);
}

/* Script native setQuestFlag (table 0x3ec8f0): flag number (1-based) and value; stored by questFlagSet. */
int x2_setQuestFlag(SbThread *ctx) {
    int flagNumber;
    int value;

    if (x2_VM_PLUGIN_CNT_GET(ctx) != 2) {
        x2_sbSlotJumpRequest(ctx, 2);
        return 0;
    }
    flagNumber = x2_vmArgGet(ctx, 1);
    value = x2_vmArgGet(ctx, 2);
    x2_questFlagSet(flagNumber - 1, value);
    return 1;
}

/* Script native getQuestFlag (table 0x3ec8f8): flag number (1-based); the value comes from questFlagGet. */
int x2_getQuestFlag(SbThread *ctx) {
    if (x2_VM_PLUGIN_CNT_GET(ctx) != 1) {
        x2_sbSlotJumpRequest(ctx, 2);
        return 0;
    }
    return x2_questFlagGet(x2_vmArgGet(ctx, 1) - 1);
}

/* Script native setCitizenFlag (table 0x3ec900): citizen number (1-based) and value; stored by citizenFlagSet. */
int x2_setCitizenFlag(SbThread *ctx) {
    int citizenNumber;
    int value;

    if (x2_VM_PLUGIN_CNT_GET(ctx) != 2) {
        x2_sbSlotJumpRequest(ctx, 2);
        return 0;
    }
    citizenNumber = x2_vmArgGet(ctx, 1);
    value = x2_vmArgGet(ctx, 2);
    x2_citizenFlagSet(citizenNumber - 1, value);
    return 1;
}

/* Script native getCitizenFlag (table 0x3ec908): citizen number (1-based); the value comes from yg2PathGetCitizenFlag.
 */
int x2_getCitizenFlag(SbThread *ctx) {
    if (x2_VM_PLUGIN_CNT_GET(ctx) != 1) {
        x2_sbSlotJumpRequest(ctx, 2);
        return 0;
    }
    return x2_yg2PathGetCitizenFlag(x2_vmArgGet(ctx, 1) - 1);
}

/* Script native menuAddItem (table 0x3ec8b8): a string argument is added to the menu. */
int x2_menuAddItem(SbThread *ctx, int *wait_status) {
    if (x2_VM_PLUGIN_CNT_GET(ctx) != 2) {
        x2_sbSlotJumpRequest(ctx, 2);
        return 0;
    }
    if ((x2_vmArgGetHigh(ctx, 2) & 0xff) != 3) {
        x2_sbSlotJumpRequest(ctx, 2);
        return 0;
    }
    if (x2_msgWindowBusy() == 0 && x2_msgWindowHasMore() == 0 && (x2_PadData[0].pressed & 0x20) != 0) {
        x2_msgWindowOpenText(x2_vmKeyedEntryGet(ctx, x2_vmArgGet(ctx, 2)));
        x2_gameWork.control |= 0x8000;
    } else {
        *wait_status = 1;
    }
    return 1;
}

/* Kept with a parameter: msgResetBalances (msg_window_bind.c) is defined without one, but the original call passes the
 * argument (menuDeptQuest evaluates vmArgGet(ctx, 3) for it). */

/* Script native menuDeptQuest (table 0x3ec8c8): four arguments; up to 40 string entries are read from the script. */
int x2_menuDeptQuest(SbThread *ctx, int *wait_status) {
    int *names;
    int *costs;
    int count;
    int i;

    count = 640;
    if (x2_VM_PLUGIN_CNT_GET(ctx) != 4) {
        x2_sbSlotJumpRequest(ctx, 2);
        return 0;
    }
    if (x2_msgWindowBusy() != 0 || x2_msgWindowHasMore() != 0) {
        *wait_status = 1;
    } else {
        names = x2_vmEntryGet(ctx, x2_vmArgGet(ctx, 1));
        costs = x2_vmEntryGet(ctx, x2_vmArgGet(ctx, 2));
        x2_msgResetBalances(x2_vmArgGet(ctx, 3));
        for (i = 0; i < count / 16; i++) {
            x2_msgSetItemName(i, x2_vmKeyedEntryGet(ctx, names[i]));
            x2_msgSetItemCost(i, costs[i]);
        }
        if (x2_vmArgGet(ctx, 4) == 0) {
            x2_msgSetMode(0);
            for (i = 0; i < MENU_DEPT_ENTRIES; i++) {
                x2_msgSetItemCount(i, x2_dataBoxChkCategory1(i + 1));
            }
        } else {
            x2_msgSetMode(1);
            for (i = 0; i < MENU_DEPT_ENTRIES; i++) {
                x2_msgSetItemCount(i, x2_dataBoxChkCategory2(i + 1));
            }
        }
        x2_msgWindowBindTables();
        x2_gameWork.control |= 0x8000;
    }
    return 1;
}

/* Script native menuDeptGetResult (table 0x3ec8d0). */
int x2_menuDeptGetResult(SbThread *unused_ctx, int *wait_status) {
    int result = x2_msgSaleUpdate();

    if (result < 0) {
        *wait_status = 1;
    }
    return result;
}

/* Script native menuGetResult (table 0x3ec8c0): while the selection is still pending (negative poll result),
 * wait_status receives the argument count. */
int x2_menuGetResult(SbThread *ctx, int *wait_status) {
    int arg_count = x2_VM_PLUGIN_CNT_GET(ctx);
    int result;

    if (arg_count != 1) {
        x2_sbSlotJumpRequest(ctx, 2);
        return 0;
    }
    result = x2_msgPollSelect();
    if (result < 0) {
        *wait_status = arg_count;
    }
    return result + 1;
}

/* Script native slotWinOpen (table 0x3ec8d8): two arguments, passed to msgChoiceOpen when the window is ready. */
int x2_slotWinOpen(SbThread *ctx, int *wait_status) {
    int timelineFrame;
    int choiceIndex;

    if (x2_VM_PLUGIN_CNT_GET(ctx) != 2) {
        x2_sbSlotJumpRequest(ctx, 2);
        return 0;
    }
    if (x2_msgWindowBusy() == 0 && x2_msgWindowHasMore() == 0 && (x2_PadData[0].pressed & 0x20) != 0) {
        timelineFrame = x2_vmArgGet(ctx, 1);
        choiceIndex = x2_vmArgGet(ctx, 2);
        x2_msgChoiceOpen(timelineFrame, choiceIndex);
        x2_gameWork.control |= 0x8000;
    } else {
        *wait_status = 1;
    }
    return 1;
}

const char x2_segAddrOnFoundText[40] = "You found Segment Address No. %d!";

const char x2_segAddrOnDoorText[56] = "\"Segment Address No. %d\" is written on the door.";

const char x2_segAddrOnDecodedText[32] = "Segment Address No. %d decoded!";

const char x2_talkNativeNameSlotWinGetResult[24] = "slotWinGetResult";

const char x2_talkNativeNameSlotWinOpen[16] = "slotWinOpen";

const char x2_talkNativeNameMenuDeptGetResult[24] = "menuDeptGetResult";

const char x2_talkNativeNameMenuDeptQuest[16] = "menuDeptQuest";

const char x2_talkNativeNameMenuGetResult[16] = "menuGetResult";

const char x2_talkNativeNameMenuAddItem[16] = "menuAddItem";

const char x2_talkNativeNameIsDispMsg[16] = "isDispMsg";

const char x2_talkNativeNameDisableFlags[16] = "disableFlags";

const char x2_talkNativeNameEnableFlags[16] = "enableFlags";

const char x2_talkNativeNameWinClose[16] = "winClose";

const char x2_g2pathNativeNameGetCitizenFlag[16] = "getCitizenFlag";

const char x2_g2pathNativeNameSetCitizenFlag[16] = "setCitizenFlag";

const char x2_g2pathNativeNameGetQuestFlag[16] = "getQuestFlag";

const char x2_g2pathNativeNameSetQuestFlag[16] = "setQuestFlag";

const char x2_segNativeNameGetAddrOn[16] = "getAddrOn";

/* Script native slotWinGetResult (table 0x3ec8e0). */
int x2_slotWinGetResult(SbThread *thread, int *failure_flag) {
    int status;

    status = x2_msgChoicePoll();
    if (status < 0) {
        *failure_flag = 1;
    }
    return status;
}

extern char x2_talkModuleName[];
extern char x2_g2pathModuleName[];
extern char x2_segModuleName[];
extern SbNativeMethod x2_talkNativeTable[];
extern SbNativeMethod x2_g2pathNativeTable[];
extern SbNativeMethod x2_segNativeTable[];

/*
 * Registers three native groups with the script VM: "talk" (table 0x3ec868),
 * "g2path" (table 0x3ec8f0) and "seg" (table 0x3ec918); the group names sit at
 * talkModuleName, g2pathModuleName and segModuleName.
 */
void x2_scriptRegisterNatives(void) {
    x2_sbNativeOwnerAdd(x2_talkModuleName, x2_talkNativeTable);
    x2_sbNativeOwnerAdd(x2_g2pathModuleName, x2_g2pathNativeTable);
    x2_sbNativeOwnerAdd(x2_segModuleName, x2_segNativeTable);
}

void x2_mapObjectBeginMessage(UwamonoRecord *object) {
    if (object != 0) {
        x2_XenoActorSetBlendLocal(object->body.actor);
        x2_XenoActorSetMode(object->body.actor, 0);
        x2_gameWork.control |= CONTROL_SCRIPTED;
    }
}

void x2_mapObjectSetActive(UwamonoRecord *owner, UwamonoRecord *value) {
    x2_mapActiveObject = value;
}

void x2_mapObjectFaceActive(UwamonoRecord *object) {
    if (object != 0 && x2_mapActiveObject != 0) {
        x2_mapActiveObject->flags |= 0x400400;
        if (x2_msgSlotTestCurrent(16) == 0) {
            /* The active object turns to face `object`: heading = offset - atan2 of the pose difference. */
            struct XenoActor *targetPose = object->body.actor;
            struct XenoActor *activePose = x2_mapActiveObject->body.actor;
            x2_mapActiveObject->body.actor->direction.y =
                1.5707963705062866f - x2_xglAtan2Angle(targetPose->position.x - activePose->position.x,
                                                    targetPose->position.z - activePose->position.z);
        }
        if (x2_msgSlotTestCurrent(8) == 0) {
            x2_XenoActorSetBlendLocal(x2_mapActiveObject->body.actor);
            x2_XenoActorSetMode(x2_mapActiveObject->body.actor, x2_mapActiveObject->body.motions->walk[3]);
        }
        x2_mapActiveObject = 0;
    }
}

int x2_mapObjectClearTalkFlags(UwamonoRecord *object) {
    int masked;
    int flags;

    masked = object->flags & 0xFFBFFFFF;
    flags = masked & ~0x400;
    object->flags = flags;
    return flags;
}

void x2_talkStateReset(void) {
    x2_mapActiveObject = 0;
    x2_talkResult = -1;
}

void x2_talkSetResult(int value) {
    x2_talkResult = value;
}

SbNativeMethod x2_talkNativeTable[17] = {{x2_talkNativeNameCheck, x2_talkCheck},
                                      {x2_talkNativeNameReset, x2_talkReset},
                                      {x2_talkNativeNameSmsg, x2_talkSmsg},
                                      {x2_talkNativeNameMsgDtl, x2_talkMsgDtl},
                                      {x2_talkNativeNameWinClose, x2_talkWinClose},
                                      {x2_talkNativeNameResume, x2_talkResume},
                                      {x2_talkNativeNameEnableFlags, x2_talkEnableFlags},
                                      {x2_talkNativeNameDisableFlags, x2_talkDisableFlags},
                                      {x2_talkNativeNameIsDispMsg, x2_talkIsDispMsg},
                                      {x2_talkNativeNameWait, x2_talkWait},
                                      {x2_talkNativeNameMenuAddItem, x2_menuAddItem},
                                      {x2_talkNativeNameMenuGetResult, x2_menuGetResult},
                                      {x2_talkNativeNameMenuDeptQuest, x2_menuDeptQuest},
                                      {x2_talkNativeNameMenuDeptGetResult, x2_menuDeptGetResult},
                                      {x2_talkNativeNameSlotWinOpen, x2_slotWinOpen},
                                      {x2_talkNativeNameSlotWinGetResult, x2_slotWinGetResult},
                                      {0, 0}};

SbNativeMethod x2_g2pathNativeTable[5] = {{x2_g2pathNativeNameSetQuestFlag, x2_setQuestFlag},
                                       {x2_g2pathNativeNameGetQuestFlag, x2_getQuestFlag},
                                       {x2_g2pathNativeNameSetCitizenFlag, x2_setCitizenFlag},
                                       {x2_g2pathNativeNameGetCitizenFlag, x2_getCitizenFlag},
                                       {0, 0}};

SbNativeMethod x2_segNativeTable[3] = {
    {x2_segNativeNameAddrOn, x2_segAddrOnMessage}, {x2_segNativeNameGetAddrOn, x2_segAddrOnGetFlag}, {0, 0}};

/* .sdata of this file (0x69D7B8-0x69D7D0): the module names of scriptRegisterNatives. */
char x2_talkModuleName[8] = "talk";

char x2_g2pathModuleName[8] = "g2path";

char x2_segModuleName[8] = "seg";
