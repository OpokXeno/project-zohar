#ifndef INCLUDE_MAIN_CREATE_EVT_ITEM_GET_TASK_H
#define INCLUDE_MAIN_CREATE_EVT_ITEM_GET_TASK_H

#include "shared.h"

/* Functions and data used by other translation units. */
/* Event-item IDs index a 0x80-byte formatted name slot. */
extern char x1_EvtItemTbl[255 * 0x80];
extern ItemBoxRecord x1_ItemBoxTbl[601];
extern const char *x1_GetItemName(int category, int id);
extern void x1_MAP_updateUnitItemSymbol(MapUnitRecordItemView *unit);
extern void x1_MAP_updateUnitItemBox(MapUnitRecordItemView *unit);
extern void x1_MAP_drawUnitItemBox(UnitItemBox *box);
char *x1_dataEvtItmNameGet(int index);
void x1_InitItemSymbol(MapUnitRecordItemView *unit);
int x1_HexToStr(int value, char *result);

#endif /* INCLUDE_MAIN_CREATE_EVT_ITEM_GET_TASK_H */
