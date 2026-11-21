/* The battle pilot of the port (game argument pilot=1, x2_battle_tools.h): a player for the party
 * in a battle, for unattended runs that play battles to their end.
 *
 * It plays through the buttons, as a player does: in every frame the pilot writes the buttons it
 * chooses into the first pad's record, after the game has read the pads (the hook in x2_xglSleep), and
 * the battle's own input code does the rest. It reads what the battle shows: the unit whose
 * command is asked for (the cursor stage of the target selection), the state of the battle menu, the
 * hit points of the party and the inventory.
 *
 * Episode II's battle input is a chain of zone attacks: Square or Triangle choose the zone, a second press
 * the next one, and Circle ends the chain (the key table of battle_init.c). The pilot's plans, in
 * the order it tries them at the start of a party unit's input:
 *   - a party member below 35 percent of its hit points and an item that can be used in battle: the
 *     item (Cross opens the command panel, Down to the item row, Circle, Circle on the first item,
 *     Circle on the target), at most three times in a battle
 *   - otherwise an attack: a chain of two zones and Circle (Square, Square, Circle; Triangle, Triangle, Circle;
 *     Square, Triangle, Circle; Triangle, Square, Circle), the chain changing from turn to turn, with a pause
 *     between the presses; it repeats while the unit has the input
 *   - a unit whose input lasts 900 frames without ending (no points for the chain) waits: Cross, then Circle
 *     on the first row of the command panel
 * It never boosts and never leaves the battle. Outside a unit's input the pilot presses Circle now
 * and then, which the messages, the victory and the result screens need, until the field has the
 * control again. The choices are a function of the battle's state and the frame count, so a run is as
 * deterministic as without the pilot. Each plan is noted in the battle log of the run report. */
#ifndef X2_BATTLE_PILOT_H
#define X2_BATTLE_PILOT_H

#include "zohar/zbase.h"

ZOHAR_EXTERN_C_BEGIN

/* Plans of X2_BATTLE_NOTE_PILOT. */
enum {
    X2_BATTLE_PILOT_ATTACK = 1, /* argument: the chain, 0 Square Square, 1 Triangle Triangle, 2 Square Triangle,
                                   3 Triangle Square (each ends with Circle) */
    X2_BATTLE_PILOT_ITEM = 2,   /* argument: the lowest hit point percent of the party */
    X2_BATTLE_PILOT_WAIT = 3,   /* the chain did not end the turn: wait */
    X2_BATTLE_PILOT_GIVE_UP = 4 /* a menu plan took too long: back out */
};

void x2_battle_pilot_enable(int on);
int x2_battle_pilot_enabled(void);
/* Once per frame of the game, right after the game read the pads (called by x2_xglSleep). */
void x2_battle_pilot_pad(void);
/* The scene of a battle begins and ends. */
void x2_battle_pilot_begin(void);
void x2_battle_pilot_end(void);

ZOHAR_EXTERN_C_END

#endif
