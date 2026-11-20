/* The file system the game's file layer reads from, and which of the game's discs it holds. */
#ifndef X2_FILES_H
#define X2_FILES_H

#include "zohar/zfs.h"

/* Gives the game the virtual file system to read from. Called at start, before any game
 * code reads a file, and with null before the file system is destroyed. */
void x2_files_set_system(ZfsSystem *fs);
/* The file system given with x2_files_set_system, or null. */
ZfsSystem *x2_files_system(void);

/* Looks for the converted discs among the mounted packs and selects what the file system
 * shows: the files of both discs when both are there, or those of the only one. A disc is
 * there when its pack holds the mark the converter writes into it (".disc1", ".disc2"). */
void x2_files_refresh_discs(void);
/* The converted discs found: bit 0 for disc 1, bit 1 for disc 2. */
int x2_files_discs(void);

#endif
