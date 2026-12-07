#include "common.h"
#include "main/messageRuntime.h"
#include "main/xenoActor.h"
#include "main/textStep.h"
#include "main/xgl_pad.h"
#include "main/xgl_render.h"
#include "main/systemMessageTable.h"

/* .rodata: the named constants that precede the literal of moneyNoticeBuild in address order. */
const unsigned char x3_gDebugValueEditorFormat[24] = "$colc0c0c0;$bg1;%04d";

/* JP: $col2000c0;▽
 * EN: Down-pointing triangle marker (cursor), colour tag $col2000c0; */
const unsigned char x3_gDebugCursorDownText[16] = "$col2000c0;\xa2"
                                               "\xa6"
                                               "";

/* JP: $col2000c0;△
 * EN: Up-pointing triangle marker (cursor), colour tag $col2000c0; */
const unsigned char x3_gDebugCursorUpText[16] = "$col2000c0;\xa2"
                                             "\xa4"
                                             "";

const unsigned char x3_gNativeNameScaleReserve[16] = "ScaleReserve";

const unsigned char x3_gNativeNameHearReserve[16] = "HearReserve";

const unsigned char x3_gNativeNameNpclenGet[16] = "NpclenGet";

const unsigned char x3_gNativeNameKeyWait[8] = "KeyWait";

const unsigned char x3_gNativeNameMsgWait[8] = "MsgWait";

const unsigned char x3_gNativeNameExit[8] = "Exit";

const unsigned char x3_gNativeNameSlot[8] = "Slot";

const unsigned char x3_gNativeNameDebSlot[8] = "DebSlot";

const unsigned char x3_gNativeNameEvtEnd[8] = "EvtEnd";

const unsigned char x3_gNativeNameEvtScr[8] = "EvtScr";

const unsigned char x3_gNativeNameEvtMsg[8] = "EvtMsg";

const unsigned char x3_gNativeNamePosReserve[16] = "PosReserve";

const unsigned char x3_gNativeNameSelResult[16] = "SelResult";

const unsigned char x3_gNativeNameThink[8] = "Think";

const unsigned char x3_gOwnerNameExtalk[8] = "extalk";

const unsigned char x3_gTalkOwnerBlock[56] = {116, 97,  108, 107, 0,  0,  0,   0,  11,  25,  2,  13,  2,   12,
                                           56,  56,  112, 15,  68, 1,  255, 36, 115, 104, 97, 100, 111, 119,
                                           43,  48,  44,  43,  50, 44, 48,  48, 48,  48,  48, 48,  59,  36,
                                           112, 114, 111, 112, 49, 59, 0,   0,  0,   0,   0,  0,   0,   0};

/* JP: <s0>%s%s:\n\014誓\300%s%s%s\014誓\300%s
 * EN: subtitle header <s0>%s%s: newline, glyph mark, %s%s%s, glyph mark, %s */
const unsigned char x3_gNoticeFormatFull[32] = "<s0>%s%s:\\n\x0c"
                                            "\xc0"
                                            "\xc0"
                                            "\xc0"
                                            "%s%s%s\x0c"
                                            "\xc0"
                                            "\xc0"
                                            "\xc0"
                                            "%s";

const unsigned char x3_gNoticeColorHeader[16] = "$col509030;";

const unsigned char x3_gNoticeColorBody[16] = "$col404080;";

/* JP: <s0>%s%s:\n\014誓\300%s
 * EN: subtitle header <s0>%s%s: newline, glyph mark, %s */
const unsigned char x3_gNoticeFormatShort[24] = "<s0>%s%s:\\n\x0c"
                                             "\xc0"
                                             "\xc0"
                                             "\xc0"
                                             "%s";

/* JP: %s%s\014誓\300
 * EN: %s%s followed by a glyph mark */
const unsigned char x3_gNoticeItemNameFormat[16] = "%s%s\x0c"
                                                "\xc0"
                                                "\xc0"
                                                "\xc0"
                                                "";

typedef int s32;

void x3_balloonsCloseForOwner(s32 owner, s32 blendResetMode);
s32 x3_vmArgGet(void *thread, s32 argIndex);
s32 x3_vmStringGet();
s32 x3_VM_PLUGIN_CNT_GET();
s32 x3_balloonOwnerState(s32 ownerId);
void x3_balloonStart(s32 startArg, s32 stepMode, s32 slotParamValue, s32 blendMode);
s32 x3_sbNativeBalloonOpen();

/* Script native "Msg" of module extalk (gExtalkNativeTable[0]): argument 1 is the owner key (a person). It opens a
 * balloon with the text of argument 2 over that owner; when the owner already has a balloon, its slots are closed first
 * (balloonsCloseForOwner). */
s32 x3_sbNativeBalloonOpen(void *thread) {
    s32 ownerKey;
    s32 slotParam;
    s32 argCount;

    if (x3_VM_PLUGIN_CNT_GET(thread) < 2 || x3_VM_PLUGIN_CNT_GET(thread) >= 4) {
        return 0;
    }
    ownerKey = x3_vmArgGet(thread, 1);
    argCount = x3_VM_PLUGIN_CNT_GET(thread);
    if (argCount >= 3) {
        slotParam = x3_vmArgGet(thread, 3);
    } else {
        slotParam = 0;
    }
    if (x3_balloonOwnerState(ownerKey) == 0) {
        x3_balloonStart(ownerKey, x3_vmStringGet(thread, x3_vmArgGet(thread, 2)), slotParam, 0);
    } else {
        x3_balloonsCloseForOwner(ownerKey, 1);
        x3_balloonStart(ownerKey, x3_vmStringGet(thread, x3_vmArgGet(thread, 2)), slotParam, 1);
    }
    return 1;
}

/* Script native "Exit" (gExtalkNativeTable[0] tag): clears the owner slots with balloonsCloseForOwner and blend mode 0.
 */
s32 x3_sbNativeStopOwnedEntries(void *thread) {
    s32 ownerId;

    ownerId = x3_vmArgGet(thread, 1);
    x3_balloonsCloseForOwner(ownerId, 0);
    return 1;
}

/* Script native "MsgWait" (gExtalkNativeTable[1]): stores 1 in *waitStatus when the owner slot state is 1. */
s32 x3_sbNativeQueryOwnedEntry(void *thread, s32 *waitStatus) {
    s32 ownedEntryFound;
    s32 ownerId;

    ownerId = x3_vmArgGet(thread, 1);
    ownedEntryFound = x3_balloonOwnerState(ownerId);
    if (ownedEntryFound == 1) {
        *waitStatus = ownedEntryFound;
    }
    return 1;
}

s32 x3_keywordLabelAnyActive(s32 entry);
s32 x3_fieldAiTalkRunning();
s32 x3_talkPartnerAcceptByName(s32 ownerArg);
s32 x3_sbNativeKeyWait();

/* Script native "KeyWait" (gExtalkNativeTable[1] tag): sets *waitStatus when the keyed entry is active and neither
 * scene bit 1 nor talkPartnerAcceptByName holds. */
s32 x3_sbNativeKeyWait(void *thread, s32 *waitStatus) {
    s32 keyedEntry;

    keyedEntry = x3_vmStringGet(thread, x3_vmArgGet(thread, 1));
    if (keyedEntry == 0) {
        return 0;
    }
    if (x3_keywordLabelAnyActive(keyedEntry) == 0) {
        return 0;
    }
    if (x3_fieldAiTalkRunning() != 0) {
        *waitStatus = 1;
    } else if (x3_talkPartnerAcceptByName(keyedEntry) == 0) {
        *waitStatus = 1;
    }
    return 1;
}

s32 x3_rgDispModelGetActorId(s32 actorId);

typedef float f32;

s32 x3_sbNativeNpcDistance();

/* Script native "NpclenGet" (gExtalkNativeTable[2]): the distance between actor 0 and the actor named by argument 1,
 * times 100. Returns 0 when that actor is missing. */
s32 x3_sbNativeNpcDistance(void *thread) {
    XenoActor *actors[2];
    f32 dx;
    f32 dy;
    f32 dz;
    f32 distance;

    /* actors[0] is the actor of id 0, actors[1] the actor named by the script argument. */
    actors[0] = (XenoActor *)x3_rgDispModelGetActorId(0);
    actors[1] = (XenoActor *)x3_rgDispModelGetActorId(x3_vmArgGet(thread, 1));
    if (actors[1] == 0) {
        return 0;
    }
    dx = actors[1]->position.x - actors[0]->position.x;
    dy = actors[1]->position.y - actors[0]->position.y;
    dz = actors[1]->position.z - actors[0]->position.z;
    distance = __builtin_sqrtf(dx * dx + dy * dy + dz * dz);
    return (s32)(distance * 100.0f);
}

double dpmul(double a, double b);
float dptofp(double a);
void x3_nextWindowHearSet(f32 auxLevel);
s32 x3_sbNativeHearReserve();

/* Script native "HearReserve" (gExtalkNativeTable[2] tag): argument 1, through dpmul and dptofp, becomes aux value A.
 */
s32 x3_sbNativeHearReserve(void *thread) {
    float reserveValue;

    reserveValue = x3_vmArgGet(thread, 1);
    x3_nextWindowHearSet(dptofp(dpmul(reserveValue, 0.01)));
    return 1;
}

void x3_nextWindowScaleSet(f32 auxAlpha);
s32 x3_sbNativeScaleReserve();

/* Script native "ScaleReserve" (gExtalkNativeTable[3]): argument 1, through dpmul and dptofp, becomes aux value B. */
s32 x3_sbNativeScaleReserve(void *thread) {
    float reserveValue;

    reserveValue = x3_vmArgGet(thread, 1);
    x3_nextWindowScaleSet(dptofp(dpmul(reserveValue, 0.01)));
    return 1;
}

s32 x3_talkWindowStart(s32 path, s32 playMode, s32 channel, s32 playParam);
s32 x3_sbNativeTalkWindowOpen();

/* Script native "Msg" of module talk (gTalkNativeTable[0]): opens the talk window (talkWindowStart) with the text of
 * argument 1, the play mode of argument 2, and bits 0 and 1 of argument 3 as the channel and the play parameter. Waits
 * while the window is open. */
s32 x3_sbNativeTalkWindowOpen(void *thread, s32 *waitStatus) {
    s32 playMode;
    s32 channel;
    s32 playParam;

    playMode = 0;
    channel = 0;
    playParam = 0;
    if (x3_VM_PLUGIN_CNT_GET(thread) <= 0 || x3_VM_PLUGIN_CNT_GET(thread) >= 4) {
        return 0;
    }
    if (x3_VM_PLUGIN_CNT_GET(thread) >= 2) {
        playMode = x3_vmArgGet(thread, 2);
    }
    if (x3_VM_PLUGIN_CNT_GET(thread) >= 3) {
        channel = x3_vmArgGet(thread, 3) & 1;
        playParam = x3_vmArgGet(thread, 3) & 2;
    }
    if (x3_talkWindowStart(x3_vmStringGet(thread, x3_vmArgGet(thread, 1)), playMode, channel, playParam) != 0) {
        *waitStatus = 1;
    }
    return 1;
}

s32 x3_thoughtWindowStart(s32 path, s32 playMode);
s32 x3_vmArgGet();

/* Script native "Think" (gTalkNativeTable[0] tag): opens the thought window (thoughtWindowStart) with the text of
 * argument 1 and sets *waitStatus when that returns nonzero. */
s32 x3_sbNativeThoughtWindowOpen(s32 thread, s32 *waitStatus) {
    s32 testOperand;
    s32 entryKey;
    s32 keyedEntry;

    testOperand = 0;
    if ((x3_VM_PLUGIN_CNT_GET() <= 0) || (x3_VM_PLUGIN_CNT_GET(thread) >= 3)) {
        return 0;
    }
    if (x3_VM_PLUGIN_CNT_GET(thread) >= 2) {
        testOperand = x3_vmArgGet(thread, 2);
    }
    entryKey = x3_vmArgGet(thread, 1);
    keyedEntry = x3_vmStringGet(thread, entryKey);
    if (x3_thoughtWindowStart(keyedEntry, testOperand) != 0) {
        *waitStatus = 1;
    }
    return 1;
}

s32 x3_systemWindowStart(s32 path, s32 playMode);

/* Script native "Sys" (gTalkNativeTable[1]): as the "Think" native, but opens the system window (systemWindowStart,
 * playFlag 2). */
s32 x3_sbNativeSystemWindowOpen(s32 thread, s32 *waitStatus) {
    s32 testOperand;
    s32 entryKey;
    s32 keyedEntry;

    testOperand = 0;
    if ((x3_VM_PLUGIN_CNT_GET() <= 0) || (x3_VM_PLUGIN_CNT_GET(thread) >= 3)) {
        return 0;
    }
    if (x3_VM_PLUGIN_CNT_GET(thread) >= 2) {
        testOperand = x3_vmArgGet(thread, 2);
    }
    entryKey = x3_vmArgGet(thread, 1);
    keyedEntry = x3_vmStringGet(thread, entryKey);
    if (x3_systemWindowStart(keyedEntry, testOperand) != 0) {
        *waitStatus = 1;
    }
    return 1;
}

void x3_selectBoxOpen();

/* Script native "Sel" (gTalkNativeTable[1] tag): opens the selection box with the choice text of argument 1
 * (selectBoxOpen sets it up). */
s32 x3_sbNativeSelectBoxOpen(s32 thread) {
    s32 entryKey;
    s32 keyedEntry;

    entryKey = x3_vmArgGet(thread, 1);
    keyedEntry = x3_vmStringGet(thread, entryKey);
    x3_selectBoxOpen(keyedEntry);
    return 1;
}

s32 x3_selectBoxChoicePoll();

/* Script native "SelResult" (gTalkNativeTable[2]): sets *waitStatus while the choice poll (selectBoxChoicePoll) returns
 * 0, and returns the chosen row plus one. */
s32 x3_sbNativeSelectResult(s32 unusedThread, s32 *waitStatus) {
    s32 nativeCheckResult;

    nativeCheckResult = x3_selectBoxChoicePoll();
    if (nativeCheckResult == 0) {
        *waitStatus = 1;
    }
    return nativeCheckResult;
}

void x3_nextWindowPositionSet(f32, f32);

/* Script native "PosReserve" (gTalkNativeTable[2] tag): arguments 1 and 2 become aux values C and D through
 * nextWindowPositionSet. */
s32 x3_vmArgSetFloatPair(s32 thread) {
    f32 nextWindowX;
    s32 nextWindowY;

    nextWindowX = x3_vmArgGet(thread, 1);
    nextWindowY = x3_vmArgGet(thread, 2);
    x3_nextWindowPositionSet(nextWindowX, nextWindowY);
    return 1;
}

s32 x3_eventMessageStart(s32 channel, s32 faceKey, s32 voiceName, s32 textSource, s32 textFlagSwitch, s32 holdFrames);
s32 x3_sbNativeEvtMsgPlay();

/* Script native "EvtMsg" (gTalkNativeTable[3]): shows an event message with eventMessageStart: the channel (argument
 * 1), face key (argument 2), voice name (argument 3), text (argument 4), auto-advance switch (argument 5) and hold
 * frames (argument 6). */
s32 x3_sbNativeEvtMsgPlay(void *thread, s32 *channelStarted) {
    s32 voiceName;
    s32 textFlagSwitch;
    s32 holdFrames;
    s32 channel;
    s32 faceKey;
    s32 textSource;
    s32 voiceNameArg;
    s32 argCount;

    if (x3_VM_PLUGIN_CNT_GET(thread) < 4 || x3_VM_PLUGIN_CNT_GET(thread) >= 7) {
        return 0;
    }
    voiceNameArg = x3_vmArgGet(thread, 3);
    voiceName = 0;
    if (voiceNameArg != 0) {
        voiceName = x3_vmStringGet(thread, x3_vmArgGet(thread, 3));
    }
    argCount = x3_VM_PLUGIN_CNT_GET(thread);
    if (argCount >= 5) {
        textFlagSwitch = x3_vmArgGet(thread, 5);
    } else {
        textFlagSwitch = 0;
    }
    argCount = x3_VM_PLUGIN_CNT_GET(thread);
    if (argCount >= 6) {
        holdFrames = x3_vmArgGet(thread, 6);
    } else {
        holdFrames = 0;
    }
    channel = x3_vmArgGet(thread, 1);
    faceKey = x3_vmArgGet(thread, 2);
    textSource = x3_vmStringGet(thread, x3_vmArgGet(thread, 4));
    if (x3_eventMessageStart(channel, faceKey, voiceName, textSource, textFlagSwitch, holdFrames) != 0) {
        *channelStarted = 1;
    }
    return 1;
}

void x3_eventPictureSet();

/* Script native "EvtScr" (gTalkNativeTable[3] tag): fades in the full-screen event picture named by argument 1
 * (eventPictureSet). */
s32 x3_sbNativeEventPictureShow(s32 thread) {
    s32 entryKey;
    s32 keyedEntry;

    entryKey = x3_vmArgGet(thread, 1);
    keyedEntry = x3_vmStringGet(thread, entryKey);
    x3_eventPictureSet(keyedEntry);
    return 1;
}

s32 x3_eventMessagesEnd();

/* Script native "EvtEnd" (gTalkNativeTable[4]): ends an event conversation; sets *waitStatus while eventMessagesEnd
 * (which closes the event windows and the picture) returns 0. */
s32 x3_sbNativeEventEnd(s32 unusedThread, s32 *waitStatus) {
    if (x3_eventMessagesEnd() == 0) {
        *waitStatus = 1;
    }
    return 1;
}

u8 x3_gDebugValueEditorActive = 0;

signed char x3_gDebugValueDigit = 0;

s16 x3_gDebugValue = 0;

typedef struct PadInputView {
    u8 unk_00[0x2A];
    unsigned short unk_2A;
    u8 unk_2C[8];
    unsigned short pressed;
} PadInputView;

extern PadInputView x3_PadData[];
void x3_xglFontDebugPrintAt(s32 x, s32 y, const unsigned char *fmt, ...);

/* Script native "DebSlot" (gTalkNativeTable[4] tag): a debug value editor on pad 0. The up and down buttons move the
 * digit cursor, left and right add or subtract the digit step, and button 0x20 ends the editor with the value. */
s32 x3_sbNativeDebugValueEdit(void *thread, s32 *runningFlag) {
    s16 digitStep;
    s32 i;

    digitStep = 1;
    if (!x3_gDebugValueEditorActive) {
        if (x3_VM_PLUGIN_CNT_GET() != 0) {
            x3_gDebugValue = x3_vmArgGet(thread, 1);
        } else {
            x3_gDebugValue = 0;
        }
        x3_gDebugValueDigit = 0;
        x3_gDebugValueEditorActive = 1;
    }
    if (((PadRecord *)x3_PadData)[0].repeated & 0x8000) {
        if (++x3_gDebugValueDigit >= 4) {
            x3_gDebugValueDigit = 0;
        }
    }
    if (((PadRecord *)x3_PadData)[0].repeated & 0x2000) {
        if (--x3_gDebugValueDigit < 0) {
            x3_gDebugValueDigit = 3;
        }
    }
    for (i = x3_gDebugValueDigit; i != 0; i--) {
        digitStep *= 10;
    }
    if (((PadRecord *)x3_PadData)[0].repeated & 0x1000) {
        x3_gDebugValue += digitStep;
    }
    if (((PadRecord *)x3_PadData)[0].repeated & 0x4000) {
        x3_gDebugValue -= digitStep;
    }
    if (x3_gDebugValue >= 10000) {
        x3_gDebugValue = 0;
    }
    if (x3_gDebugValue < 0) {
        x3_gDebugValue = 9999;
    }
    x3_xglFontDebugPrintAt(230, 200, x3_gDebugValueEditorFormat, x3_gDebugValue);
    x3_xglFontDebugPrintAt(((3 - x3_gDebugValueDigit) << 4) + 228, 178, x3_gDebugCursorDownText);
    x3_xglFontDebugPrintAt(((3 - x3_gDebugValueDigit) << 4) + 228, 214, x3_gDebugCursorUpText);
    if (((PadRecord *)x3_PadData)[0].pressed & 0x20) {
        x3_gDebugValueEditorActive = 0;
        return x3_gDebugValue;
    }
    *runningFlag = 1;
    return 1;
}

s32 x3_debugTextSelect(char *text);
s32 x3_sbNativeSlotSelect();

/* Script native "Slot" (gTalkNativeTable[5]): runs the test text selector debugTextSelect on the text of argument 1;
 * sets *waitStatus and returns 0 when the selector reports -1, otherwise returns its result. */
s32 x3_sbNativeSlotSelect(void *thread, s32 *waitStatus) {
    s32 entryKey;
    s32 keyedEntry;
    s32 nativeResult;

    entryKey = x3_vmArgGet(thread, 1);
    keyedEntry = x3_vmStringGet(thread, entryKey);
    nativeResult = x3_debugTextSelect(keyedEntry);
    if (nativeResult == -1) {
        *waitStatus = 1;
        return 0;
    }
    return nativeResult;
}

typedef unsigned char u8;

typedef signed char s8;

/* The flag block at gGameLoopRuntimeStorage (the leading words of the game loop runtime block;
 * include/main/sefEffectRuntime.h views the same words, that header is not included here). */
typedef struct GameLoopRuntime {
    s32 loopFlags; /* +0x00 */
} GameLoopRuntime;

/* A message window (0x60 bytes): a flags word whose bit 0 enables the layer, the setup kind, the origin and position,
 * the scale, fade and scroll state. */
struct DrawListWindow {
    s32 windowFlags;
    s32 drawKind;
    u8 unmodeled_08[0x8];
    f32 originX;
    f32 originY;
    u8 unmodeled_18[0x8];
    f32 posX;
    f32 posY;
    f32 posZ;
    f32 posW;
    u8 unmodeled_30[0x4];
    f32 scale;
    f32 fadeLevel;
    s32 labelWord0;
    s32 labelWord1;
    s32 id;
    signed char firstRow;
    signed char rowCount;
    signed char middleRow;
    signed char lastRow;
    f32 scroll;
    f32 scrollTarget;
    u8 unmodeled_54[0xC];
};

typedef struct MessageWindowBlock {
    struct DrawListWindow talkWindow; /* +0x000 */
    u8 unk_060[0x50];
    struct DrawListWindow selectBox;     /* +0x0B0 */
    struct DrawListWindow debugSelector; /* +0x110 */
    u8 unk_170[0x50];
    u8 stateFlags; /* +0x1C0: bit 0 set by the layer setup of talkWindowStart, cleared on its 0x800 exit */
    u8 unk_1C1[0x0F];
    struct DrawListWindow eventWindow0; /* +0x1D0 */
    u8 unk_230[0x50];
    struct DrawListWindow eventWindow1; /* +0x280 */
    u8 unk_2E0[0x80];
    struct DrawListWindow noticeWindow; /* +0x360 */
} MessageWindowBlock;

/* gEventWindows: layers at +0x000 and +0x0B0; the sub-blocks at +0x160, +0x174 and +0x188 are passed by address. */
typedef struct EventWindowBlock {
    struct DrawListWindow eventWindow0; /* +0x000 */
    u8 unk_060[0x50];
    struct DrawListWindow eventWindow1; /* +0x0B0 */
    u8 unk_110[0x50];
    u8 unk_160[0x14]; /* +0x160 */
    u8 unk_174[0x14]; /* +0x174 */
    u8 unk_188[0x14]; /* +0x188: extent not measured */
} EventWindowBlock;

/* One 0xD0-byte slot of gNpcBalloonRecords (24 slots): an active word at 0x00, flags at 0x10 (bit 0 enables,
 * bit 2 gates the call on the threshold), a threshold float at 0x48 and an owner word at 0xC0. */
typedef struct TalkBalloon {
    s32 active; /* +0x00 */
    u8 unk_04[0x0C];
    s32 tagFlags; /* +0x10 */
    u8 unk_14[0x34];
    f32 threshold; /* +0x48 */
    u8 unk_4C[0x74];
    s32 owner; /* +0xC0 */
    u8 unk_C4[0x0C];
} TalkBalloon;

typedef struct TalkBalloonTable {
    TalkBalloon effectSlots[24];
    u8 slotParam[0x18]; /* +0x1380: one byte per slot */
    s8 playFlag;        /* +0x1398 */
    s8 playChannel;     /* +0x1399 */
    u8 unk_139A[0x06];
    MessageWindowBlock windows; /* +0x13A0: the layer block that follows the slots in gNpcBalloonRecords */
} TalkBalloonTable;

/* gNextWindow: three enable bytes and four floats (0x14 bytes). */
typedef struct NextWindowSettings {
    s8 enabledA; /* +0x00 */
    s8 enabledB; /* +0x01 */
    u8 enabledC; /* +0x02 */
    u8 unk_03;   /* +0x03 */
    f32 valueA;  /* +0x04 */
    f32 valueB;  /* +0x08 */
    f32 valueC;  /* +0x0C */
    f32 valueD;  /* +0x10 */
} NextWindowSettings;

/* The block returned by stateBlockGet: a phase word at 0x314. */
typedef struct GamePhaseBlock {
    u8 unk_000[0x314];
    s32 gameState; /* +0x314 */
} GamePhaseBlock;

/* The request of the face cache load callback: the face key at 0x18 and the loaded picture at 0x1C. */
typedef struct FaceCacheAssignment {
    u8 unk_00[0x18];
    s32 faceKey; /* +0x18 */
    s32 picture; /* +0x1C */
} FaceCacheAssignment;

/* One six-word native table entry: a name, a handler, a flag, a second name, a second handler and a second flag. */
typedef struct TalkNativeRow {
    char *name;
    void *handler;
    s32 flags;
    char *tag;
    void *handler2;
    s32 flags2;
} TalkNativeRow;

s32 x3_sbNativeStopOwnedEntries();
s32 x3_sbNativeQueryOwnedEntry();
s32 x3_sbNativeSystemWindowOpen();
s32 x3_sbNativeSelectResult();
s32 x3_sbNativeEventEnd();
s32 x3_vmArgSetFloatPair();
s32 x3_sbNativeEventPictureShow();
s32 x3_sbNativeDebugValueEdit(void *thread, s32 *out);

/* Typed views of the untyped data blobs (their externs stay unsized: a sized one changes the object). */
#define gTalkBalloons (*(TalkBalloonTable *)x3_gNpcBalloonRecords)
#define gMessageWindows (*(MessageWindowBlock *)x3_gTalkWindowStepBlock)
#define gEventWindows (*(EventWindowBlock *)x3_gEventTopWindowStepArea)
#define gNextWindow (*(NextWindowSettings *)x3_gNextWindowSetup)
#define gGameLoopRuntime (*(GameLoopRuntime *)x3_gGameLoopRuntimeStorage)

extern TalkNativeRow x3_gExtalkNativeTable[];
extern TalkNativeRow x3_gTalkNativeTable[];
extern const unsigned char x3_gTalkOwnerBlock[];
s32 x3_sbNativeOwnerAdd();

/* Registers the two script native tables: gExtalkNativeTable under the owner name gOwnerNameExtalk and gTalkNativeTable
 * under gTalkOwnerBlock. */
void x3_messageNativesRegister(void) {
    x3_sbNativeOwnerAdd(x3_gOwnerNameExtalk, x3_gExtalkNativeTable);
    x3_sbNativeOwnerAdd(x3_gTalkOwnerBlock, x3_gTalkNativeTable);
}

extern unsigned char x3_gNpcBalloonRecords[];
void x3_nextWindowClear(void);
static void messageBlockClear(void);

/* Clears the balloon slots and the next-window settings. */
void x3_messageBlockReset(void) {
    messageBlockClear();
}

/* Clears the whole message block and the next-window settings. */
static void messageBlockClear(void) {
    memset(x3_gNpcBalloonRecords, 0, 0x17B0);
    x3_nextWindowClear();
}

void x3_messageModeToggle(void);
void x3_eventWindowsUpdate();
void x3_balloonNearestSelect(void);
void x3_messageWindowsUpdate();
void x3_messageFrameDimUpdate(void);

/* Per-frame update of the message system: mode toggle, event windows, nearest balloon, frame fade and balloons, in that
 * order. */
void x3_messageUpdateAll(void) {
    x3_messageModeToggle();
    x3_eventWindowsUpdate();
    x3_balloonNearestSelect();
    x3_messageFrameDimUpdate();
    x3_messageWindowsUpdate();
}

extern unsigned char x3_gEventPictureFadePair[];
struct EventPictureFadeView;
void x3_eventPictureFadeDraw(struct EventPictureFadeView *fade);

/* Runs eventPictureFadeDraw on gEventPictureFadePair. */
void x3_eventPictureDraw(void) {
    x3_eventPictureFadeDraw(x3_gEventPictureFadePair);
}

typedef struct MessageModeLabelRef {
    unsigned char *text;
} MessageModeLabelRef;

extern MessageModeLabelRef x3_gMessageModeLabelRef;
s32 x3_facePictureDraw();
s32 x3_gameStateIsPlace(void);
u8 x3_messageModeGet(void);
void x3_xglFontPrint();
void x3_xglFontPrintDirect();
extern unsigned char x3_gEventTopWindowStepArea[];

/* Draws the face pictures of the two event windows of gEventTopWindowStepArea while their window is enabled, and, in
 * game state phase 3 while the mode label timer runs, the message mode label (text 25 + mode at (375, 405)). */
s32 x3_messageModeLabelDraw(void) {
    EventWindowBlock *overlayBlock = (EventWindowBlock *)x3_gEventTopWindowStepArea;
    struct DrawListWindow *eventWindow1 = &overlayBlock->eventWindow1;
    unsigned char *debugBlock;

    if (overlayBlock->eventWindow0.windowFlags & 1) {
        x3_facePictureDraw(overlayBlock->unk_160);
    }
    if (eventWindow1->windowFlags & 1) {
        x3_facePictureDraw(overlayBlock->unk_174);
    }
    if (x3_gameStateIsPlace()) {
        debugBlock = (unsigned char *)overlayBlock - 5488;
        if (*(short *)(debugBlock + 5474) != 0) {
            x3_gMessageModeLabelRef.text[12] = debugBlock[5474];
            x3_xglFontPrint(375, 405, 0x00FFFFFF, x3_gMessageModeLabelRef.text);
            x3_xglFontPrintDirect(x3_messageTextGet(x3_messageModeGet() + 25));
        }
    }
}

/* Shuts the message windows down: clears the message block and the next-window settings. */
void x3_messageBlockShutdown(void) {
    messageBlockClear();
}

/* kept apart from TalkBalloon: the same slot read from +0x10 (tagFlags at +0x00 here), so the field offsets differ. The
 * entry = gNpcBalloonRecords + 0x10 + k * 0xD0. */
typedef struct TalkBalloonView {
    s32 tagFlags; /* +0x00 (effectSlot +0x10) */
    u8 unk_04[0x34];
    f32 threshold; /* +0x38 (effectSlot +0x48) */
    u8 unk_3C[0x08];
    s32 stepFlags; /* +0x44 (effectSlot +0x54) */
    u8 unk_48[0x68];
    s32 owner; /* +0xB0 (effectSlot +0xC0) */
    u8 unk_B4[0xC];
    s32 nextActive; /* +0xC0 (next effectSlot +0x00) */
    u8 unk_C4[0xC];
} TalkBalloonView;

extern unsigned char x3_gNextWindowSetup[];
extern unsigned char x3_gNpcBalloonRecords[];
s32 x3_balloonSlotFindFree(void);
void x3_npcBalloonStart(TalkBalloon *slot, s32 startArg);
void x3_textStepInitDefaults(TalkBalloonView *view);
void x3_stepStateSetAuxValue(TalkBalloonView *view, s32 startArg);
void x3_npcBalloonSetHearRange(TalkBalloon *slot, f32 level);
void x3_stepStateSetup(TalkBalloonView *view, s32 stepMode, s32 zero);
void x3_npcBalloonSetScale(TalkBalloon *slot, f32 alpha);
void x3_blendStateSetModeFlag(TalkBalloonView *view, s32 blendMode);

/* Starts a balloon: takes the first free slot (balloonSlotFindFree), starts its effect, sets the level and alpha from
 * the aux block when enabled, applies the blend mode and clears the aux block. */
void x3_balloonStart(s32 effectStartArg, s32 effectStepMode, s32 effectParamByte, s32 blendMode) {
    s32 freeSlotIndex;
    TalkBalloon *effectSlot;
    TalkBalloonView *slotView;

    freeSlotIndex = x3_balloonSlotFindFree();
    if (freeSlotIndex == -1) {
        return;
    }
    effectSlot = &gTalkBalloons.effectSlots[freeSlotIndex];
    slotView = (TalkBalloonView *)&effectSlot->tagFlags;
    x3_npcBalloonStart(effectSlot, effectStartArg);
    x3_textStepInitDefaults(slotView);
    slotView->stepFlags |= 5;
    x3_stepStateSetAuxValue(slotView, effectStartArg);
    gTalkBalloons.slotParam[freeSlotIndex] = effectParamByte;
    if (gNextWindow.enabledA != 0) {
        x3_npcBalloonSetHearRange(effectSlot, gNextWindow.valueA);
    }
    x3_stepStateSetup(slotView, effectStepMode, 0);
    if (gNextWindow.enabledB != 0) {
        x3_npcBalloonSetScale(effectSlot, gNextWindow.valueB);
    }
    x3_blendStateSetModeFlag(slotView, blendMode);
    memset(&gNextWindow, 0, 0x14);
}

s32 x3_textStepBeginClose();

/* Resets the blend mode of the active tagged slots of owner. A slot with flag 4 is reset only when its threshold is 1.0
 * or more. */
void x3_balloonsCloseForOwner(s32 owner, s32 blendResetMode) {
    s32 slotTagFlags;
    s32 effectSlotIndex;
    TalkBalloon *effectSlot;
    TalkBalloonView *effectSlotView;
    effectSlot = gTalkBalloons.effectSlots;
    effectSlotView = (TalkBalloonView *)&effectSlot->tagFlags;
    for (effectSlotIndex = 0; effectSlotIndex < 24; effectSlotIndex++) {
        if (effectSlotView[-1].nextActive != 0) {
            slotTagFlags = effectSlotView->tagFlags;
            if ((slotTagFlags & 1) && (owner == effectSlotView->owner)) {
                if (!(slotTagFlags & 4) || !(effectSlotView->threshold < 1.0f)) {
                    x3_textStepBeginClose(effectSlotView, blendResetMode);
                }
            }
        }
        effectSlotView++;
    }
}

/* Owner lookup: returns 1 when a tagged effectSlot of ownerId is active without flag 4, -1 when only flagged ones
 * match, and 0 when none does. */
s32 x3_balloonOwnerState(s32 ownerId) {
    s32 ownerState;
    s32 slotIndex;

    ownerState = 0;
    for (slotIndex = 0; slotIndex < 24; slotIndex++) {
        if (gTalkBalloons.effectSlots[slotIndex].active != 0) {
            if (gTalkBalloons.effectSlots[slotIndex].tagFlags & 1) {
                if (ownerId == gTalkBalloons.effectSlots[slotIndex].owner) {
                    if (!(gTalkBalloons.effectSlots[slotIndex].tagFlags & 4)) {
                        return 1;
                    }
                    ownerState = -1;
                }
            }
        }
    }
    return ownerState;
}

typedef struct DispModelHeader {
    u8 unk_00[0x08];
    s32 modelFlags; /* +0x08 */
} DispModelHeader;

extern unsigned char x3_gGameLoopRuntimeStorage[];
DispModelHeader *x3_RgDispModelFindByKey(s32 key);
s32 x3_talkPartnerTakeByName();
void x3_seVoiceStartDefault(unsigned int voice);
void x3_Vibration_Set_Strong(u8 startValue, u8 endValue, s32 framesTotal);

/* Releases the tagged slots of the owner key found for ownerArg (talkPartnerTakeByName), unless game loop flag 0x8 or
 * the model flag 0x2 blocks it; then it plays SE 0x17 with a strong vibration. Returns 0 when blocked, else 1. */
s32 x3_talkPartnerAcceptByName(s32 ownerArg) {
    DispModelHeader *model;
    s32 ownerKey;
    s32 slotIndex;
    s32 releaseResult;
    TalkBalloonView *view;
    TalkBalloon *slotArray;

    model = x3_RgDispModelFindByKey(0);
    releaseResult = 0;
    if (gGameLoopRuntime.loopFlags & 8) {
        return releaseResult;
    }
    if (model != 0 && (model->modelFlags & 2)) {
        return releaseResult;
    }
    releaseResult = x3_talkPartnerTakeByName(&ownerKey, ownerArg);
    if (releaseResult == 0) {
        return 0;
    }
    slotArray = gTalkBalloons.effectSlots;
    view = (TalkBalloonView *)&slotArray->tagFlags;
    for (slotIndex = 0; slotIndex < 24; slotIndex++) {
        if (view[-1].nextActive != 0) {
            if ((view->tagFlags & 1) && ownerKey == view->owner && !(view->tagFlags & 4)) {
                x3_textStepBeginClose(view, 2);
            }
        }
        view++;
    }
    x3_seVoiceStartDefault(0x17U);
    x3_Vibration_Set_Strong(0x90, 0, 8);
    return 1;
}

s32 x3_messageWindowStart(s32 path, s32 blendMode, s32 playParam);

/* Opens the talk window (playFlag 0) on the text path: stores the channel, then starts the window with blend mode 0x10
 * when playMode is set, else 0. Returns nonzero while the window is open. */
s32 x3_talkWindowStart(s32 path, s32 playMode, s32 channel, s32 playParam) {
    gTalkBalloons.playFlag = 0;
    gTalkBalloons.playChannel = channel;
    return x3_messageWindowStart(path, (playMode == 0) ? 0 : 0x10, playParam);
}

/* gNpcBalloonRecords: the 24 slots, then two bytes at +0x1398 (playFlag, cleared by talkWindowStart) and +0x1399
 * (playChannel). */
/* The slot part of gNpcBalloonRecords: one 0x13A0-byte block, so the layer block is the next block (gMessageWindows).
 */
typedef struct TalkBalloonBlock {
    TalkBalloon effectSlots[24];
    u8 unk_1380[0x18];
    s8 playFlag;    /* +0x1398 */
    s8 playChannel; /* +0x1399 */
    u8 unk_139A[0x06];
} TalkBalloonBlock;

extern unsigned char x3_gTalkWindowStepBlock[];
void x3_messageWindowTextSetup(TextStep *textStep, s32 textSource, s32 textMode);
void x3_textStepStartPageChange(TextStep *textStep, s32 mode);

/* Opens a message window in the talk window block: its text step is set up unless bit 0 of stateFlags is set, the
 * selection box after it gets its colour words when playParam is set, and the 0x800 exit clears the bit again. */
s32 x3_messageWindowStart(s32 path, s32 blendMode, s32 playParam) {
    TextStep *textStep;
    TalkBalloonTable *slotTable;

    if (!(gTalkBalloons.windows.stateFlags & 1)) {
        textStep = (TextStep *)&gTalkBalloons.windows;
        if (!(textStep->statusBits & 1)) {
            x3_messageWindowTextSetup(textStep, path, blendMode);
            x3_blendStateSetModeFlag(&textStep->statusBits, 0);
        } else {
            x3_stepStateResetToPending(textStep);
            x3_messageWindowTextSetup(textStep, path, blendMode);
            x3_textStepStartPageChange(textStep, 0);
        }
        if (playParam != 0) {
            textStep = (TextStep *)&gMessageWindows;
            x3_textStepSetColourText(textStep, 0x6E2F2F2F);
            x3_textStepSetColourBox(textStep, 0x78744D4F);
        }
        gTalkBalloons.windows.stateFlags |= 1;
    }
    if (!(((TextStep *)&gMessageWindows)->statusBits & 0x800)) {
        return 1;
    }
    slotTable = (TalkBalloonTable *)((TalkBalloonBlock *)&gMessageWindows - 1);
    slotTable->windows.stateFlags &= 0xFE;
    return 0;
}

typedef struct NextWindowSettingsAlt {
    u8 enabledA; /* +0x00 */
    u8 enabledB; /* +0x01 */
    s8 enabledC; /* +0x02 */
    u8 unk_03;   /* +0x03 */
    f32 valueA;  /* +0x04 */
    f32 valueB;  /* +0x08 */
    f32 valueC;  /* +0x0C */
    f32 valueD;  /* +0x10 */
} NextWindowSettingsAlt;

#define gNextWindowAlt (*(NextWindowSettingsAlt *)x3_gNextWindowSetup)

unsigned char x3_gMessageWindowKindData[8];
void x3_stepStateSetOrigin(TextStep *textStep, f32 originX, f32 originY);
void x3_stepStateFetchOffset(f32 *offsetX, f32 *offsetY, TextStep *textStep);
void x3_messageWindowOriginCentre(f32 *dst, f32 *src);

/* Sets up one text step for the message text textSource: text flags 0x108 | textMode, the step setup, the origin from
 * the aux block (or from messageWindowOriginCentre when gMessageWindowKindData is set), then the aux block is cleared.
 */
void x3_messageWindowTextSetup(TextStep *textStep, s32 textSource, s32 textMode) {
    f32 offset[2];
    f32 origin[2];

    x3_textStepInitDefaults(textStep);
    textMode |= 0x108;
    textStep->textFlags |= textMode;
    x3_stepStateSetup(textStep, textSource, 0);
    x3_stepStateFetchOffset(&offset[0], &offset[1], textStep);
    if (gNextWindowAlt.enabledC != 0) {
        x3_stepStateSetOrigin(textStep, gNextWindowAlt.valueC, gNextWindowAlt.valueD);
    } else if (((s8 *)x3_gMessageWindowKindData)[0] != 0) {
        x3_messageWindowOriginCentre(origin, offset);
        x3_stepStateSetOrigin(textStep, origin[0], origin[1]);
    }
    memset(&gNextWindowAlt, 0, 0x14);
}

unsigned char x3_gNoticeWindowStepBlock[176];
void x3_textStepSetHoldFrames(TextStep *textStep, s32 frames);
void x3_noticeWindowShow(unsigned char *textSource);

/* Shows the notice text textSource (item or money notice) in the fixed notice window gNoticeWindowStepBlock at origin
 * (20, 20) for 90 frames. */
void x3_noticeWindowShow(unsigned char *textSource) {
    TextStep *textStep;

    textStep = (TextStep *)x3_gNoticeWindowStepBlock;
    x3_textStepInitDefaults(textStep);
    textStep->textFlags |= 0x84;
    x3_stepStateSetup(textStep, (s32)textSource, 0);
    x3_stepStateSetOrigin(textStep, 20.0f, 20.0f);
    x3_textStepSetHoldFrames(textStep, 90);
    x3_blendStateSetModeFlag(&textStep->statusBits, 0);
}

/* Stores the HearReserve value as aux level A and enables it; balloonStart applies it as the slot level. */
void x3_nextWindowHearSet(f32 auxLevel) {
    f32 storedValueA;
    storedValueA = auxLevel;
    gNextWindow.enabledA = 1;
    gNextWindow.valueA = storedValueA;
}

/* Stores the ScaleReserve value as aux alpha B and enables it; balloonStart applies it as the slot alpha. */
void x3_nextWindowScaleSet(f32 auxAlpha) {
    f32 storedValueB;
    storedValueB = auxAlpha;
    gNextWindow.enabledB = 1;
    gNextWindow.valueB = storedValueB;
}

/* Stores the pair as aux origin X and Y and enables C; messageWindowTextSetup uses it as the step origin. */
void x3_nextWindowPositionSet(f32 auxOriginX, f32 auxOriginY) {
    f32 storedValueC;
    f32 storedValueD;
    storedValueC = auxOriginX;
    gNextWindow.enabledC = 1;
    storedValueD = auxOriginY;
    gNextWindow.valueC = storedValueC;
    gNextWindow.valueD = storedValueD;
}

/* Shows the text path as a thought window with playFlag 1 (channel 1); mode 64, or 80 when playMode is set.
 * kept: the unconditional first store of mode decides the emitted code (removing it is NOTSTRICT). */
s32 x3_thoughtWindowStart(s32 path, s32 playMode) {
    s32 mode;

    mode = 64;
    if (playMode == 0) {
        mode = 64;
    } else {
        mode = 80;
    }
    gTalkBalloons.playFlag = 1;
    gTalkBalloons.playChannel = 1;
    return x3_messageWindowStart(path, mode, 0);
}

/* Shows the text path as a system window with playFlag 2 (channel 1); mode 128, or 144 when playMode is set.
 * kept: the unconditional first store of mode decides the emitted code (removing it is NOTSTRICT). */
s32 x3_systemWindowStart(s32 path, s32 playMode) {
    s32 mode;

    mode = 128;
    if (playMode == 0) {
        mode = 128;
    } else {
        mode = 144;
    }
    gTalkBalloons.playFlag = 2;
    gTalkBalloons.playChannel = 1;
    return x3_messageWindowStart(path, mode, 0);
}

extern unsigned char x3_gNoticeTextBufferArea[];
extern char x3_gNoticeAmountFormat[];

/* Builds the item notice text from the label, the message texts (ids 20 to 22) and the item name, then shows it in the
 * notice window (noticeWindowShow). For an amount of 2 and up the staged template is copied while its %D (amount) and
 * %S (coloured item name) escapes are expanded. */
void x3_itemNoticeBuild(const char *label, s32 itemName, u8 amount) {
    char staged[256];
    char *stagedRead;
    char *pathWrite;
    char currentChar;
    const char *firstText;
    const char *secondText;

    if (amount < 2) {
        firstText = x3_messageTextGet(20);
        secondText = x3_messageTextGet(21);
        sprintf(x3_gNoticeTextBufferArea, x3_gNoticeFormatFull, x3_gNoticeColorHeader, label, firstText, x3_gNoticeColorBody,
                itemName, secondText);
    } else {
        secondText = x3_messageTextGet(22);
        sprintf(staged, x3_gNoticeFormatShort, x3_gNoticeColorHeader, label, secondText);
        stagedRead = staged;
        pathWrite = x3_gNoticeTextBufferArea;
        currentChar = *stagedRead;
        while (currentChar != 0) {
            if (*stagedRead == '%') {
                switch (stagedRead[1] & 0x5f) {
                case 'D': sprintf(pathWrite, x3_gNoticeAmountFormat, amount); break;
                case 'S': sprintf(pathWrite, x3_gNoticeItemNameFormat, x3_gNoticeColorBody, itemName); break;
                }
                while (*pathWrite != 0) {
                    pathWrite++;
                }
                stagedRead += 2;
            } else {
                *pathWrite = *stagedRead;
                pathWrite++;
                stagedRead++;
            }
            currentChar = *stagedRead;
        }
        *pathWrite = 0;
    }
    x3_noticeWindowShow(x3_gNoticeTextBufferArea);
}

extern const unsigned char x3_gNoticeColorHeader[];
extern const unsigned char x3_gNoticeColorBody[];

/* Builds the money notice text from the label, the message texts 0x17 and 0x18 and the amount (with the G sign), and
 * shows it in the notice window (noticeWindowShow). */
void x3_moneyNoticeBuild(s32 label, s32 amount) {
    const char *firstText;
    const char *secondText;

    firstText = x3_messageTextGet(0x17);
    secondText = x3_messageTextGet(0x18);
    /* JP: <s0>%s%s:\n\014誓\300%s%s%dG\014誓\300%s
     * EN: subtitle header <s0>%s%s: newline, glyph mark, %s%s%dG, glyph mark, %s */
    sprintf(x3_gNoticeTextBufferArea, "<s0>%s%s:\\n\014\300\300\300%s%s%dG\014\300\300\300%s", x3_gNoticeColorHeader, label,
            firstText, x3_gNoticeColorBody, amount, secondText);
    x3_noticeWindowShow(x3_gNoticeTextBufferArea);
}

double fptodp(float value);
double dpsub(double a, double b);
void x3_selectBoxSetup(struct DrawListWindow *layer, s32 keyedEntry);
void x3_objectPositionGetOrigin(f32 *originX, f32 *originY, struct ObjectPosition *position);
void x3_objectPositionSetLocal(struct ObjectPosition *position, f32 originX, f32 originY);
void x3_textStepBeginOpening(struct TextStepRecord *font);
unsigned char x3_gSelectBoxStep[288];

/* Opens the selection box gSelectBoxStep with the choice text keyedEntry: its X comes from originX through dpmul and
 * dpsub, and its Y is 224, reduced by the span of the range fields when the layer 176 bytes earlier is enabled. */
void x3_selectBoxOpen(s32 keyedEntry) {
    f32 originX;
    f32 originY;
    struct DrawListWindow *layer;
    f32 *rangeBlock;
    f32 rangeSpan;

    layer = (struct DrawListWindow *)x3_gSelectBoxStep;
    x3_selectBoxSetup(layer, keyedEntry);
    x3_objectPositionGetOrigin(&originX, &originY, (struct ObjectPosition *)layer);
    x3_objectPositionSetLocal((struct ObjectPosition *)layer, dptofp(dpsub(256.0, dpmul(fptodp(originX), 0.5))), 224.0f);
    if (((struct DrawListWindow *)((u8 *)layer - 176))->windowFlags & 1) {
        rangeBlock = (f32 *)((u8 *)layer - 5200);
        rangeSpan = (*(f32 *)((u8 *)rangeBlock + 5244) - *(f32 *)((u8 *)rangeBlock + 5060)) + 20.0f;
        if (0.0f < rangeSpan) {
            x3_objectPositionSetLocal((struct ObjectPosition *)layer, dptofp(dpsub(256.0, dpmul(fptodp(originX), 0.5))),
                                   224.0f - rangeSpan);
        }
    }
    x3_textStepBeginOpening((struct TextStepRecord *)x3_gSelectBoxStep);
}

extern unsigned short gPadDataPressed[];
void x3_textStepBeginClosing();

/* Reads the choice of the selection box: when both the box and the talk window are closed it returns the chosen row
 * plus one; otherwise it returns 0. When CIRCLE (0x20) is pressed and the cursor bar has settled, it closes the talk
 * window, plays sound effect 2 and starts the fade out of the box. */
s32 x3_selectBoxChoicePoll(void) {
    struct DrawListWindow *layer;
    struct DrawListWindow *layer00;
    f32 *rangeBlock;
    s32 layerWord;
    f32 diff;

    if (((((struct DrawListWindow *)x3_gSelectBoxStep)->windowFlags & 1) == 0) &&
        (((((struct DrawListWindow *)(x3_gSelectBoxStep - 176))->windowFlags) & 1) == 0)) {
        return (s8)x3_gSelectBoxStep[75] + 1;
    }
    layer = (struct DrawListWindow *)x3_gSelectBoxStep;
    if (layer->windowFlags & 2) {
        return 0;
    }
    if ((gPadDataPressed[0] & 0x20) == 0) {
        return 0;
    }
    rangeBlock = (f32 *)((u8 *)layer - 5200);
    diff = __builtin_fabsf(*(f32 *)((u8 *)rangeBlock + 5280) - *(f32 *)((u8 *)rangeBlock + 5276));
    if (1.0f < diff) {
        return 0;
    }
    layer00 = (struct DrawListWindow *)((u8 *)layer - 176);
    if ((*(unsigned long long *)layer00 & 5) == 1) {
        x3_textStepBeginClose(layer00, 0);
    }
    layerWord = layer->windowFlags;
    if ((layerWord & 4) == 0) {
        x3_seVoiceStartDefault(2);
        x3_textStepBeginClosing(layer);
    }
    return 0;
}

typedef struct EventWindowStep {
    s32 windowFlags; /* +0x00: bit 0 enables the layer, bit 1 and bits 4/5 gate the sound start */
    u8 unk_04[0x40];
    s32 layerWord44; /* +0x44: bit 0x800 is the object type, bit 0x100 and bit 4 are cleared and set here */
    u8 unk_48[0x68];
} EventWindowStep;

typedef struct EventFaceEntry {
    u8 unk_00[3];
    s8 flag03;  /* +0x03 */
    s32 *ptr04; /* +0x04 */
    s32 *ptr08; /* +0x08 */
    u8 unk_0C[8];
} EventFaceEntry;

typedef struct EventWindowView {
    EventWindowStep layer[2]; /* +0x000 and +0x0B0 */
    EventFaceEntry entry[3];  /* +0x160, +0x174, +0x188 */
} EventWindowView;

typedef struct EventVoiceView {
    u8 unk_0000[0x1560];
    u8 soundFlags; /* +0x1560: bit 2 (channel 0) or bit 1 (channel 1) marks the slot as started */
    s8 soundState; /* +0x1561: 0 idle, 1 started, 2 paused */
    u8 unk_1562[0xE];
    EventWindowView overlay; /* +0x1570: gEventTopWindowStepArea */
} EventVoiceView;

typedef struct WindowOrigin {
    f32 x;
    f32 y;
} WindowOrigin;

#define gEventVoice (*(EventVoiceView *)x3_gNpcBalloonRecords)

extern unsigned char x3_gEventVoicePath[];
void x3_stepStateResetToPending(void *textStep);
void x3_textStepSetColourText(void *textStep, s32 firstTag);
void x3_textStepSetColourBox(void *textStep, s32 secondTag);
void x3_facePictureSet(void *blendChannel, s32 blendMode, s32 blendLevel);
void x3_faceEntrySetType(void *object, s32 type);
void x3_faceEntryResetScale(void *object);
void x3_faceCacheTick(void);
void x3_soundSlotStop(s32 soundSlotNumber);
void x3_soundSlotSetVolume(s32 soundSlotNumber, s32 level, s32 rampStep);
void x3_soundSlotSetPause(s32 soundSlotNumber, s32 level);
s32 x3_soundSlotStatus(s32 soundSlotNumber);
void x3_soundSlotStartNumbered(s32 soundSlotNumber, void *voiceName);
void x3_xglCdWaitQueueDrain(s32, s32, s32);
void x3_faceEntrySetEnabled(void *block, s32 mode);
s32 *x3_faceCacheGet(s32 faceKey);
void x3_eventWindowOriginGet();
void x3_eventVoicePathBuild();
void x3_faceCacheRelease(void *slotKey);

/* Event message start (channel 0 to 3): the event window is channel >> 1, its voice bit starts the voice (voiceName is
 * the voice name) when free, and the other window is dimmed when it is busy. Returns 0 for a bad channel or when the
 * window has flag 0x800, else 1. */
s32 x3_eventMessageStart(s32 channel, s32 faceKey, s32 voiceName, s32 textSource, s32 textFlagSwitch, s32 holdFrames) {
    s32 soundMask;
    EventVoiceView *sound;
    EventWindowView *overlay;
    EventWindowStep *layer;
    EventWindowStep *otherLayer;
    EventFaceEntry *layerEntry;
    EventFaceEntry *otherLayerEntry;
    EventFaceEntry *entries;
    WindowOrigin origin;
    s32 layerIndex;
    s32 wasEnabled;
    s32 blendLevel;
    s32 textMode;

    layerIndex = channel >> 1;
    overlay = (EventWindowView *)x3_gEventTopWindowStepArea;
    layer = &overlay->layer[layerIndex];
    entries = overlay->entry;
    layerEntry = &entries[layerIndex];
    if ((unsigned int)channel >= 4) {
        return 0;
    }
    sound = (EventVoiceView *)(x3_gEventTopWindowStepArea - 0x1570);
    soundMask = (layerIndex != 0) ? 2 : 4;
    if (!(sound->soundFlags & soundMask)) {
        wasEnabled = layer->windowFlags & 1;
        otherLayer = (layerIndex == 0) ? &overlay->layer[1] : &overlay->layer[0];
        otherLayerEntry = (layerIndex == 0) ? &entries[1] : entries;
        blendLevel = 0;
        textMode = 16;
        if (textFlagSwitch == 0) {
            textMode = blendLevel;
        }
        if (faceKey > 0) {
            blendLevel = (s32)x3_faceCacheGet(faceKey);
        }
        if (wasEnabled) {
            x3_stepStateResetToPending(layer);
        }
        x3_messageWindowTextSetup(layer, textSource, textMode);
        if (holdFrames != 0) {
            x3_textStepSetHoldFrames(layer, holdFrames);
        }
        x3_eventWindowOriginGet(&origin, channel);
        x3_stepStateSetOrigin(layer, origin.x, origin.y);
        x3_facePictureSet(layerEntry, channel, blendLevel);
        x3_faceCacheTick();
        x3_faceCacheRelease(sound->overlay.entry[0].ptr04);
        x3_faceCacheRelease(sound->overlay.entry[0].ptr08);
        x3_faceCacheRelease(sound->overlay.entry[1].ptr04);
        x3_faceCacheRelease(sound->overlay.entry[1].ptr08);
        if (!wasEnabled) {
            x3_blendStateSetModeFlag(&layer->windowFlags, 0);
            x3_faceEntrySetEnabled(layerEntry, 1);
        } else {
            x3_textStepStartPageChange(layer, 0);
            if (layerEntry->ptr04 != layerEntry->ptr08) {
                x3_faceEntryResetScale(layerEntry);
            }
        }
        x3_textStepSetColourText(layer, 0x735F5A5A);
        x3_textStepSetColourBox(layer, 0x73463232);
        layer->layerWord44 &= ~0x800;
        x3_faceEntrySetType(layerEntry, 0);
        if (otherLayer->windowFlags & 1) {
            if (!(otherLayer->windowFlags & 0x12)) {
                x3_textStepSetColourText(otherLayer, 0x73231E1E);
                x3_textStepSetColourBox(otherLayer, 0x73463232);
                otherLayer->layerWord44 |= 0x800;
                x3_faceEntrySetType(otherLayerEntry, 1);
            } else {
                x3_xglCdWaitQueueDrain(2, 0, 0);
            }
        }
        gEventVoice.soundState = 0;
        gEventVoice.soundFlags |= soundMask;
        x3_soundSlotStop(1);
        x3_soundSlotSetVolume(1, 127, 0);
    }
    if (voiceName != 0 && (faceKey == 0 || (layerEntry->ptr04 != 0 && *layerEntry->ptr04 != 0))) {
        if (gEventVoice.soundState == 0) {
            x3_eventVoicePathBuild(x3_gEventVoicePath, voiceName);
            x3_soundSlotSetPause(1, 0);
            x3_soundSlotStartNumbered(1, x3_gEventVoicePath);
            gEventVoice.soundState = 1;
        }
        if (gEventVoice.soundState == 1) {
            if (!(layer->windowFlags & 2)) {
                if (x3_soundSlotStatus(1) == 0) {
                    x3_soundSlotSetPause(1, 1);
                    gEventVoice.soundState = 2;
                }
            }
        }
    }
    if (x3_messageModeGet() != 0 && (voiceName == 0 || x3_soundSlotStatus(1) == 5)) {
        layer->layerWord44 |= 4;
    }
    if ((layer->windowFlags & 4) && layerEntry->flag03 != 0) {
        x3_faceEntrySetEnabled(layerEntry, 0);
    }
    if (!(layer->windowFlags & 0x800)) {
        return 1;
    }
    {
        s32 layerWordMask = ~0x100;

        gEventVoice.soundFlags &= ~soundMask;
        /* kept: the empty do-while(0) orders the soundFlags store before the next store (NOTSTRICT without it). */
        do {
        } while (0);
        layer->layerWord44 &= layerWordMask;
    }
    if (voiceName != 0) {
        x3_soundSlotSetVolume(1, 0, 16);
    }
    return 0;
}

s32 x3_eventPictureRequest(s32);
struct EventPictureSwitch;
void x3_eventPictureFadeEnable(struct EventPictureSwitch *pictureFade, s32 switchIndex);

/* Shows the event picture file id: requests the file (eventPictureRequest) and enables the picture fade
 * gEventPictureFadePair for it; id 0 disables the fade. */
void x3_eventPictureSet(s32 id) {
    void *switchTable;
    s32 switchIndex;

    if (id != 0) {
        switchTable = x3_gEventPictureFadePair;
        switchIndex = x3_eventPictureRequest(id);
        x3_eventPictureFadeEnable(switchTable, switchIndex);
        return;
    }
    x3_eventPictureFadeEnable(x3_gEventPictureFadePair, 0);
}

unsigned char x3_gEventBottomWindowStepArea[216];
void x3_faceCacheClear(void);
void x3_eventPictureReset();

/* Closes the event windows: resets the overlay layers and the gEventBottomWindowStepArea block, clears the switch table
 * and the face cache, and returns 1. Returns 0 while a flag in the switch table is still set. */
s32 x3_eventMessagesEnd(void) {
    EventWindowBlock *overlayBlock;

    overlayBlock = &gEventWindows;
    if ((*(unsigned long long *)overlayBlock & 5) == 1) {
        x3_textStepBeginClose(overlayBlock, 0);
        if ((s8)overlayBlock->unk_160[3] != 0) {
            x3_faceEntrySetEnabled(overlayBlock->unk_160, 0);
        }
    }
    if ((*(unsigned long long *)x3_gEventBottomWindowStepArea & 5) == 1) {
        x3_textStepBeginClose(x3_gEventBottomWindowStepArea, 0);
        if ((s8)x3_gEventBottomWindowStepArea[199] != 0) {
            x3_faceEntrySetEnabled(x3_gEventBottomWindowStepArea + 196, 0);
        }
    }
    x3_eventPictureFadeEnable(x3_gEventPictureFadePair, 0);
    if (*(s32 *)((u8 *)x3_gEventPictureFadePair - 392) & 1) {
        return 0;
    }
    if (*(s32 *)((u8 *)x3_gEventPictureFadePair - 216) & 1) {
        return 0;
    }
    x3_faceCacheClear();
    x3_eventPictureReset();
    return 1;
}

u8 x3_gDebugTextListBuffer[11];
u8 x3_gDebugTextDrawBuffer[117];
extern const unsigned char x3_gDebugTextListFormat[48];
extern const unsigned char x3_gDebugCursorMarkerText[32];
/* Start of the chosen entry in gDebugTextListBuffer (debug text selector). */
static s32 sDebugTextStart;
/* Cursor index of the debug text selector inside gDebugTextListBuffer. */
static s32 sDebugTextCursor;

typedef struct DebugCursorMarker24 {
    u8 bytes[24];
} DebugCursorMarker24;

s32 packetSlotWord(s32 value);
s32 textFindCharOrEnd();
s32 stringFindLastChar();

/* Debug text selector over the ';'-separated list written into gDebugTextListBuffer (format gDebugTextListFormat, from
 * text): the pad moves between entries (up and down) and changes the digit under the cursor (left and right). It draws
 * the list as the text step at gNpcBalloonRecords + 0x14B0 and returns -1 while it runs; when the step is waitStatus it
 * returns packetSlotWord of the chosen entry start. */
s32 x3_debugTextSelect(char *text) {
    f32 offsetX;
    f32 offsetY;
    s32 result;
    s32 *textState;
    u8 *slotTableBase;
    long long *layerBlockWord;

    if (!(x3_gNpcBalloonRecords[0x1560] & 8)) {
        sprintf(x3_gDebugTextListBuffer, x3_gDebugTextListFormat, text, text);
        sDebugTextStart = stringFindLastChar(x3_gDebugTextListBuffer, ';') + 1;
        sDebugTextCursor = textFindCharOrEnd(x3_gDebugTextListBuffer, 0) - 1;
    }
    if ((*(s32 *)(x3_gNpcBalloonRecords + 0x14B0) & 6) == 0) {
        if (x3_PadData[0].pressed & 0x2000) {
            sDebugTextCursor += 1;
            if (*(char *)sDebugTextCursor == 0) {
                sDebugTextCursor = stringFindLastChar(x3_gDebugTextListBuffer, ';') + 1;
            }
        }
        if (x3_PadData[0].pressed & 0x8000) {
            sDebugTextCursor -= 1;
            if (*(char *)sDebugTextCursor == ';') {
                sDebugTextCursor = textFindCharOrEnd(x3_gDebugTextListBuffer, 0) - 1;
            }
        }
        if (x3_PadData[0].pressed & 0x1000) {
            {
                s32 digitValue = *(u8 *)sDebugTextCursor;

                digitValue += 1;
                *(u8 *)sDebugTextCursor = digitValue;
            }
            if (*(char *)sDebugTextCursor >= 58) {
                *(u8 *)sDebugTextCursor = '0';
            }
        }
        if (x3_PadData[0].pressed & 0x4000) {
            {
                s32 digitValue = *(u8 *)sDebugTextCursor;

                digitValue -= 1;
                *(u8 *)sDebugTextCursor = digitValue;
            }
            if (*(char *)sDebugTextCursor < 48) {
                *(u8 *)sDebugTextCursor = '9';
            }
        }
    }
    result = strlen(text);
    slotTableBase = x3_gNpcBalloonRecords;
    memset(x3_gDebugTextDrawBuffer, 32, result + 23);
    *(DebugCursorMarker24 *)(x3_gDebugTextDrawBuffer + (sDebugTextCursor - sDebugTextStart)) =
        *(DebugCursorMarker24 *)x3_gDebugCursorMarkerText;
    if (!(slotTableBase[0x1560] & 8)) {
        x3_textStepInitDefaults(slotTableBase + 0x14B0);
        textState = (s32 *)(slotTableBase + 0x14B0);
        textState[17] |= 0x88;
        x3_stepStateSetup(textState, x3_gDebugTextDrawBuffer - 11, 0);
        x3_stepStateFetchOffset(&offsetX, &offsetY, textState);
        x3_stepStateSetOrigin(textState, 256.0f - offsetX * 0.5f, 224.0f - offsetY * 0.5f);
        x3_blendStateSetModeFlag(textState, 0);
        slotTableBase[0x1560] |= 8;
    }
    textState = (s32 *)(slotTableBase + 0x14B0);
    if (!(textState[0] & 1)) {
        result = slotTableBase[0x1560] & 0xF7;
        slotTableBase[0x1560] = result;
        return packetSlotWord(sDebugTextStart);
    }
    if (textState[0] & 2) {
        return -1;
    }
    if (!(x3_PadData[0].unk_2A & 0x20)) {
        return -1;
    }
    layerBlockWord = (long long *)(slotTableBase + 0x13A0);
    if ((*layerBlockWord & 5) == 1) {
        x3_textStepBeginClose(x3_gNpcBalloonRecords + 0x13A0, 0);
    }
    if (!(textState[0] & 4)) {
        x3_textStepBeginClose(textState, 0);
    }
    return -1;
}

/* Clears the next-window settings gNextWindow (0x14 bytes). */
void x3_nextWindowClear(void) {
    memset(&gNextWindow, 0, 0x14);
}

typedef struct TalkBalloonTableAlt {
    TalkBalloon effectSlots[24];
    u8 unk_1380[0x18];
    s8 playFlag;    /* +0x1398 */
    s8 playChannel; /* +0x1399 */
    u8 unk_139A[0x1C8];
    short modeFadeTimer; /* +0x1562: armed by the pad toggle, counted down per frame */
} TalkBalloonTableAlt;

#define gTalkBalloonsAlt (*(TalkBalloonTableAlt *)x3_gNpcBalloonRecords)

void x3_messageModeSet(s32 newMode);

/* Message mode toggle during game state phase 3: pad button 0x100 flips the message mode and arms the fade timer at
 * 255, which counts down by 7 per frame. */
void x3_messageModeToggle(void) {
    if (x3_gameStateIsPlace()) {
        if (((PadRecord *)&x3_PadData)[0].pressed & 0x100) {
            if (x3_messageModeGet()) {
                x3_messageModeSet(0);
            } else {
                x3_messageModeSet(1);
            }
            gTalkBalloonsAlt.modeFadeTimer = 255;
        }
        if (gTalkBalloonsAlt.modeFadeTimer != 0) {
            gTalkBalloonsAlt.modeFadeTimer -= 7;
            if (gTalkBalloonsAlt.modeFadeTimer < 0) {
                gTalkBalloonsAlt.modeFadeTimer = 0;
            }
        }
    }
}

s32 x3_facePictureStep();
struct EventPictureFade;
void x3_eventPictureFadeStep(struct EventPictureFade *fade);

/* Per-frame update of the overlay layers and their fade, unless game loop flag 0x4000 is set. */
void x3_eventWindowsUpdate(void) {
    if (!(gGameLoopRuntime.loopFlags & 0x4000)) {
        if (gEventWindows.eventWindow0.windowFlags & 1) {
            x3_facePictureStep(gEventWindows.unk_160);
        }
        if (gEventWindows.eventWindow1.windowFlags & 1) {
            x3_facePictureStep(gEventWindows.unk_174);
        }
        x3_eventPictureFadeStep(gEventWindows.unk_188);
    }
}

typedef struct TalkBalloonAlt {
    s32 active; /* +0x00 */
    u8 unk_04[0x0C];
    s32 tagFlags; /* +0x10 */
    u8 unk_14[0x34];
    f32 threshold; /* +0x48 */
    u8 unk_4C[0x08];
    s32 renderFlags; /* +0x54 */
    u8 unk_58[0x14];
    s32 modelId; /* +0x6C */
    u8 unk_70[0x50];
    s32 owner; /* +0xC0 */
    u8 unk_C4[0x0C];
} TalkBalloonAlt;

typedef struct TalkBalloonTableLocal {
    TalkBalloonAlt effectSlots[24];
    s8 slotFlags[0x18]; /* +0x1380: one signed flag per slot */
    s8 playFlag;        /* +0x1398 */
    s8 playChannel;     /* +0x1399 */
} TalkBalloonTableLocal;

typedef struct TalkBalloonTail {
    u8 unk_0000[0x1370];
    s8 slotFlags[0x18]; /* gNpcBalloonRecords +0x1380 */
} TalkBalloonTail;

#define gTalkBalloonsLocal (*(TalkBalloonTableLocal *)x3_gNpcBalloonRecords)
#define gTalkBalloonTail (*(TalkBalloonTail *)((unsigned char *)&x3_gBalloonSlots))

unsigned char x3_gBalloonSlots[5000];

typedef struct TalkBalloonViewAlt {
    s32 tagFlags; /* +0x00 (slot +0x10) */
    u8 unk_04[0x34];
    f32 threshold; /* +0x38 (slot +0x48) */
    u8 unk_3C[0x08];
    s32 renderFlags; /* +0x44 (slot +0x54) */
    u8 unk_48[0x14];
    s32 modelId; /* +0x5C (slot +0x6C) */
    u8 unk_60[0x50];
    s32 owner; /* +0xB0 (slot +0xC0) */
    u8 unk_B4[0xC];
    s32 nextActive; /* +0xC0 (next slot +0x00) */
    u8 unk_C4[0xC];
} TalkBalloonViewAlt;

s32 x3_balloonLoopFlagTest(void);
f32 x3_xglPointLength(f32 *segmentStartPoint, f32 *segmentEndPoint);

/* Chooses the balloon slot nearest to actor 0 among the active slots that do not have flag 4, marks it with render flag
 * 0x10 and 0x8 (and 0x4 cleared when within 2.5 units), and sets the render flags of every active slot. */
void x3_balloonNearestSelect(void) {
    TalkBalloonViewAlt *slotView;
    s32 playerActor;
    s32 modelActor;
    s32 loopFlag800;
    s32 renderFlags;
    s32 i;
    s32 bestIndex;
    f32 bestDistance;
    f32 distance;
    s8 *tailFlags;

    bestIndex = 0;
    playerActor = x3_rgDispModelGetActorId(0);
    loopFlag800 = x3_balloonLoopFlagTest();
    bestDistance = 9999.0f;
    for (i = 0; i < 24; i++) {
        if (gTalkBalloonsLocal.effectSlots[i].active == 0) {
            continue;
        }
        slotView = (TalkBalloonViewAlt *)&gTalkBalloonsLocal.effectSlots[i].tagFlags;
        renderFlags = slotView->renderFlags & ~0x10;
        slotView->renderFlags = renderFlags;
        if (loopFlag800 == 0) {
            slotView->renderFlags = (renderFlags | 4) & ~8;
        } else {
            slotView->renderFlags = (renderFlags & ~4) | 8;
            if (gTalkBalloonsLocal.slotFlags[i] != 0) {
                slotView->renderFlags = (renderFlags & ~4) | 0x18;
            }
        }
        modelActor = x3_rgDispModelGetActorId(slotView->modelId);
        distance = x3_xglPointLength((void *)(playerActor + 0x20), (void *)(modelActor + 0x20));
        if (bestDistance < distance) {
            continue;
        }
        if (slotView->tagFlags & 4) {
            continue;
        }
        bestDistance = distance;
        bestIndex = i;
    }
    if (bestDistance != 9999.0f) {
        slotView = &((TalkBalloonViewAlt *)x3_gBalloonSlots)[bestIndex];
        tailFlags = gTalkBalloonTail.slotFlags;
        if (tailFlags[bestIndex] != 0) {
            slotView->renderFlags |= 0x10;
        }
        slotView->renderFlags |= 8;
        if (bestDistance < 2.5f) {
            slotView->renderFlags &= ~4;
        }
    }
}

s32 x3_npcBalloonUpdate();
s32 x3_npcBalloonRelease();
s32 x3_textStepUpdateFrame();
s32 x3_selectBoxUpdate();

/* Per-frame update of the active effect slots (released when tag bit 1 is clear) and of the enabled layers of
 * gMessageWindows. */
void x3_messageWindowsUpdate(void) {
    s32 effectSlotIndex;
    TalkBalloon *effectSlot;
    MessageWindowBlock *windowBlock;
    struct DrawListWindow *layer;

    effectSlot = gTalkBalloons.effectSlots;
    for (effectSlotIndex = 0; effectSlotIndex < 24; effectSlotIndex++) {
        if (effectSlot->active != 0) {
            x3_npcBalloonUpdate(effectSlot);
            if (!(effectSlot->tagFlags & 1)) {
                x3_npcBalloonRelease(effectSlot);
            }
        }
        effectSlot++;
    }
    windowBlock = &gMessageWindows;
    if (windowBlock->talkWindow.windowFlags & 1) {
        x3_textStepUpdateFrame(windowBlock);
    }
    layer = &windowBlock->selectBox;
    if (layer->windowFlags & 1) {
        x3_selectBoxUpdate(layer);
    }
    layer = &windowBlock->debugSelector;
    if (layer->windowFlags & 1) {
        x3_textStepUpdateFrame(layer);
    }
    layer = &windowBlock->eventWindow0;
    if (layer->windowFlags & 1) {
        x3_textStepUpdateFrame(layer);
    }
    layer = &windowBlock->eventWindow1;
    if (layer->windowFlags & 1) {
        x3_textStepUpdateFrame(layer);
    }
    layer = &windowBlock->noticeWindow;
    if (layer->windowFlags & 1) {
        x3_textStepUpdateFrame(layer);
    }
}

typedef struct TalkBalloonTableOther {
    TalkBalloonAlt effectSlots[24];
    s8 slotFlags[0x18]; /* +0x1380: one signed flag per slot */
    s8 playFlag;        /* +0x1398 */
    s8 playChannel;     /* +0x1399 */
    s8 fadeStep;        /* +0x139A: frame alpha is fadeStep / 10 */
    u8 unk_139B[5];
    s32 fadeFlags; /* +0x13A0: bit 0 selects fade in */
} TalkBalloonTableOther;

#define gTalkBalloonsOther (*(TalkBalloonTableOther *)x3_gNpcBalloonRecords)

void x3_messageFrameDimSet(f32 alpha);

/* Frame fade: fadeStep moves one step per frame up to 10 while the play channel is 0 and fadeFlags bit 0 is set, else
 * down to 0; the frame alpha is fadeStep / 10 when it is not zero. */
void x3_messageFrameDimUpdate(void) {
    f32 frameAlpha;
    s32 fadeIn;

    if (gTalkBalloonsOther.playChannel == 0 && (gTalkBalloonsOther.fadeFlags & 1)) {
        fadeIn = 1;
    } else {
        fadeIn = 0;
    }
    if (fadeIn != 0) {
        if (gTalkBalloonsOther.fadeStep < 10) {
            gTalkBalloonsOther.fadeStep++;
        }
    } else {
        if (gTalkBalloonsOther.fadeStep > 0) {
            gTalkBalloonsOther.fadeStep--;
        }
    }
    frameAlpha = gTalkBalloonsOther.fadeStep / 10.0f;
    if (frameAlpha != 0.0f) {
        x3_messageFrameDimSet(frameAlpha);
    }
}

/* Returns the index of the first free balloon slot (active == 0), or -1 when all 24 are in use. */
s32 x3_balloonSlotFindFree(void) {
    s32 index;

    for (index = 0; index < 24; index++) {
        if (gTalkBalloons.effectSlots[index].active == 0) {
            return index;
        }
    }
    return -1;
}

/* Returns 1 when game loop runtime flag 0x800 is set, else 0. */
s32 x3_balloonLoopFlagTest(void) {
    if ((gGameLoopRuntime.loopFlags & 0x800) != 0) {
        return 1;
    }
    return 0;
}

GamePhaseBlock *x3_stateBlockGet();

/* Returns 1 while the game state word of stateBlockGet is 3. */
s32 x3_gameStateIsPlace(void) {
    return x3_stateBlockGet()->gameState == 3;
}

/* Maps the source origin to the screen origin for the layout mode in gMessageWindowKindData: mode 1 maps X only and
 * sets Y to 50; mode 2 maps both axes. */
void x3_messageWindowOriginCentre(f32 *originOut, f32 *originIn) {
    switch (*(s8 *)x3_gMessageWindowKindData) {
    case 1:
        originOut[0] = dptofp(dpsub(256.0, dpmul(fptodp(originIn[0]), 0.5)));
        originOut[1] = 50.0f;
        break;
    case 2:
        originOut[0] = dptofp(dpsub(256.0, dpmul(fptodp(originIn[0]), 0.5)));
        originOut[1] = dptofp(dpsub(224.0, dpmul(fptodp(originIn[1]), 0.5)));
        break;
    }
}

extern unsigned char x3_gEventWindowOrigins[32];

/* Copies the origin pair at gEventWindowOrigins + originIndex * 8 into *origin. */
void x3_eventWindowOriginGet(WindowOrigin *origin, s32 originIndex) {
    *origin = *(WindowOrigin *)(x3_gEventWindowOrigins + originIndex * 8);
}

typedef struct VoicePrefixText5 {
    unsigned char text[5];
} VoicePrefixText5;

extern const unsigned char x3_gEventVoicePrefixText[8];

/* Writes the 5-byte literal of gEventVoicePrefixText at pathBuffer, then appends pathSuffix (strcat). */
void x3_eventVoicePathBuild(char *pathBuffer, const char *pathSuffix) {
    *(VoicePrefixText5 *)pathBuffer = *(VoicePrefixText5 *)x3_gEventVoicePrefixText;
    strcat(pathBuffer, pathSuffix);
}

extern unsigned char x3_gMessageMode[];

/* Returns the message mode byte gMessageMode[0]. */
u8 x3_messageModeGet(void) {
    return x3_gMessageMode[0];
}

/* Sets the message mode byte gMessageMode[0]. */
void x3_messageModeSet(s32 newMode) {
    x3_gMessageMode[0] = newMode;
}

/* One 0xC-byte row of the face cache table (nine rows): the face key at 0x0, the picture word at 0x4 and a use count at
 * 0x8. */
typedef struct FaceCacheSlot {
    s32 faceKey;
    s32 picture; /* +0x4: the picture word, gFaceCachePictures[3 * row] */
    s8 useCount;
} FaceCacheSlot;

extern FaceCacheSlot x3_gFaceCacheSlots[];

/* Empties the nine rows of the face cache. */
void x3_faceCacheClear(void) {
    memset(x3_gFaceCacheSlots, 0, 0x6C);
}

extern s32 gFaceCachePictures[];
s32 x3_faceCacheRowFind(s32 faceKey);
s32 x3_faceCacheFindMostUsed(void);
s32 x3_xcBlockClear();
s32 x3_xcLoadFile();
void x3_faceCacheSetPicture(FaceCacheAssignment *assignment);

/* Returns the picture word of the face with faceKey. When the face has no row yet, it takes a free row (key 0) or the
 * most used row and starts loading the picture with xcLoadFile into 0x00980000 + row * 0x19800. */
s32 *x3_faceCacheGet(s32 faceKey) {
    s32 callArgs[8];
    s32 row;

    row = x3_faceCacheRowFind(faceKey);
    if (row >= 0) {
        return &gFaceCachePictures[row * 3];
    }
    row = x3_faceCacheRowFind(0);
    if (row < 0) {
        row = x3_faceCacheFindMostUsed();
    }
    x3_xcBlockClear(callArgs);
    callArgs[0] = 2;
    callArgs[1] = faceKey;
    callArgs[2] = 0x00980000 + ((row * 3 * 17) << 11);
    callArgs[3] = (s32)x3_faceCacheSetPicture;
    x3_xcLoadFile(callArgs);
    x3_gFaceCacheSlots[row].faceKey = faceKey;
    x3_gFaceCacheSlots[row].picture = 0;
    x3_gFaceCacheSlots[row].useCount = 1;
    return &x3_gFaceCacheSlots[row].picture;
}

s32 x3_faceCacheRowFind();

/* Load callback: stores the loaded face picture in the picture word of its row. */
void x3_faceCacheSetPicture(FaceCacheAssignment *assignment) {
    s32 row;
    row = x3_faceCacheRowFind(assignment->faceKey);
    gFaceCachePictures[row * 3] = assignment->picture;
}

/* Returns the row of faceKey among the nine face cache rows, or -1 when it has none. */
s32 x3_faceCacheRowFind(s32 faceKey) {
    s32 index;

    for (index = 0; index < 9; index++) {
        if (x3_gFaceCacheSlots[index].faceKey == faceKey) {
            return index;
        }
    }
    return -1;
}

/* Adds one to the use count of every row that holds a face. */
void x3_faceCacheTick(void) {
    s32 rowIndex;
    FaceCacheSlot *cacheRow;

    cacheRow = x3_gFaceCacheSlots;
    for (rowIndex = 0; rowIndex < 9; rowIndex++) {
        if (cacheRow->faceKey != 0) {
            cacheRow->useCount += 1;
        }
        cacheRow++;
    }
}

/* Clears the use count of the row whose picture word is at slotKey, so that row is the last to be replaced. */
void x3_faceCacheRelease(void *slotKey) {
    s32 index;

    for (index = 0; index < 9; index++) {
        if (&x3_gFaceCacheSlots[index].picture == slotKey) {
            x3_gFaceCacheSlots[index].useCount = 0;
            return;
        }
    }
}

/* Returns the face cache row with the highest use count (the first one on a tie), the next to be replaced. */
s32 x3_faceCacheFindMostUsed(void) {
    s32 rowIndex;
    s32 bestIndex;
    s32 slotUseCount;
    s32 bestCount;
    FaceCacheSlot *cacheRow;
    bestIndex = 0;
    rowIndex = 1;
    bestCount = x3_gFaceCacheSlots[0].useCount;
    cacheRow = &x3_gFaceCacheSlots[1];
    do {
        slotUseCount = cacheRow->useCount;
        cacheRow++;
        if (bestCount < slotUseCount) {
            bestCount = slotUseCount;
            bestIndex = rowIndex;
        }
        rowIndex += 1;
    } while (rowIndex < 9);
    return bestIndex;
}

char x3_gNativeTagMsg[] = "Msg";

char x3_gNativeTagSel[] = "Sel";

char x3_gNativeTagSys[] = "Sys";

MessageModeLabelRef x3_gMessageModeLabelRef = {&x3_gTalkOwnerBlock[8]};

char x3_gNoticeAmountFormat[] = "%d";

char x3_gStreamNameReu[] = "reu";

char x3_gStreamNameDin[] = "din";

char x3_gStreamNameZeb[] = "zeb";

char x3_gStreamNameAsh[] = "ash";

char x3_gStreamNameAll[] = "all";

char x3_gStreamNameCan[] = "can";

char x3_gStreamNameMiy[] = "miy";

char x3_gStreamNameJrr[] = "jrr";

char x3_gStreamNameCha[] = "cha";

char x3_gStreamNameKos[] = "kos";

char x3_gStreamNameZig[] = "zig";

char x3_gStreamNameMom[] = "mom";

char x3_gStreamNameJin[] = "jin";

char x3_gStreamNameShi[] = "shi";

short x3_gGameBootMode = 0;

/* .rodata: the named constants after that literal, in address order. */
const unsigned char x3_gEventVoicePrefixText[8] = "mev\\";

const unsigned char x3_gDebugTextListFormat[48] = "$prop0;<s0>%s                       \\n$prop0;%s";

/* JP: $colc0c020;▽$colc0c0c0;
 * EN: Down-pointing triangle marker (cursor) in colour $colc0c020;, then colour reset $colc0c0c0; */
const unsigned char x3_gDebugCursorMarkerText[32] = "$colc0c020;\xa2"
                                                 "\xa6"
                                                 "$colc0c0c0;";

TalkNativeRow x3_gExtalkNativeTable[4] = {
    {x3_gNativeTagMsg, x3_sbNativeBalloonOpen, 0, x3_gNativeNameExit, x3_sbNativeStopOwnedEntries, 1},
    {x3_gNativeNameMsgWait, x3_sbNativeQueryOwnedEntry, 1, x3_gNativeNameKeyWait, x3_sbNativeKeyWait, 1},
    {x3_gNativeNameNpclenGet, x3_sbNativeNpcDistance, 1, x3_gNativeNameHearReserve, x3_sbNativeHearReserve, 1},
    {x3_gNativeNameScaleReserve, x3_sbNativeScaleReserve, 1, 0, 0, 0},
};

TalkNativeRow x3_gTalkNativeTable[6] = {
    {x3_gNativeTagMsg, x3_sbNativeTalkWindowOpen, 0, x3_gNativeNameThink, x3_sbNativeThoughtWindowOpen, 0},
    {x3_gNativeTagSys, x3_sbNativeSystemWindowOpen, 0, x3_gNativeTagSel, x3_sbNativeSelectBoxOpen, 1},
    {x3_gNativeNameSelResult, x3_sbNativeSelectResult, 0, x3_gNativeNamePosReserve, x3_vmArgSetFloatPair, 2},
    {x3_gNativeNameEvtMsg, x3_sbNativeEvtMsgPlay, 0, x3_gNativeNameEvtScr, x3_sbNativeEventPictureShow, 1},
    {x3_gNativeNameEvtEnd, x3_sbNativeEventEnd, 0, x3_gNativeNameDebSlot, x3_sbNativeDebugValueEdit, 0},
    {x3_gNativeNameSlot, x3_sbNativeSlotSelect, 1, 0, 0, 0},
};

/* .data: the byte block of eventWindowOriginGet and the face cache table (its inner label stays an address). */
unsigned char x3_gEventWindowOrigins[32] = {0, 0, 52, 67, 0, 0,   0,   66, 0, 0, 160, 65, 0, 0,   0,   66,
                                         0, 0, 52, 67, 0, 128, 172, 67, 0, 0, 160, 65, 0, 128, 172, 67};

FaceCacheSlot x3_gFaceCacheSlots[9] = {0};

unsigned char x3_gNpcBalloonRecords[16];
unsigned char x3_gTalkWindowStepBlock[176];
unsigned char x3_gEventTopWindowStepArea[176];
unsigned char x3_gEventPictureFadePair[8];
unsigned char x3_gNextWindowSetup[24];
unsigned char x3_gNoticeTextBufferArea[264];
unsigned char x3_gEventVoicePath[32];

typedef struct EventPictureRecord {
    unsigned char unk_00[8];
    s32 textureSet; /* +0x08: texture set word of the loaded picture file */
} EventPictureRecord;

static s32 gEventPictureTextureSet;

/* Clears the texture set word of the current event picture (gEventPictureTextureSet). */
void x3_eventPictureReset(void) {
    gEventPictureTextureSet = 0;
}

typedef struct EventPictureCdRequest {
    s32 channel;
    s32 recordId;
    s32 fileLoadAddress;
    void (*callback)();
    unsigned char unmodeled_10[112];
} EventPictureCdRequest;

void x3_xglCdFileRequestClear(EventPictureCdRequest *request);
s32 x3_xglCdReadRecordPrepare(EventPictureCdRequest *request);
void x3_eventPictureLoaded(EventPictureRecord *pictureRecord);

/*
 * Queues a CD read of the picture file recordId into address 0x9FF800 on channel 1. eventPictureLoaded is the
 * read callback. Returns the address of gEventPictureTextureSet.
 */
s32 x3_eventPictureRequest(s32 recordId) {
    EventPictureCdRequest pictureReadRequest;

    x3_xglCdFileRequestClear(&pictureReadRequest);
    pictureReadRequest.channel = 1;
    pictureReadRequest.recordId = recordId;
    pictureReadRequest.callback = x3_eventPictureLoaded;
    pictureReadRequest.fileLoadAddress = 0x9FF800;
    x3_xglCdReadRecordPrepare(&pictureReadRequest);
    gEventPictureTextureSet = 0;
    return (s32)&gEventPictureTextureSet;
}

/* CD read callback of eventPictureRequest: stores the texture set word (+0x08) of the picture file that was read. */
void x3_eventPictureLoaded(EventPictureRecord *pictureRecord) {
    gEventPictureTextureSet = pictureRecord->textureSet;
}

typedef short s16;

typedef struct EventPictureSwitch {
    s16 enabled;
    s16 disabled;
    s32 activeSwitchIndex;
} EventPictureSwitch;

/* Enables or disables the event picture fade: a nonzero switchIndex enables it and records the picture word; zero
 * disables it. */
void x3_eventPictureFadeEnable(EventPictureSwitch *pictureFade, s32 switchIndex) {
    if (switchIndex != 0) {
        pictureFade->activeSwitchIndex = switchIndex;
        pictureFade->enabled = 1;
        pictureFade->disabled = 0;
        return;
    }
    pictureFade->enabled = 0;
    pictureFade->disabled = 1;
}

typedef struct EventPictureHandle {
    s32 textureSet;
} EventPictureHandle;

typedef struct EventPictureFade {
    s16 enabled;
    s16 level;
    EventPictureHandle *fadeObject;
} EventPictureFade;

/*
 * One step of the event picture fade: while enabled the level rises by 8 up to 128, otherwise it falls by 8 down to 0.
 * Nothing changes until the picture file has arrived (its textureSet is set).
 */
void x3_eventPictureFadeStep(EventPictureFade *fade) {
    if (fade->fadeObject == 0) {
        return;
    }
    if (fade->fadeObject->textureSet == 0) {
        return;
    }
    if (fade->enabled != 0) {
        if (fade->level < 128) {
            fade->level += 8;
            if (fade->level > 128) {
                fade->level = 128;
            }
        }
        return;
    }
    if (fade->level > 0) {
        fade->level -= 8;
        if (fade->level < 0) {
            fade->level = 0;
        }
    }
}

typedef struct EventPictureHandleView {
    void *textureSet;
} EventPictureHandleView;

typedef struct EventPictureFadeView {
    s16 enabled;
    union {
        s16 fadeLevel;
    } level;
    EventPictureHandleView *fadeObject;
} EventPictureFadeView;

extern s32 x3_gEventPictureFadePacket[36];

extern u16 gFontClutBase[];
void x3_xglPacketTextureTrans(void *textureSet);
void x3_xglPacketScratchBegin(void);
void x3_xglPacketScratchGetBatch(GsAdPair **quadsOut, s32 **countOut);
void x3_xglPacketScratchFlush(void);

typedef struct GsAdPacket9 {
    GsAdPair pairs[9];
} GsAdPacket9;

/*
 * Draws one fade sprite: uploads the fade's texture set, then appends a 9-pair packet built from the
 * gEventPictureFadePacket template (grey 0x808080 with the fade level as alpha) to the scratchpad batch.
 */
void x3_eventPictureFadeDraw(EventPictureFadeView *fade) {
    GsAdPair *scratchQuads;
    s32 *batchQuadCount;
    GsAdPair *scratchTemplate;

    if (fade->fadeObject == 0) {
        return;
    }
    if (fade->fadeObject->textureSet == 0) {
        return;
    }
    x3_xglPacketTextureTrans(fade->fadeObject->textureSet);
    x3_xglPacketScratchBegin();
    x3_xglPacketScratchGetBatch(&scratchQuads, &batchQuadCount);
    scratchTemplate = (GsAdPair *)x3_gEventPictureFadePacket;
    scratchTemplate[4].data = (fade->level.fadeLevel << 24) | 0x808080;
    scratchTemplate[0].data = 0x24220000 | (gFontClutBase[0] << 5) | ((u64)0xC800 << 19);
    *(GsAdPacket9 *)(scratchQuads + *batchQuadCount) = *(GsAdPacket9 *)scratchTemplate;
    *batchQuadCount += 9;
    x3_xglPacketScratchFlush();
}

/* Template of the fade packet read by eventPictureFadeDraw (pairs of words, 8 bytes each). */
s32 x3_gEventPictureFadePacket[36] = {0,          0,  6,  0, 68,        0, 66, 0, 822083584,   1,  78, 0,
                                   350,        0,  0,  0, 0,         0, 1,  0, 0,           0,  3,  0,
                                   1912631296, -1, 12, 0, 469770240, 0, 3,  0, -1912565760, -1, 4,  0};
