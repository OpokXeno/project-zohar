/* Weak stand-ins the debug tools group needs from files of other groups (see x1_pending.c).
 *
 * x1_xglFontDebugPrintEnable is the switch of the font's debug print that main/xgl_font.c
 * receives with the test screens' entry. Until it is there the debug option opens the tools
 * without their text. */
#include "x1_debug_tools.h"
#include "x1_run_report.h"

#define X1_PENDING __attribute__((weak))

X1_PENDING void x1_xglFontDebugPrintEnable(int enable) {
    X1_PENDING_CALLED();
    (void)enable;
}

/* The party page of the debug menu (page 5), defined by main/endou_test.c. */
X1_PENDING void x1_PauseMenuPagePartyDebug(void) {
    X1_PENDING_CALLED();
}
