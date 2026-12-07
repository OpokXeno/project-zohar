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

typedef struct AuxSlot {
    XenoActor *actor; /* 0x00 */
    u8 unk_04[0x0C];
    AlignedVector4 position; /* 0x10 */
    f32 screenX;             /* 0x20 */
    f32 screenY;             /* 0x24 */
    f32 timer[3];            /* 0x28: per-channel fade level */
    s32 active;              /* 0x34 */
    s8 count[3];             /* 0x38: per-channel step count */
    s8 flags;                /* 0x3B: channel mask */
    u8 unk_3C[4];
} AuxSlot;

typedef struct MarkerSlot {
    s32 actor; /* +0x00 */
    u8 unk_04[0x10 - 0x04];
    AlignedVector4 position; /* +0x10: filled by XenoActorMulVector */
    f32 screenX;             /* +0x20 */
    f32 screenY;             /* +0x24 */
    f32 timer[3];            /* +0x28 */
    union {
        f32 timer3;
        s32 active; /* non-zero while the slot is in use */
    } last;         /* +0x34 */
    s8 count[3];    /* +0x38 */
    s8 flags;       /* +0x3B */
} MarkerSlot;

AuxSlot x3_gDamageMarkerTableA[5];
MarkerSlot x3_gDamageMarkerSetB[5];
s32 x3_gSceneOriginTable[6] = {80, 30, 42, 30, 14, 30};
u8 x3_gDamageNumberGroupPositionsValue[80];
u8 x3_gDamageNumberGroupActorPointers[32];
s32 x3_gMrPackStateBlock[12];
