/* header_harvest: hand-maintained (owner header of main/game_movie; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_GAME_MOVIE_H
#define INCLUDE_MAIN_GAME_MOVIE_H

/* Functions of main/game_movie (movie captions and the small screens) used by other TUs: synopsisViewer is the synopsis
 * text viewer. */

#include "shared.h"

void x3_synopsisViewer(void *arg);

/* Intermission screen queued in gGameLoopRuntimeStorage.pendingMovie: shows the numbered picture with its text
 * entries, offers the save screen (saveScreenRun) on CIRCLE and a confirmation on CROSS, and asks for disc 2 through
 * the disc change screen (discChangeScreenRun) when the save state index is 0xF0. */
void x3_intermissionScreenRun(void);

/*
 * Plays a movie file (the name plus the suffix at gameMovieSuffix) with its caption script: drives
 * moviePlayerFrameStep until the movie ends, or until START pauses it and the pad skips it or soft-resets.
 * The display environment is switched for the movie and restored on exit.
 */
void x3_moviePlayWithCaptions(char *movieName);

#endif /* INCLUDE_MAIN_GAME_MOVIE_H */
