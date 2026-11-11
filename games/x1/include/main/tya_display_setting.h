#ifndef INCLUDE_MAIN_TYA_DISPLAY_SETTING_H
#define INCLUDE_MAIN_TYA_DISPLAY_SETTING_H

#include "shared.h"

/*
 * The screen position setting of the system menu.
 *
 * framebuffer_or_mode is TYA_DISPLAY_APPLY (null) to apply the saved position, TYA_DISPLAY_RESET
 * to put the position back to the middle, or a work buffer of the caller to run the adjust
 * screen. The original passed the integer 1 for the reset and used the buffer to decode the
 * test picture into. The port decodes the picture into memory of its own and only tells the
 * buffer from the two modes.
 */
#define TYA_DISPLAY_APPLY ((u8 *)0)
#define TYA_DISPLAY_RESET (&x1_tyaDisplayResetMode[0])

extern u8 x1_tyaDisplayResetMode[1];

void x1_tyaDisplaySetting(u8 *framebuffer_or_mode);

#endif /* INCLUDE_MAIN_TYA_DISPLAY_SETTING_H */
