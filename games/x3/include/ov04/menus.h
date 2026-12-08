/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_OV04_MENUS_H
#define INCLUDE_OV04_MENUS_H

#include "shared.h"

/* Functions of ov04/menus.c that other OV04 files call. */
void x3_editorMenuOpen(void);
void x3_menuCursorInit(s16 mode);
s32 x3_buttonHistoryMatches(const char *code);
void x3_buttonHistoryPush(s16 button);
void x3_editorToolsMenuOpen(void);
void x3_buttonHistoryClear(void);

void x3_editorHelpOpen(void);

s16 x3_menuCursorUpdate(s16 x, s16 y, s16 step, s16 count, signed char wrap);

void x3_stageGroupMenuOpen(s16 screenMode);
void x3_optionMenuOpen(s16 screenMode);
void x3_stageReadyOpen(void);

extern const char x3_gStageMenuRowPrefix[8];
extern const char x3_gStageEmptyText[8];
extern char x3_gStageMenuTexts[10][32];

void x3_stageMenuOpen(s16 screenMode, s16 group);
void x3_savedMenuCursorsClear(void);
void x3_stageGroupMenuUpdate(void);
void x3_stageMenuUpdate(void);
void x3_pauseMenuUpdate(void);
void x3_stageReadyUpdate(void);
void x3_stageStartMenuUpdate(void);
void x3_resultMenuUpdate(void);
void x3_optionMenuUpdate(void);
void x3_editorMenuUpdate(void);
void x3_editorToolsMenuUpdate(void);
void x3_boardPasswordUpdate(void);
void x3_editorNoticeUpdate(void);
void x3_boardTitleInputUpdate(void);
void x3_editorHelpUpdate(void);
void x3_helpPagesUpdate(void);
void x3_screenContinueOnButton(void);
void x3_pauseMenuOpen(void);
void x3_stageStartMenuOpen(void);
void x3_resultMenuOpen(void);

#endif
