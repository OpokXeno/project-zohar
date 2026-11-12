/* The game's side of the pick tool (zohar/zdbg_pick.h): who entered each model of a frame, and
 * what a 2D draw of the frame is.
 *
 * The callers of the model library's entries name the owner of the models they enter just
 * before the entry (X1_PICK_OWNER), the entry notes it for its entry number in a table of the
 * port's own, and the flush gives it to the renderer with each item. The renderer keeps it in the
 * item's record, and the tool asks x1_debug_pick.c what it is when a pixel is picked. The table
 * and the owner are plain statics of the port, outside the game's memory, and are written only
 * while the tool is in use: otherwise each step is one test of x1_pick_on. */
#ifndef X1_PICK_H
#define X1_PICK_H

#include <stddef.h>
#include <stdint.h>

/* Kinds of owners. */
enum {
    X1_PICK_NONE = 0,
    X1_PICK_ACTOR = 1,      /* number: the actor's slot */
    X1_PICK_MAP = 2,        /* the field map */
    X1_PICK_MAP_UNIT = 3,   /* number: the map unit's index */
    X1_PICK_BATTLE_MAP = 4, /* the battle stage's map */
    X1_PICK_EFFECT = 5,     /* number: X1_PICK_EFFECT_ */
    X1_PICK_MENU = 6        /* number: X1_PICK_MENU_ */
};
enum { X1_PICK_EFFECT_BATTLE = 1, X1_PICK_EFFECT_IMAGE = 2, X1_PICK_EFFECT_LIBRARY = 3 };
enum { X1_PICK_MENU_MAIN = 1, X1_PICK_MENU_ENEMY = 2, X1_PICK_MENU_TITLE = 3, X1_PICK_MENU_ITEM = 4 };

/* Tags of 2D draws (zr_frame_set_tag). */
enum {
    X1_PICK_TAG_NONE = 0,
    X1_PICK_TAG_EFFECTS = 1, /* the 3D effects, projected by the game and drawn as 2D */
    X1_PICK_TAG_MODELS = 2,  /* the model library's flush: its screen passes (filters, stencil shadows) */
    X1_PICK_TAG_TEXT = 3,    /* the text of the font flush */
    X1_PICK_TAG_FADE = 4,    /* the global fade */
    X1_PICK_TAG_FINAL = 5,   /* the final packets of the frame */
    X1_PICK_TAG_DIRECT = 6   /* a draw the game handed to the model library to run in its flush */
};

/* Nonzero while the pick tool is in use: set once per turn of the program. */
extern int x1_pick_on;

/* The actor array and the map unit array, so that an owner given by its address gets its number
 * (x1_debug_pick.c sets them). */
void x1_pick_set_arrays(const void *actors, size_t actor_size, int actor_count, const void *units, size_t unit_size,
                        int unit_count);
/* The owner of the models entered from now on (kind X1_PICK_NONE for none). */
void x1_pick_owner_set(int kind, int number);
/* The owner is the actor at this address of the actor array. */
void x1_pick_owner_actor(const void *actor);
/* The owner is the map unit at this address of the map unit array. */
void x1_pick_owner_unit(const void *unit);
#define X1_PICK_OWNER(kind, number)                                                                                    \
    do {                                                                                                               \
        if (x1_pick_on)                                                                                                \
            x1_pick_owner_set(kind, number);                                                                           \
    } while (0)
#define X1_PICK_OWNER_ACTOR(actor)                                                                                     \
    do {                                                                                                               \
        if (x1_pick_on)                                                                                                \
            x1_pick_owner_actor(actor);                                                                                \
    } while (0)
#define X1_PICK_OWNER_UNIT(unit)                                                                                       \
    do {                                                                                                               \
        if (x1_pick_on)                                                                                                \
            x1_pick_owner_unit(unit);                                                                                  \
    } while (0)
#define X1_PICK_OWNER_END() X1_PICK_OWNER(X1_PICK_NONE, 0)

/* Entries of a frame the table holds: the model library's NML_MODEL_MAX. */
#define X1_PICK_ENTRIES 512

/* For the model library: the owner now becomes that of entry model_index, and the owner of an
 * entry of the frame being flushed. */
void x1_pick_note_entry(int model_index);
uint64_t x1_pick_entry_owner(int model_index);

/* Tags the 2D draws of the current frame from now on. */
void x1_pick_tag(int tag);
#define X1_PICK_TAG(tag)                                                                                               \
    do {                                                                                                               \
        if (x1_pick_on)                                                                                                \
            x1_pick_tag(tag);                                                                                          \
    } while (0)

/* Once per turn of the program: whether the tool is in use. */
void x1_debug_pick_turn(void);
/* Gives the tool the game's descriptions. */
void x1_debug_pick_register(void);

#endif
