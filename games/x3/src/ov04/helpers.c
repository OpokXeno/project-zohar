/*
 * OV04 original TU 11: 0x00a9a8d8..0x00a9a9d0 (4 functions)
 */
#include "common.h"
#include "ov04/minigame_main.h"
#include "ov04/helpers.h"
#include "main/cameraShared.h"

#include "main/filter.h"
/* The command block of the fade (hud.c): the first word is the fade length. */
extern s32 x3_gScratchpadSendValue[6];

/* Screen fade from black: stores the 16-bit value (the fade length in frames) in gScratchpadSendValue and sends it
   with scratchpad command 23, mode 0. Callers: screenCountdownTick (value 20) and the round set-up of minigameMainLoop
   (value 60). */
void x3_screenFadeFromBlack(s16 scratchpadValue) {
    x3_gScratchpadSendValue[0] = scratchpadValue;
    x3_filterGlobalFadeAwayStart(x3_gScratchpadSendValue);
}

/* Screen fade to black: stores the 16-bit value (the fade length in frames) in gScratchpadSendValue and sends it with
   scratchpad command 23, mode 1. Caller: screenExitUpdate (value 22). */
void x3_screenFadeToBlack(s16 scratchpadValue) {
    x3_gScratchpadSendValue[0] = scratchpadValue;
    x3_filterGlobalFadeInStart(x3_gScratchpadSendValue);
}

/* Scales the red, green and blue bytes of a packed colour (red in the low byte) by scale; the top byte is kept. */
unsigned int x3_colorScaleChannels(unsigned int color, float scale) {
    s16 red;
    s16 green;
    s16 blue;

    green = (int)((s32)((color & 0xFF00) >> 8) * scale);
    red = (int)((s32)(color & 0xFF) * scale);
    blue = (int)((s32)((color >> 16) & 0xFF) * scale);
    return ((blue << 16) + (green << 8) + red) | (color & 0xFF000000);
}

/* The font resource: gLoadedResources[1], the second file the loading screen reads. */
void *x3_fontResourceGet(void) {
    return x3_gLoadedResources[1];
}
