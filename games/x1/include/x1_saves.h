/* The save store that the game's memory card module (main/xgl_mc.c) reads and writes. */
#ifndef X1_SAVES_H
#define X1_SAVES_H

#include "zohar/zsv.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The store, opened on first use in the folder of the saves of the user's data with one slot for
 * each of the game's 99 save slots. Null when the folder cannot be used: the game then sees
 * no memory card. */
ZsvStore *x1_saves_store(void);
/* The program of the game's data (ZGameRunArgs.program), which keys the saves: data of one program
 * share them, whatever variant of the data. The saves of the program the code follows, SLUS-20469,
 * are in x1/saves; those of another program in x1/saves-<program>, with the program as the data
 * set of the store. Null or "" for the program the code follows. Called before the store opens. */
void x1_saves_set_program(const char *program);
const char *x1_saves_program(void);
/* The folder of the saves of that program, Z_ERROR_NOT_FOUND without a user data folder and
 * Z_ERROR_RANGE when it does not fit. */
int x1_saves_folder(char *folder, size_t size);
/* Makes the module use this store instead, for tests. The caller keeps and closes it. Null
 * returns to the store of the user's data. */
void x1_saves_set_store(ZsvStore *store);

#ifdef __cplusplus
}
#endif

#endif
