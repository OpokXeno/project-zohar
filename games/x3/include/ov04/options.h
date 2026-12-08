/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_OV04_OPTIONS_H
#define INCLUDE_OV04_OPTIONS_H

#include "ov04/board.h"

/* Functions of ov04/options.c that other OV04 files call. */
void x3_optionUnlocksUpdate(signed char unlockAll);
void x3_optionStageBitSet(s16 bitIndex);
s32 x3_optionCharacterBitTest(s16 bitIndex);
s32 x3_optionStageBitTest(s16 bitIndex);
s32 x3_optionStageBitRangeAllSet(s16 firstBit, s16 lastBit);
void x3_optionStageBitClear(s16 bitIndex);
void x3_optionStateInitDefaults(void);
void x3_boardSetDefaultCamera(s16 board);
void x3_optionCharacterBitSet(s16 bitIndex);
void x3_optionStateSave(void);
void x3_optionStateLoad(void);

#endif
