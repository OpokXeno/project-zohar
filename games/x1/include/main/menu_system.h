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
extern const char x1_MenuSkillSetSuffixText[8];
extern const char x1_MenuSkillTitleText[8];
extern XglClock x1__CountTime;

#endif /* INCLUDE_MAIN_MENU_SYSTEM_H */
