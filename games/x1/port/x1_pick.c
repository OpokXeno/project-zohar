/* The owners of the model entries of a frame and the tags of 2D draws, for the pick tool
 * (x1_pick.h). Plain statics of the port, outside the game's memory range, written only while the
 * tool is in use. */
#include "x1_pick.h"
#include "x1_frame.h"

#include "zohar/zdbg_pick.h"
#include "zohar/zr_views.h"

#include <string.h>

int x1_pick_on;

/* The owner named by the callers now, and the owners of the entries of the frame being entered,
 * by entry number. An owner is its kind in the top byte and its number in the low word. */
static uint64_t sOwner;
static uint64_t sEntryOwner[X1_PICK_ENTRIES];

/* The actor and map unit arrays, to number an owner given by its address. */
static const unsigned char *sActors, *sUnits;
static size_t sActorSize, sUnitSize;
static int sActorCount, sUnitCount;

static uint64_t owner_of(int kind, int number) {
    return (uint64_t)(unsigned int)kind << 56 | (uint64_t)(unsigned int)number;
}

/* The element number of an address in an array, or -1. */
static int element_of(const void *item, const unsigned char *base, size_t size, int count) {
    const unsigned char *p = item;
    if (base == NULL || size == 0 || p < base || p >= base + size * (size_t)count)
        return -1;
    return (int)((size_t)(p - base) / size);
}

void x1_pick_set_arrays(const void *actors, size_t actor_size, int actor_count, const void *units, size_t unit_size,
                        int unit_count) {
    sActors = actors;
    sActorSize = actor_size;
    sActorCount = actor_count;
    sUnits = units;
    sUnitSize = unit_size;
    sUnitCount = unit_count;
}

void x1_pick_owner_set(int kind, int number) {
    sOwner = kind == X1_PICK_NONE ? 0 : owner_of(kind, number);
}

void x1_pick_owner_actor(const void *actor) {
    int slot = element_of(actor, sActors, sActorSize, sActorCount);
    sOwner = slot >= 0 ? owner_of(X1_PICK_ACTOR, slot) : 0;
}

void x1_pick_owner_unit(const void *unit) {
    int index = element_of(unit, sUnits, sUnitSize, sUnitCount);
    sOwner = index >= 0 ? owner_of(X1_PICK_MAP_UNIT, index) : 0;
}

void x1_pick_note_entry(int model_index) {
    if (model_index >= 0 && model_index < X1_PICK_ENTRIES)
        sEntryOwner[model_index] = sOwner;
}

uint64_t x1_pick_entry_owner(int model_index) {
    return model_index >= 0 && model_index < X1_PICK_ENTRIES ? sEntryOwner[model_index] : 0;
}

void x1_pick_tag(int tag) {
    zr_frame_set_tag(x1_frame_current(), (uint32_t)tag);
}

void x1_debug_pick_turn(void) {
    int on = zdbg_pick_tags_on() ? 1 : 0;
    if (on && !x1_pick_on) {
        /* Owners noted before the tool came into use are stale. */
        memset(sEntryOwner, 0, sizeof(sEntryOwner));
        sOwner = 0;
    }
    x1_pick_on = on;
}
