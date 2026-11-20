#ifndef INCLUDE_MAIN_CONTROL_ENTRY_H
#define INCLUDE_MAIN_CONTROL_ENTRY_H

#include "shared.h"

/* Data and functions of src/main/control_entry.c that other files use. */

/* The end of the work heap: InitializeSystem sets it to the start of the heap and the carving
 * code (sound driver, LAN, resource loaders) advances it. */
extern u8 *x2_WorkEnd;
/* What the title screen returns to the entry point: nothing was chosen and the title runs
 * again, the logo slides (in the title's overlay), or the play session (in overlay 1). */
enum { TITLE_SELECT_NONE = 0, TITLE_SELECT_LOGO_SLIDES = 1, TITLE_SELECT_GAME = 2 };

/* The game's entry point, which the port's session calls on the game's thread. */
int x2_main(int argc, char **argv);
/* Bytes of the work area in use. */
size_t x2_work_area_used(void);

/* Nonzero while the uwamono (map object) drawing is switched off. */
extern signed char x2_uwamonoDrawDisabled;

#endif /* INCLUDE_MAIN_CONTROL_ENTRY_H */
