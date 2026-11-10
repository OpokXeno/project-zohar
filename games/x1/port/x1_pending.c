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

/* The packet list of the original renderer. Callers that still ask for packet memory get none. */
X1_PENDING void *x1_xglPacketGetCurrent(void) {
    return 0;
}
X1_PENDING void x1_xglPacketInterpolate(void) {}

/* The studio thread's cameras and lights (the vector math file of the system library). */
X1_PENDING int x1_StudioEntrySkip;
