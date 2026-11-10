#ifndef INCLUDE_OV01_OBJ_H
#define INCLUDE_OV01_OBJ_H

#include "shared.h"

#include <stddef.h>

/* Queued commands per object (ObjectCommandQueue.entries). */
#define OBJ_CMD_QUEUE_CAPACITY 5

/* One 20-byte queued command; objCmdPtrGet, objCmdTailGet and objCmdPop index it. */
typedef struct ObjectCommandEntry {
    int selector;
    int argument;
    int word08;
    int word0c;
    int word10;
} ObjectCommandEntry;

/* The head of every object's work slot: the flags word and the command queue. objCmdNext
 * and objCmdClear zero word70 and word74, which a battle unit uses as its run frame
 * counter and its move step (BattleWork in ov01/actor.h). */
typedef struct ObjectCommandQueue {
    int flags;
    ObjectCommandEntry entries[OBJ_CMD_QUEUE_CAPACITY];
    int writeIndex;
    int readIndex;
    int word70;
    int word74;
} ObjectCommandQueue;

/*
 * The +0x90..+0x110 tail of a work slot: objStdInit clears all 0x80 bytes then seeds the
 * homogeneous w and the scale to 1.0f. objStdMove advances the position (+0x00) by
 * velocity (+0x40), velocity by acceleration (+0x50), and stops each axis at target
 * (+0x60).
 */
typedef struct ObjectWorkTransform {
    Vector4 homogeneousVector;        /* +0x00: the object's position */
    Vector4 offset;                   /* +0x10: added to the position when the object is drawn */
    Vector4 rotation;                 /* +0x20: Y, X and Z angles; a unit's turn destination */
    Vector4 scale;                    /* +0x30 */
    Vector4 velocity;                 /* +0x40 */
    Vector4 acceleration;             /* +0x50 */
    Vector4 target;                   /* +0x60 */
    unsigned char unmodeled_70[0x10]; /* +0x70 */
} ObjectWorkTransform;

/* The work slot offset of the transform. The bytes between the command queue and the
 * transform belong to the kind of the object (BattleWork, CursorCommandState). */
#define OBJ_WORK_TRANSFORM_OFFSET 0x90

/*
 * One slot of the 60-entry work pool. objWorkInit clears `used` for every slot and
 * objWorkFree clears it when a slot returns to the pool. `used` is the same word as the
 * command queue's flags: bit 0x1 marks a taken slot.
 */
typedef struct ObjectWork {
    int used;                                                    /* +0x00 */
    unsigned char unmodeled_04[OBJ_WORK_TRANSFORM_OFFSET - 0x04]; /* +0x04 */
    ObjectWorkTransform transform;                               /* +0x90 */
} ObjectWork;

_Static_assert(offsetof(ObjectWork, transform) == OBJ_WORK_TRANSFORM_OFFSET, "the work slot transform moved");
_Static_assert(sizeof(ObjectCommandQueue) <= OBJ_WORK_TRANSFORM_OFFSET, "the command queue overlaps the transform");

/*
 * The object task node of the pool, inside a scheduler slot of 0x80 bytes. ObjectTask
 * carries the scheduler prefix and the work pointer. objEntrySub clears exec, objEntry2
 * stores the caller's callback, objExec2 calls it and objRemove clears it again. A battle
 * unit keeps its motion actor in `owner` (BattleUnit in ov01/battle_init.h).
 */
typedef struct ObjectTaskNode {
    ObjectTask base;          /* +0x00 */
    void *owner;              /* +0x14 in the original */
    ObjectTaskCallback exec;  /* +0x18 in the original */
} ObjectTaskNode;

/* Functions and data used by other translation units. */
void x1_objRemovePure(ObjectTask *task);

#endif /* INCLUDE_OV01_OBJ_H */
