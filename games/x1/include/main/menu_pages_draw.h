#ifndef INCLUDE_MAIN_MENU_PAGES_DRAW_H
#define INCLUDE_MAIN_MENU_PAGES_DRAW_H

/*
 * The pages of the main menu that draw without their logic (main/step_loop.h). Each returns 1
 * while its page function can run as a draw run: called with x1_StepDrawRun set, it changes no
 * state and draws what the last pass left, the steps of that pass at x1_StepDrawReached.
 */
int x1_TopMenuDrawable(void);
int x1_MenuItemDrawable(void);
int x1_MenuEtherDrawable(void);
int x1_MenuCharactorDrawable(int formation);
int x1_MenuTecDrawable(void);
int x1_MenuSkillDrawable(void);
int x1_MenuAgwsDrawable(void);
int x1_MenuSystemDrawable(void);
/* The tasks of the menu's task lists and the menu models: 1 while every one that is active can
 * be drawn on a draw run. */
int x1_MenuTasksDrawable(void);

#endif /* INCLUDE_MAIN_MENU_PAGES_DRAW_H */
