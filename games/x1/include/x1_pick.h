/* The game's side of the pick tool (zohar/zdbg_pick.h): what a 2D draw of the frame is.
 *
 * Who entered each model is in the key of its items (x1_item_key.h), which the renderer keeps in
 * the item's record. The tool asks x1_debug_pick.c what an item's key or a draw's tag names when
 * a pixel is picked. Tags are set only while the tool is in use: otherwise each step is one test
 * of x1_pick_on. */
#ifndef X1_PICK_H
#define X1_PICK_H

#include <stddef.h>
#include <stdint.h>

/* Tags of 2D draws (zr_frame_set_tag), for the passes of the scene layer. What the interface
 * and the passes over the whole picture are says their layer (zr_frame_layer_begin). */
enum {
    X1_PICK_TAG_NONE = 0,
    X1_PICK_TAG_EFFECTS = 1, /* the effect passes, projected by the game and drawn as 2D */
    X1_PICK_TAG_MODELS = 2,  /* the model library's flush: its screen passes (filters, stencil shadows) */
    X1_PICK_TAG_FINAL = 5,   /* the final packets of the frame */
    X1_PICK_TAG_DIRECT = 6   /* a draw the game handed to the model library to run in its flush */
};

/* Nonzero while the pick tool is in use: set once per turn of the program. */
extern int x1_pick_on;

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
