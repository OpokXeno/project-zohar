#ifndef INCLUDE_OV01_MENU_COMBO_PANEL_H
#define INCLUDE_OV01_MENU_COMBO_PANEL_H

/* Functions of src/ov01/menu_combo_panel.c that other files call. */

struct BattleUnit;
struct MenuState;

/* Binds the unit to the timed sequence (or arms its tick, below MENU_TIMED_SEQ_MIN_HITS hits); called by
 * dataTargetShow (battle_init.c). */
void x2_menuComboPanelShow(struct BattleUnit *unit);
void x2_menuComboPanelArmTick(void);
void x2_menuComboPanelNew(void);
void x2_menuComboPanelStart(struct BattleUnit *unit);
/* Draws a timed panel while it has an owner: the title from menuTimedTitleTable, then the combo count. Also the draw
 * of the extra panels menuComboPanelExtraNew makes. */
void x2_menuComboPanelDraw(struct MenuState *sequence);
/* The timed sequence panel menuComboPanelNew makes. */
extern struct MenuState *x2_menuTimedSeqPanel;

#endif /* INCLUDE_OV01_MENU_COMBO_PANEL_H */
