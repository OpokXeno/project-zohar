/* Where each game of the series keeps its saves in the user's data, and the stores that open them.
 *
 * A game's saves are a save store (zohar/zsv.h) in a folder of the user's data: <game>/saves for the
 * program its code follows and <game>/saves-<program> for another program, whose saves are kept
 * apart. The store's game identity is the game's id and its data set the program.
 *
 * The homes of every game are listed here, not in the games, because a later episode reads the
 * saves of the one before it as the console's game read the earlier game's folders on the memory
 * card: Episode II looks for a finished Episode I, Episode III for a finished Episode II. The game
 * that reads them takes the earlier game's home from this table and opens its store read only
 * through a card family (engine/zgs_card.h). */
#ifndef ENGINE_ZGS_SAVES_H
#define ENGINE_ZGS_SAVES_H

#include "zohar/zsv.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ZgsSaveHome {
    const char *game;        /* the game's id and the first part of its folder: "x1" */
    const char *own_program; /* the program the game's code follows, whose saves are in <game>/saves */
    int slots;               /* the store's slots: the save numbers of the game's card folders */
} ZgsSaveHome;

/* Episode I: SLUS-20469, 99 save numbers. */
extern const ZgsSaveHome zgs_save_home_x1;
/* Episode II: SLUS-20892 (both discs), 100 save numbers. */
extern const ZgsSaveHome zgs_save_home_x2;
/* Episode III: SLUS-21389 (both discs), 100 save numbers. */
extern const ZgsSaveHome zgs_save_home_x3;

/* Writes the folder of the saves of program (null or "": the home's own program) into folder, the
 * user's data folder followed by the home's sub-folder. Z_OK, Z_ERROR_NOT_FOUND when the user's
 * data folder is not available, or Z_ERROR_RANGE when the name does not fit. */
int zgs_saves_folder(const ZgsSaveHome *home, const char *program, char *folder, size_t size);

/* Opens the store of the saves of program (null or "": the home's own program). Null when the folder
 * cannot be used, which is logged on the game's channel. The caller closes it. */
ZsvStore *zgs_saves_open(const ZgsSaveHome *home, const char *program);

/* A store opened once, on first use, and kept for the run: a game's own store, or the store of an
 * earlier game that it reads. given replaces it (tests). A store that could not open is not tried
 * again: a folder that cannot be used does not start working between two frames. */
typedef struct ZgsSaveStore {
    ZsvStore *given;
    ZsvStore *opened;
    int tried;
} ZgsSaveStore;

ZsvStore *zgs_saves_store(ZgsSaveStore *store, const ZgsSaveHome *home, const char *program);

#ifdef __cplusplus
}
#endif

#endif
