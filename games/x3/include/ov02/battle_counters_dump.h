/* header_harvest: hand-maintained (the functions of ov02/battle_counters_dump). */
#ifndef INCLUDE_OV02_BATTLE_COUNTERS_DUMP_H
#define INCLUDE_OV02_BATTLE_COUNTERS_DUMP_H

#include "shared.h"
#include <stdio.h>

void x3_battleCountersDump(s32 fileNumber);
void x3_battleCountersDumpMode(FILE *descriptor, s32 slot);
void x3_splitSecondsToHms(s32 total_seconds, s32 *hours, s32 *minutes, s32 *seconds);
char *x3_eucToShiftJis(const char *text);

#endif /* INCLUDE_OV02_BATTLE_COUNTERS_DUMP_H */
