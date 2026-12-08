#include "common.h"
#include "main/soundCommand.h"
#include "main/gameLoop.h"
#include "main/sb_natives.h"

#include "main/xgl_cd.h"

typedef int s32;

/* Script native runtime.waitRead: raises the disc reader's maximum byte limit to argument 1 (default 0x1E). */
int x3_sbNativeCdUpdateMaxByte(SbThread *vm, int *status) {
    s32 cdByteCeiling;

    cdByteCeiling = x3_vmArgGetOrDefault(vm, 1, 0x1E);
    x3_xglCdSetReadDelay(cdByteCeiling);
    return 1;
}

/* Script native sound.setBGM: stores argument 1 (the music number) as the music key of the game loop block and starts nothing. */
int x3_scriptBgmSet(SbThread *vm, int *status) {
    s32 storedArg;

    storedArg = x3_vmArgGet(vm, 1);
    GAME_LOOP_BLOCK->musicKey = storedArg;
    return 1;
}

/* Script native sound.changeBGM: needs at most 3 arguments (else requests a slot jump); stores arg 1 (the music number)
   as the music key of the game loop block and starts it with musicQueuePlay (argument 3 the volume, default 0x7F; argument 2 used twice,
   default 2). */
int x3_scriptBgmChange(SbThread *vm, int *status) {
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
    GAME_LOOP_BLOCK->musicKey = storedArg;
    x3_musicQueuePlay(storedArg, thirdVmArg, secondVmArg, secondVmArg);
    return 1;
}

