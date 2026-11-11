#ifndef INCLUDE_MAIN_DATA_H
#define INCLUDE_MAIN_DATA_H

#include "shared.h"

/* Inventory categories: the first argument of dataBoxInc/dataBoxChk/dataBoxDec. */
#define ITEM_CATEGORY_ITEM 0
#define ITEM_CATEGORY_WEAPON 1
#define ITEM_CATEGORY_BULLET 2
#define ITEM_CATEGORY_ACCESSORY 3
#define ITEM_CATEGORY_EVENT 10 /* event items: names come from EvtItemTbl */

/* Each category keeps DATA_BOX_SLOTS quantities of at most DATA_BOX_QUANTITY_MAX. */
#define DATA_BOX_SLOTS 255
#define DATA_BOX_QUANTITY_MAX 99

/* Money: dataMoneyBoxInc caps the purse at MONEY_BOX_MAX and reports a total
 * of MONEY_BOX_LIMIT or more as failure. */
#define MONEY_BOX_LIMIT 1000000000ULL
#define MONEY_BOX_MAX 999999999

/* Functions and data used by other translation units. */
extern int x1_dataBoxInc(int category, int id);
int x1_dataMoneyBoxInc(int amount);
extern int x1_dataBoxChk(int category, int id);
int x1_dataItmBoxChk(int id);
int x1_dataItmBoxInc(int id);
void x1_dataItmBoxDec(int id);
int x1_dataWpnBoxChk(int weapon_id);
void x1_dataWpnBoxInc(int weapon_id);
void x1_dataWpnBoxDec(int weapon_id);
int x1_dataBltBoxChk(int bullet_id);
void x1_dataBltBoxInc(int bullet_id);
void x1_dataBltBoxDec(int bullet_id);
int x1_dataAccBoxChk(int accessory_id);
/* The two return dataBoxInc's result: the original's bodies end in a jump to dataBoxInc, and the
 * casino's prize exchange tests the value that leaves. */
int x1_dataAccBoxInc(int accessory_id);
void x1_dataAccBoxDec(int accessory_id);
int x1_dataEvtBoxChk(int event_id);
int x1_dataEvtBoxInc(int event_id);
void x1_dataEvtBoxDec(int event_id);
int x1_dataBoxDec(int category, int id);
int x1_dataMoneyBoxChk(void);
int x1_dataMoneyBoxDec(int amount);

#endif /* INCLUDE_MAIN_DATA_H */
