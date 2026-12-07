/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_MAIN_SELECTPANEL_H
#define INCLUDE_MAIN_SELECTPANEL_H

#include "shared.h"
#include "main/njPlane.h"

/* One effect pool record (0xE40 bytes): the head and tail words its tick checks and the reset word. */
typedef struct ReticleRecord {
    s32 actor;
    s32 headWordB;
    u8 unk_08[0x24 - 0x08];
    s32 tailWordA;
    s32 tailWordC;
    s32 tailWordD;
    s32 tailWordB;
    s32 resetWord;
    u8 unk_38[0xE40 - 0x38];
} ReticleRecord;

/* One NjPlane slot of the HUD plane block (0xC0 bytes). */
typedef struct DrawPlaneSlot {
    NjPlane plane; /* 0x00 */
    u8 unmodeled_80[0x40];
} DrawPlaneSlot;

/* The HUD plane block: its extent, 19 plane slots, a clear vector and a state word (0xEA4 bytes). */
typedef struct DrawPlaneBlock {
    f32 extentX; /* 0x00 */
    f32 extentY; /* 0x04 */
    u8 unmodeled_08[0x8];
    DrawPlaneSlot planeSlots[19]; /* 0x10 */
    u8 unmodeled_E50[0x40];
    f32 clearVector[4]; /* 0xE90 */
    s32 stateWord;      /* 0xEA0 */
} DrawPlaneBlock;

extern ReticleRecord x3_gEffectPool[8];
extern DrawPlaneBlock x3_gActionBannerPlanes;

#endif /* INCLUDE_MAIN_SELECTPANEL_H */
