/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_OV04_SCREEN_MODES_H
#define INCLUDE_OV04_SCREEN_MODES_H

#include "shared.h"

/* Functions of ov04/screen_modes.c that other OV04 files call. */
void x3_titleScreenOpen(void);
void x3_mainMenuOpen(void);
void x3_screenCountdownStart(s16 countdownTicks);

void x3_characterSelectOpen(void);
void x3_screenModeClear(void);
void x3_screenTitleDelayTick(void);
void x3_screenExitUpdate(void);
void x3_screenCountdownTick(void);
void x3_titleScreenUpdate(void);
void x3_mainMenuUpdate(void);
void x3_helpMenuUpdate(void);
void x3_characterSelectUpdate(void);

#endif
