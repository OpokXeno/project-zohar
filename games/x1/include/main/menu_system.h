#ifndef INCLUDE_MAIN_MENU_SYSTEM_H
#define INCLUDE_MAIN_MENU_SYSTEM_H

#include "shared.h"
#include "main/save_block.h"

/* SaveData bytes holding the system options. */
enum {
    SAVE_DATA_SOUND_OUTPUT = X1_SAVE_OPTION_SOUND,
    SAVE_DATA_VIBRATION = X1_SAVE_OPTION_VIBRATION,
    SAVE_DATA_HDD = X1_SAVE_OPTION_HDD,
    SAVE_DATA_CURSOR_MEMORY = X1_SAVE_OPTION_CURSOR
};

/* Functions and data used by other translation units. */
extern XglClock x1__CountTime;

/* PORT: writes the program's settings of the options screen (x1_options.h) into the save data
 * and applies them. */
void x1_MenuSystemOptionsApply(void);
/* PORT: runs the options screen from the title until the player closes it. */
void x1_MenuSystemTitle(void);

#endif /* INCLUDE_MAIN_MENU_SYSTEM_H */
