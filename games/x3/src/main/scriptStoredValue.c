#include "common.h"
#include "main/soundCommand.h"

typedef int s32;

s32 x3_xglCdSetReadDelay(s32);
s32 x3_vmArgGetOrDefault(s32, s32, s32);

/* Script native runtime.waitRead: raises the disc reader's maximum byte limit to argument 1 (default 0x1E). */
s32 x3_sbNativeCdUpdateMaxByte(s32 vm) {
    s32 cdByteCeiling;

    cdByteCeiling = x3_vmArgGetOrDefault(vm, 1, 0x1E);
    x3_xglCdSetReadDelay(cdByteCeiling);
    return 1;
}

extern s32 x3_gScriptBgmNumber[];
s32 x3_vmArgGet(s32 vm, s32 index);

/* Script native sound.setBGM: stores argument 1 (the music number) in gScriptBgmNumber and starts nothing. */
s32 x3_scriptBgmSet(s32 vm) {
    s32 storedArg;

    storedArg = x3_vmArgGet(vm, 1);
    x3_gScriptBgmNumber[0] = storedArg;
    return 1;
}

s32 x3_VM_PLUGIN_CNT_GET(s32 vm);
s32 x3_vmArgTagIsZero(s32 vm, s32 index);
void x3_sbSlotJumpRequest(s32 vm, s32 key);
/* Script native sound.changeBGM: needs at most 3 arguments (else requests a slot jump); stores arg 1 (the music number)
   in gScriptBgmNumber and starts it with musicQueuePlay (argument 3 the volume, default 0x7F; argument 2 used twice,
   default 2). */
s32 x3_scriptBgmChange(s32 vm) {
    s32 storedArg;
    s32 secondVmArg;
    s32 thirdVmArg;

    if (x3_VM_PLUGIN_CNT_GET(vm) >= 4) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    storedArg = x3_vmArgGet(vm, 1);
    if (x3_vmArgTagIsZero(vm, 2) == 0) {
        secondVmArg = x3_vmArgGet(vm, 2);
    } else {
        secondVmArg = 2;
    }
    if (x3_vmArgTagIsZero(vm, 3) == 0) {
        thirdVmArg = x3_vmArgGet(vm, 3);
    } else {
        thirdVmArg = 0x7F;
    }
    x3_gScriptBgmNumber[0] = storedArg;
    x3_musicQueuePlay(storedArg, thirdVmArg, secondVmArg, secondVmArg);
    return 1;
}

s32 x3_gScriptBgmNumber[5] = {0};
