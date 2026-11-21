#ifndef INCLUDE_MAIN_BATTLE_RESULT_H
#define INCLUDE_MAIN_BATTLE_RESULT_H

/* Functions of src/main/battle_result.c that other files call. */

/* Label texts of the battle result and choice menus (8-byte .sdata strings, declared without a size so that
 * their users address them as externs, not as gp-relative small data). */
extern char x2_statusLabelText[];
extern char x2_wEtherLabelText[];
extern char x2_specialLabelText[];
extern char x2_doubleLabelText[];
extern char x2_emptyLabelText[];
/* "EXPLANATION", the last style text of the choice menus (choice_menu.c textStyleTable). */
extern char x2_explanationLabelText[];

/* Runs the battle result scene. Both callers pass 0 in mode; the body does not read it. */
void x2_battleResultScene(int mode);

#endif /* INCLUDE_MAIN_BATTLE_RESULT_H */
