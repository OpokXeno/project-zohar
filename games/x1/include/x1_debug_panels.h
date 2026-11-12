/* The panels of the debug overlay that show the state of the game: the script machine, the
 * sound voices, the flags and events and the resource table. They read the game and change
 * nothing, except the script debugger's switches. */
#ifndef X1_DEBUG_PANELS_H
#define X1_DEBUG_PANELS_H

/* Adds the panels to the debug content registry (zohar/zdbg_content.h). */
void x1_debug_panels_register(void);

#endif
