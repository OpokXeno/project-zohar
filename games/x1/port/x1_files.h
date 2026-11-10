/* The file system the game's file layer reads from, and the hooks that layer calls. */
#ifndef X1_FILES_H
#define X1_FILES_H

#include "zohar/zfs.h"

/* Gives the game the virtual file system to read from. Called at start, before any game
 * code reads a file, and with null before the file system is destroyed. */
void x1_files_set_system(ZfsSystem *fs);
/* The file system given with x1_files_set_system, or null. */
ZfsSystem *x1_files_system(void);

/* Makes an overlay current. Defined by the overlay module of the port. */
void x1_overlay_load(int overlay);

#endif
