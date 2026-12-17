/* The cheats of Episode I (game.x1.cheat.*), each an option of its own (x1_options.h) and off by default. With its
 * option off a function gives back what it was given.
 *
 * The party is every unit of a battle without ACTOR_FLAG_ENEMY, so the A.G.W.S. count too. */
#ifndef X1_CHEATS_H
#define X1_CHEATS_H

#include "ov01/battle_init.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The change of a unit's HP, EP or boost count (calcHp, calcEp, calcBc): 0 for a loss of the party. */
int x1_cheat_hp(const BattleUnit *unit, int delta);
int x1_cheat_ep(const BattleUnit *unit, int delta);
int x1_cheat_boosts(const BattleUnit *unit, int delta);
/* The rate in percent of a critical hit (calcCrit): 100 for the party. */
int x1_cheat_critical(const BattleUnit *unit, int rate);
/* Whether the hit of user on target takes all its HP (calcHitDmg): a hit of the party on an enemy. */
int x1_cheat_one_hit(const BattleUnit *user, const BattleUnit *target);
/* Multiplies what a won battle gives, before the party shares it (calcResult). */
void x1_cheat_rewards(MonsGain *gain);
/* Whether the enemies of the field leave the player alone (Check_Discovery, Check_Encount). */
int x1_cheat_no_encounters(void);

/* Whether any cheat is on. The achievements wait meanwhile (ZGameAchievements.paused). */
int x1_cheat_any(void);

#ifdef __cplusplus
}
#endif

#endif
