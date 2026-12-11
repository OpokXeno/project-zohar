/* The battle tools of the port: the game arguments that start and change a battle, the hooks in the battle's code
 * where the tools take part (every one a single call with a comment that starts "PORT:"), and the battle panel and
 * actions of the debug overlay.
 *
 * The game argument battle=N[,KEY=VALUE...] asks for the enemy formation N (1 to 400, the formation table of the battle
 * data file, BlockEntry). The first time the field gives the player control, the tools request the battle as the
 * place scripts' native encount does (battleRequestSet with the formation's enemy ids), and the field loop enters it
 * (gameRequestScriptedBattle). The battle picks its formation by itself among those whose lead enemy and enemies the
 * request names (formationPickEntry), so the report says which formation it took.
 *
 * The keys, given after the number or as arguments of their own:
 *   pilot=1            the battle pilot plays the party through the pad (x3_battle_pilot.h)
 *   turns=N            end the program when N turns (both sides together) are done
 *   party=A+B+C        the members of the party (characters 1 to 10, or E.S. units 13 to 16, 0 for an empty slot)
 *   level=N            raise every party member to level N (1 to 99) before the battle starts
 *   invincible=party|enemy|both|off
 *                      the hit points of those units do not fall
 *   ichigeki=1|0       the party's hits take all the hit points of the enemy they hit
 *   defeat=1|0         an enemy's hit on a party member takes all its hit points, so that the party loses
 *   stock=1|0          the party's Boost stock is full at all times
 *   learn=1|0          unlock every skill board node, level-up ether, tech, special attack, skill and consumable item
 *   quit=1|0           end the program when the battle is over and the field has the control again (or the session
 *                      went back to the title after a defeat)
 *
 * The report of a run (--report) has the battle's section (x3_battle_report.h) for any battle, also one the game
 * started by itself. The E.S. battles (roboBattleMainLoop) have their own loop and are not hooked: they get no section
 * and the pilot does not play them. */
#ifndef X3_BATTLE_TOOLS_H
#define X3_BATTLE_TOOLS_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

struct BattleUnit;

/* Reads one KEY=VALUE of the list above. Returns 1 when the key is one of the tools' (a bad value is logged and
 * ignored), 0 when it is not. */
int x3_battle_tools_read(const char *key, const char *value);
/* The same for a whole argument, "KEY=VALUE". */
int x3_battle_tools_read_argument(const char *argument);
/* Reads KEY=VALUE,... (the text after the formation number of battle=). Returns 0 when a key is not understood (it is
 * logged). */
int x3_battle_tools_read_list(const char *text);
/* Reads the text after battle=: N[,KEY=VALUE...]. Returns 0 for a text that is not that (nothing is asked then). */
int x3_battle_tools_read_battle(const char *text);
/* Whether the place that runs has a battle map (its script called setBattleMap), and so a battle script: a battle
 * requested in a place without one would never start. */
int x3_battle_tools_place_has_map(void);
/* Whether the battle would find a formation for a request that names count enemies, the lead first (the rule of
 * formationPickEntry): one of the place's battle map or of none. A request that fits none gives a battle with the
 * lead enemy alone, which the map's battle script has no model for. */
int x3_battle_tools_request_fits(int count, const int *ids);
/* The formation battle= asked for and has not started yet, 0 for none. */
int x3_battle_tools_battle_pending(void);
/* Requests the battle with formation (1 to 400) now, as the native encount does: for an action at the game's gate
 * (a field with the player in control). Writes one sentence into why when it cannot and returns 0, else 1. pilot, quit
 * and the switches stay as they are. */
int x3_battle_tools_request(int formation, char *why, size_t size);

/* The hooks of the game's code. */

/* A character battle's scene is set up and its formation picked (battleRequestRun, after formationPickEntry). */
void x3_battle_tools_begin(void);
/* The scene's loop has ended (battleRequestRun, after sceneStartSubsystem): the advance status is final. */
void x3_battle_tools_end(void);
/* Once per frame of the battle scene's loop (battleSceneLoop). */
void x3_battle_tools_frame(void);
/* A unit entered the battle (unitCreate). side 0 is the party, 1 the enemies. */
void x3_battle_tools_unit(struct BattleUnit *unit, int side);
/* A unit's turn begins (advanceNextUnit). */
void x3_battle_tools_turn(struct BattleUnit *unit, int round);
/* A unit's turn is over, its commands carried out (contextFinishAdvance, after unitStatTurn). */
void x3_battle_tools_turn_end(struct BattleUnit *unit);
/* A command goes into a unit's queue (actionCommandQueueAdd): kind is BattleCommand.kind. */
void x3_battle_tools_command(struct BattleUnit *unit, int kind, int argument);
/* A hit is paid around calcHpDmg (calcHitDmg): kind is the low byte of the target's kind word, result the amount. */
void x3_battle_tools_hit_begin(struct BattleUnit *attacker, struct BattleUnit *target, int kind, int result);
void x3_battle_tools_hit_end(void);
/* The hit points of a unit move from before to after (calcHp): returns the value the unit keeps, which is after unless
 * a switch holds the hit points or takes them all. */
int x3_battle_tools_hp(struct BattleUnit *unit, int before, int after);
/* An effect of a unit starts (unitSpawnSef): key is category << 12 | event. */
void x3_battle_tools_effect(int key);
/* The program's turn, on logic-frame ticks (x3_module.c main_turn): decides whether the battle of battle= is due,
 * notes the levels the battle gave and ends the program for quit=1. */
void x3_battle_tools_main_turn(void);
/* Starts the battle that x3_battle_tools_main_turn decided was due, on the boundary of the next logic frame
 * (x3_xglStepRoundTick), after the subframes of the current logic frame finish. */
void x3_battle_tools_battle_start(void);

/* The battle panel and actions (x3.battle_units, x3.battle_win, x3.battle_lose, x3.battle_set_hp,
 * x3.battle_switches). Called by x3_debug_register. */
void x3_battle_tools_register(void);

/* The switches, for the tester's actions and the tests. */
enum { X3_INVINCIBLE_NONE, X3_INVINCIBLE_PARTY, X3_INVINCIBLE_ENEMY, X3_INVINCIBLE_BOTH };
void x3_battle_tools_set_invincible(int who);
int x3_battle_tools_invincible(void);
void x3_battle_tools_set_ichigeki(int on);
int x3_battle_tools_ichigeki(void);
void x3_battle_tools_set_defeat(int on);
int x3_battle_tools_defeat(void);
void x3_battle_tools_set_stock(int on);
int x3_battle_tools_stock(void);
/* The turn limit of turns=, 0 for none. */
int x3_battle_tools_turn_limit(void);
/* The level of level= (0 for none) and the learn= switch. */
int x3_battle_tools_level(void);
int x3_battle_tools_learn(void);
/* Raises a member (1..10 or 13..16) to level through expAdd and groupEntryApply and restores HP/EP to the new maxima.
 * Returns the level reached, or -1 if the member id is invalid. */
int x3_battle_tools_raise_member(int id, int level);
/* Sets the party, level and learn options for the next battle. Returns 0 when party is malformed. */
int x3_battle_tools_set_start(const char *party, int level, int learn);

/* Ends the battle that runs: the hit points of every living unit of the losing side go to 0 through the game's calcHp.
 * The game's own steps do the rest after the next command (battleExecDead takes the units out, advanceCheckResult
 * gives the result), so a party member whose command menu is open has to act first. Writes one sentence into out and
 * returns 0 when no battle runs. */
int x3_battle_tools_finish(int party_wins, char *out, size_t size);
/* Sets the hit points of the unit in slot (0 to 2 the party, 3 to 7 the enemies) to hp, clamped to its maximum. A unit
 * set to 0 is taken out by the game's defeat step. Returns 0 with a sentence in out when there is no such unit. */
int x3_battle_tools_set_hp(int slot, int hp, char *out, size_t size);
/* The number of a unit in the battle's report (x3_battle_report.h): its place among the units the battle has had,
 * -1 for none. */
int x3_battle_tools_unit_number(const struct BattleUnit *unit);
/* The unit in a slot of the unit table (0 to 2 the party, 3 to 7 the enemies), or null. */
struct BattleUnit *x3_battle_tools_unit_at(int slot);

/* True while a battle's scene runs. */
int x3_battle_tools_in_battle(void);
/* True from the battle's end until the field has the control again (the result screen). */
int x3_battle_tools_after_battle(void);
/* True when the field gives the player control: a place is loaded, no battle or place change is asked and the player's
 * unit takes the pad. */
int x3_battle_tools_field_in_control(void);

#ifdef __cplusplus
}
#endif

#endif
