/* Static storage of the battle HUD scene (no code): the pending pack requests, the slot levels and the first slices of
   the HUD registry (header words, plane block, plane and string storage, scratch). It lies apart from the code of the
   HUD scene files in the original. */
#include "common.h"
typedef int s32;
typedef unsigned short u16;

s32 x3_gMrPackPendingRequests[5];
s32 x3_gStateSlotLevels[7];
s32 x3_gNjPlaneRegistryStorage[12];
s32 x3_gNjPlaneBlockStorage[192];
unsigned char x3_gNjPlaneSpriteStorage[62960];
unsigned char x3_gNjPlaneScratchStorage[2768];
/* gPadDirectionHeld is a label inside PadData[0] (+0x30), defined in xgl_pad.c. */
extern u16 gPadDirectionHeld[16];
