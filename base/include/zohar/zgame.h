/* What a game module gives the program: one descriptor per game.
 *
 * A session is one run of a game in a process of its own. The program sets up memory,
 * files, the window, rendering and input, then calls the module's run function on the
 * main thread. The function returns an exit reason when the game ends. */
#ifndef ZOHAR_ZGAME_H
#define ZOHAR_ZGAME_H

#include "zohar/zbase.h"
#include "zohar/zcfg.h"
#include "zohar/zdbg.h"
#include "zohar/zfs.h"
#include "zohar/zi.h"
#include "zohar/zr.h"

ZOHAR_EXTERN_C_BEGIN

enum { Z_EXIT_QUIT = 0, Z_EXIT_TO_LAUNCHER = 1, Z_EXIT_ERROR = 2 };

typedef struct ZGameDiscSpec {
    const char *label;         /* neutral label, for example "disc 1" */
    const char *boot_file;     /* name of the boot program on the disc */
    const char *data_set_id;   /* for example "SLUS-20469" */
    int field_rate_millihertz; /* 59940 for 60 Hz data */
    /* For a game whose discs are converted one by one: the file name of the pack that holds what
     * only this disc has, beside the main pack. Its entries carry the disc's number as their tag
     * (1 for the first disc of the list), and the game selects the disc in play with
     * zfs_set_disc. Null when the main pack holds everything. */
    const char *pack;
} ZGameDiscSpec;

typedef struct ZGameRunArgs {
    ZfsSystem *files;     /* the game's packs are mounted */
    ZcfgRegistry *config;
    ZrContext *render;
    ZdbgOverlay *overlay; /* null in a session without a window */
    /* Called by the game once per round of its threads, on the main thread: the program
     * handles window events, input and the overlay there. Returns false when the user
     * asked to quit. */
    bool (*service)(void *user);
    void *service_user;
    /* A break request for the game's own debugger, for example the name of a script method
     * (--script-break). Null for none. */
    const char *debug_break;
    int frame_limit; /* for automated runs: stop after this many frames, 0 for none */
    /* The game's own arguments (--game-arg): argv[0] is the game's id, then one KEY=VALUE
     * per option, in the order given. */
    int argc;
    const char *const *argv;
    /* For automated runs: a file where the game writes at exit what the run met (faults,
     * missing parts, what was drawn), as one JSON object. Null for none. */
    const char *report_path;
} ZGameRunArgs;

typedef struct ZGameModule {
    const char *id;    /* "x1" */
    const char *label; /* neutral label shown before any data is converted */
    const ZGameDiscSpec *discs;
    int disc_count;
    const char *main_pack; /* file name of the main pack inside the game's data folder */
    int (*run)(const ZGameRunArgs *args);
    void (*register_options)(ZcfgRegistry *registry);
    /* The lines of --help that describe the game's arguments (--game-arg), null for none. */
    const char *argument_help;
    /* The game's controls with the names and labels of its remapping screen and settings file,
     * null for the console pad's table of the input module. */
    const ZiAction *input_actions;
    int input_action_count;
    /* Writes a short line of the game's own counters (tasks, memory) for the program's periodic
     * statistics (--stats-every), on the main thread. Null for none. The text before a '|', when
     * there is one, names the game's state (a mode, a scene): with the statistics on, the
     * program asks for the line every frame and logs each change of that state with its time,
     * which is how load and transition times are measured. */
    void (*stats_text)(char *buffer, int size);
    /* Declares the game's debug content (zdbg_content.h): panels, actions, watch values and
     * detectors. The program calls it once per session, before run, after the overlay exists and
     * also in a session without a window. Null for none. */
    void (*register_debug)(void);
    /* Writes where the play is, in one sentence for a problem report or a tester's note: "field
     * place cf2130 (Kukai Foundation), the player in control", "battle 12.3, turn 4". Main
     * thread. Null for none. */
    void (*where_text)(char *buffer, int size);
    /* Writes the game's state in one sentence for the Performance panel (detail 1) or as a short
     * label for the statistics line's state changes (detail 0): "field cf2130". Main thread.
     * Null for none. */
    void (*state_text)(char *buffer, int size, int detail);
    /* Display fields per logic frame of the game: 2 for a game that advances once every second
     * field. 0 is taken as 2. */
    int fields_per_frame;
} ZGameModule;

ZOHAR_EXTERN_C_END

#endif
