/* The game's settings (x2_options.h). */
#include "x2_options.h"

#include <stddef.h>

typedef struct X2OptionSpec {
    const char *key;
    const char *description_key;
    int default_value;
    int apply; /* ZcfgApply */
} X2OptionSpec;

/* In the order of X2Option. The description of each is the interface string of its key: it
 * says what the original does and what the option changes. */
static const X2OptionSpec specs[X2_OPTION_COUNT] = {
    {"game.x2.debug.menus", "settings.game.x2.debug.menus", 0, ZCFG_APPLY_RESTART},
};

static ZcfgOption *options[X2_OPTION_COUNT];

void x2_options_register(ZcfgRegistry *registry) {
    for (int i = 0; i < X2_OPTION_COUNT; i++) {
        const X2OptionSpec *spec = &specs[i];
        ZcfgMeta meta = {spec->description_key, spec->apply};

        if (registry == NULL) {
            options[i] = NULL;
            continue;
        }
        options[i] = zcfg_register_bool(registry, spec->key, spec->default_value != 0, &meta);
    }
}

int x2_option(X2Option option) {
    if ((unsigned int)option >= X2_OPTION_COUNT)
        return 0;
    if (options[option] == NULL)
        return specs[option].default_value;
    return zcfg_get_bool(options[option]) ? 1 : 0;
}

const char *x2_option_key(X2Option option) {
    return (unsigned int)option < X2_OPTION_COUNT ? specs[option].key : NULL;
}
