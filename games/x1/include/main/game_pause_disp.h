#ifndef INCLUDE_MAIN_GAME_PAUSE_DISP_H
#define INCLUDE_MAIN_GAME_PAUSE_DISP_H

#include "shared.h"

/* Functions and data used by other translation units. */
extern void x1_PauseMenu(void);
extern void x1_GamePauseDispBG(void);
void x1_GamePauseDispEvent(void);
/* PORT: keeps the picture under a pause screen that is about to be drawn, and draws the screen
 * again while it stands when the button symbols shown change. */
void x1_GamePauseDispKeep(void);
void x1_GamePauseDispFollow(void);

#endif /* INCLUDE_MAIN_GAME_PAUSE_DISP_H */
