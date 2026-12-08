/* The tester panels and actions of Episode III's debug overlay that change the party, the items, the play time,
 * the saves and the battles. Each action runs at the field gate (x3_debug_actions.h) through the calls the game
 * makes for the same change:
 *
 *   party_add, party_remove, leader
 *                the script natives ptIn_Load, ptOut_Load and ptSetLeader_Load (partyNatives.c): the roster calls,
 *                then partyResourcesUpdate, which loads the models of the party
 *   level        expAdd with the points that are left to the next level, once per level, and groupEntryApply for
 *                each new level, as the battle's reward does (ov02/battle_scene.c). Levels only rise, as in the game
 *   experience   the same reward with a number of points
 *   skill_points skillPointsAdd, the reward's call, clamped to 0 to 99999 by the game
 *   hp           the HP and EP of a unit's slot (battleEntrySlot), at most the maxima of its stats
 *   play_time    the start time of the save header, which the menus subtract from the clock
 *   save         the save screen as a save terminal opens it (terminalObject.c)
 *   load         the save screen in its load mode, as the debug stage menu opens it, and the placement of the save
 *                as the title's Continue starts it (gameStartSavedPlacement), by a change of place
 *   battle       battleRequestSet, the call of the script native encountBoss: up to three enemies by their unit
 *                keys, the field's next frame starts the battle
 *
 * Panels: x3.tester (the record actions as buttons), x3.members, x3.items, x3.time_save, x3.battle_start. */
#ifndef X3_DEBUG_TESTER_H
#define X3_DEBUG_TESTER_H

/* Declares the panels and the actions. */
void x3_debug_tester_register(void);

/* Whether id is a unit that a roster takes: the characters and guests 1 to 10, the E.S. units 13 to 16. */
int x3_debug_member_valid(int id);

#endif
