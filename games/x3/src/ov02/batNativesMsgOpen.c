/*
 * Battle overlay original TU 33: 0x00a8d018..0x00a8d0f8 (3 functions)
 */
#include "common.h"
#include "ov02/scene_layout_text.h"

struct SbThread;
int x3_vmArgGet(struct SbThread *thread, int argIndex);
int x3_vmStringGet(struct SbThread *thread, int key);

/* Script native msgOn: shows the message line whose text is the keyed entry named by argument 1 (captionShow). It sets
 * no flag. */
int x3_batMsgOn(struct SbThread *call) {
    x3_sceneLayoutTextShow((char *)x3_vmStringGet(call, x3_vmArgGet(call, 1)));
    return 1;
}

typedef int s32;

/* Script native msgOff: clears the message line at once and returns 1. */
s32 x3_batMsgOff(void) {
    x3_sceneLayoutTextClearNow();
    return 1;
}

s32 x3_battleMessageStart(s32, s32, s32);
s32 x3_battleMessageOpen();

/* Script native msgOpen: opens the tutorial message window at (argument 1, argument 2) with the text of the keyed entry
 * named by argument 3, then enables it. No voice is played. */
s32 x3_batMsgOpen(struct SbThread *thread) {
    s32 textX;
    s32 textY;
    int entryKey;
    int textSource;

    textX = x3_vmArgGet(thread, 1);
    textY = x3_vmArgGet(thread, 2);
    entryKey = x3_vmArgGet(thread, 3);
    textSource = x3_vmStringGet(thread, entryKey);
    x3_battleMessageStart(textX, textY, textSource);
    x3_battleMessageOpen();
    return 1;
}
