/* The frame clock that follows the sound of a movie.
 *
 * The original showed one picture per frame of the display and played the sound at the sample rate
 * of the sound hardware: two clocks of one machine, which kept their ratio for the length of any
 * movie. A PC's display, timer and sound device do not keep such a ratio. While a movie with sound
 * plays, a logic frame therefore lasts until the voice bank has mixed that many output samples, and
 * picture and sound cannot drift apart. Between two blocks of the sound device the time is carried
 * on with the host's timer, which also keeps the frames coming when nothing pulls the voice bank.
 * The time never runs backward.
 *
 * Does nothing in the deterministic clock mode: there the session mixes the bank by the logic
 * frame, which gives the same ratio. One movie at a time holds the clock. */
#ifndef ENGINE_ZGS_SOUND_CLOCK_H
#define ENGINE_ZGS_SOUND_CLOCK_H

#include "zohar/za.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Returns the voice bank whose mixed frames give the time. Asked at every reading of the clock. */
typedef ZaBank *(*ZgsSoundClockBank)(void);

/* follow nonzero: the frame clock follows the sound that bank() mixes, for owner (any non-null
 * address, in practice the movie's record). Taken only when no other owner holds the clock, the
 * clock is not in the deterministic mode and the bank exists. follow zero: gives the clock back
 * when owner holds it (a null owner gives it back whoever holds it); the clock mode it had before
 * is restored unless somebody changed it in the meantime. */
void zgs_sound_clock_follow(const void *owner, int follow, ZgsSoundClockBank bank);
/* True while the frame clock follows a movie's sound. */
int zgs_sound_clock_following(void);

#ifdef __cplusplus
}
#endif

#endif
