#ifndef INCLUDE_MAIN_PATHAGENT_H
#define INCLUDE_MAIN_PATHAGENT_H

typedef unsigned char u8;

typedef int s32;

typedef float f32;

/* 0x40-byte obstacle entry in the table at gObstacleTable (the obstacles the path agents keep away from). */
typedef struct ObstacleEntry {
    u8 unk_00[0x2C];
    s32 active; /* +0x2C */
    u8 unk_30[0x10];
} ObstacleEntry;

typedef struct TrackOwnerFull {
    u8 unk_00[0x20];
    f32 positionX; /* +0x20 */
    u8 unk_24[0x6A0 - 0x24];
    s32 ownerValue; /* +0x6A0 */
    u8 unk_6A4[0x6CC - 0x6A4];
    f32 boundRadius; /* +0x6CC */
} TrackOwnerFull;

/*
 * Buffer variant of pathAgentSystemInit: 32 path agents, 128 obstacle entries, and
 * the path collision block for 128 obstacles. Returns the end of the obstacle table.
 */
ObstacleEntry *x3_pathAgentSystemInitBuffer(u8 *auxBuffer);

/*
 * Allocates the first free path agent (agent bits == 0), links it to
 * linkedSegment (the path buffer) and sets its path pointers from anchorIndex. Returns the slot, or -1.
 */
s32 x3_pathAgentAllocate(s32 linkedSegment, s32 anchorIndex);

/*
 * Fills path agent index from owner. The high nibble of kind selects how the
 * goal is read from linkArg: 0x10 a point copied to the origin, 0x20 an optional owner, 0x30 a
 * point pair, 0x40 a linked agent index, 0x50 an obstacle entry.
 */
void x3_pathAgentSetGoal(s32 index, TrackOwnerFull *owner, void *linkArg, u32 kind, f32 radius);

void x3_pathAgentSetOffsetTurns(s32 pointSegmentIndex, s32 isEnabled);

#endif /* INCLUDE_MAIN_PATHAGENT_H */
