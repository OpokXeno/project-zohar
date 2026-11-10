/* The game module descriptor and the session entry of Episode I.
 *
 * The game's own start-up (the main unit's entry and system initialisation) is not ported
 * yet. Until it is, a session runs the port's four cooperative threads with stand-in bodies:
 * they prove the path from the program to a presented frame, with the pack mounted, the
 * overlay data snapshot taken and the frame clock pacing the render thread. */
#include "x1_module.h"
#include "x1_files.h"
#include "x1_overlay.h"
#include "x1_port.h"

#include "zohar/zlog.h"
#include "zohar/zrt.h"

static const ZGameRunArgs *session;
static int frames_shown;

const ZGameRunArgs *x1_session(void) {
    return session;
}

static void main_turn(void *user) {
    (void)user;
    if (!session->service(session->service_user))
        zrt_coop_request_exit(Z_EXIT_QUIT);
}

/* Stand-in for the renderer thread: one frame per turn at the logic rate. */
static void render_thread(void) {
    ZrState state;
    for (;;) {
        ZrFrame *frame = zr_frame_begin(session->render);
        zr_clear(frame, 1, 1, 0x00100808u);
        zr_state_default(&state);
        zr_2d_set_state(frame, &state);
        /* A bar that crosses the picture, so that pacing is visible. */
        int x = (frames_shown * 4) % (ZR_GAME_WIDTH + 64) - 64;
        Zr2dVertex corners[2] = {{x * 16, 200 * 16, 0, 0x80C0C0C0u, 0, 0, 1, 255},
                                 {(x + 64) * 16, 248 * 16, 0, 0x80C0C0C0u, 0, 0, 1, 255}};
        zr_2d_sprite(frame, corners);
        zr_frame_submit(frame);
        frames_shown++;
        if (session->frame_limit > 0 && frames_shown >= session->frame_limit)
            zrt_coop_request_exit(Z_EXIT_QUIT);
        int late = 0;
        zrt_clock_wait_frame(2, &late);
        zrt_coop_yield();
    }
}

static void idle_thread(void) {
    for (;;)
        zrt_coop_yield();
}

/* Stand-in for the control thread: checks that the game's data is there. */
static void control_thread(void) {
    ZfsFile *font = zfs_open(session->files, "data\\font1.tex");
    if (font) {
        zlog_write(zlog_channel("x1"), ZLOG_INFO, "data\\font1.tex: %lld bytes", (long long)zfs_size(font));
        zfs_close(font);
    } else {
        zlog_write(zlog_channel("x1"), ZLOG_WARN, "the game data is not mounted: data\\font1.tex is missing");
    }
    for (;;)
        zrt_coop_yield();
}

static int run(const ZGameRunArgs *args) {
    static void (*const entries[4])(void) = {render_thread, idle_thread, idle_thread, control_thread};
    session = args;
    x1_files_set_system(args->files);
    x1_overlay_init();
    ZrtCoop *threads = zrt_coop_create(4, entries, 0);
    zrt_coop_set_main_turn(threads, main_turn, 0);
    return zrt_coop_run(threads);
}

static const ZGameDiscSpec discs[] = {
    {"disc 1", "SLUS_204.69", "SLUS-20469", 59940},
};

const ZGameModule x1_game_module = {
    "x1", "Episode I", discs, 1, "main.zpk", run, 0,
};
