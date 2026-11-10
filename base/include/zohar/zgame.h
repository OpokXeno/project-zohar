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
#include "zohar/zr.h"

ZOHAR_EXTERN_C_BEGIN

enum { Z_EXIT_QUIT = 0, Z_EXIT_TO_LAUNCHER = 1, Z_EXIT_ERROR = 2 };

typedef struct ZGameDiscSpec {
    const char *label;         /* neutral label, for example "disc 1" */
    const char *boot_file;     /* name of the boot program on the disc */
    const char *data_set_id;   /* for example "SLUS-20469" */
    int field_rate_millihertz; /* 59940 for 60 Hz data */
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
    int argc;
    const char *const *argv;
} ZGameRunArgs;

typedef struct ZGameModule {
    const char *id;    /* "x1" */
    const char *label; /* neutral label shown before any data is converted */
    const ZGameDiscSpec *discs;
    int disc_count;
    const char *main_pack; /* file name of the main pack inside the game's data folder */
    int (*run)(const ZGameRunArgs *args);
    void (*register_options)(ZcfgRegistry *registry);
} ZGameModule;

ZOHAR_EXTERN_C_END

#endif
