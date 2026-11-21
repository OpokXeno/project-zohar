/* The world layers of Episode II's debug overlay (zohar/zdbg_world.h): the actors, the map
 * objects, the entry points of the map and the camera, drawn over the picture from the game's
 * own records. */
#ifndef X2_DEBUG_WORLD_H
#define X2_DEBUG_WORLD_H

#include <stddef.h>

/* Declares the layers and the view of the picture. */
void x2_debug_world_register(void);
/* The place the player's character stands on, for the free camera's "go to the player". Returns 0
 * when there is none. */
int x2_debug_world_reference_point(float out[3]);
/* What the actor in a pool slot is, in a few lines of English: slot, record, position, model. For
 * the pick tool. Writes nothing for a slot that is not in use. */
void x2_debug_world_actor_text(int slot, char *out, size_t size);

#endif
