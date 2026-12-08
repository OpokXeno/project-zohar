/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_ROBO_MENU_H
#define INCLUDE_OV02_ROBO_MENU_H

#include "ov02/robo.h"


void x3_publishEntryRecords(void);
/* Removes the record from the active source table and clears its slot entry. */
void x3_battleSourceRecordRelease(BattleActor *releasedRecord);
/* Starts the battle entry that shows text, without an actor. */
void x3_battleEntryStartDefault(const char *text);
/* Starts the battle entry that shows text; actor (or 0) selects the side. */
void x3_battleEntryStartWithMode(const char *text, BattleActor *actor, int actionFlags);

/* Functions of ov02/robo_menu. */
void x3_battleSourceTableInit(void);
void x3_battleSourceTableInitWithCallback(void);
void x3_battleSourceCallbacksRun(PadRecord *padState);
void x3_battleMessageUpdateFlags(PadRecord *padButtonsRecord);
void x3_entryCancelCurrent(void);
void x3_roboActorStartEntry(BattleActor *actor);
void x3_battleSourceEntryEnd(void);
void x3_publishEntryRecordsAndSync(void);
void x3_entryDrainThenTeardown(void);
s32 x3_battleMenuIsOpen(void);
void x3_entryStopWait(s32 publishEnabled);
void x3_entryTeardown(void);
void x3_notifyOwnerHandle(BattleActor *actor);
void x3_battleUnitSubmitQueuedValue(BattleActor *unused, s32 queuedAmount, s32 queuedValue);
void x3_battleActorDamageNumberSubmit(BattleActor *actor, s32 modeMask, s32 queuedCount, s32 queuedValue, s32 queueSetupRequest, s32 submitRate, s32 serviceLimit);
s32 x3_requestOwnerMode1(BattleActor *actor);
s32 x3_requestOwnerMode4(BattleActor *actor);
void x3_actorOwnerHandleRelease(BattleActor *actor, s32 amount, s32 markMask);
void x3_battleCaptionBoxShow(s32 show);
void x3_battleSlotsAndVoiceClear(void);
void x3_publishEntryRecord(s32 battleUnitSlot);
void x3_battleEntryInfoFromOwner(BattleActor *actor);
void x3_battleEntryInfoFromActor(BattleActor *actor, s32 commandId);
void x3_battleMenuCommandRun(BattleActor *actor, s32 menuMode);
void x3_battleActiveRecordsRebuild(void);
void x3_battleSourceRecordCommitPending(BattleActor *sourceRecord);
void x3_battleSourceMarkUnitSlots(s32 unitSlot);
void x3_battleSourceRecordClearSlots(BattleActor *sourceRecord);
void x3_battleSourceIdListClear(void);
void x3_appendEntryRecord(BattleActor *battleSourceRecord);
void x3_flushRecordList(void);
s32 x3_entryQueueHasItems(void);
void x3_entryQueueFlushDefault(void);
void x3_entryQueueFlushSelected(s32 alternate);
void x3_entryHookNoop(BattleActor *actor, PadRecord *pad);
void x3_battleActionMenuOpen(BattleActor *actor);
void x3_battleActionTextRecordUpdate(BattleActor *actor);
void x3_roboTargetSelectByPad(BattleActor *actor, PadRecord *padRecordBytes);
void x3_battleCommandMenuBuild(BattleActor *commandUnit);
void x3_battleCommandMenuPadStep(BattleActor *actor, PadRecord *padButtonsRecord);
void x3_battleAnimaMenuOpen(BattleActor *actor);
void x3_battleRestartMenuPadStep(BattleActor *actor, PadRecord *padButtonsRecord);
void x3_battleSpecialMenuOpen(BattleActor *actor);
void x3_battleQueueRestartPadStep(BattleActor *actor, PadRecord *padButtonsRecord);
void x3_battleItemMenuOpen(BattleActor *actor);
void x3_battleActionKindPadStep(BattleActor *actor, PadRecord *padRecord);
void x3_entryPublishCurrent(BattleActor *battleUnitHandle);
void x3_battleActionTargetPadStep(BattleActor *actor, PadRecord *padFlagBlock);
void x3_battleStrategyMenuBuild(BattleActor *actor);
void x3_battleStrategyPadStep(BattleActor *actor, PadRecord *padButtonsRecord);
void x3_battleEntryHandlerSelect(s32 index);
void x3_battleResetToSlot(s32 actionSlot);
void x3_startActorEntry(BattleActor *actor);
s32 x3_entryRecordIsMarked(s32 entryNumber);
void x3_setActorState(BattleTextRecordTable *table, s32 listKind);
s32 x3_battleTextRecordAppend(BattleTextRecordTable *recordTable, const char *firstText, const char *secondText, s32 thirdValue, s32 flaggedValue, s32 fallbackValue, s32 usesFlagValue);
void x3_setBattleEntryRecord(BattleTextRecord *textRecords, s32 textRecordIndex, const char *firstText, const char *secondText, s32 thirdValue, s32 flaggedValue, s32 fallbackValue, s32 usesFlagValue);
void x3_battleEntryStateFlush(BattleTextRecordTable *table);
s32 x3_battleTextRecordAppendTemplate(BattleTextRecordTable *recordTable, u32 templateIndex, s32 usesFlagValue);
void x3_setEntryRecordFromTemplate(BattleTextRecord *textRecords, s32 textRecordIndex, u32 templateIndex, s32 usesFlagValue);
void x3_battleUnitSnapshotFill(UnitSnapshot *snapshot, BattleActor *actor);
void x3_actorSetOwnerMode(BattleActor *actor, s32 ownerMode);
s32 x3_battleTargetPickByDirection(u32 direction, s32 startIndex, s32 rangeStart, s32 rangeEnd, s32 fallback);

#endif /* INCLUDE_OV02_ROBO_MENU_H */
