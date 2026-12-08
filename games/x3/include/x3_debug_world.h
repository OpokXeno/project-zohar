/* The world layers of Episode III's debug overlay (zohar/zdbg_world.h): the map units, the camera, the collision
 * block of the place (its walk mesh, exits, keep-off blocks, camera areas and meshes, sound and floor light areas), the
 * jump points, the markers, the locator triggers, the field enemies' home and sight, and the battle's units, drawn over
 * the picture from the game's own records. Only reads.
 *
 * Layers of Episode II that Episode III has no data for are left out: the territories of the enemies (Episode III keeps
 * the home and radius in the behaviour record of each slot, drawn by x3.enemies), the ladders (no record found), the
 * skeletons and joint numbers, the light packs of the studio and the battle positions. The moving floors (groups
 * 0x05xx) are left out too: their meshes move with the elevator code's state, which the layer would have to follow. */
#ifndef X3_DEBUG_WORLD_H
#define X3_DEBUG_WORLD_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct RgDispModel;

/* Declares the layers, the view of the picture and the actions x3.world_measure and x3.actor_pixel. Called by
 * x3_debug_register. */
void x3_debug_world_register(void);
/* What a map unit is, in a few lines of English: slot, key, kind, position, model. For the pick tool. */
void x3_debug_world_unit_text(const struct RgDispModel *unit, char *out, size_t size);
/* The name of the first kind bit of a map unit's spawnKind ("player", "door", "locator"), "unit" for none known. */
const char *x3_debug_world_kind_name(uint32_t spawn_kind);

#ifdef __cplusplus
}
#endif

#endif
