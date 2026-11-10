#include "common.h"
#include "shared.h"
#include "main/xgl_thread.h"
#include "xgl_thread.h"
#include "main/xgl_studio.h"
#include "zohar/zrt.h"

extern void x1_xglRenderEntry(void *argument);
extern void x1_xglCdControlThread(void *argument);
extern void x1_ControlEntry(void *argument);

/* The four system threads: the renderer, the file service thread, the studio
 * and the main control thread. xglSleep() hands control from one to the next
 * in this order. The original built them on kernel threads with a semaphore
 * and gave each a priority and a stack carved from main memory. Here they are
 * the runtime's cooperative threads, which run one at a time in the same order. */
#define XGL_THREAD_COUNT 4

static void render_thread(void) {
    x1_xglRenderEntry(0);
}

static void file_thread(void) {
    x1_xglCdControlThread(0);
}

static void studio_thread(void) {
    x1_xglStudioEntry(0);
}

static void control_thread(void) {
    x1_ControlEntry(0);
}

static ZrtCoop *sThreads;
static int sExitReason;

/* The session's turn on the thread that runs the others: window events, input, the overlay.
 * A program without a session (a test) does not define it. */
extern void x1_session_main_turn(void *user) __attribute__((weak));

/*
 * Runs the system threads, the first one first, until the game asks to exit.
 * The original looped here forever: it woke the current thread, waited for the
 * rotate signal and advanced to the next thread.
 */
void x1_xglThreadRotate(void) {
    sExitReason = zrt_coop_run(sThreads);
}

/* The reason the threads stopped with, for the session that started them. */
int x1_xglThreadExitReason(void) {
    return sExitReason;
}

/* Lets the next system thread run and returns when the turn comes back. */
void x1_xglSleep(void) {
    zrt_coop_yield();
}

/* Creates the system threads. They start in x1_xglThreadRotate. */
void x1_xglThreadInitial(void) {
    static void (*const entries[XGL_THREAD_COUNT])(void) = {render_thread, file_thread, studio_thread, control_thread};

    sThreads = zrt_coop_create(XGL_THREAD_COUNT, entries, 0);
    if (x1_session_main_turn)
        zrt_coop_set_main_turn(sThreads, x1_session_main_turn, 0);
}
