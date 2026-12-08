/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_OV04_BOARD_SCRIPT_H
#define INCLUDE_OV04_BOARD_SCRIPT_H

#include "shared.h"

/* Functions of ov04/board_script.c that other OV04 files call. */
int x3_boardScriptFindSection(void);
void x3_boardScriptUpdate(void);

#endif
