/* The debug option of the port (x1_debug_tools.h). */
#include "x1_debug_tools.h"

static int enabled;

int x1_debug_tools_enabled(void) {
    return enabled;
}

void x1_debug_tools_set_enabled(int on) {
    enabled = on != 0;
    x1_xglFontDebugPrintEnable(enabled);
}
