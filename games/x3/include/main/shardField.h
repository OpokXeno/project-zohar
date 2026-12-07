/* header_harvest: hand-maintained (owner header of main/shardField; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_SHARDFIELD_H
#define INCLUDE_MAIN_SHARDFIELD_H

/* Types and functions of main/shardField used by other TUs (the animated backdrop shared by the result screen, the main
   menu, the save screen, the shop, the stream player and the decode screen). */

#include "shared.h"

/* One row of the five spring values of a shard field: the X and Z rotation of the backdrop, its y and x offset and
   a distance that starts at 30.0 (it is never used for drawing). The integer members are the ones shardFieldInit clears
   with an integer zero. */
typedef struct ShardSpringRow {
    s32 rotationX;
    f32 targetAngle;
    s32 offsetY;
    s32 offsetX;
    f32 distance;
} ShardSpringRow;

/* The 0x340-byte shard field block as shardFieldInit fills it: the start timer and state of the four shards, the
   three rows of spring values (position, previous position, target), the scroll and the random text. */
typedef struct ShardFieldBlock {
    u8 unmodeled_0[0x30];
    s16 slotStart0;
    u8 slotFlag0;
    u8 unmodeled_33[0x70 - 0x33];
    s16 slotStart1;
    u8 slotFlag1;
    u8 unmodeled_73[0xB0 - 0x73];
    s16 slotStart2;
    u8 slotFlag2;
    u8 unmodeled_B3[0xF0 - 0xB3];
    s16 slotStart3;
    u8 slotFlag3;
    u8 unmodeled_F3[0x100 - 0xF3];
    ShardSpringRow lanes[3];
    s32 scroll;
    s8 randomText[512];
} ShardFieldBlock;
_Static_assert(sizeof(ShardFieldBlock) == 0x340, "a shard field block keeps its size");

/* One shard of the field: where it is, its pivot offset and rotation, and its timer and state. */
typedef struct FieldShard {
    Vector4 position;
    Vector4 offset;
    Vector4 rotation;
    s16 timer;
    u8 state;
    unsigned char unmodeled_33[0x0D];
} FieldShard;

/* The start of the same block as shardFieldUpdate steps it: the four shards, the spring values by row, the scroll
   and the random text. */
typedef struct ShardField {
    FieldShard shards[4];
    f32 springPos[5];
    f32 springPrev[5];
    f32 springTarget[5];
    f32 scroll;
    unsigned char randomText[0x10]; /* the start of the 512-byte random text; shardFieldUpdate prints the whole text,
                                       not 16 bytes */
} ShardField;

/* Resets a shard field block: the camera window, random NUL-terminated text, four slot starts with cleared flags, and
   the spring targets copied down to the other two rows. */
void x3_shardFieldInit(ShardFieldBlock *block);
/* Releases what shardFieldInit loaded: clears loop flag 0x400 and the payload sections. The callers pass the shard
   field block they are done with; it is not read. */
void x3_shardFieldRelease(ShardFieldBlock *block);
/* One frame of the shard field: steps the springs, scrolls, draws the backdrop models and the label, then runs
   the shard state machine. */
void x3_shardFieldUpdate(ShardField *shardField);

#endif /* INCLUDE_MAIN_SHARDFIELD_H */
