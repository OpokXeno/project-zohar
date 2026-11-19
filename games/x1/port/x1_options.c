/* The game's settings: optional fixes, raised limits and the debug tools (x1_options.h). */
#include "x1_options.h"

#include <stddef.h>

typedef struct X1OptionSpec {
    const char *key;
    const char *description_key;
    int default_value;
    int apply; /* ZcfgApply */
} X1OptionSpec;

/* In the order of X1Option. The description of each is the interface string of its key: it
 * says what the original does and what the option changes. */
static const X1OptionSpec specs[X1_OPTION_COUNT] = {
    {"game.x1.limit.battle_file_areas", "settings.game.x1.limit.battle_file_areas", 0, ZCFG_APPLY_RESTART},
    {"game.x1.fix.card_attack_palette", "settings.game.x1.fix.card_attack_palette", 0, ZCFG_APPLY_NEXT_SCENE},
    {"game.x1.debug.menus", "settings.game.x1.debug.menus", 0, ZCFG_APPLY_RESTART},
    {"game.x1.debug.english", "settings.game.x1.debug.english", 0, ZCFG_APPLY_NOW},
};

static ZcfgOption *options[X1_OPTION_COUNT];

void x1_options_register(ZcfgRegistry *registry) {
    for (int i = 0; i < X1_OPTION_COUNT; i++) {
        const X1OptionSpec *spec = &specs[i];
        ZcfgMeta meta = {spec->description_key, spec->apply};

        if (registry == NULL) {
            options[i] = NULL;
            continue;
        }
        options[i] = zcfg_register_bool(registry, spec->key, spec->default_value != 0, &meta);
    }
}

int x1_option(X1Option option) {
    if ((unsigned int)option >= X1_OPTION_COUNT)
        return 0;
    if (options[option] == NULL)
        return specs[option].default_value;
    return zcfg_get_bool(options[option]) ? 1 : 0;
}

const char *x1_option_key(X1Option option) {
    return (unsigned int)option < X1_OPTION_COUNT ? specs[option].key : NULL;
}
