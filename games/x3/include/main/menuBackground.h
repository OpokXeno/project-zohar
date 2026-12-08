/* header_harvest: hand-maintained (owner header of main/xcPayloadSections; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_MENUBACKGROUND_H
#define INCLUDE_MAIN_MENUBACKGROUND_H

/* Functions of main/xcPayloadSections used by other files. */

#include "shared.h"

/* Text helper, unrelated to the menu background held by this file. Copies text into the font escape buffer with each
   placeholder byte replaced by the next digit of number, most significant first (the code 7 once the digits are used
   up), and returns the buffer. */
char *x3_fontFormatPlaceholderNumber(const char *text, s32 number, s8 placeholder);

s32 x3_menuBgLoadSections(void);

#endif /* INCLUDE_MAIN_MENUBACKGROUND_H */
