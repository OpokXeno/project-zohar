/* The world layers of Episode II's debug overlay (zohar/zdbg_world.h): the actors, the map
 * objects, the entry points of the map and the camera, drawn over the picture from the game's
 * own records. */
#ifndef X2_DEBUG_WORLD_H
#define X2_DEBUG_WORLD_H

#include <stddef.h>
#include <stdint.h>

/* Declares the layers and the view of the picture. */
void x2_debug_world_register(void);
/* For the files of the layers (x2_debug_world_map.c): declares a layer whose titles are the zstr keys
 * x2.world.KEY.title and .help; unavailable gives the key of why the layer cannot draw now, or null. */
void x2_debug_world_add_layer(const char *id, const char *key, void (*emit)(void *),
                              void (*describe)(void *, uint64_t, char *, size_t), const char *(*unavailable)(void *));
/* A label of a layer at a world point, drawn only within the label range of the player (the action x2.world_label_range). */
void x2_debug_world_label(const float at[3], uint32_t rgba, const char *format, ...) __attribute__((format(__printf__, 3, 4)));
/* Declares the layers of the map, the camera zones, the triggers, the enemies, the ladders, the lights, the joints and the
 * battle's units. Called by x2_debug_world_register. */
void x2_debug_world_map_register(void);
/* Declares the layers of the battle's positions and cameras and of the studio's light packs (x2_debug_world_stage.c).
 * Called by x2_debug_world_map_register. */
void x2_debug_world_stage_register(void);
struct BattleUnit;
/* The unit in a slot of the battle's unit table (0 to 2 the party, 3 to 7 the enemies), or null. */
const struct BattleUnit *x2_debug_world_unit(int slot);
/* The place the player's character stands on, for the free camera's "go to the player". Returns 0
 * when there is none. */
int x2_debug_world_reference_point(float out[3]);
/* What the actor in a pool slot is, in a few lines of English: slot, record, position, model. For
 * the pick tool. Writes nothing for a slot that is not in use. */
void x2_debug_world_actor_text(int slot, char *out, size_t size);

#endif
