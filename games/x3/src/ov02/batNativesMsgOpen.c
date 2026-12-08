/*
 * Battle overlay original TU 33: 0x00a8d018..0x00a8d0f8 (3 functions)
 */
#include "common.h"
#include "main/sb_natives.h"
#include "ov02/scene_layout_text.h"
#include "main/battleHudWidgets.h"


/* Script native msgOn: shows the message line whose text is the keyed entry named by argument 1 (captionShow). It sets
 * no flag. */
int x3_batMsgOn(SbThread *call, int *status) {
    x3_sceneLayoutTextShow(x3_vmStringGet(call, x3_vmArgGet(call, 1)));
    return 1;
}

typedef int s32;

/* Script native msgOff: clears the message line at once and returns 1. */
int x3_batMsgOff(SbThread *call, int *status) {
    x3_sceneLayoutTextClearNow();
    return 1;
}


/* Script native msgOpen: opens the tutorial message window at (argument 1, argument 2) with the text of the keyed entry
 * named by argument 3, then enables it. No voice is played. */
int x3_batMsgOpen(SbThread *thread, int *status) {
    s32 textX;
    s32 textY;
    int entryKey;
    char *textSource;

    textX = x3_vmArgGet(thread, 1);
    textY = x3_vmArgGet(thread, 2);
    entryKey = x3_vmArgGet(thread, 3);
    textSource = x3_vmStringGet(thread, entryKey);
    x3_battleMessageStart(textX, textY, (const char *)textSource);
    x3_battleMessageOpen();
    return 1;
}
