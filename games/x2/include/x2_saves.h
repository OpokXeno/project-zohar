/* The save stores that the game's memory card module (main/xgl_mc_request.c) reads and writes. */
#ifndef X2_SAVES_H
#define X2_SAVES_H

#include "zohar/zsv.h"

/* The game's own store, opened on first use in the folder x2/saves of the user's data with one
 * slot for each of the game's 100 save numbers. Null when the folder cannot be used: the game
 * then sees no memory card. */
ZsvStore *x2_saves_store(void);
/* The store of Episode I's saves (x1/saves of the user's data), which the game looks into for
 * a finished game as the original looked at the card. Null when it cannot be opened. Nothing
 * is written to it. */
ZsvStore *x2_saves_episode1_store(void);
/* A family of old saves the port has no store for: always null. */
ZsvStore *x2_saves_no_store(void);
/* Makes the module use these stores instead, for tests. The caller keeps and closes them. Null
 * returns to the stores of the user's data. */
void x2_saves_set_stores(ZsvStore *own, ZsvStore *episode1);

#endif
