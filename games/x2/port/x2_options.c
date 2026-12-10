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
    {"game.x2.fix.field_fade_plane", "settings.game.x2.fix.field_fade_plane", 0, ZCFG_APPLY_NEXT_SCENE},
};

static ZcfgOption *options[X2_OPTION_COUNT];

/* The options of the game's options page, in the order of X2SystemOptions. */
enum {
    SYSTEM_SOUND,
    SYSTEM_SUBTITLES,
    SYSTEM_VIBRATION,
    SYSTEM_MENU_CONTROLS,
    SYSTEM_CURSOR_MEMORY,
    SYSTEM_COUNT
};

static const char *const sound_names[] = {"mono", "stereo"};
static const char *const menu_control_names[] = {"basic", "expert"};
static ZcfgOption *system_options[SYSTEM_COUNT];
/* The original's defaults (saveDataSetDefaults). */
static const X2SystemOptions system_defaults = {1, 1, 1, 0, 0};
/* What the game set since the last main turn. The game's threads and the main turn never run at
 * the same time. */
static X2SystemOptions system_pending;
static int system_pending_set;

static void register_system_options(ZcfgRegistry *registry) {
    ZcfgMeta meta = {NULL, ZCFG_APPLY_NEXT_SCENE};

    system_pending_set = 0;
    if (registry == NULL) {
        for (int i = 0; i < SYSTEM_COUNT; i++)
            system_options[i] = NULL;
        return;
    }
    system_options[SYSTEM_SOUND] =
        zcfg_register_enum(registry, "game.x2.system.sound", system_defaults.sound, sound_names, 2, &meta);
    system_options[SYSTEM_SUBTITLES] =
        zcfg_register_bool(registry, "game.x2.system.subtitles", system_defaults.subtitles != 0, &meta);
    system_options[SYSTEM_VIBRATION] =
        zcfg_register_bool(registry, "game.x2.system.vibration", system_defaults.vibration != 0, &meta);
    system_options[SYSTEM_MENU_CONTROLS] = zcfg_register_enum(
        registry, "game.x2.system.menu_controls", system_defaults.expert_menus, menu_control_names, 2, &meta);
    system_options[SYSTEM_CURSOR_MEMORY] =
        zcfg_register_bool(registry, "game.x2.system.cursor_memory", system_defaults.cursor_memory != 0, &meta);
    /* The screen adjustment and the optical digital output were removed: the values that earlier versions wrote
     * leave the settings file. */
    zcfg_retire(registry, "game.x2.system.screen_x");
    zcfg_retire(registry, "game.x2.system.screen_y");
    zcfg_retire(registry, "game.x2.system.optical_output");
}

void x2_system_options_get(X2SystemOptions *values) {
    if (system_pending_set) {
        *values = system_pending;
        return;
    }
    *values = system_defaults;
    if (system_options[SYSTEM_SOUND] == NULL)
        return;
    values->sound = zcfg_get_int(system_options[SYSTEM_SOUND]);
    values->subtitles = zcfg_get_bool(system_options[SYSTEM_SUBTITLES]) ? 1 : 0;
    values->vibration = zcfg_get_bool(system_options[SYSTEM_VIBRATION]) ? 1 : 0;
    values->expert_menus = zcfg_get_int(system_options[SYSTEM_MENU_CONTROLS]);
    values->cursor_memory = zcfg_get_bool(system_options[SYSTEM_CURSOR_MEMORY]) ? 1 : 0;
}

void x2_system_options_set(const X2SystemOptions *values) {
    system_pending = *values;
    system_pending_set = 1;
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

void x2_system_options_main_turn(void) {
    const X2SystemOptions *v = &system_pending;

    if (!system_pending_set)
        return;
    system_pending_set = 0;
    if (system_options[SYSTEM_SOUND] == NULL)
        return;
    set_int(SYSTEM_SOUND, v->sound);
    set_bool(SYSTEM_SUBTITLES, v->subtitles);
    set_bool(SYSTEM_VIBRATION, v->vibration);
    set_int(SYSTEM_MENU_CONTROLS, v->expert_menus);
    set_bool(SYSTEM_CURSOR_MEMORY, v->cursor_memory);
}

void x2_options_register(ZcfgRegistry *registry) {
    register_system_options(registry);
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
