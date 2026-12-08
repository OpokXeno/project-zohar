/* The save stores that the game's memory card module (main/xgl_mc_request.c) reads and writes. */
#ifndef X3_SAVES_H
#define X3_SAVES_H

#include "zohar/zsv.h"

/* The game's own store, opened on first use in the folder of the saves of the user's data with
 * one slot for each of the game's 100 save numbers (the screen shows 50). Null when the folder cannot be used: the game
 * then sees no memory card. */
ZsvStore *x3_saves_store(void);
/* The program of the game's data (ZGameRunArgs.program), which keys the saves: data of one program
 * share them, whatever variant of the data. The saves of the program the code follows, SLUS-21389,
 * are in x3/saves; those of another program in x3/saves-<program>, with the program as the data
 * set of the store. Null or "" for the program the code follows. Called before a store opens. */
void x3_saves_set_program(const char *program);
/* The store of Episode II's saves (x2/saves of the user's data, the saves of Episode II's North
 * American program), which the game looks into for a finished game as the original looked at the
 * card. Null when it cannot be opened, and for data of another program than the one the code
 * follows. Nothing is written to it. */
ZsvStore *x3_saves_episode2_store(void);
/* Opens the game's store for the saves of a program (null: the one the code follows), apart from
 * the module's own, for the program's Saves page. The caller closes it. Null when it cannot open. */
ZsvStore *x3_saves_store_open(const char *program);
/* A family of old saves the port has no store for: always null. */
ZsvStore *x3_saves_no_store(void);
/* Makes the module use these stores instead, for tests. The caller keeps and closes them. Null
 * returns to the stores of the user's data. */
void x3_saves_set_stores(ZsvStore *own, ZsvStore *episode2);

#endif
