/* The battle tools of the port: the game arguments that start and change a battle, and the places
 * in the battle's code where the tools take part (every one a single call with a comment).
 *
 * The arguments, given as battle=SET,KEY=VALUE... or as arguments of their own:
 *   pilot=1            the battle pilot plays the party through the pad (x2_battle_pilot.h)
 *   turns=N            end the program when N turns (both sides together) are done
 *   party=A+B+C        the characters of the battle's party: character numbers 1 to 10, 0 for an empty
 *                      place, as the original's BATTLE CONFIG rows PLAYER1 to PLAYER3 set them
 *   level=N            every party member that is below level N is raised to N (the experience calls
 *                      of the battle's result), with hit points and energy restored
 *   invincible=party|enemy|both|off
 *                      the hit points of those units do not fall (the original's PL MUTEKI and
 *                      EN MUTEKI rows)
 *   ichigeki=1|0       the party's hits take the hit points of the enemy they hit (PL ICHIGEKI)
 *   defeat=1|0         a hit on a party member takes all its hit points, so that the party loses and the game
 *                      over screen follows (no key of the original's battle tests does this)
 *   stock=1|0          the boost stock is full at all times (STOCK MUGEN)
 *   learn=1|0          the party knows every skill, pair attack and has every item (LEARN ALL)
 *   quit=1|0           end the program when the battle is over and the field has the control again
 * The report of a run (--report) has the battle's section (x2_battle_report.h) for any battle. */
#ifndef X2_BATTLE_TOOLS_H
#define X2_BATTLE_TOOLS_H

#include "zohar/zbase.h"

ZOHAR_EXTERN_C_BEGIN

struct BattleUnit;

/* Reads one KEY=VALUE of the list above. Returns 1 when the key is one of the tools' (a bad value
 * is logged and ignored), 0 when it is not. */
int x2_battle_tools_read(const char *key, const char *value);
/* The same for a whole argument, "KEY=VALUE". */
int x2_battle_tools_read_argument(const char *argument);
/* Reads the keys after the set number of battle=SET,KEY=VALUE,...: text is what follows the first
 * comma. Returns 0 when a key is not understood (it is logged). */
int x2_battle_tools_read_list(const char *text);

/* The hooks of the battle code. */

/* The scene of a battle begins (x2_ov01SceneEnter): applies the party and the levels, starts the
 * report's battle section. */
void x2_battle_tools_begin(void);
/* The scene ends (x2_ov01SceneEnd): the battle's status is final. */
void x2_battle_tools_end(void);
/* Once per frame of the battle scene's loop. */
void x2_battle_tools_frame(void);
/* A unit entered the battle (x2_unitCreateSide). */
void x2_battle_tools_unit(struct BattleUnit *unit, int side);
/* The hit points of a unit moved from before to after (x2_calcHp): returns the value the unit keeps, which is
 * after unless a switch holds the hit points or takes them all. */
int x2_battle_tools_hp(struct BattleUnit *unit, int before, int after);
/* The program's turn, once per frame: ends the program for quit=1. */
void x2_battle_tools_main_turn(void);

/* The switches, for the tester's actions and tests. */
enum { X2_INVINCIBLE_NONE, X2_INVINCIBLE_PARTY, X2_INVINCIBLE_ENEMY, X2_INVINCIBLE_BOTH };
void x2_battle_tools_set_invincible(int who);
int x2_battle_tools_invincible(void);
void x2_battle_tools_set_ichigeki(int on);
int x2_battle_tools_ichigeki(void);
void x2_battle_tools_set_defeat(int on);
int x2_battle_tools_defeat(void);
void x2_battle_tools_set_stock(int on);
int x2_battle_tools_stock(void);
/* Raises party member id (1 to 15) to level: the experience calls of the battle's result step the level up
 * with its growth, then the member's hit points and energy are restored. A member above level is not
 * lowered. Returns the level the member has, or -1 for an id that has no battle slot. */
int x2_battle_tools_raise_member(int id, int level);
/* The party, the level and the learning of the next battle's start, as the battle= keys party, level and learn give
 * them: party is "A+B+C" (member ids, 0 for an empty place; null or empty keeps the party), level 0 keeps the levels,
 * learn gives the party every skill, pair attack and item. For the tester's action; the values hold for the next
 * battle only if set again. Returns 0 for a party that is not understood (nothing of it is applied). */
int x2_battle_tools_set_start(const char *party, int level, int learn);
/* True while a battle's scene runs. */
int x2_battle_tools_in_battle(void);
/* True from the battle's end until the field has the control again (the result screens). */
int x2_battle_tools_after_battle(void);

ZOHAR_EXTERN_C_END

#endif
