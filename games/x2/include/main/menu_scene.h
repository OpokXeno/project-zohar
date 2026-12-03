#ifndef INCLUDE_MAIN_MENU_SCENE_H
#define INCLUDE_MAIN_MENU_SCENE_H

#include "main/cursor_buffer.h"

/* Functions of src/main/menu_scene.c that other files call. */

/* The config screen's button index of each caption setting (8 bytes, declared without a size). */
extern signed char x2_menuConfigButtonIndexTable[];

void x2_menuSceneReset(void);
int x2_menuSceneRunLoop(void);
/* PORT: the main menu's options page opened from the title, until cross closes it. */
void x2_menuConfigTitleRun(void);
void x2_menuSceneRunKeyCheck(void);
int x2_menuSceneRunSplit(void);
void x2_menuSkillModelReset(void);
void x2_menuSkillModelTailReset(void);
void x2_menuSkillModelReadDone(int key);
void x2_menuUmnImageDecode(u8 sequenceIndex);
void x2_cursorBufferTablesInit(void);
void x2_cursorBuffersRewind(void);
void x2_cursorBufferSetOrInit(ListCursor *buffer, int capacity, int unit_size, int mode_flags);

/* ov01 battle functions (src/ov01/calc.c) that this file calls. */
int x2_calcUseItemMenu(int key, int value);
int x2_calcSkillEquipOrg(int first, int index, int dispatch_value);
int x2_calcAccEquipOrg(int battle, int slot, int value);
int x2_slotPairSet(int value);
int x2_slotPairTest(int value);

#endif /* INCLUDE_MAIN_MENU_SCENE_H */
