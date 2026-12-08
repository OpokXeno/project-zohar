/* Stand-ins for the functions whose files are not ported yet.
 *
 * Each is weak, so the real function takes its place the moment its file joins the build, and
 * each starts with ZDBG_STAND_IN, which counts its calls for the report of an automated run
 * (zohar/zdbg_stand_in.h). An integration that ports a file removes its group from here. */
#include "x3_port.h"

#include "zohar/zdbg_stand_in.h"
#include "zohar/zlog.h"

#define X3_PENDING __attribute__((weak))

/* Episode II's port library has stand-ins of the same names for the same debug windows, and the
 * program links both libraries whole. On Windows the weak definitions of two objects whose first
 * symbol is the same string get default symbols of the same name, which lld-link refuses as
 * duplicates, so there Episode III's stand-ins are ordinary definitions that both games share. */
#if defined(_WIN32)
#define X3_PENDING_SHARED
#else
#define X3_PENDING_SHARED X3_PENDING
#endif

/* ---- The debug windows of the heap viewer (main/heap_test.c) and of the screen monitor ----
 * (main/screenMonitor.c). No file of the game holds them. */

struct WindowCreateParam;
struct HeapMapLayout;
struct HeapWindowRow;

X3_PENDING_SHARED int testWindowCreate(struct WindowCreateParam *pParam, int parentWindow) {
    ZDBG_STAND_IN();
    return -1;
}
X3_PENDING_SHARED int testWindowFindByName(int parentWindow, const char *pName) {
    ZDBG_STAND_IN();
    return -1;
}
X3_PENDING_SHARED void testWindowShow(int window) {
    ZDBG_STAND_IN();
}
X3_PENDING_SHARED void *testWindowGetUserData(int window) {
    ZDBG_STAND_IN();
    return 0;
}
X3_PENDING_SHARED void testWindowGetInfo(int window, struct HeapMapLayout *pInfo) {
    ZDBG_STAND_IN();
}
X3_PENDING_SHARED void testWindowDrawLine(int window, int x0, int y0, int x1, int y1, unsigned int color) {
    ZDBG_STAND_IN();
}
X3_PENDING_SHARED void testWindowAddRow(int window, struct HeapWindowRow *pRow) {
    ZDBG_STAND_IN();
}
X3_PENDING_SHARED void testWindowClearRows(void) {
    ZDBG_STAND_IN();
}
X3_PENDING_SHARED void testWindowSetColumnTable(int window, const unsigned char *table) {
    ZDBG_STAND_IN();
}
X3_PENDING_SHARED void testWindowSetRefreshCallback(int window, void (*refresh)(int)) {
    ZDBG_STAND_IN();
}
X3_PENDING void debugWindowPrintf(const char *pText, int window) {
    ZDBG_STAND_IN();
}
X3_PENDING_SHARED void testOverlayMenuOpen(int menuIndex, int a, int b, int c, int d) {
    ZDBG_STAND_IN();
}
