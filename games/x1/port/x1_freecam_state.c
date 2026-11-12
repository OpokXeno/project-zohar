/* The free camera's state that the game's camera getters and drawing code read (x1_freecam.h):
 * the camera a drawing scope replaces, its debug copy and the drawing switches of the scope. It
 * stands alone, so that the code that reads it needs nothing more. */
#include "x1_freecam.h"

#include "common.h"
#include "shared.h"

StudioCamera *x1_freecam_replaced;
StudioCamera x1_freecam_camera;
unsigned x1_freecam_draw_switches;
