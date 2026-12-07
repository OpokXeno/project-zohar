#include "common.h"
#include "shared.h"

typedef int s32;

/* Header of a memory-pool block; it sits 0x0C bytes before the block address handed out to callers. */
typedef struct MemPoolBlock {
    /* 0x00 */ s32 blockSizeCopy;
    /* 0x04 */ s32 footprintBytes;
    /* 0x08 */ s32 previousBlock;
} MemPoolBlock;

/* Number of decimal digits of number (1 for 0 to 9). */
s32 x3_unsignedDecimalDigits(u32 number) {
    s32 digits;
    u32 remaining;

    remaining = number;
    digits = 1;
    if (remaining >= 0xAU) {
        do {
            remaining = remaining / 10U;
            digits += 1;
        } while (remaining >= 0xAU);
    }
    return digits;
}

extern s32 x3_memPoolSize;
extern s32 x3_memPoolInitialSize;
extern s32 x3_memPoolFirstBlock;
extern s32 x3_memPoolTop;
extern s32 x3_memPoolLastBlock;
extern s32 x3_memPoolBase;
s32 x3_memPoolAlloc(s32 requestedBytes);
void x3_memPoolInit(s32 address, s32 size);

/* Starts the pool over [address, address + size): the first block sits at the next 0x800 boundary after its 0x0C
 * header, and one block of one byte is allocated there (memPoolFlush calls this again with the same base and size). */
void x3_memPoolInit(s32 address, s32 size) {
    s32 firstBlock = ((u32)address + 0x80B) & ~0x7FF;

    x3_memPoolInitialSize = size;
    x3_memPoolSize = size;
    x3_memPoolTop = firstBlock;
    x3_memPoolLastBlock = firstBlock;
    x3_memPoolFirstBlock = firstBlock;
    x3_memPoolBase = address;
    x3_memPoolFirstBlock = x3_memPoolAlloc(1);
}

/* Clears the pool state (base, top, last block, first block and sizes) to 0. */
void x3_memPoolReset(void) {
    x3_memPoolBase = 0;
    x3_memPoolLastBlock = 0;
    x3_memPoolTop = 0;
    x3_memPoolFirstBlock = 0;
    x3_memPoolInitialSize = 0;
    x3_memPoolSize = 0;
}

/* Takes requestedBytes from the top of the pool. The block header sits 0x0C bytes below the returned address; its
 * footprint is rounded up to the next 0x800 boundary and recorded in the header. */
s32 x3_memPoolAlloc(s32 requestedBytes) {
    s32 blockAddress;
    s32 oldTop;
    s32 previousBlock;
    s32 newTop;
    s32 blockFootprintBytes;
    MemPoolBlock *memPoolHeader;

    oldTop = x3_memPoolTop;
    previousBlock = x3_memPoolLastBlock;
    memPoolHeader = (MemPoolBlock *)(oldTop - 0xC);
    memPoolHeader->previousBlock = previousBlock;
    newTop = ((oldTop + requestedBytes) + 0x80B) & (~0x7FF);
    blockAddress = oldTop;
    blockFootprintBytes = newTop - oldTop;
    x3_memPoolTop = newTop;
    memPoolHeader->footprintBytes = blockFootprintBytes;
    memPoolHeader->blockSizeCopy = blockFootprintBytes;
    x3_memPoolLastBlock = oldTop;
    return blockAddress;
}

void x3_memPoolRestoreTop(void);

/* Frees the block at address: its footprint is merged into the block before it (the previousBlock link), then the
 * top of the pool is repaired by memPoolRestoreTop. */
void x3_memPoolFree(s32 address) {
    s32 mergedSize;
    s32 nextAddress;
    s32 freeEndBelowTop;
    u32 freedBlockEnd;
    u32 poolTop;
    MemPoolBlock *memPoolHeader;
    MemPoolBlock *nextMemPoolHeader;

    memPoolHeader = (MemPoolBlock *)(address - 0xC);
    nextAddress = memPoolHeader->previousBlock;
    nextMemPoolHeader = (MemPoolBlock *)(nextAddress - 0xC);
    if (address != nextAddress) {
        poolTop = x3_memPoolTop;
        mergedSize = nextMemPoolHeader->footprintBytes + memPoolHeader->footprintBytes;
        nextMemPoolHeader->footprintBytes = mergedSize;
        freedBlockEnd = address + memPoolHeader->footprintBytes;
        freeEndBelowTop = freedBlockEnd < poolTop;
        if (freeEndBelowTop != 0) {
            ((s32 *)freedBlockEnd)[-1] = nextAddress;
        }
        memPoolHeader->previousBlock = address;
        x3_memPoolRestoreTop();
    }
}

/* Re-initializes the pool with its base and initial size. */
void x3_memPoolFlush(void) {
    x3_memPoolInit(x3_memPoolBase, x3_memPoolInitialSize);
}

/* Repairs the top of the pool after a free: walks the blocks from memPoolFirstBlock up to memPoolTop, and when the last
 * block footprint differs from its saved copy, restores that footprint and the top and last-block values. */
void x3_memPoolRestoreTop(void) {
    s32 blockAddress = x3_memPoolFirstBlock;
    MemPoolBlock *blockHeader = (MemPoolBlock *)blockAddress - 1;

    while ((u32)(blockAddress + blockHeader->footprintBytes) < (u32)x3_memPoolTop) {
        blockAddress += blockHeader->footprintBytes;
        blockHeader = (MemPoolBlock *)blockAddress - 1;
    }
    if (blockHeader->footprintBytes != blockHeader->blockSizeCopy) {
        blockHeader->footprintBytes = blockHeader->blockSizeCopy;
        x3_memPoolTop = blockAddress + blockHeader->blockSizeCopy;
        x3_memPoolLastBlock = blockAddress;
    }
}

extern s32 x3_completionDoneFlags;

/* The XcLoadCommand of the load functions (include/main/xc_decode.h), filled in by completionRequestStart: read queue
 * index, file key, destination buffer, completion callback and its parameter (the done flag to clear). */
typedef struct CompletionRequest {
    /* 0x00 */ s32 channel;
    /* 0x04 */ s32 key;
    /* 0x08 */ s32 buffer;
    /* 0x0C */ void (*completionCallback)(struct CompletionRequest *completedRequest);
    /* 0x10 */ s32 doneFlag;
} CompletionRequest;

/* Completion callback: clears the request done flag in completionDoneFlags. */
void x3_completionRequestClearFlag(CompletionRequest *completedRequest) {
    x3_completionDoneFlags &= ~completedRequest->doneFlag;
}

/* Clears every completion done flag. */
void x3_completionFlagsReset(void) {
    x3_completionDoneFlags = 0;
}

/* Sets the completion done flag bits in mask. */
void x3_completionFlagsSet(s32 mask) {
    x3_completionDoneFlags |= mask;
}

/* Nonzero when any completion done flag is set. */
s32 x3_completionFlagsAny(void) {
    return x3_completionDoneFlags > 0;
}

/* Nonzero when a completion done flag in mask is set. */
s32 x3_completionFlagsTest(s32 mask) {
    return (x3_completionDoneFlags & mask) > 0;
}

void x3_xcBlockClear(void *blockAddress);
s32 x3_xcLoadFile();
void x3_completionRequestClearFlag(CompletionRequest *completedRequest);
void x3_completionFlagsSet(s32 mask);

/* Starts the load of file key into buffer through xcLoadFile. When the load is accepted, doneFlag is set in
 * completionDoneFlags and stays set until completionRequestClearFlag runs at completion. Returns 1 when accepted, else
 * 0. */
s32 x3_completionRequestStart(s32 buffer, s32 key, s32 doneFlag) {
    CompletionRequest completionRequest; /* compiler-managed */
    s32 succeeded;

    x3_xcBlockClear(&completionRequest.channel);
    completionRequest.key = key;
    completionRequest.completionCallback = x3_completionRequestClearFlag;
    completionRequest.buffer = buffer;
    completionRequest.channel = 0;
    completionRequest.doneFlag = doneFlag;
    succeeded = x3_xcLoadFile(&completionRequest.channel);
    if (succeeded != 0) {
        x3_completionFlagsSet(doneFlag);
        succeeded = 1;
    }
    return succeeded;
}

/* Pool state, load completion flags and the buffer cursor kept in .sdata (address order). */
s32 x3_memPoolSize = 0;
s32 x3_memPoolInitialSize = 0;
s32 x3_memPoolFirstBlock = 0;
s32 x3_memPoolTop = 0;
s32 x3_memPoolLastBlock = 0;
s32 x3_memPoolBase = 0;
s32 x3_completionDoneFlags = 0;
unsigned char *x3_gBufferCursor = 0;
