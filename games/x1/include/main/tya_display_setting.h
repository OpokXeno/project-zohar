#ifndef INCLUDE_MAIN_TYA_DISPLAY_SETTING_H
#define INCLUDE_MAIN_TYA_DISPLAY_SETTING_H

#include "shared.h"

/*
 * The screen position setting of the system menu.
 *
 * The original took one pointer-sized argument that was either a mode or a work buffer: null
 * applied the saved position, the integer 1 put the position back to the middle, and any
 * other value was a buffer of the caller to decode the test picture into while the adjust
 * screen ran. The port decodes the picture into memory of its own, so the argument is only
 * the mode.
 */
typedef enum TyaDisplayMode {
    TYA_DISPLAY_APPLY = 0,  /* apply the saved position (game.c after a load) */
    TYA_DISPLAY_RESET = 1,  /* put the position back to the middle (the option defaults) */
    TYA_DISPLAY_ADJUST = 2, /* run the adjust screen (the original passed its work buffer) */
} TyaDisplayMode;

void x1_tyaDisplaySetting(TyaDisplayMode mode);

#endif /* INCLUDE_MAIN_TYA_DISPLAY_SETTING_H */
