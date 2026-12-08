#include "common.h"
#include "shared.h"
#include "main/memPool.h"
#include "main/xc_decode.h"
#include "main/xglCdReadQueue.h"
#include "x3_original_defect.h"
#include "zohar/zmem.h"

/* The menu pool and the load completion flags.
 *
 * Port: the original kept addresses in the pool state and in the block headers as 32-bit words.
 * The state holds pointers now. The header keeps its 0x0C bytes, because the block layout (a block
 * at each 0x800 boundary, the header right below it, the free routine writing the link of the next
 * header through the end of a block) depends on it: the link to the block before is a 32-bit
 * reference of the game memory range (zref), where the menu pool always lies. */

/* Header of a memory-pool block; it sits 0x0C bytes before the block address handed out to callers. */
typedef struct MemPoolBlock {
    /* 0x00 */ s32 blockSizeCopy;
    /* 0x04 */ s32 footprintBytes;
    /* 0x08 */ zref previousBlock;
} MemPoolBlock;

_Static_assert(sizeof(MemPoolBlock) == 0xC, "the menu pool's block header keeps the original's 0x0C bytes");

#define MEM_POOL_ALIGN 0x800
/* The header plus the rounding to the next 0x800 boundary: 0xC + 0x7FF. */
#define MEM_POOL_ROUND (sizeof(MemPoolBlock) + MEM_POOL_ALIGN - 1)

static MemPoolBlock *blockHeader(u8 *block) {
    return (MemPoolBlock *)(block - sizeof(MemPoolBlock));
}

/* The next 0x800 boundary of address + bytes after a header. */
static u8 *poolRoundUp(u8 *address, size_t bytes) {
    return (u8 *)(((uintptr_t)address + bytes + MEM_POOL_ROUND) & ~(uintptr_t)(MEM_POOL_ALIGN - 1));
}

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

static s32 x3_memPoolSize;
static s32 x3_memPoolInitialSize;
static u8 *x3_memPoolFirstBlock;
static u8 *x3_memPoolTop;
static u8 *x3_memPoolLastBlock;
static u8 *x3_memPoolBase;

/* Starts the pool over [address, address + size): the first block sits at the next 0x800 boundary after its 0x0C
 * header, and one block of one byte is allocated there (memPoolFlush calls this again with the same base and size). */
void x3_memPoolInit(void *address, s32 size) {
    u8 *firstBlock = poolRoundUp((u8 *)address, 0);

    x3_memPoolInitialSize = size;
    x3_memPoolSize = size;
    x3_memPoolTop = firstBlock;
    x3_memPoolLastBlock = firstBlock;
    x3_memPoolFirstBlock = firstBlock;
    x3_memPoolBase = (u8 *)address;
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
void *x3_memPoolAlloc(s32 requestedBytes) {
    u8 *blockAddress;
    u8 *oldTop;
    u8 *previousBlock;
    u8 *newTop;
    s32 blockFootprintBytes;
    MemPoolBlock *memPoolHeader;

    oldTop = x3_memPoolTop;
    previousBlock = x3_memPoolLastBlock;
    memPoolHeader = blockHeader(oldTop);
    memPoolHeader->previousBlock = zref_from_ptr(previousBlock);
    newTop = poolRoundUp(oldTop, (size_t)(ptrdiff_t)requestedBytes);
    blockAddress = oldTop;
    blockFootprintBytes = (s32)(newTop - oldTop);
    x3_memPoolTop = newTop;
    memPoolHeader->footprintBytes = blockFootprintBytes;
    memPoolHeader->blockSizeCopy = blockFootprintBytes;
    x3_memPoolLastBlock = oldTop;
    return blockAddress;
}

/* Frees the block at address: its footprint is merged into the block before it (the previousBlock link), then the
 * top of the pool is repaired by memPoolRestoreTop. */
void x3_memPoolFree(void *address) {
    u8 *block = (u8 *)address;
    s32 mergedSize;
    u8 *nextAddress;
    u8 *freedBlockEnd;
    MemPoolBlock *memPoolHeader;
    MemPoolBlock *nextMemPoolHeader;

    /* PORT: a null block (menuPad.c frees one when its allocation fails) reads the header below address 0 on the
     * console. B25: memPoolFree of a null block reads and writes below address 0. */
    if (block == 0) {
        X3_ORIGINAL_DEFECT(B25, "memPoolFree of no block");
        return;
    }
    memPoolHeader = blockHeader(block);
    nextAddress = (u8 *)zref_to_ptr(memPoolHeader->previousBlock);
    nextMemPoolHeader = blockHeader(nextAddress);
    if (block != nextAddress) {
        mergedSize = nextMemPoolHeader->footprintBytes + memPoolHeader->footprintBytes;
        nextMemPoolHeader->footprintBytes = mergedSize;
        freedBlockEnd = block + memPoolHeader->footprintBytes;
        if (freedBlockEnd < x3_memPoolTop) {
            /* The previousBlock word of the header of the block that follows. */
            blockHeader(freedBlockEnd)->previousBlock = zref_from_ptr(nextAddress);
        }
        memPoolHeader->previousBlock = zref_from_ptr(block);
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
    u8 *blockAddress = x3_memPoolFirstBlock;
    MemPoolBlock *header = blockHeader(blockAddress);

    while (blockAddress + header->footprintBytes < x3_memPoolTop) {
        blockAddress += header->footprintBytes;
        header = blockHeader(blockAddress);
    }
    if (header->footprintBytes != header->blockSizeCopy) {
        header->footprintBytes = header->blockSizeCopy;
        x3_memPoolTop = blockAddress + header->blockSizeCopy;
        x3_memPoolLastBlock = blockAddress;
    }
}

static s32 x3_completionDoneFlags;

/* Completion callback: clears the request done flag in completionDoneFlags. The read queue calls it with the read
 * request, which carries the done flag that completionRequestStart gave as the callback's parameter. */
void x3_completionRequestClearFlag(void *completedRequest) {
    x3_completionDoneFlags &= ~((CdFileRequest *)completedRequest)->callbackParam;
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

/* Starts the load of file key into buffer through xcLoadFile. When the load is accepted, doneFlag is set in
 * completionDoneFlags and stays set until completionRequestClearFlag runs at completion. Returns 1 when accepted, else
 * 0. */
s32 x3_completionRequestStart(void *buffer, s32 key, s32 doneFlag) {
    XcLoadCommand completionRequest;
    s32 succeeded;

    x3_xcBlockClear(&completionRequest);
    completionRequest.key = key;
    completionRequest.completionCallback = x3_completionRequestClearFlag;
    completionRequest.buffer = buffer;
    completionRequest.channel = 0;
    completionRequest.callbackParam = doneFlag;
    succeeded = x3_xcLoadFile(&completionRequest);
    if (succeeded != 0) {
        x3_completionFlagsSet(doneFlag);
        succeeded = 1;
    }
    return succeeded;
}

/* The buffer cursor kept in .sdata after the pool state. */
unsigned char *x3_gBufferCursor = 0;
