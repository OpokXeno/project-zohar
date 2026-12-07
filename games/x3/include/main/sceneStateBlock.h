/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_MAIN_SCENESTATEBLOCK_H
#define INCLUDE_MAIN_SCENESTATEBLOCK_H

#include "shared.h"
#include "main/njPlane.h"

/* One plane group of the scene state block: three NjPlane records, origin, mode and row values (0x370 bytes). */
typedef struct PlaneGroup {
    f32 x; /* 0x000 */
    f32 y; /* 0x004 */
    u8 unk_008[0x10 - 0x08];
    f32 depth; /* 0x010 */
    f32 scale; /* 0x014 */
    u8 unk_018[0x20 - 0x18];
    f32 labelX; /* 0x020 */
    f32 labelY; /* 0x024 */
    u8 unk_028[0x30 - 0x28];
    NjPlane plane_30; /* 0x030 */
    u8 unk_0B0[0x40];
    NjPlane plane_f0;            /* 0x0F0 */
    AlignedVector4 matrix_f0[4]; /* 0x170 */
    NjPlane plane_1b0;           /* 0x1B0 */
    u8 unk_230[0x40];
    NjPlane plane_270;         /* 0x270 */
    AlignedVector4 unk_2F0[4]; /* 0x2F0 */
    s32 originX;               /* 0x330 */
    s32 originY;               /* 0x334 */
    s32 activityMode;          /* 0x338, gSceneSlots[n] */
    s32 pendingMode;           /* 0x33C, the mode queued after activityMode */
    f32 alpha;                 /* 0x340 */
    s32 enabled;               /* 0x344, the owner key: nonzero while the group is in use */
    u8 unk_348[0x350 - 0x348];
    union {
        s32 stateWords[4]; /* 0x350 */
        struct {
            f32 planeOffsetX; /* 0x350, the slide of the badge plane while the group animates */
            f32 planeOffsetY; /* 0x354 */
            f32 planeTintX;   /* 0x358, the slide of the tinted planes */
            f32 planeTintY;   /* 0x35C */
        };
    };
    s32 phase;         /* 0x360 */
    s32 rowValue;      /* 0x364 */
    s32 highlightFlag; /* 0x368 */
    s32 queued;        /* 0x36C, gSceneRecords[n - 1] */
} PlaneGroup;

/*
 * The scene state block (0x3900 bytes at 0x5EAB90), the state of the battle HUD turn order lane, cleared whole by its
 * reset: sixteen plane groups (0..3 the fixed groups, 4..15 the window of portraits), the per-group levels, the queue
 * of unit keys with a kind for each (table_37C0) and the index of the current turn (queueTail), and the
 * request/done/reset words. counterLimit holds the lane mode, not a limit. Labels the code still uses point inside it:
 * gSceneSlots (+0x338), gSceneFlagSlots (+0x360), gSceneRecords (+0x36C), gScenePlanePassRecords (groups[4]),
 * gSceneQueueWords (queue), gSceneValueWords (table_37C0), gSlotUsedFlags (table_3840), gCounterCells (queueTail, the
 * current turn index) and gSceneLaneMode (counterLimit, the lane mode).
 */
typedef struct SceneStateBlock {
    PlaneGroup groups[16]; /* 0x0000 */
    s32 levels[16];        /* 0x3700 */
    s32 queue[32];         /* 0x3740 */
    s32 kinds[32];         /* 0x37C0 */
    s32 table_3840[32];    /* 0x3840 */
    s32 cursor;            /* 0x38C0 */
    s32 word_38C4;         /* 0x38C4 */
    s32 activeSlot;        /* 0x38C8 */
    s32 currentIndex;      /* 0x38CC */
    s32 queueHead;         /* 0x38D0 */
    s32 headMark;          /* 0x38D4 */
    s32 windowCursor;      /* 0x38D8 */
    s32 prevWindowCursor;  /* 0x38DC */
    s32 windowCount;       /* 0x38E0 */
    s32 flagRequested;     /* 0x38E4 */
    s32 flagAccepted;      /* 0x38E8 */
    s32 flagDone;          /* 0x38EC */
    s32 flagF0;            /* 0x38F0 */
    s32 resetCounter;      /* 0x38F4 */
    s32 modeChangePending; /* 0x38F8 */
    s8 laneMode;           /* 0x38FC */
    s8 statusFlag;         /* 0x38FD */
} SceneStateBlock;

extern SceneStateBlock x3_gTurnOrderLane;

/* Moves a plane group towards the label height of its row (defined with the pad menus); returns whether it arrived. */
s32 x3_planeGroupSlideToLabelY(PlaneGroup *planeGroup);

#endif /* INCLUDE_MAIN_SCENESTATEBLOCK_H */
