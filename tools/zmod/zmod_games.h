/* The games of the project as zmod takes them: their discs, as the game modules describe them, and
 * their modding hooks. */
#ifndef ZOHAR_ZMOD_GAMES_H
#define ZOHAR_ZMOD_GAMES_H

#include "zohar/zgame.h"

ZOHAR_EXTERN_C_BEGIN

/* Sets *games to the list and returns its length. */
int zmod_project_games(const ZGameModule *const **games);

ZOHAR_EXTERN_C_END

#endif
