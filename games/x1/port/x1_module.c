/* The game module descriptor and the session entry of Episode I.
 *
 * A session runs the game's own thread module: the renderer thread, the file service thread,
 * the studio thread and the control thread, in the original order. The parts of the game
 * that are not ported yet are stand-ins (x1_pending.c). */
#include "x1_module.h"
#include "x1_files.h"
#include "x1_frame.h"
#include "x1_overlay.h"
#include "x1_port.h"
#include "main/xgl_cd.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"

#include "zohar/zlog.h"
#include "zohar/zrt.h"

void x1_xglPadInitial(void);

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
    x1_overlay_init();

    /* What the original's system initialisation did for the parts that are ported:
     * the file layer and the controllers. The render thread initialises itself. */
    x1_xglCdInitial();
    x1_xglPadInitial();

    ZfsFile *font = zfs_open(args->files, "data\\font1.tex");
    if (font) {
        zlog_write(zlog_channel("x1"), ZLOG_INFO, "data\\font1.tex: %lld bytes", (long long)zfs_size(font));
        zfs_close(font);
    } else {
        zlog_write(zlog_channel("x1"), ZLOG_WARN, "the game data is not mounted: data\\font1.tex is missing");
    }

    x1_xglThreadInitial();
    x1_xglThreadRotate();
    return x1_xglThreadExitReason();
}

static const ZGameDiscSpec discs[] = {
    {"disc 1", "SLUS_204.69", "SLUS-20469", 59940},
};

const ZGameModule x1_game_module = {
    "x1", "Episode I", discs, 1, "main.zpk", run, 0,
};
