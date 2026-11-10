/*
 * OV12 original TU 12: 0x00a0f340..0x00a0f490 (4 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_debug_flags.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_singleton_id.h"

/* Assertion expression and source location used by the guards below. */
const char x1_debugFlagsAssertFlagsNotNil[16] = "pFlags != NIL";
const char x1_debugFlagsSourcePath[24] = "../rg_debug_flags.euc.c";

/* Disables the mode and sets the five flags to 1. */
static void _InitRgDebugFlags(RgDebugFlags *flags) {
    if (flags == 0) {
        x1_assert_prog(x1_debugFlagsAssertFlagsNotNil, x1_debugFlagsSourcePath, 16);
    }
    flags->modeEnabled = 0;
    flags->flags[0] = 1;
    flags->flags[1] = 1;
    flags->flags[2] = 1;
    flags->flags[3] = 1;
    flags->flags[4] = 1;
}

static void _DestructRgDebugFlags(RgDebugFlags *flags) {
    if (flags == 0) {
        x1_assert_prog(x1_debugFlagsAssertFlagsNotNil, x1_debugFlagsSourcePath, 27);
    }
}

static void _WrapperDestruct(void *pFlags) {
    _DestructRgDebugFlags(pFlags);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pFlags, x1_debugFlagsSourcePath, 29);
}

/* Returns the debug flags singleton, creating it on first use. */
RgDebugFlags *x1_InstanceOfRgDebugFlags(void) {
    RgDebugFlags *pFlags;

    pFlags = x1_RgSingletonIDGet(RG_SINGLETON_DEBUG_FLAGS);
    if (pFlags == 0) {
        pFlags = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgDebugFlags), x1_debugFlagsSourcePath, 39);
        _InitRgDebugFlags(pFlags);
        x1_RgSingletonIDEntry(RG_SINGLETON_DEBUG_FLAGS, pFlags, _WrapperDestruct);
    }
    return pFlags;
}
