/* The game's settings: optional fixes, raised limits and the debug tools (x1_options.h). */
#include "x1_options.h"

#include <stddef.h>

typedef struct X1OptionSpec {
    const char *key;
    const char *description_key;
    int default_value;
    int apply; /* ZcfgApply */
    const char *description;
} X1OptionSpec;

/* In the order of X1Option. The descriptions say what the original does and what the option
 * changes. */
static const X1OptionSpec specs[X1_OPTION_COUNT] = {
    {"game.x1.limit.battle_file_areas", "settings.game.x1.limit.battle_file_areas", 0, ZCFG_APPLY_RESTART,
     "The original reads a battle's models and motions into areas of fixed size that lie one behind "
     "the other: 1.5 MiB for each party member's model, 1 MiB for each enemy's model, 256 KiB for "
     "a party member's motions and 200 KiB for an enemy's. A few files are larger than their area "
     "and run into the next one, and a file loaded there later overwrites their end. Some battles "
     "then cannot go on, on the console as here: battle 40.2 of the story (field 1211) stops before "
     "the first hit because the boss's motion timing is overwritten, and the test battles 0.5 and "
     "0.92 stop or hang. On: every area has room for the largest file of its kind on the disc, so "
     "no file overwrites another. Off (default): the original's sizes and what follows from them. "
     "Read at start."},
    {"game.x1.fix.card_attack_palette", "settings.game.x1.fix.card_attack_palette", 0, ZCFG_APPLY_NEXT_SCENE,
     "The original's card game reads the second file of the direct attack effect 0x380 bytes "
     "before the end of the first, so the last picture of the effect's first part shows with the "
     "end of its palette overwritten. On: each file keeps its own bytes and that picture has its "
     "own colours. Off (default): as on the console. Takes effect when the card game starts."},
    {"game.x1.debug.menus", "settings.game.x1.debug.menus", 0, ZCFG_APPLY_RESTART,
     "The original's debug tools, which the retail game had no way into: the font's debug text, "
     "and in the field SELECT opens the debug menu (L1 and R1 change its page, SELECT leaves) and "
     "R3 the script debug menu with the event tools and the light and wind editors. These are the "
     "developers' tools of the original game, and using them can break a play session. On: a "
     "session starts with them, as with the game argument debug=1 (debug=0 turns them off for one "
     "run). Off (default): as the retail game. Read when a session starts."},
    {"game.x1.debug.english", "settings.game.x1.debug.english", 0, ZCFG_APPLY_NOW,
     "The original's debug tools (the debug menu, the script debug menu with the event tools and "
     "the light and wind editors, the pause debug pages and the test programs) print their labels "
     "in Japanese. On: those labels are shown in English, with the same values in the same places. "
     "It changes nothing else. Off (default): the original's Japanese labels. Takes effect at "
     "once."},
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
        if (options[i] != NULL)
            zcfg_set_description(options[i], spec->description);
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
