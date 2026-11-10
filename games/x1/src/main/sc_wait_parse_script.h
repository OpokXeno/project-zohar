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

/*
 * An item of the image mapper's lists, as svGetImageListItem returns it. A runtime record
 * of sv_get_image_item.c, repeated here member for member because that file keeps the
 * type to itself. data is the address of the chunk's data inside the loaded effect file.
 */
typedef struct MissileImage {
    const void *data;
    unsigned char unmodeled_04[4];
    int used;
    short resource_kind;
    unsigned short type_flags;
    unsigned char unmodeled_10[2];
    unsigned short base_pointer;
    unsigned short format; /* bits per pixel */
    unsigned short buffer_width;
    unsigned short width;
    unsigned short height;
    unsigned short width_log2;
    unsigned short height_log2;
    const char *name;
} MissileImage;

/*
 * The request passed to the battle overlay's missile creation (MEfCreate). A runtime
 * record: the three contexts are the pointers of the task's effect request (source actor,
 * target actor, parent unit), and target is a position. The overlay's copy of this record
 * (MEfCreateParam) has to be this type.
 */
typedef struct MissileSpawn {
    int command_value; /* the kind of missile object, MEfCreate's type */
    void *spawn_context0;
    void *spawn_context2;
    int command_flag;
    float position[4];
    unsigned short spawn_parameter;
    unsigned char unmodeled_22[2];
    void *spawn_context1;
    int command_type;
    unsigned char unmodeled_2c[4];
    float target[4];
    const void *primary_image_data;   /* the data of the block's first image or model */
    const void *secondary_image_data; /* the data of its second one */
    /*
     * The three image pairs of the block: the item of the image and the item of its
     * colour table, both null unless both exist. The original packed each pair into the
     * value of a texture selection register of the graphics chip. The missile objects
     * select their texture from the items instead.
     */
    const MissileImage *pair_images[3][2];
    unsigned char unmodeled_60[8];
    unsigned short tail_parameters[2];
    unsigned char unmodeled_6c[4];
} MissileSpawn;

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
