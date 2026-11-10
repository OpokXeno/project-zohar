/*
 * Declarations of src/main/map_create_unit_peer.c: the sequences of the map units.
 *
 * The unit records (MapUnitRecord) and their sequence entries (UnitSequenceEntry)
 * are the shared ones of main/exm_2.h. They live in memory only and hold real
 * pointers, so this file reaches their members by name. The few members that the
 * shared records do not name are reached through the helpers below, which place
 * them in the unnamed bytes where the original had them.
 */

#ifndef SRC_MAIN_MAP_CREATE_UNIT_PEER_H
#define SRC_MAIN_MAP_CREATE_UNIT_PEER_H

#include "shared.h"
#include "main/exm_2.h"
#include "main/Undulate.h"
#include "main/near_dir.h"
#include "main/spl.h"
#include "main/xgl_2.h"
#include "main/anm.h"
#include "main/act_1.h"
#include "main/map_create_unit_peer.h"

/* flags bit: snap position.y to the ground undulation under x/z each update */
#define MAP_UNIT_FOLLOW_GROUND 0x100

/*
 * The motion state of a unit, at +0x100 of the original record: the clock that
 * ANM_resetDefault sets up. The shared record keeps these bytes unnamed.
 */
_Static_assert(sizeof(AnmDefaultState) <= sizeof(((MapUnitRecord *)0)->unmodeled_100), "the unit's motion state");

static inline AnmDefaultState *mapUnitAnim(MapUnitRecord *unit) {
    return (AnmDefaultState *)unit->unmodeled_100;
}

/*
 * The walk of the movement channel (SEQ_moveUnitXZ to a fixed point, SEQ_moveUnitChr to
 * an actor). The Unit.move natives fill it through their own view of the channel
 * (UnitMoveChannel in main/unit.c), which has the same members in the same places:
 * the two declarations have to change together. `start` lies in bytes that the
 * natives do not name.
 */
typedef struct MapUnitWalkTrack {
    void *followed; /* +0x00: the actor that the unit walks to */
    int frames;     /* +0x04 */
    unsigned char unmodeled_08[8];
    float start[3]; /* +0x10 */
    unsigned char unmodeled_1c[4];
    float target_x; /* +0x20 */
    float target_y; /* +0x24 */
    float target_z; /* +0x28 */
    float step;     /* +0x2c */
} MapUnitWalkTrack;

_Static_assert(sizeof(MapUnitWalkTrack) <= sizeof(UnitTransSequence), "the walk lies in the movement channel");
_Static_assert(offsetof(MapUnitWalkTrack, target_x) == offsetof(MapUnitWalkTrack, frames) + 4 + 0x18,
               "the place of the target in the view of main/unit.c");

static inline MapUnitWalkTrack *mapSequenceWalk(UnitSequenceEntry *sequence) {
    return (MapUnitWalkTrack *)&sequence->trans;
}

/* The group of a unit's sequence, the halfword at +0x10 (Toolkit.peerSetGroup writes the same bytes). */
static inline short *mapSequenceGroup(UnitSequenceEntry *sequence) {
    return (short *)sequence->unmodeled_10;
}

/* The frame counter of a sequence, the word at +0x34. */
static inline unsigned int *mapSequenceFrameCounter(UnitSequenceEntry *sequence) {
    return (unsigned int *)sequence->unmodeled_34;
}

/* The fourth component of the pivot, the float at +0x24c. */
static inline float *mapSequencePivotW(UnitSequenceEntry *sequence) {
    return (float *)sequence->unmodeled_24c;
}

/* The start angles of the rotation channel, three floats at +0x20 of the channel. */
static inline float *mapRotationStart(UnitRotChannel *channel) {
    return (float *)channel->unmodeled_20;
}

/* The start values of the scale channel, three floats at +0x20 of the channel. */
static inline float *mapScaleStart(UnitScaleChannel *channel) {
    return (float *)(channel->unmodeled_1c + 4);
}

extern UnitSequenceEntry x1_unitSequence[MAP_UNIT_COUNT];
extern MapUnitRecord x1_MapUnit[MAP_UNIT_COUNT];

#endif /* SRC_MAIN_MAP_CREATE_UNIT_PEER_H */
