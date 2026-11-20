#include "common.h"
#include "shared.h"
#include "main/xgl_thread.h"
#include "main/pad.h"
#include "main/sef_print.h"
#include "main/xgl_font.h"
#include "main/xgl_render.h"

extern u8 *buffer;

void x2_tracePrint(const char *format, ...);



extern const char x2_tracePrintFormat[];
extern const char x2_tracePrintFormat[8];

/* Word of sefUpdateEntryTransforms (sef.c). */
int x2_sefFallbackVectorFlag = 0;

/* Shows the reset message until SELECT and START are held together. */
void x2_resetWaitForPad(void) {
    while ((x2_PadData[0].heldAndPressed & (PAD_SELECT | PAD_START)) != (PAD_SELECT | PAD_START)) {
        x2_xglFontDebugPrintf(8, 8, "RESET");
        x2_xglRenderClearFrame();
        x2_xglSleep();
    }
}

void x2_tracePrint(const char *format, ...) {
    va_list args;
    char buffer[0x100];

    va_start(args, format);
    vsprintf(buffer, format, args);
    printf(x2_tracePrintFormat, buffer);
    va_end(args);
}

/* Log call sites use this variadic no-op (lightSetLogDump passes a vector, a format and an index): it spills
 * its arguments and returns. */
void x2_LOG(const void *data, const char *format, ...) {}

/* Scene flags of the sv line and image functions. */
unsigned int x2_svSceneFlags = 0;
