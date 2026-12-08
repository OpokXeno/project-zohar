/* Static storage of the battle HUD scene (no code): gEsChoicePanelPosition, the position (x 0x30, y 0xA5) of the E.S.
   choice panel. The list entries and the sheet box of the original are members of the HUD registry
   (main/njPlaneRegistry.h). It lies apart from the code of the
   HUD scene files in the original. */
#include "common.h"
typedef signed char s8;
typedef unsigned char u8;
typedef int s32;
typedef float f32;
#include "main/njPlane.h"
typedef unsigned int u32;
typedef unsigned short u16;
typedef signed short s16;
typedef unsigned long long u64;

s32 x3_gEsChoicePanelPosition[2] = {0x30, 0xa5};
