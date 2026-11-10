/*
 * Declarations local to src/main/srs.c.
 */

#ifndef SRC_MAIN_SRS_H
#define SRC_MAIN_SRS_H
#include "main/srs.h"

short x1_srsEftNo2WeaponID(int effectNo);
short x1_srsGetBossWaitEftNo(int effectNo);
void x1_sresLoadBattleData(SrsBattlePrm *battlePrm);
static int fileLoad(void *buffer, const char *name, int mode);

static int srsLoadMode = 0;

static int _nRead;

#endif /* SRC_MAIN_SRS_H */
