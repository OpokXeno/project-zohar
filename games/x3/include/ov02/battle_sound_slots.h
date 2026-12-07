/* header_harvest: hand-maintained (the functions of ov02/battle_sound_slots). */
#ifndef INCLUDE_OV02_BATTLE_SOUND_SLOTS_H
#define INCLUDE_OV02_BATTLE_SOUND_SLOTS_H

#include "ov02/unit_tbl.h"
#include "shared.h"
#include "ov02/calc_hit.h"

void x3_soundSlotTableClear(void);
void x3_soundSlotSystemReset(void);
void x3_soundSlotHandleClear(s32 soundSlot);
void x3_soundSlotSystemInit(void);
s32 x3_soundSlotLoadNext(void);
s32 x3_soundSlotLoadUpdate(void);
void x3_soundSlotStateSet(void *currentValue);
void x3_soundSlotReleaseCurrent(void);
void x3_soundSlotLoadEvent(void *bank);
void x3_soundSlotStopEvent(void);
void x3_soundSlotVoiceStart(s32 soundSlot, s32 idOffset);
void x3_soundSlotVoiceStop(s32 soundSlot, s32 idOffset);
void x3_unitSoundSlotStart(BattleUnit *battleUnit, s32 number);
void x3_soundSlotStartIfFlag(void);
void x3_soundSlotStartPrimary(const char *fileNumber);
s32 x3_soundSlotPrimaryActive(void);
void x3_unitSoundPlayRandom(s32 soundKind);
void x3_soundToggleReset(void);
s32 x3_soundSlotAlternateStart(void);
void x3_seVoiceStartDefaultCall(u32 voice);
void x3_unitSoundPlay(BattleUnit *battleUnit, s32 soundKind);
void x3_unitSoundPlayNamed(BattleUnit *battleUnit, CombatCommand *param);
s32 x3_soundSlotCurrentBankReady(void);
void x3_unitSoundSlotAssign(BattleUnit *battleUnit, void *bank);
void x3_unitSoundSlotRelease(BattleUnit *battleUnit);
void x3_unitSoundStartRecord(BattleUnit *battleUnit, CombatCommand *command);

#endif /* INCLUDE_OV02_BATTLE_SOUND_SLOTS_H */
