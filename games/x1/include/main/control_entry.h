#ifndef INCLUDE_MAIN_CONTROL_ENTRY_H
#define INCLUDE_MAIN_CONTROL_ENTRY_H

#include "shared.h"

/* Size of the work area that WorkEnd hands out: the original's range from 0x00A80000 to the
 * first packet buffer at 0x00C00000. */
#define WORK_AREA_SIZE 0x180000

/* The bump pointer of the work area. Loaders read their data there and move it on, and
 * several readers use the memory behind it as scratch space without moving it. */
extern u8 *x1_WorkEnd;

/* Functions and data used by other translation units. */
extern int x1_main_param_argc;
extern char **x1_main_param_argv;

/* The program's entry: stores the start-up options, initialises the system and runs the
 * system threads until the game asks to exit. The session calls it once. */
int x1_main(int argc, char **argv);
/* Initialises the game's system modules in the original order. Called by x1_main. A
 * session that starts the threads itself calls it before x1_xglThreadInitial. */
void x1_InitializeSystem(void);
/* The entry of the control thread (see main/xgl_thread.c). */
void x1_ControlEntry(void *argument);

#endif /* INCLUDE_MAIN_CONTROL_ENTRY_H */
