#ifndef INCLUDE_OV01_MENU_ICON_LIST_H
#define INCLUDE_OV01_MENU_ICON_LIST_H

/* Functions of src/ov01/menu_icon_list.c that other files call. */

struct BattleUnit;

void x2_menuIconListClose(void);
void x2_menuIconListNew(void);
void x2_menuIconListAppend(struct BattleUnit *unit);
void x2_menuIconListShow(struct BattleUnit *unit);

#endif /* INCLUDE_OV01_MENU_ICON_LIST_H */
