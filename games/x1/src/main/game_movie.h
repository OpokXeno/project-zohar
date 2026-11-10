#ifndef SRC_MAIN_GAME_MOVIE_H
#define SRC_MAIN_GAME_MOVIE_H

#include "shared.h"
#include "main/game_movie.h"

/* The view of the game loop state that the movie players use. It is a bounded prefix of
 * foreign data, not an allocation. */
typedef struct MovieGameLoopState {
    unsigned char unmodeled_00[0x10];
    unsigned int flags;
    unsigned char unmodeled_14[0x29f40 - 0x14];
    unsigned char input_delay;
} MovieGameLoopState;

#endif
