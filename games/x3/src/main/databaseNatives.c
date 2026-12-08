#include "common.h"

#include "main/xgl_render.h"
#include "main/gs_packet_setup.h"
#include "main/xgl_font.h"
#include "main/njPlane.h"
extern XglRenderStateBlock x3_gRenderStateBlock;

typedef int s32;

/* Selects the final packet callback in slot 19 of the render state block: njPlaneDrawMessageZTest for
 * mode 1, njPlaneDrawMessage343 otherwise. The font is flushed before and after.
 * kept: the goto skips the second store; an if/else form changes the emitted code. */
void x3_xglFontSelectFinalCallback(s32 finalCallbackMode) {
    x3_xglFontFlush();
    if (finalCallbackMode != 0) {
        if (finalCallbackMode == 1) {
            if (x3_gRenderStateBlock.finalPacketCallbacks[X3_RENDER_HOOK_RUNTIME_FLAG] != x3_njPlaneDrawMessageZTest) {
                x3_gRenderStateBlock.finalPacketCallbacks[X3_RENDER_HOOK_RUNTIME_FLAG] = x3_njPlaneDrawMessageZTest;
            }
            goto done;
        }
    }
    if (x3_gRenderStateBlock.finalPacketCallbacks[X3_RENDER_HOOK_RUNTIME_FLAG] != x3_njPlaneDrawMessage343) {
        x3_gRenderStateBlock.finalPacketCallbacks[X3_RENDER_HOOK_RUNTIME_FLAG] = x3_njPlaneDrawMessage343;
    }
done:
    x3_xglFontFlush();
}

typedef unsigned char u8;

/* Clears final packet callback slot X3_RENDER_HOOK_RUNTIME_FLAG (slot 19, the database/pause message draw); the game
 * loop paths in tu065, tu066 and EventViewer call it. */
void x3_gameClearRuntimeFlag(void) {
    x3_gRenderStateBlock.finalPacketCallbacks[X3_RENDER_HOOK_RUNTIME_FLAG] = 0;
}

struct SbThread;
s32 x3_vmArgGet(struct SbThread *thread, s32 argIndex);
signed char x3_doorStateGet(s32 index);
void x3_doorStateSet(s32 index, s32 value);
char *x3_messageTextGet(s32 messageId);
s32 x3_talkWindowPrintf(const char *text, s32 arg);
void x3_seVoiceStartDefault(s32 id);

/* Native seg.addrOn: argument 1 is the Segment Address door (1..15), argument 2 the kind (1 found, 2 named, 3 decoded;
 * messages 340..342). A kind below 4 is written as the new state of the door first. The message window of the kind
 * (talkWindowPrintf plays no movie) sets *playResult (kind 1 stores the kind, kinds 2 and 3 store 1). Returns 1. */
s32 x3_sbNativeSegAddrOn(struct SbThread *vm, s32 *playResult) {
    s32 doorKind;
    s32 doorNumber;
    s32 doorGetNumber;
    s32 oldDoorState;
    s32 doorSetNumber;
    const char *messageText;

    doorKind = x3_vmArgGet(vm, 2);
    doorNumber = x3_vmArgGet(vm, 1);
    doorGetNumber = x3_vmArgGet(vm, 1);
    oldDoorState = x3_doorStateGet(doorGetNumber - 1);
    if (doorKind < 4) {
        doorSetNumber = x3_vmArgGet(vm, 1);
        x3_doorStateSet(doorSetNumber - 1, doorKind);
    }
    switch (doorKind) {
    case 1:
        messageText = x3_messageTextGet(340);
        if (x3_talkWindowPrintf(messageText, doorNumber) != 0) {
            if (oldDoorState != doorKind) {
                x3_seVoiceStartDefault(12);
            }
            *playResult = doorKind;
        }
        break;
    case 2:
        messageText = x3_messageTextGet(341);
        if (x3_talkWindowPrintf(messageText, doorNumber) != 0) {
            *playResult = 1;
        }
        break;
    case 3:
        messageText = x3_messageTextGet(342);
        if (x3_talkWindowPrintf(messageText, doorNumber) != 0) {
            if (oldDoorState != doorKind) {
                x3_seVoiceStartDefault(39);
            }
            *playResult = 1;
        }
        break;
    }
    return 1;
}

/* Native seg.getAddrOn: returns the state byte of the door (argument 1) - 1. The original ended in the call and left the
 * state in the result register, so the script reads it as the native's result. The status word is not used. */
s32 x3_sbNativeSegGetAddrOn(struct SbThread *vm, s32 *status) {
    s32 byteRow;

    (void)status;
    byteRow = x3_vmArgGet(vm, 1);
    return x3_doorStateGet(byteRow - 1);
}

extern u8 x3_gDatabaseEntryFlags[];

/* Native seg.getComplete: returns 1 when bit 0x10 of gDatabaseEntryFlags[0] is set (all fifteen doors complete), else
 * 0. */
s32 x3_sbNativeSegGetComplete(struct SbThread *vm, s32 *status) {
    (void)vm;
    (void)status;
    if ((x3_gDatabaseEntryFlags[0] & 0x10) != 0) {
        return 1;
    }
    return 0;
}

s32 x3_databaseEntrySetStage(s32 count, s32 index);

/* Native database.setFlag: when the entry number (argument 1) is positive, returns databaseEntrySetStage(count, index)
 * with the index from argument 2; else 0. */
s32 x3_sbNativeDatabaseSetFlag(struct SbThread *vm, s32 *status) {
    s32 callCount;
    s32 callIndex;
    s32 callResult;

    callCount = x3_vmArgGet(vm, 1);
    callIndex = x3_vmArgGet(vm, 2);
    callResult = 0;
    if (callCount > 0) {
        callResult = x3_databaseEntrySetStage(callCount, callIndex);
    }
    return callResult;
}

/* Native database.getComplete: returns 2 when bit 0x4 of gDatabaseEntryFlags[0] is set, else 1 when bit 0x2 is set,
 * else 0. */
s32 x3_sbNativeDatabaseGetComplete(struct SbThread *vm, s32 *status) {
    (void)vm;
    (void)status;
    if ((x3_gDatabaseEntryFlags[0] & 4) != 0) {
        return 2;
    }
    if ((x3_gDatabaseEntryFlags[0] & 2) != 0) {
        return 1;
    }
    return 0;
}

extern u8 x3_gModelViewerSeenFlags[];

/* Native modelviewer.setFlag: when gDatabaseEntryFlags[flagIndex] is zero, marks gModelViewerSeenFlags[flagIndex] with
 * bit 2. The second argument is read and dropped. */
s32 x3_sbNativeModelViewerSetFlag(struct SbThread *vm, s32 *status) {
    s32 flagIndex;

    flagIndex = x3_vmArgGet(vm, 1);
    x3_vmArgGet(vm, 2);
    /* kept: the signed char view keeps the flag load signed; the u8 view changes the emitted load. */
    if (((signed char *)x3_gDatabaseEntryFlags)[flagIndex] == 0) {
        x3_gModelViewerSeenFlags[flagIndex] |= 2;
    }
    return 1;
}
