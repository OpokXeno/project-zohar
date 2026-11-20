#include "common.h"
#include "ov01/ov01_task.h"
#include "ov01/screen_flash.h"
#include "ov01/screen_fill.h"

/* Frames the flash stays on screen, and the grey level (R = G = B) of the screen fill. */
#define SCREEN_FLASH_FRAMES 0xA
#define SCREEN_GREY 0xC0

void x2_screenFlashTick(ScreenTask *task);

/* Starts a 10-frame grey screen flash. */
void x2_screenFlashStart(void) {
    ScreenTask *task;

    task = x2_ov01TaskClaim();
    if (task != 0) {
        task->update = x2_screenFlashTick;
        task->draw = x2_screenFillGray;
        task->framesLeft = SCREEN_FLASH_FRAMES;
    }
}

/* Per-frame tick: counts framesLeft down to zero, then removes the task. */
void x2_screenFlashTick(ScreenTask *task) {
    if (task->framesLeft > 0) {
        task->framesLeft = task->framesLeft - 1;
        return;
    }
    x2_ov01TaskRelease(task);
}

/* Draw callback of the flash: a grey (SCREEN_GREY) screen fill. */
void x2_screenFillGray(void) {
    x2_grPacketScreenFill(SCREEN_GREY, SCREEN_GREY, SCREEN_GREY);
}
