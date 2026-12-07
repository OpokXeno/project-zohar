/* The game's settings (x3_options.h). */
#include "x3_options.h"

#include <stddef.h>

typedef struct X3OptionSpec {
    const char *key;
    const char *description_key;
    int default_value;
    int apply; /* ZcfgApply */
} X3OptionSpec;

/* In the order of X3Option. The description of each is the interface string of its key: it
 * says what the original does and what the option changes. */
static const X3OptionSpec specs[X3_OPTION_COUNT] = {
    {"game.x3.debug.menus", "settings.game.x3.debug.menus", 0, ZCFG_APPLY_RESTART},
    {"game.x3.fix.field_fade_plane", "settings.game.x3.fix.field_fade_plane", 0, ZCFG_APPLY_NEXT_SCENE},
};

static ZcfgOption *options[X3_OPTION_COUNT];

void x3_options_register(ZcfgRegistry *registry) {
    for (int i = 0; i < X3_OPTION_COUNT; i++) {
        const X3OptionSpec *spec = &specs[i];
        ZcfgMeta meta = {spec->description_key, spec->apply};

        if (registry == NULL) {
            options[i] = NULL;
            continue;
        }
        options[i] = zcfg_register_bool(registry, spec->key, spec->default_value != 0, &meta);
    }
}

int x3_option(X3Option option) {
    if ((unsigned int)option >= X3_OPTION_COUNT)
        return 0;
    if (options[option] == NULL)
        return specs[option].default_value;
    return zcfg_get_bool(options[option]) ? 1 : 0;
}

const char *x3_option_key(X3Option option) {
    return (unsigned int)option < X3_OPTION_COUNT ? specs[option].key : NULL;
}
