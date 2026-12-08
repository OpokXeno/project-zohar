/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_OV04_BOARD_SETUP_H
#define INCLUDE_OV04_BOARD_SETUP_H

#include "ov04/board.h"

/* Functions of ov04/board_setup.c that other OV04 files call. */
void x3_boardClear(s16 boardIndex);
void x3_boardModelsCreate(s16 boardIndex);
void x3_boardShift(s16);

#endif
