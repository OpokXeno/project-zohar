/* The fast-forward control on the remapping screen: the keyboard and mouse sources and the gamepad
 * sources of the control that speeds the game up (speed_control.h), set the way the controls of
 * the game are: press what should drive it. The sources live in the options input.fast_forward.key
 * and input.fast_forward.pad. Drawn inside the window the remapping screen has begun. */
#ifndef ZOHAR_APP_SPEED_SCREEN_H
#define ZOHAR_APP_SPEED_SCREEN_H

#include "input_options.h"

#include "zohar/zp.h"

#include <cstdint>

/* Draws the section. now_ns: zp_time_ns. */
void speed_screen_draw(InputRuntime *rt, uint64_t now_ns);
/* True while a capture of this section waits. */
bool speed_screen_capturing();
/* While the section's capture waits, presses belong to it (as input_screen_route_event): returns
 * true when the event went to the input module only. */
bool speed_screen_route_event(const ZpEvent *event);

#endif
