/*
 * TU-local declarations of main/tu117 (src/main/game_pause_disp.c).
 */

#ifndef SRC_MAIN_GAME_PAUSE_DISP_H
#define SRC_MAIN_GAME_PAUSE_DISP_H
#include "main/game.h"
#include "main/game_pause_disp.h"
#include "main/game_snap_shot.h"
#include "main/xgl_font.h"
#include "main/xgl_render.h"

extern void x1_GamePauseDispCf(void);
extern int x1_GameSnapShotSave(int quality, unsigned char *x1_image);

#endif /* SRC_MAIN_GAME_PAUSE_DISP_H */
