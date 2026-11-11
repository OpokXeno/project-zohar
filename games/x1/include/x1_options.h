/* The game's settings: the optional fixes of the original's defects (game.x1.fix.*), the
 * original's limits that can be raised (game.x1.limit.*) and the way into the original's debug
 * tools (game.x1.debug.*).
 *
 * Every option defaults to the original's behaviour. The game's code reads an option at the
 * site of the defect or limit through x1_option. games/x1/ORIGINAL_DEFECTS.txt lists every
 * defect and limit of the original that the port has met, with the options and the fixes that
 * are always on. */
#ifndef X1_OPTIONS_H
#define X1_OPTIONS_H

#include "zohar/zcfg.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum X1Option {
    /* Battle file areas with room for every model and motion pack of the disc (bool). */
    X1_OPTION_LIMIT_BATTLE_FILE_AREAS = 0,
    /* The card game's direct attack effect without the colours of atac_b.bin in its last
     * picture (bool). */
    X1_OPTION_FIX_CARD_ATTACK_PALETTE,
    /* The original's debug tools, as the game argument debug=1 opens them (bool,
     * x1_debug_tools.h). */
    X1_OPTION_DEBUG_MENUS,
    /* English labels in the original's debug tools instead of the Japanese ones (bool,
     * x1_debug_text.h). */
    X1_OPTION_DEBUG_ENGLISH,
    X1_OPTION_COUNT
} X1Option;

/* Registers the options in the registry, the game module's register_options. The registry
 * must outlive every later x1_option call, or x1_options_register(0) forgets it. */
void x1_options_register(ZcfgRegistry *registry);
/* The option's value: 0 or 1 for a bool, the number of an int or enum. The default, which is
 * the original's behaviour, when no registry was given. */
int x1_option(X1Option option);
/* The option's settings key, null for an option that does not exist. */
const char *x1_option_key(X1Option option);

#ifdef __cplusplus
}
#endif

#endif
