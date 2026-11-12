/* The overlay's side of the world drawing (zohar/zdbg_world.h). */
#ifndef ZOHAR_ZDBG_WORLD_INTERNAL_H
#define ZOHAR_ZDBG_WORLD_INTERNAL_H

struct ImDrawList;

/* Draws the layers that are on into the list, over the game picture that takes this rectangle
 * of the overlay (in the overlay's coordinates). Does nothing while every layer is off or the
 * game gives no view. */
void zdbg_world_draw_overlay(ImDrawList *list, float x, float y, float width, float height);

#endif
