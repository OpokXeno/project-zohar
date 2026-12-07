/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_MAIN_MESSAGERUNTIME_H
#define INCLUDE_MAIN_MESSAGERUNTIME_H

/* Boot mode of the game: 0 new game, 1 load from the title, 2 replay from the Data mode of the title; it decides how
 * gameRuntimeFullReset starts the scene loop. Every reader loads a halfword. */
extern short x3_gGameBootMode;

#endif /* INCLUDE_MAIN_MESSAGERUNTIME_H */
