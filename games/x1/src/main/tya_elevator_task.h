#ifndef SRC_MAIN_TYA_ELEVATOR_TASK_H
#define SRC_MAIN_TYA_ELEVATOR_TASK_H

/* The disc layout of the map data the elevator reads: the map's scene block holds the offset
 * of its table of elevator entries, and an entry holds the floor height the elevator moves. */
typedef struct ElevatorMapEntry {
    unsigned char unmodeled_00[0x34];
    float height; /* +0x34 */
    unsigned char unmodeled_38[0x40 - 0x38];
} ElevatorMapEntry;

typedef struct ElevatorMapScene {
    unsigned char unmodeled_00[0x50];
    unsigned int elevator_entries_offset; /* +0x50, relative to this scene */
} ElevatorMapScene;

_Static_assert(sizeof(ElevatorMapEntry) == 0x40, "disc layout");

#endif
