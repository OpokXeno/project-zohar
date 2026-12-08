/* The occlusion test of the lens flares, see x3_flare.h. */
#include "x3_flare.h"

#include "zohar/zlog.h"

void x3_flare_light_test(ZrState *state, int x, int y, uint32_t depth) {
    static int told;

    (void)x;
    (void)y;
    (void)depth;
    /* No depth reference at one pixel in the render services yet: no test. */
    state->depth_test = ZR_DEPTH_ALWAYS;
    if (!told) {
        told = 1;
        zlog_write(zlog_channel("x3.effect"), ZLOG_INFO, "lens flares are drawn without the occlusion test of their light");
    }
}
