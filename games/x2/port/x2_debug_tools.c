/* The debug option of the port (x2_debug_tools.h). */
#include "x2_debug_tools.h"
#include "x2_options.h"

/* A weak reference: a program that links only some of the game's libraries (the tests) has no
 * font code and the switch then does nothing. */
__attribute__((weak)) void x2_xglFontDebugPrintEnable(int enable);

static int enabled;

int x2_debug_tools_enabled(void) {
    return enabled;
}

void x2_debug_tools_set_enabled(int on) {
    enabled = on != 0;
    if (x2_xglFontDebugPrintEnable)
        x2_xglFontDebugPrintEnable(enabled);
}

int x2_debug_tools_read_option(void) {
    if (!x2_option(X2_OPTION_DEBUG_MENUS))
        return 0;
    x2_debug_tools_set_enabled(1);
    return 1;
}
