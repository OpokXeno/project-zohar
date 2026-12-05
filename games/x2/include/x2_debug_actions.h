/* The tester actions of Episode II's debug overlay (zohar/zdbg_content.h).
 *
 * Every action that touches the game's records runs at the field gate: the place in the field's
 * frame where the camera update starts (x2_debug_gate, called by x2_cameraUpdateFrame, which only
 * the field's loop runs) while the player is in control. The program's turn, which runs between
 * two frames, runs the actions that touch no game record (ZDBG_AT_ANY_FRAME).
 *
 *   travel       gameWork.nextMap and gameWork.entryKey, as the place changes of the scripts and of
 *                the map objects write them; the field loop leaves for the place at once
 *   flag         the script flags of the save image (xglFlagsSet, the script native setFlag)
 *   event_flag   gameWork.eventFlags, the flags of the events of kind 8
 *   money        the balance (msgBalanceSet, the value the save image keeps as balance)
 *   recover      the HP and EP of the party's members in the battle slot table to the maximum
 *                that calcTotalParaMenu gives (what the menus show)
 *   debug_text   the original's debug text (x2_debug_tools.h), a switch of the font
 *   flags_copy keep           a copy of the flag area kept and put back
 *   travel_back               the place the last travel left, by its entry key
 *   display actors objects entries camera
 *                             the overlay's world layers of the field objects (the original's drawers are empty)
 *   light set kind r g b dx dy dz, map_color, clear_color, fog, wind, light_hold, light_restore, light_text
 *                             the look of the scene: the light sets, the map colour, the clear colour and the fog
 *                             that the scripts write, and the wind of the dynamics. They run between two frames. */
#ifndef X2_DEBUG_ACTIONS_H
#define X2_DEBUG_ACTIONS_H

#include "zohar/zdbg.h"

/* Declares the actions. */
void x2_debug_actions_register(void);

/* The field gate: runs the queued actions of ZDBG_AT_GAME_GATE when the field is in a state that
 * takes them. A single call, made by the game's camera update. Returns 1 when an action took the
 * frame. */
int x2_debug_gate(void);
/* The condition of an action that runs at the gate (the unavailable callback), and the claim of the
 * frame by an action that changes the field's state (a travel, a battle, a screen). */
const char *x2_debug_action_at_gate(void *user);
void x2_debug_action_take_frame(void);
/* For tests: the kinds of the look that the actions changed (and kept the scene's values of), and the kinds held
 * (bit 0 lights, 1 map colour, 2 clear colour, 3 fog, 4 wind; the kept set has them all, the held none of 4). */
unsigned x2_debug_light_state(unsigned *held);

/* The places of the data (the ones with a place script) as the choices of a list, by their four digits. Returns their
 * count; at most max are written. */
int x2_debug_place_choices(ZdbgChoice *out, int max);

/* Whether a copy of the flags is kept (x2.flags_copy keep=1), for the panel's Restore button. */
int x2_debug_flags_copy_kept(void);
/* The place the last travel left and the entry key it was entered by, for the Travel panel's way back. Returns 0
 * when no travel has left a place yet. */
int x2_debug_travel_origin(int *place, int *entry);

/* The maps of the game's map table (model\map) whose model is on the discs, as the choices of x2.map. */
int x2_debug_map_choices(ZdbgChoice *out, int max);
/* The script native mapChange: the map resource id that x2.map asked for, once, in place of id, the place's first
 * map; id itself when none is asked for. */
int x2_debug_map_swap(int id);
/* The entry row the player starts at when the entry key is not on the map x2.map loaded: 0 once after that load
 * when the map has entries, else -1. */
int x2_debug_map_entry_fallback(void);

/* A zstr key of why the field takes no request now, or null when it does. */
const char *x2_debug_gate_wait_reason(void);

#endif
