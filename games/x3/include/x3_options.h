/* The game's settings: the way into the original's debug tools (game.x3.debug.*).
 *
 * Every option defaults to the original's behaviour. The game's code reads an option through
 * x3_option. */
#ifndef X3_OPTIONS_H
#define X3_OPTIONS_H

#include "zohar/zcfg.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum X3Option {
    /* The original's debug tools, as the game argument debug=1 opens them (bool,
     * x3_debug_tools.h). */
    X3_OPTION_DEBUG_MENUS = 0,
    /* game.x3.fix.field_fade_plane: the plane fade of the field models as meant (bool, class c). */
    X3_OPTION_FIX_FIELD_FADE_PLANE,
    X3_OPTION_COUNT
} X3Option;

/* Registers the options in the registry, the game module's register_options. The registry
 * must outlive every later x3_option call, or x3_options_register(0) forgets it. */
void x3_options_register(ZcfgRegistry *registry);
/* The option's value: 0 or 1 for a bool. The default, which is the original's behaviour, when
 * no registry was given. */
int x3_option(X3Option option);
/* The option's settings key, null for an option that does not exist. */
const char *x3_option_key(X3Option option);

#ifdef __cplusplus
}
#endif

#endif
