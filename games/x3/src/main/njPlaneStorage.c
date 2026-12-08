/* Static storage of the battle HUD scene (no code): the pending pack requests, the HUD registry and
   the plane block. It lies apart from the code of the HUD scene files in the original. The original's registry was
   followed by the plane and string storage and the scratch area, which its views read as one block, so the registry is
   one object here (main/njPlaneRegistry.h). */
#include "common.h"
#include "main/njPlaneRegistry.h"
typedef unsigned short u16;

NjPlaneRegistryStorage x3_gNjPlaneRegistryStorage;
/* gPadDirectionHeld is a label inside PadData[0] (+0x30), defined in xgl_pad.c. */
extern u16 gPadDirectionHeld[16];
