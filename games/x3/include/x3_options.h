/* The game's settings: the way into the original's debug tools (game.x3.debug.*), the fixes of
 * the original's defects (game.x3.fix.*) and the options of the game's own options page
 * (game.x3.system.*).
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

/* The options of the game's options page and of the setup of a new game. The original kept them
 * in each save. Here they are settings of the program (game.x3.system.*) that hold for every
 * save: the game's code writes them into the save image when the game starts, when a game is
 * loaded and when one of them changes in the program's settings page, and gives them back when
 * the player changes one inside the game. */
typedef struct X3SystemOptions {
    int stereo;        /* Audio Output: 1 stereo, 0 mono */
    int subtitles;     /* Subtitles: 1 on */
    int vibration;     /* Vibration Function: 1 on */
    int cursor_memory; /* Cursor Memory: 1 on */
    int message_skip;  /* Message Skip: 1 on */
    int screen_x;      /* Display Adjustment, in the original's steps */
    int screen_y;
} X3SystemOptions;

/* The limit of the display adjustment, in steps each way. */
#define X3_SYSTEM_SCREEN_LIMIT 20

/* The values of the settings (the original's defaults when no registry was given). The game has
 * these values from here on. */
void x3_system_options_get(X3SystemOptions *values);
/* Takes the values the game has now. When they differ from what the game had, they become
 * settings at the next main turn. On a thread of the game. */
void x3_system_options_set(const X3SystemOptions *values);
/* On the main thread, while the game's threads wait: writes the values kept by
 * x3_system_options_set into the settings. Returns 1 when the settings hold values that the
 * game does not have yet (the player changed one in the program's settings page), for the
 * caller to hand them to the game. */
int x3_system_options_main_turn(void);

#ifdef __cplusplus
}
#endif

#endif
