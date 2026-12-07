#ifndef INCLUDE_MAIN_CONTROL_ENTRY_H
#define INCLUDE_MAIN_CONTROL_ENTRY_H

#include "shared.h"

/* Data and functions of src/main/control_entry.c that other files use. */

/* What the title screen (x3_Title) returns to the entry point. The original returned the address
 * of the next screen in the low 24 bits of a word and the number of its overlay in the top byte.
 * The port names each value the title can produce:
 *   TITLE_SELECT_NONE         nothing was chosen, the title runs again (also the cancelled save screen)
 *   TITLE_SELECT_LOGO_SLIDES  the credit pictures in overlay 1. The entry point skips it, as the
 *                             original's did, because overlay 1 is already in memory
 *   TITLE_SELECT_GAME         the play session x3_Game in overlay 2 (New Game, Load Game, and the
 *                             debug stage menu with the boot mode -1)
 *   TITLE_SELECT_DATA_MODE    the Data mode x3_dataModeRun in overlay 2 (third entry)
 *   TITLE_SELECT_UNUSED_SLOT  the word -1 of the unreachable entry value 4. The original would have
 *                             called an address that holds no code. */
enum {
    TITLE_SELECT_NONE = 0,
    TITLE_SELECT_LOGO_SLIDES = 1,
    TITLE_SELECT_GAME = 2,
    TITLE_SELECT_DATA_MODE = 3,
    TITLE_SELECT_UNUSED_SLOT = 4
};

/* The game's entry point, which the port's session calls on the game's thread. Never returns. */
int x3_gameBootAndScreenLoop(int argc, char **argv);
/* Takes the work areas and initialises every module of the system library. */
void x3_InitializeSystem(void);

/* The frame boundary is in src/main/xgl_thread.c (main/xgl_thread.h). The prototype stays here
 * too because many files of the game include this header for it. */
void x3_xglSleep(void);

extern int x3_mainParamArgc;
extern char **x3_mainParamArgv;

#endif /* INCLUDE_MAIN_CONTROL_ENTRY_H */
