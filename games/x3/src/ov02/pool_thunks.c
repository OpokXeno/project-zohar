/*
 * Battle TU 88: 0x00ab12b8..0x00ab1310 (3 functions). Three one-call wrappers over the pool and sound helpers.
 */
#include "common.h"
#include "main/poolBlock.h"

/* Allocates a pool block of size bytes and returns it. */
void *x3_bufferAllocThunk(s32 size) {
    return x3_poolBlockAlloc(size);
}

/* Frees a pool block when releaseBlock is not null. */
void x3_poolBlockFreeIf(void *releaseBlock) {
    if (releaseBlock != 0) {
        x3_poolBlockFree(releaseBlock);
    }
}

void x3_seResetInitialized(void);

/* Resets the sound effect initialization through seResetInitialized. */
void x3_seInitFlagClearThunk(void) {
    x3_seResetInitialized();
}
