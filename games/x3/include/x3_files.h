/* The file system the game's file layer reads from, and which of the game's discs it holds. */
#ifndef X3_FILES_H
#define X3_FILES_H

#include "zohar/zfs.h"

/* Gives the game the virtual file system to read from. Called at start, before any game
 * code reads a file, and with null before the file system is destroyed. */
void x3_files_set_system(ZfsSystem *fs);
/* The file system given with x3_files_set_system, or null. */
ZfsSystem *x3_files_system(void);

/* Looks for the converted discs among the mounted packs and selects what the file system
 * shows: the files of both discs when both are there, or those of the only one. A disc is
 * there when its pack holds the mark the converter writes into it (".disc1", ".disc2"). */
void x3_files_refresh_discs(void);
/* Gives the file layer the program's means to look again for the packs of the discs and to say
 * that a disc is waited for (ZGameRunArgs.look_for_discs and wait_for_disc, with the user pointer
 * the program gave). Called at start with the run's arguments, with null functions for none. */
void x3_files_set_disc_service(unsigned (*look)(void *user), void (*wait)(void *user, int disc), void *user);
/* For the screen that waits for a disc that is not converted: asks the program to look again for
 * its pack, and takes the discs found into account (x3_files_refresh_discs). Cheap to call every
 * frame: the program looks about once a second. */
void x3_files_look_for_discs(void);
/* Says which disc the screen waits for (1 or 2), or 0 when it does not wait. The program shows how
 * to make the disc ready over the screen. */
void x3_files_wait_for_disc(int disc);
/* The converted discs found: bit 0 for disc 1, bit 1 for disc 2. */
int x3_files_discs(void);

#endif
