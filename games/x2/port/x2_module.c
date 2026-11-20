/* The game module descriptor and the session entry of Episode II.
 *
 * The game has no threads of its own: one cooperative thread runs its entry point, and the
 * program gets its turn at every frame boundary (x2_xglSleep). */
#include "x2_module.h"
#include "x2_files.h"
#include "x2_overlay.h"
#include "x2_port.h"
#include "x2_text.h"
#include "main/control_entry.h"

#include "zohar/zdbg_content.h"
#include "zohar/zlog.h"
#include "zohar/zrt.h"

static const ZGameRunArgs *session;

const ZGameRunArgs *x2_session(void) {
    return session;
}

/* The program's turn, once per frame of the game, on the thread that runs the game's. */
static void main_turn(void *user) {
    (void)user;
    if (session && session->service && !session->service(session->service_user))
        zrt_coop_request_exit(Z_EXIT_QUIT);
    /* The game waits for this turn to end: the debug actions that touch no game record run here. */
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
}

static void game_thread(void) {
    x2_main(session->argc, (char **)session->argv);
}

static int run(const ZGameRunArgs *args) {
    static void (*const entries[1])(void) = {game_thread};
    ZrtCoop *threads;

    session = args;
    x2_files_set_system(args->files);
    /* The game text, before the overlays keep the initial values of their data. */
    x2_text_mount(args->files, X2_TEXT_LANGUAGE);
    x2_overlay_init();
    threads = zrt_coop_create(1, entries, 0);
    zrt_coop_set_main_turn(threads, main_turn, 0);
    /* The game's own entry never returns: the thread stops when the game is asked to exit. */
    return zrt_coop_run(threads);
}

static const ZGameDiscSpec discs[] = {
    {"disc 1", "SLUS_208.92", "SLUS-20892", 59940, "disc1.zpk"},
    {"disc 2", "SLUS_211.33", "SLUS-21133", 59940, "disc2.zpk"},
};

/* The controls the game reads through xglPadRead: the console pad's sixteen buttons (by their
 * bit in the logical pad) and the two sticks, for the remapping screen and the settings file. */
static const ZiAction input_actions[] = {
    {"cross", 14},
    {"circle", 13},
    {"square", 15},
    {"triangle", 12},
    {"up", 4},
    {"down", 6},
    {"left", 7},
    {"right", 5},
    {"l1", 10},
    {"r1", 11},
    {"l2", 8},
    {"r2", 9},
    {"l3", 1},
    {"r3", 2},
    {"start", 3},
    {"select", 0},
    {"left_stick_left", ZI_CONTROL_LEFT_STICK_LEFT},
    {"left_stick_right", ZI_CONTROL_LEFT_STICK_RIGHT},
    {"left_stick_up", ZI_CONTROL_LEFT_STICK_UP},
    {"left_stick_down", ZI_CONTROL_LEFT_STICK_DOWN},
    {"right_stick_left", ZI_CONTROL_RIGHT_STICK_LEFT},
    {"right_stick_right", ZI_CONTROL_RIGHT_STICK_RIGHT},
    {"right_stick_up", ZI_CONTROL_RIGHT_STICK_UP},
    {"right_stick_down", ZI_CONTROL_RIGHT_STICK_DOWN},
};

const ZGameModule x2_game_module = {
    "x2",
    "Episode II",
    discs,
    2,
    "main.zpk",
    run,
    0,
    0,
    input_actions,
    (int)(sizeof(input_actions) / sizeof(input_actions[0])),
    0,
    0,
    0,
    0,
    2,
};
