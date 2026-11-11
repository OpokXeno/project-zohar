#ifndef X1_BATTLE_PILOT_H
#define X1_BATTLE_PILOT_H

/*
 * The battle pilot of the port: a player for the party in a battle the battle entry started
 * (battle=THINK.SET,pilot=1, x1_boot.h), for unattended runs that play battles to their end.
 *
 * It plays through the buttons, as a player does: in each frame in which the battle asks a
 * party member for its command, the pilot writes the buttons it chooses into the first pad's
 * record (the mapped button words that dataPadRead and the battle windows read), from what
 * the battle shows, and the battle's own input code does the rest. It reads the party and the enemies
 * (hit points, deaths), the unit whose command is asked for, the state of the command input
 * (manInput's tgtSelect), the highlighted lines of the command menu and of the ether and item
 * windows, the target cursor and the inventory. What it does, in this order, at the start of
 * a party member's command:
 *   - a dead member and an item that revives in the inventory: that item on the member
 *   - a member below 40 percent of its hit points: a healing ether the unit can cast on it,
 *     or else a healing item
 *   - a unit below 25 percent with nothing to heal it: guard
 *   - when the unit's attacks twice in a row left the target's hit points as they were (an
 *     armoured enemy, a protection, an enemy out of reach): an ether that can reach it
 *   - otherwise attack the living enemy with the fewest hit points. A character with a Tech
 *     Attack on a three-button command uses it with 6 action points, and with 4 attacks once
 *     and ends the command to carry 2 points to the next turn; else Square twice and Circle
 *     when points are left. A refused button is followed by Triangle, Circle, the next target
 *     and finally the end of the command (guard at the root of the input).
 * It never escapes and never boosts. Outside a party member's command it leaves the pad to the
 * input recording (the messages and the settlement screen read the recording). While the
 * battle's scripts drive the virtual pad (dataVPadModeSet: a tutorial's messages) the pilot
 * waits and leaves the pad to the recording. Every choice is a
 * function of the battle's state and the frame count, so a run is as deterministic as without
 * the pilot. Each plan is noted in the battle log of the run report (X1_BATTLE_NOTE_PILOT).
 */
struct BattleUnit;

/* Plans of X1_BATTLE_NOTE_PILOT. */
enum {
    X1_BATTLE_PILOT_ATTACK = 1, /* id: the unit's first Tech Attack (0: none), target: the enemy's character id */
    X1_BATTLE_PILOT_ETHER = 2,  /* id: the ether, target: the member's character id */
    X1_BATTLE_PILOT_ITEM = 3,   /* id: the item, target: the member's character id */
    X1_BATTLE_PILOT_GUARD = 4,
    X1_BATTLE_PILOT_GIVE_UP = 5, /* a menu plan took too long: back out and attack */
};

/* On or off for the battles that follow (the battle entry sets it). */
void x1_battle_pilot_enable(int on);
int x1_battle_pilot_enabled(void);
/* Once per battle frame, before the battle's sequencer (after the pad was read): chooses this
 * frame's buttons when the battle asked for a command in the frame before. */
void x1_battle_pilot_frame(void);
/* The battle asks the party unit for its command this frame, in input state tgtSelect. */
void x1_battle_pilot_turn(struct BattleUnit *unit, int tgtSelect);

#endif
