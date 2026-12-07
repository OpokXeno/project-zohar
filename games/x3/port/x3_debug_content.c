/* The game's debug content, declared once per session (the module's register_debug). For now the script
 * debugger and the detectors. The panels, actions and world tools of the other games come with their own files. */
#include "x3_debug_content.h"

#include "x3_detectors.h"
#include "x3_script_debug.h"

#include "zohar/zdbg_content.h"

void x3_debug_register(void) {
    x3_script_debug_register();
    x3_detectors_register();
    zdbg_add_layout("scripts", "overlay.layout.scripts",
                    "x3.script_threads,x3.script_debugger,x3.script_calls,x3.script_memory");
}
