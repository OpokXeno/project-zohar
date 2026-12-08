#include "common.h"
#include "main/xgl_pad.h"

typedef int s32;
typedef unsigned int u32;

extern PadRecord x3_PadData[];
void x3_assertFailed(const char *message, const char *file, int line);

#define PAD_PORT_COUNT 8U

/* Returns the pad record of controller port `port`; the assert allows ports 0 to 7. */
PadRecord *x3_padGetPortData(u32 port) {
    if (port >= PAD_PORT_COUNT) {
        x3_assertFailed("(0<= nPort) && (nPort < 8)", "pad.euc.c", 0x19A);
    }
    return &x3_PadData[port];
}

/* Nonzero when every bit of buttons was pressed this frame (pad->pressed). */
s32 x3_padPressedAll(PadRecord *pad, s32 buttons) {
    return (~pad->pressed & buttons) == 0;
}

/* Nonzero when every bit of buttons is held (pad->held). */
s32 x3_padHeldAll(PadRecord *pad, s32 buttons) {
    return (~pad->held & buttons) == 0;
}
