/* The game's settings: the way into the original's debug tools (game.x2.debug.*).
 *
 * Every option defaults to the original's behaviour. The game's code reads an option through
 * x2_option. */
#ifndef X2_OPTIONS_H
#define X2_OPTIONS_H

#include "zohar/zcfg.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum X2Option {
    /* The original's debug tools, as the game argument debug=1 opens them (bool,
     * x2_debug_tools.h). */
    X2_OPTION_DEBUG_MENUS = 0,
    X2_OPTION_COUNT
} X2Option;

/* Registers the options in the registry, the game module's register_options. The registry
 * must outlive every later x2_option call, or x2_options_register(0) forgets it. */
void x2_options_register(ZcfgRegistry *registry);
/* The option's value: 0 or 1 for a bool. The default, which is the original's behaviour, when
 * no registry was given. */
int x2_option(X2Option option);
/* The option's settings key, null for an option that does not exist. */
const char *x2_option_key(X2Option option);

#ifdef __cplusplus
}
#endif

#endif
