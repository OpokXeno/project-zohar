/* Static storage of the battle screen (no code): the five auxiliary slots and five marker slots kept for actors, a
   small origin table, and the buffers of the plane slot code. It lies apart from the code of the HUD scene files in the
   original. */
#include "common.h"
typedef int s32;
typedef float f32;
typedef signed char s8;
typedef unsigned char u8;
#include "main/njPlane.h"
#include "gs.h"
#include "main/xgl_direct_queue.h"
#include "main/xgl_2.h"
#include "main/xenoActor.h"
#include "main/battleMarkerData.h"

AuxSlot x3_gDamageMarkerTableA[5];
MarkerSlot x3_gDamageMarkerSetB[5];
s32 x3_gSceneOriginTable[6] = {80, 30, 42, 30, 14, 30};
f32 x3_gDamageNumberGroupPositionsValue[5][4];
XenoActor *x3_gDamageNumberGroupActorPointers[5];
