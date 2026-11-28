/* zmod: the modding tool of the program's games, over the games' modding hooks (zgame.h,
 * ZGameModding) and the mod module (zohar/zmod.h). It knows no game: the games it works on are
 * given to it. docs/guide/modding.md describes its use. */
#ifndef ZOHAR_ZMOD_TOOL_H
#define ZOHAR_ZMOD_TOOL_H

#include "zohar/zgame.h"

/* Runs the command line argv (argv[0] the program's name) over the games of the list. Returns the
 * exit status: 0 for success, 1 for a failure or a mod with errors, 2 for a command line that is
 * not one of zmod's. */
int zmod_tool_run(int argc, char **argv, const ZGameModule *const *games, int count);

#endif
