#ifndef INCLUDE_MAIN_ANM_H
#define INCLUDE_MAIN_ANM_H

#include "shared.h"
#include "main/fcv2.h"

/*
 * The header of a motion pack ("FPK"), as it is on disc. The entry table follows the
 * header: one 32-bit offset per entry, 0 for an empty slot. In format 3 the offsets count
 * from the start of the pack and a second table of the same length follows, one attribute
 * slot per entry. In format 2 each offset points at a prefix word before the curve set and
 * data_offset skips it.
 *
 * The original replaced the offsets with addresses on first use and marked the pack in the
 * top byte of the magic word. Here the bytes stay as they were loaded: PACK_getEntry and
 * ANM_getEntry add the pack's address at each use.
 */
typedef struct FpkFcvPack {
    u32 magic;
    u16 format;
    u16 unmodeled_06;
    int entry_count;
    u16 unmodeled_0c;
    u16 data_offset;
    u32 entries[1];
} FpkFcvPack;

_Static_assert(offsetof(FpkFcvPack, entries) == 0x10, "disc layout");

/* One word of the slot table of a format 3 pack. */
typedef struct FpkAnimationAttributeSlot {
    u16 attribute_index;
    u16 unmodeled_02;
} FpkAnimationAttributeSlot;

_Static_assert(sizeof(FpkAnimationAttributeSlot) == 4, "disc layout");

/* An entry of a pack is a curve set. */
typedef FCV2CurveData FpkAnimationEntry;

/*
 * The motion clock. It is the first part of an actor's animation state (ActorAnimationState
 * in main/act_1.h declares the same members under the actor's names), so both declarations
 * have to keep the same order and types. Time is in seconds.
 */
typedef struct AnmClock {
    u32 flags;
    float frame;
    float speed;
    float reverse_limit;
    float forward_limit;
    u16 current_data_id;
    u8 unmodeled_16[0xA];
    u16 attribute_index;
    u16 unmodeled_22;
    float wait_duration;
    float loop_limit;
    FpkAnimationEntry *entry;
    void *attribute_data;
    FpkFcvPack *pack;
    float reset_low;
    float reset_high;
} AnmClock;

typedef struct AnmDefaultState {
    u32 flags;
    float frame;
    float speed;
    float reverse_limit;
    float forward_limit;
    u16 entry_index;
} AnmDefaultState;

/* Functions and data used by other translation units. */
void *x1_PACK_getEntry(FpkFcvPack *pack, int index);
FpkAnimationEntry *x1_ANM_getEntry(AnmClock *clock, FpkFcvPack *pack);
FpkAnimationEntry *x1_ANM_reset(AnmClock *clock, FpkFcvPack *pack);
void x1_ANM_update(AnmClock *clock);
FpkAnimationEntry *x1_ANM_resetDefault(AnmDefaultState *state, FpkFcvPack *pack);

#endif /* INCLUDE_MAIN_ANM_H */
