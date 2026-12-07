/* Static storage of the battle HUD scene (no code): the planes of the pack list in mode A, its reset values and the
   three sub hosts of the pack list in mode B. It lies apart from the code of the HUD scene files in the original. */
#include "common.h"
typedef int s32;
typedef unsigned char u8;

s32 x3_gMrPackStateAPlanes[88];
s32 x3_gMrPackStateAResetBlock[60];
s32 x3_gMrPackModeBPlanes[360];
s32 x3_gMrPackTailWords[8];
