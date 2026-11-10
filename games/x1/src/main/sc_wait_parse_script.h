/*
 * Declarations local to src/main/sc_wait_parse_script.c.
 */

#ifndef SRC_MAIN_SC_WAIT_PARSE_SCRIPT_H
#define SRC_MAIN_SC_WAIT_PARSE_SCRIPT_H

#include <stddef.h>

#include "shared.h"
#include "main/sc_get.h"
#include "main/sdv.h"

typedef struct MissileImagePair {
    short primary_index;
    short secondary_index;
} MissileImagePair;

typedef struct MissileCommandEntry {
    short frame;
    u16 flags;
    short position_x;
    short position_y;
    short position_z;
    u16 spawn_parameter;
} MissileCommandEntry;

/*
 * A missile block inside an effect script table. Disc layout: 12 words, then entries of
 * 6 words up to one whose frame is 1024 or more.
 */
typedef struct MissileCommandData {
    short command_value;
    short primary_image_index;
    short secondary_image_index;
    short command_kind;
    MissileImagePair image_pairs[3];
    unsigned char unmodeled_14[4]; /* not read */
    MissileCommandEntry entries[1]; /* followed by the remaining entries */
} MissileCommandData;

_Static_assert(sizeof(MissileCommandEntry) == 12, "disc layout of a missile entry");
_Static_assert(offsetof(MissileCommandData, entries) == 24, "disc layout of a missile block");

/* The wait and move handlers take the task itself. */
typedef ScriptTask ScriptTaskWaitView;

int x1_scWaitParseScript(ScriptTask *task);
int x1_scMoveParseScript(ScriptTask *task);

/* The battle overlay's movie player. */
extern int x1_MMvIsPlaying(void);

#endif /* SRC_MAIN_SC_WAIT_PARSE_SCRIPT_H */
