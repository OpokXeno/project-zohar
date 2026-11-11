/* The debug option of the port (x1_debug_tools.h). */
#include "x1_debug_tools.h"
#include "x1_options.h"

static int enabled;

int x1_debug_tools_enabled(void) {
    return enabled;
}

void x1_debug_tools_set_enabled(int on) {
    enabled = on != 0;
    x1_xglFontDebugPrintEnable(enabled);
}

int x1_debug_tools_read_option(void) {
    if (!x1_option(X1_OPTION_DEBUG_MENUS))
        return 0;
    x1_debug_tools_set_enabled(1);
    return 1;
}
