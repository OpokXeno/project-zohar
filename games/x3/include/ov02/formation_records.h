/* header_harvest: hand-maintained (the functions of ov02/formation_records). */
#ifndef INCLUDE_OV02_FORMATION_RECORDS_H
#define INCLUDE_OV02_FORMATION_RECORDS_H

#include "shared.h"
#include "main/battle_shared.h"

/* Registers the "bat" native module of the battle scripts and resets the music state (the table is the
 * whole battle script interface). */
void x3_batNativesRegister(void);
void x3_battleMapStateReset(void);
void x3_formationTablesInit(void);
void x3_formationBuild(void);
s32 x3_formationEntryGap(s32 entryId);
/* Picks the formation entry of the next enemy of the roboEnemyListBuild loop. */
s32 x3_formationPickEntry(void);
FormationRecord *x3_enemyRecordTableGet(void);
FormationRecord *x3_partyRecordTableGet(void);

#endif /* INCLUDE_OV02_FORMATION_RECORDS_H */
