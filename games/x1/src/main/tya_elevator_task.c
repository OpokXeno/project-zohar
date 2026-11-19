#include "common.h"
#include "tya_elevator_task.h"
#include "main/exm_2.h"
#include "main/tya_elevator_task.h"
#include "main/game_loop_state.h"

extern MapUnitRecord x1_MapUnit[MAP_UNIT_COUNT];

/* The height each elevator had when its last logic frame began, by unit slot: the picture goes
 * from it to the height the logic frame ended at. */
static float sElevatorFrom[MAP_UNIT_COUNT];

/*
 * Advances one elevator peer's state machine and copies its height into the
 * shared height table, its map entry and the Java height field.
 * The peer is a map unit record. The original read it through a view of its own with the
 * offsets of the console's record. The port uses the named members of MapUnitRecord.
 */
void x1_tyaElevatorTask(MapUnitRecord *peer) {
    ElevatorMapScene *scene;
    ElevatorMapEntry *elevator_entries;
    float current_height;
    int highest_slot;
    int i;
    MapUnitRecord *other;
    float remaining;
    unsigned char initial_state;
    float target_height;

    initial_state = (unsigned char)peer->elevator_state;
    sElevatorFrom[peer->slot] = peer->elevator_height;
    /* State 0 assigns the slot and map entry, 1 picks the direction, 2 moves toward the target. */
    switch (initial_state) {
    case 0:
        highest_slot = 0;
        /* Scan every MapUnit record for other active elevators and take the slot after the highest one. */
        for (i = 0, other = x1_MapUnit; i < MAP_UNIT_COUNT; i++, other++) {
            if (other->serial >= 0 && other->elevator_task == x1_tyaElevatorTask && other != peer &&
                (unsigned char)other->elevator_state != 0) {
                if (highest_slot < other->elevator_slot) {
                    highest_slot = other->elevator_slot + 1;
                }
            }
        }

        peer->elevator_slot = highest_slot;
        scene = x1_GameLoopState.map->lex_file;
        /* The entry-table displacement is stored relative to the scene resource. */
        elevator_entries = (ElevatorMapEntry *)((unsigned char *)scene + scene->elevator_entries_offset);
        peer->elevator_state = 1;
        peer->elevator_map_entry = &elevator_entries[peer->elevator_map_index];
        /* Fall through: a newly initialized elevator checks its target now. */
    case 1:
        target_height = peer->elevator_target;
        if (target_height == peer->elevator_height) {
            break;
        }
        if (target_height < peer->elevator_height) {
            peer->elevator_step = -peer->elevator_speed;
        } else {
            peer->elevator_step = peer->elevator_speed;
        }
        peer->elevator_state = 2;
        /* Fall through: start moving after choosing the direction. */
    case 2:
        target_height = peer->elevator_target;
        current_height = peer->elevator_height;
        current_height += peer->elevator_step;
        remaining = target_height - current_height;
        peer->elevator_height = current_height;

        if ((remaining >= 0.0f && peer->elevator_step < 0.0f) || (remaining <= 0.0f && peer->elevator_step > 0.0f)) {
            peer->elevator_height = target_height;
            peer->elevator_state = 1;
        }
        break;
    default: break;
    }

    peer->elevator_map_entry->height = peer->elevator_height;
    /* Slot s is entry s + 1 of the floor height table, a script parameter. The original
     * wrote past the table for a slot beyond it, which no map has. */
    if (peer->elevator_slot + 1 < GAME_ATTRIBUTE_HEIGHT_COUNT)
        x1_GameLoopState.attribute_heights[peer->elevator_slot + 1] = peer->elevator_height;
    *(float *)peer->elevator_field = peer->elevator_height;
}

/*
 * Shows the elevators at the part of the logic frame that the picture has reached. The entry of
 * the elevator in the map is the matrix of one of its parts, which the map draw reads, and its
 * height is the part's translation in y. The logic keeps the height of the logic frame's end in
 * the peer, in the floor height table and in the script's field, and writes the entry again with
 * it on every logic frame.
 */
void x1_ElevatorShow(float reached) {
    int i;

    for (i = 0; i < MAP_UNIT_COUNT; i++) {
        MapUnitRecord *peer = &x1_MapUnit[i];
        float from;

        if (peer->serial < 0 || peer->elevator_task != x1_tyaElevatorTask || (unsigned char)peer->elevator_state == 0 ||
            peer->elevator_map_entry == 0) {
            continue;
        }
        from = sElevatorFrom[peer->slot];
        if (reached < 1.0f && from != peer->elevator_height) {
            peer->elevator_map_entry->height = from + (peer->elevator_height - from) * reached;
        } else {
            peer->elevator_map_entry->height = peer->elevator_height;
        }
    }
}
