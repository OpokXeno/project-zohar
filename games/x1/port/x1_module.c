/* The game module descriptor and the session entry of Episode I.
 *
 * A session runs the game's own thread module: the renderer thread, the file service thread,
 * the studio thread and the control thread, in the original order. The parts of the game
 * that are not ported yet are stand-ins (x1_pending.c). */
#include "x1_module.h"
#include "x1_debug_panels.h"
#include "x1_files.h"
#include "x1_frame.h"
#include "x1_overlay.h"
#include "x1_port.h"
#include "x1_script_debug.h"
#include "x1_text.h"
#include "main/xgl_cd.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"

#include "zohar/zlog.h"
#include "zohar/zrt.h"

int x1_main(int argc, char **argv);

static const ZGameRunArgs *session;

const ZGameRunArgs *x1_session(void) {
    return session;
}

/* The program's turn, once per round of the game's threads, on the thread that runs them. */
void x1_session_main_turn(void *user) {
    (void)user;
    if (session && session->service && !session->service(session->service_user))
        zrt_coop_request_exit(Z_EXIT_QUIT);
}

static int run(const ZGameRunArgs *args) {
    session = args;
    x1_files_set_system(args->files);
    /* The game text, before the overlays keep the initial values of their data. */
    x1_text_mount(args->files, X1_TEXT_LANGUAGE);
    x1_overlay_init();
    if (args->overlay)
        x1_debug_panels_register(args->overlay);
    if (args->debug_break)
        x1_script_debug_set_break(args->debug_break);

    /* The game's own entry: system initialisation, then the thread module runs until the game asks to exit. */
    x1_main(args->argc, (char **)args->argv);
    return x1_xglThreadExitReason();
}

static const ZGameDiscSpec discs[] = {
    {"disc 1", "SLUS_204.69", "SLUS-20469", 59940},
};

const ZGameModule x1_game_module = {
    "x1", "Episode I", discs, 1, "main.zpk", run, 0,
};
