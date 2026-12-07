/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_HUDPANELS_H
#define INCLUDE_MAIN_HUDPANELS_H

#include "shared.h"

/* Entry point of the command list slide that is still in asm; the return type is the one its callers use. */
s32 x3_sceneSlotPairsUpdate(s32 mode);

/* The text of the current entry of the enabled command list (mode A or B); 0 while neither is enabled. */
const char *x3_commandListCurrentValue(void);

#endif /* INCLUDE_MAIN_HUDPANELS_H */
