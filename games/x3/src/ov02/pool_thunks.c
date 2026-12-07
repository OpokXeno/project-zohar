/*
 * Battle TU 88: 0x00ab12b8..0x00ab1310 (3 functions). Three one-call wrappers over the pool and sound helpers.
 */
#include "common.h"

typedef int s32;
s32 x3_poolBlockAlloc();

/* Allocates a pool block and drops the handle (its callers use it for the side effect). */
void x3_bufferAllocThunk(void) {
    x3_poolBlockAlloc();
}

s32 x3_poolBlockFree();

/* Frees a pool block when releaseBlock is nonzero. */
void x3_poolBlockFreeIf(s32 releaseBlock) {
    if (releaseBlock != 0) {
        x3_poolBlockFree();
    }
}

void x3_seResetInitialized(void);

/* Resets the sound effect initialization through seResetInitialized. */
void x3_seInitFlagClearThunk(void) {
    x3_seResetInitialized();
}
