/* The tags of 2D draws, for the pick tool (x1_pick.h). A plain static of the port, outside the
 * game's memory range, read once per turn. */
#include "x1_pick.h"
#include "x1_frame.h"

#include "zohar/zdbg_pick.h"
#include "zohar/zr_views.h"

int x1_pick_on;

void x1_pick_tag(int tag) {
    zr_frame_set_tag(x1_frame_current(), (uint32_t)tag);
}

void x1_debug_pick_turn(void) {
    x1_pick_on = zdbg_pick_tags_on() ? 1 : 0;
}
