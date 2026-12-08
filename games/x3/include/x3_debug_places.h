/* The places of Episode III's data and the travel panel of the debug overlay.
 *
 * A place is a scene resource list cf\NNNN.t of the discs (647 on the American discs). Its map line names the
 * place's kind by one of the letters TDBERMG (or a digit 0 to 6, the same kinds) and its map model, and an event
 * place names its event on an event line (sceneResourceList.c). The list below is read from those files, once per
 * set of discs, and labels each place with its kind letter and its map or event, so that nothing is typed in by
 * hand.
 *
 *   x3.travel   the place list, an entry, Travel and Travel back (x3.travel and x3.travel_back at the field gate),
 *               and a map alone loaded into the place that runs (x3.map) */
#ifndef X3_DEBUG_PLACES_H
#define X3_DEBUG_PLACES_H

#include "zohar/zdbg.h"

/* Whether the discs hold the place's scene resource list. Without a file system (a program that links part of
 * the game) every number from 0 to 9999 stands. */
int x3_debug_place_exists(int place);
/* The places as the choices of a list, by their four digits, with the label "D E3_UMD01" (the kind letter and the
 * map, or the event of an event place). Returns their count; at most max are written. */
int x3_debug_place_choices(ZdbgChoice *out, int max);
/* The label of one place ("D E3_UMD01"), or an empty text for a number that is not a place. */
const char *x3_debug_place_label(int place);
/* The maps of the game's map key table (key 0x01000000 + number) whose file is on the discs, as the choices of
 * x3.map. */
int x3_debug_map_choices(ZdbgChoice *out, int max);

/* Declares the travel panel. */
void x3_debug_places_register(void);

#endif
