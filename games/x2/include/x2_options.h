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
    /* game.x2.fix.field_fade_plane: the plane fade of the field models as meant (bool, class c). */
    X2_OPTION_FIX_FIELD_FADE_PLANE,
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

/* The options of the game's own options page (the main menu's Options, src/main/menu_scene.c) and
 * of the setup screen of a new game, which the original kept in each save. Here they are settings
 * of the program (game.x2.system.*) that hold for every save: the game writes them into its save
 * data when a game starts or is loaded and when the main menu opens, and what a save brought is not
 * used. The values are those the player sees, not the bytes of the save data. */
typedef struct X2SystemOptions {
    int sound;         /* audio output: 0 mono, 1 stereo, 2 Dolby Pro Logic II */
    int dolby_digital; /* optical digital output: 0 two channels, 1 Dolby Digital 5.1 */
    int subtitles;     /* the captions of the event movies */
    int vibration;
    int expert_menus;  /* menu controls: 0 basic, 1 expert */
    int cursor_memory; /* the menus keep their cursors */
    int screen_x;      /* the screen adjustment, in the original's steps */
    int screen_y;
} X2SystemOptions;

/* The present values: those the game set last, or the settings when it set none since the last
 * main turn. The original's defaults when no registry was given. */
void x2_system_options_get(X2SystemOptions *values);
/* Keeps the values the player chose in the game's screens for the next main turn. From the
 * game's threads. */
void x2_system_options_set(const X2SystemOptions *values);
/* Writes the values kept by x2_system_options_set into the settings. On the main thread, while
 * the game's threads wait. */
void x2_system_options_main_turn(void);

#ifdef __cplusplus
}
#endif

#endif
