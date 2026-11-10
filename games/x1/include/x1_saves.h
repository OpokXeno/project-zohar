/* The save store that the game's memory card module (main/xgl_mc.c) reads and writes. */
#ifndef X1_SAVES_H
#define X1_SAVES_H

#include "zohar/zsv.h"

/* The store, opened on first use in the folder x1/saves of the user's data with one slot for
 * each of the game's 99 save slots. Null when the folder cannot be used: the game then sees
 * no memory card. */
ZsvStore *x1_saves_store(void);
/* Makes the module use this store instead, for tests. The caller keeps and closes it. Null
 * returns to the store of the user's data. */
void x1_saves_set_store(ZsvStore *store);

#endif
