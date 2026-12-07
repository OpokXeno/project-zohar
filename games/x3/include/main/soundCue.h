/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_SOUNDCUE_H
#define INCLUDE_MAIN_SOUNDCUE_H

#include "shared.h"

/* The footstep command (see main/soundCue.c): group 0 is the leader, a group above 0 another walking unit. */
void x3_footstepCommand(s32 cueGroup, s32 cueMode, s32 soundId, Vector4 *pos);

/* Sets two driver parameters and copies the group tags of the bank named bankName. */
void x3_soundBankTagsSet(int driverParamFirst, int driverParamSecond, signed char *bankName);

#endif
