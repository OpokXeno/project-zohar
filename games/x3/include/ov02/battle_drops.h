/* header_harvest: hand-maintained (the functions of ov02/battle_drops). */
#ifndef INCLUDE_OV02_BATTLE_DROPS_H
#define INCLUDE_OV02_BATTLE_DROPS_H

#include "shared.h"
#include "ov02/unit_tbl.h"

/* The result record of the battle: the rewards collected so far (experience, skill points, items) and the Finish Strike
 * shares (a bonus part of experience, skill points and money). */
typedef struct BattleSpoils {
    s32 exp;                /* +0x00 */
    s32 skillPoints;        /* +0x04 */
    s32 moneyEarned;        /* +0x08: money (G) earned */
    s32 itemCategories[10]; /* +0x0C: the inventory category plus one of each dropped item (0: none) */
    s32 itemNumbers[10];    /* +0x34: the item id that goes with the category above, not a count */
    s32 itemCount;          /* +0x5C */
    s32 bonusExp;
    s32 bonusSkillPoints;
    s32 bonusMoney;
} BattleSpoils;

void x3_battleSpoilsReset(void);
void x3_unitRollDrops(BattleUnit *unit);
BattleSpoils *x3_battleSpoilsGet(void);

#endif /* INCLUDE_OV02_BATTLE_DROPS_H */
