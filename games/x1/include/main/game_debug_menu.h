#ifndef INCLUDE_MAIN_GAME_DEBUG_MENU_H
#define INCLUDE_MAIN_GAME_DEBUG_MENU_H

#include "shared.h"

/* Functions and data used by other translation units. */
extern int x1_DebugMenuResourceSizeAdd;
/* The debug menu of the field loop (game mode 8). */
void x1_GameDebugMenu(void);
/* Called by the field mode each frame. With the port's debug option it opens the debug menu
 * (SELECT) or the script debug menu (R3) and returns 1, otherwise it returns 0. */
int x1_GameDebugEntry(void);

#endif /* INCLUDE_MAIN_GAME_DEBUG_MENU_H */
