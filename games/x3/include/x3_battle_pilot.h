/* The battle pilot of the port (game argument pilot=1, x3_battle_tools.h): a player for the party in a battle, for
 * unattended runs that play battles to their end.
 *
 * It plays through the buttons, as a player does: in every logic frame the pilot writes the buttons it chooses into
 * the first pad's record right after the game read the pads (the hook in x3_xglRenderFrame), and the battle's own input
 * code does the rest. The battle menus read that record through the virtual pad (dataVPadReadButtons and
 * dataVPadReadTailWord of battle_turn_order.c) while its mode is 0. A battle script that takes the virtual pad over
 * (VPadEnable, the tutorial battles) drives the menus itself, and the pilot's buttons are not read then.
 *
 * It reads what the battle shows: the unit whose turn it is (the advance block's target at its third turn step, a unit
 * that no script drives, below key 18), the step of its command menu (AdvanceBlock.step), the cursor of the open list
 * (the scene state of the command panel, sceneStateTick) and the hit points of the party. Its plans, in the order it
 * tries them at the start of a party unit's turn:
 *   - a living party member below 35 percent of its hit points: an item (Down to the Items line of the panel,
 *     Circle, Circle on the first item of the list, Circle on the target the cursor offers), at most three times in a
 *     battle; a line or an item the menu refuses gives the plan up for the turn
 *   - otherwise Attack (the first line of the panel, Circle, Circle on the target the cursor offers)
 *   - a turn whose input lasts 900 frames without ending backs out with Cross and takes Defend (the sixth line)
 * It never boosts, never changes members and never escapes. Outside a unit's input the pilot presses Circle now and
 * then, which the messages, the victory and the result screens need, until the field has the control again. The
 * choices are a function of the battle's state and the frame count, so a run is as deterministic as without the
 * pilot. Each plan is noted in the battle log of the run report. */
#ifndef X3_BATTLE_PILOT_H
#define X3_BATTLE_PILOT_H

#ifdef __cplusplus
extern "C" {
#endif

/* Plans of X3_BATTLE_NOTE_PILOT. */
enum {
    X3_BATTLE_PILOT_ATTACK = 1, /* argument: the turn count of the battle */
    X3_BATTLE_PILOT_ITEM = 2,   /* argument: the lowest hit point percent of the party */
    X3_BATTLE_PILOT_DEFEND = 3, /* the input did not end the turn in time: Defend */
    X3_BATTLE_PILOT_GIVE_UP = 4 /* a menu step took too long: back out; argument: the menu step */
};

struct BattleUnit;

/* The party unit whose command menu runs now (the advance block runs the turn of a unit that no script drives and that
 * is not in Break), or null. With or without the pilot. */
struct BattleUnit *x3_battle_pilot_input_unit(void);

void x3_battle_pilot_enable(int on);
int x3_battle_pilot_enabled(void);
/* Once per logic frame, right after the game read the pads (called by x3_xglRenderFrame). */
void x3_battle_pilot_pad(void);
/* The scene of a battle begins and ends. */
void x3_battle_pilot_begin(void);
void x3_battle_pilot_end(void);

#ifdef __cplusplus
}
#endif

#endif
