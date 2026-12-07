/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_OV04_HELPERS_H
#define INCLUDE_OV04_HELPERS_H

#include "ov04/board.h"

/* Functions of ov04/helpers.c that other OV04 files call. */
unsigned int x3_colorScaleChannels(unsigned int color, float scale);
/* Screen fade from black (scratchpad command 23, mode 0) and to black (mode 1); the value is the length in frames. */
void x3_screenFadeFromBlack(s16 scratchpadValue);
void x3_screenFadeToBlack(s16 scratchpadValue);

#endif
