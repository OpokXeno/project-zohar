#ifndef INCLUDE_OV01_MENU_H
#define INCLUDE_OV01_MENU_H

#include "shared.h"
#include "ov01/battle_init.h"
#include "ov01/gr_gp_init.h"

/* Functions and data used by other translation units. */
void x1_menuInitBat(void);
void x1_menuOpenBat(BattleUnit *unit);
void x1_menuCloseBat(void);
int x1_menuResultBat(void);
int x1_menuOpenChkBat(void);
void x1_menuOpenEth(BattleUnit *unit);
void x1_menuCloseEth(void);
int x1_menuResultEth(int *ethId);
void x1_menuOpenItm(BattleUnit *unit);
void x1_menuCloseItm(void);
int x1_menuResultItm(int *itmId);
void x1_menuStatDispCreate(void);
void x1_menuStatDispRemove(void);
void x1_menuStatTexTrans(void);
void x1_menuStockStart(void);
void x1_menuStockNext(void);
void x1_menuStockBoost(void);
void x1_menuStockDead(int dead);
void x1_menuTimeSet(int time);
int x1_menuTimeNext(void);
int x1_menuTimeGet(void);
int x1_menuTimeXGet(void);
void x1_menuBoostDisp(int enabled);
void x1_menuCritDispOn(int count);
void x1_menuCritDispOff(void);
void x1_menuMapHSet(int enable);
void x1_menuActCurPut(GrPacket *packet, ObjectTask *x1_cursor, BattleUnit *unit, int frame);
/* A unit's name in its frame: isEnemy 1 reads the enemy names, other values the party's. */
void x1_monsNameDisp(void *packet, BattleUnit *unitTask, int x, int y, int isEnemy);

#endif /* INCLUDE_OV01_MENU_H */
