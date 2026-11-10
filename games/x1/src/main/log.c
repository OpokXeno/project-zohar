#include "common.h"
#include "main/xgl_thread.h"
#include "main/xgl_render.h"

/* Logging stub: the format and arguments are ignored. */
void x1_LOG(const char *format, ...) {}

/* Clears the render frame, then sleeps forever. */
void x1_ItaiTest(void) {
    x1_xglRenderClearFrame();
    for (;;) {
        x1_xglSleep();
    }
}
