/* The remapping screen: the pads and their devices, and the profiles with their bindings, drawn
 * with the overlay toolkit inside a window that the caller has begun. The launcher shows it, and
 * the in-game settings page can show the same screen. Every change goes through the operations
 * of input_options.h, so it takes effect at once and is saved. */
#ifndef ZOHAR_APP_INPUT_SCREEN_H
#define ZOHAR_APP_INPUT_SCREEN_H

#include "input_options.h"

#include "zohar/zp.h"

#include <string>

struct InputScreen {
    std::string select;          /* a profile id to bring to the front at the next draw, then cleared */
    std::string message;         /* the outcome of the last capture */
    bool cancel_hovered = false; /* the pointer is on the capture's cancel button */
};

/* Draws the screen's content. now_ns: zp_time_ns. */
void input_screen_draw(InputScreen *screen, InputRuntime *rt, uint64_t now_ns);
/* While a capture waits, presses belong to it and not to the screen's widgets (a key that would
 * also press a focused button). Returns true when the event went to the input module only; the
 * caller then does not give it to the overlay. Otherwise the caller gives it to both. */
bool input_screen_route_event(InputScreen *screen, InputRuntime *rt, const ZpEvent *event);

#endif
