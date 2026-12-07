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

/* The options of the game's options page, in the order of X3SystemOptions. */
enum {
    SYSTEM_AUDIO_OUTPUT,
    SYSTEM_SUBTITLES,
    SYSTEM_VIBRATION,
    SYSTEM_CURSOR_MEMORY,
    SYSTEM_MESSAGE_SKIP,
    SYSTEM_SCREEN_X,
    SYSTEM_SCREEN_Y,
    SYSTEM_COUNT
};

static const char *const audio_output_names[] = {"mono", "stereo"};
static ZcfgOption *system_options[SYSTEM_COUNT];
/* The original's defaults (xglMcOptionsReset). */
static const X3SystemOptions system_defaults = {1, 1, 1, 0, 0, 0, 0};
/* What the game has: the values of its last get or set. */
static X3SystemOptions system_seen;
static int system_seen_set;
/* What the game set since the last main turn. The game's threads and the main turn never run at
 * the same time. */
static X3SystemOptions system_pending;
static int system_pending_set;

static int same_values(const X3SystemOptions *a, const X3SystemOptions *b) {
    return a->stereo == b->stereo && a->subtitles == b->subtitles && a->vibration == b->vibration &&
           a->cursor_memory == b->cursor_memory && a->message_skip == b->message_skip && a->screen_x == b->screen_x &&
           a->screen_y == b->screen_y;
}

static void register_system_options(ZcfgRegistry *registry) {
    ZcfgMeta meta = {NULL, ZCFG_APPLY_NOW};

    system_pending_set = 0;
    system_seen_set = 0;
    if (registry == NULL) {
        for (int i = 0; i < SYSTEM_COUNT; i++)
            system_options[i] = NULL;
        return;
    }
    system_options[SYSTEM_AUDIO_OUTPUT] = zcfg_register_enum(registry, "game.x3.system.audio_output",
                                                             system_defaults.stereo, audio_output_names, 2, &meta);
    system_options[SYSTEM_SUBTITLES] =
        zcfg_register_bool(registry, "game.x3.system.subtitles", system_defaults.subtitles != 0, &meta);
    system_options[SYSTEM_VIBRATION] =
        zcfg_register_bool(registry, "game.x3.system.vibration", system_defaults.vibration != 0, &meta);
    system_options[SYSTEM_CURSOR_MEMORY] =
        zcfg_register_bool(registry, "game.x3.system.cursor_memory", system_defaults.cursor_memory != 0, &meta);
    system_options[SYSTEM_MESSAGE_SKIP] =
        zcfg_register_bool(registry, "game.x3.system.message_skip", system_defaults.message_skip != 0, &meta);
    system_options[SYSTEM_SCREEN_X] = zcfg_register_int(registry, "game.x3.system.screen_x", system_defaults.screen_x,
                                                        -X3_SYSTEM_SCREEN_LIMIT, X3_SYSTEM_SCREEN_LIMIT, &meta);
    system_options[SYSTEM_SCREEN_Y] = zcfg_register_int(registry, "game.x3.system.screen_y", system_defaults.screen_y,
                                                        -X3_SYSTEM_SCREEN_LIMIT, X3_SYSTEM_SCREEN_LIMIT, &meta);
}

/* The values of the settings, the defaults without a registry. */
static void read_settings(X3SystemOptions *values) {
    *values = system_defaults;
    if (system_options[SYSTEM_AUDIO_OUTPUT] == NULL)
        return;
    values->stereo = zcfg_get_int(system_options[SYSTEM_AUDIO_OUTPUT]);
    values->subtitles = zcfg_get_bool(system_options[SYSTEM_SUBTITLES]) ? 1 : 0;
    values->vibration = zcfg_get_bool(system_options[SYSTEM_VIBRATION]) ? 1 : 0;
    values->cursor_memory = zcfg_get_bool(system_options[SYSTEM_CURSOR_MEMORY]) ? 1 : 0;
    values->message_skip = zcfg_get_bool(system_options[SYSTEM_MESSAGE_SKIP]) ? 1 : 0;
    values->screen_x = zcfg_get_int(system_options[SYSTEM_SCREEN_X]);
    values->screen_y = zcfg_get_int(system_options[SYSTEM_SCREEN_Y]);
}

void x3_system_options_get(X3SystemOptions *values) {
    if (system_pending_set)
        *values = system_pending;
    else
        read_settings(values);
    system_seen = *values;
    system_seen_set = 1;
}

void x3_system_options_set(const X3SystemOptions *values) {
    if (system_seen_set && same_values(values, &system_seen))
        return;
    system_pending = *values;
    system_pending_set = 1;
    system_seen = *values;
    system_seen_set = 1;
}

/* Sets an option only when its value changes, so that the settings file is written only for a
 * change. */
static void set_int(int index, int value) {
    if (zcfg_get_int(system_options[index]) != value)
        zcfg_set_int(system_options[index], value);
}

static void set_bool(int index, int value) {
    if (zcfg_get_bool(system_options[index]) != (value != 0))
        zcfg_set_bool(system_options[index], value != 0);
}

int x3_system_options_main_turn(void) {
    const X3SystemOptions *v = &system_pending;
    X3SystemOptions settings;

    if (system_options[SYSTEM_AUDIO_OUTPUT] == NULL) {
        system_pending_set = 0;
        return 0;
    }
    if (system_pending_set) {
        system_pending_set = 0;
        set_int(SYSTEM_AUDIO_OUTPUT, v->stereo);
        set_bool(SYSTEM_SUBTITLES, v->subtitles);
        set_bool(SYSTEM_VIBRATION, v->vibration);
        set_bool(SYSTEM_CURSOR_MEMORY, v->cursor_memory);
        set_bool(SYSTEM_MESSAGE_SKIP, v->message_skip);
        set_int(SYSTEM_SCREEN_X, v->screen_x);
        set_int(SYSTEM_SCREEN_Y, v->screen_y);
        return 0;
    }
    if (!system_seen_set)
        return 0;
    read_settings(&settings);
    return !same_values(&settings, &system_seen);
}

void x3_options_register(ZcfgRegistry *registry) {
    register_system_options(registry);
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
