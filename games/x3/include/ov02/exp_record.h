/* header_harvest: hand-maintained (the functions of ov02/exp_record). */
#ifndef INCLUDE_OV02_EXP_RECORD_H
#define INCLUDE_OV02_EXP_RECORD_H

#include "main/battle_shared.h"
#include "ov02/robo.h"
#include "shared.h"
#include "ov02/unit_tbl.h"
#include "ov02/battle_data_records.h"

/* Growth records of the party: learned ethers (slot flags), tech attacks (item flags), skills (flag bits) and special
 * attacks (action keys) of each character, skill points, levels and stat growth. */
void x3_expRecordsInit(void);
ExpRecord *x3_expRecordGet(s32 recordNumber);
s32 x3_etherLearn(s32 recordNumber, s32 flagNumber);
s32 x3_etherIsLearned(s32 recordNumber, s32 flagNumber);
s32 x3_skillIsLearned(s32 recordNumber, s32 flagNumber);
s32 x3_techAttackIsLearned(s32 recordNumber, s32 slotNumber);
s32 x3_techAttackLearn(s32 recordNumber, s32 itemId);
s32 x3_specialAttackLearn(s32 recordNumber, s32 ownerSlot);
s32 x3_specialAttackIsLearned(s32 recordNumber, s32 ownerSlot);
void x3_specialAttackUseCountIncrement(s32 recordNumber, s32 key);
/* Level of a use count or kill tally (thresholds 6, 15, 27, ...). */
s32 x3_levelFromTally(s32 expPoints);
s32 x3_slotLevelGet(s32 slotNumber);
s32 x3_specialAttackLevelGet(s32 recordNumber, s32 key);
s32 x3_expAdd(s32 key, s32 gain);
void x3_growthApply(s32 key);
/* Adds skill points (ExpRecord.expPoints). */
void x3_skillPointsAdd(s32 recordNumber, s32 pointsDelta);
s32 x3_battleSlotAmountGet(BattleUnit *attacker, BattleUnit *unit, s32 slotNumber, s32 kind);
s32 x3_skillLearn(s32 recordNumber, s32 flagNumber);
void x3_battleSlotApply(BattleUnit *attacker, BattleUnit *unit, s32 slotNumber);
s32 x3_battleGetRecordClass(BattleUnit *unit, BattleUnit *target, s32 slotNumber);
LearnGroupEntry *x3_groupEntryApply(s32 key, s32 groupNumber);

#endif /* INCLUDE_OV02_EXP_RECORD_H */
