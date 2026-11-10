/* Stand-ins for game functions whose files are not ported yet.
 *
 * Each one is a weak definition: the real function replaces it at link time when its file
 * joins the build, and the stand-in is then deleted from this file. A stand-in does nothing
 * except, for drawing and sound, note once that it was reached. The list is the map of what
 * the running session still lacks. */
#include "x1_frame.h"
#include "x1_port.h"

#include "zohar/zlog.h"
#include "zohar/zrt.h"

#define X1_PENDING __attribute__((weak))

static void note_once(int *noted, const char *what) {
    if (!*noted) {
        *noted = 1;
        zlog_write(zlog_channel("x1"), ZLOG_INFO, "not ported yet: %s", what);
    }
}

/* The debug switch for 60 frames per second (defined by the pause menu's enemy page). */
X1_PENDING int x1_FLAG_FRAME_60;

/* The model library's per-frame work. */
X1_PENDING void x1_nmlModelConstruct(void) {}
X1_PENDING void x1_nmlModelFlush(void) {
    static int noted;
    note_once(&noted, "the model library's flush");
}
X1_PENDING void x1_nmlModelFlushClear(void) {}
X1_PENDING int x1_nmlModelIsBackBufferRequest(void) {
    return 0;
}
X1_PENDING void x1_nmlModelSendPacketChangeSignal(void) {}

/* The effect library's draw. */
X1_PENDING void x1_sefDrawEffect3D(void) {}

/* Text. */
X1_PENDING void x1_xglFontFlush(void) {}

/* The packet list of the original renderer. Callers that still ask for packet memory get none. */
X1_PENDING void *x1_xglPacketGetCurrent(void) {
    return 0;
}
X1_PENDING void x1_xglPacketInterpolate(void) {}

/* The per-frame hand-over of sound requests to the sound driver. */
X1_PENDING void x1_xglSendSePacket(void) {}

/* The game's control thread: start-up, logos, title, and from there the whole game. Until it
 * is ported, the thread draws a moving bar through the game's own frame, so that a session
 * shows the ported threads, files, input and frame control at work. */
X1_PENDING void x1_ControlEntry(void *argument) {
    int turn = 0;
    ZrState state;
    (void)argument;
    for (;;) {
        ZrFrame *frame = x1_frame_current();
        int x = (turn * 4) % (ZR_GAME_WIDTH + 64) - 64;
        Zr2dVertex corners[2] = {{x * 16, 200 * 16, 0, 0x80C0C0C0u, 0, 0, 1, 255},
                                 {(x + 64) * 16, 248 * 16, 0, 0x80C0C0C0u, 0, 0, 1, 255}};
        zr_state_default(&state);
        zr_2d_set_state(frame, &state);
        zr_2d_sprite(frame, corners);
        turn++;
        zrt_coop_yield();
    }
}

/* The studio thread's cameras and lights (the vector math file of the system library). */
X1_PENDING int x1_StudioEntrySkip;
X1_PENDING void x1_xglCameraInit() {
}
X1_PENDING void x1_xglCameraMove() {
}
X1_PENDING void x1_xglCameraTravelProc() {
}
X1_PENDING void x1_xglLightInit() {
}
