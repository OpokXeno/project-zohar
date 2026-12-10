#include "common.h"
#include "shared.h"
#include "main/assert_fail.h"
#include "debug_break.h"
#include "main/heap_test.h"
#include "main/xgl_pad.h"

/* The RgHeap allocator with its six heaps, its checks and dumps, and the windows of the heap viewer.
 *
 * Port: the block header holds two pointers, so it grows from 0x40 bytes and keeps a multiple of
 * 16 bytes (the payload alignment the allocator checks). Every size the code derives from it is
 * sizeof. The heaps are an array of the head record, which the original kept 0x20 bytes apart.
 * The window rows of the heap viewer carry the heap or the heap id in one pointer slot (the
 * window's user data) and their callbacks as typed function pointers. */

extern PadRecord x3_PadData[2];

struct RgHeap;
void x3_InitRgHeap(struct RgHeap *pHeap, void *pMemory, int arenaSize);

/* Number of RgHeap heaps (heap 5 holds the actor matrices; the assert text names this value HEAP_MAX). */
#define HEAP_MAX 6

/* Size of one heap arena (the 2048 bytes InitRgHeap is given). */
#define HEAP_ARENA_SIZE 0x800

/* Smallest block a heap keeps: one RgHeapBlock header (0x40 on 32-bit, 0x50 on 64-bit) plus one byte. */
#define HEAP_MIN_BLOCK_SIZE ((u32)sizeof(struct RgHeapBlock) + 1)

/* Length of the block magic stamp (RgHeapBlock.magic holds it plus a terminator). */
#define HEAP_MAGIC_SIZE 15

/* Heap map: 256 pixels wide, painted over the arena in colour HEAP_MAP_ARENA_COLOR and the blocks in
 * HEAP_MAP_BLOCK_COLOR. */
#define HEAP_MAP_WIDTH 256

/* mapStride that InitRgHeap stores; the map row length and the bytes per map cell. */
#define HEAP_MAP_STRIDE_DEFAULT 0x100

/* Allocation granularity: payload sizes are rounded up to 64 bytes, and payloads are 16-byte aligned. */
#define HEAP_BLOCK_GRANULE 64
#define HEAP_PAYLOAD_ALIGN 16

#define BYTE_OFFSET(base, offset) ((u8 *)(base) + (offset))
#define HEAP_MAP_ARENA_COLOR 0x80000080
#define HEAP_MAP_BLOCK_COLOR 0x80008080
#define HEAP_ALLOC_WINDOW_X 10
#define HEAP_ALLOC_WINDOW_Y 120
#define HEAP_ALLOC_WINDOW_WIDTH 480
#define HEAP_ALLOC_WINDOW_HEIGHT 200

/* Pad buttons of the heap map window that double or halve mapStride (the zoom of the map), and the clamp range of
 * mapStride. */
#define HEAP_MAP_ZOOM_DOUBLE_BUTTON 0x10

#define HEAP_MAP_ZOOM_HALVE_BUTTON 0x80
#define HEAP_MAP_STRIDE_MIN 1
#define HEAP_MAP_STRIDE_MAX 0x10000

/*
 * RgHeapBlock: the fixed 0x40-byte header RgHeapAlloc places immediately
 * before the block it returns (RgHeapDumpBlock reads it at payloadAddress - 0x40).
 * chainPrev/chainNext link the block into whichever circular list currently owns it
 * (RgHeap's free chain from _SetHeapHead, or its allocated chain from
 * _Link/_InsertNext), evidenced by "pre %p next %p\n". blockLength is the block's
 * byte size and mark is set/cleared by _MarkAlloc/_UnmarkAlloc/_IsAllocated,
 * evidenced by "size %p mark %d\n" (blockLength itself is dumped through %p in that
 * string). module and line record the RgHeapAlloc call site (module is
 * strncpy'd from its source_file argument and terminated at module[31]),
 * evidenced by "module '%s' line %d\n". The dumps print module + 1, and
 * RgHeapFree reads module[0] as the owning heap id before it looks the heap
 * up. magic holds the 15-character
 * s_szMagicString stamp _SetMagicString/_IsCollectMagicString read and write
 * at block+0x30. Every byte from 0x00 to 0x3F is accounted for by these six
 * members (4+4+4+2+2+32+16 == 0x40).
 */
struct RgHeapBlock {
    struct RgHeapBlock *chainPrev;
    struct RgHeapBlock *chainNext;
    u32 blockLength;
    u16 mark;
    u16 line;
    char module[32];
    u8 magic[16];
} __attribute__((aligned(16))); /* the header keeps a multiple of 16 bytes with pointers of any size */

/*
 * The heap head: top and size are printed as "heap = %p top = %p size = %d",
 * +0x08 is the top of the free chain that the dump prints as "FREE MAP top",
 * +0x0C heads the allocated chain. +0x10 (mapStride) is stored as 0x100 by
 * InitRgHeap; heapWindowPaintMap uses it both as the map row length and as the
 * bytes per map cell.
 */
struct RgHeap {
    void *top;
    u32 arenaSize;
    struct RgHeapBlock *freeHead;
    struct RgHeapBlock *allocHead;
    int mapStride;
};



void x3_RgHeapDump_sub(struct RgHeap *pHeap, const char *pComment, const char *pSourceFile, int line);

void x3__Error(const char *pExpression, const void *unused, struct RgHeap *pHeap, const char *pSourceFile, int line);

extern unsigned char *x3_heapMagicStringPtr;
extern const char x3_heapMakeBlockComment[];

struct RgHeapBlock *x3__SetHeapHead(struct RgHeapBlock *heapBlock, u32 blockLength);

/* InstanceOfRgHeapById: the heap heapId (the original kept them 0x20 bytes apart; the record is larger with 8-byte
 * pointers, so they are an array of the record); its 0x800-byte arena is set up by the first call, tracked by a word
 * flag per id. */
static struct RgHeap heapInstances[HEAP_MAX];

static _Alignas(16) unsigned char heapArenas[HEAP_MAX][HEAP_ARENA_SIZE];
extern int x3_heapArenaInitialized[HEAP_MAX];

struct RgHeap *x3_InstanceOfRgHeapById(u32 heapId);


int x3_RgHeapIsInSelf(struct RgHeap *pHeap, void *payloadAddress);

void *x3_testWindowGetUserData(int window);

struct HeapMapLayout {
    unsigned char unmodeled_00[0xC];
    int rowCount;
};

void x3_testWindowGetInfo(int window, struct HeapMapLayout *pInfo);
void x3_testWindowDrawLine(int window, int x0, int y0, int x1, int y1, u32 color);

/* A row of a debug window: its two callbacks (the pad and the paint of the heap map), its name and line, the
 * window's user data (the heap of a map window, the heap id of a row of the overview) and the callback that opens
 * the row's window. */
typedef void (*HeapWindowCallback)(int window);
struct HeapWindowRow {
    HeapWindowCallback callbacks[2];
    char *pModuleName;
    u16 *pLine;
    unsigned char unmodeled_10[0x24];
    void *userData;
    unsigned char unmodeled_38[0x8];
    HeapWindowCallback windowCallback;
    unsigned char unmodeled_44[0xc];
};

/* A 0xa0-byte template: the HeapWindowRow the code copies, then 0x50 more bytes. */
struct HeapWindowRowTemplate {
    struct HeapWindowRow row;
    unsigned char unmodeled_50[0x50];
};

extern struct HeapWindowRowTemplate x3_heapWindowAllocRowTemplate;

void x3_testWindowAddRow(int window, struct HeapWindowRow *pRow);
void x3_testWindowClearRows(void);

struct WindowCreateParam {
    int x;
    int y;
    int width;
    int height;
    char name[32];
};

int x3_testWindowFindByName(int parentWindow, const char *pName);

void x3_testWindowShow(int window);

int x3_testWindowCreate(struct WindowCreateParam *pParam, int parentWindow);
void x3_testWindowSetRefreshCallback(int window, HeapWindowCallback refresh);

extern const char x3_heapAssertHeapNilFormat[40];
extern const char x3_heapMakeBlockComment[48];

/* The title of the allocation position window (the original string is Japanese). */
extern char x3_heapWindowAllocTitle[16];

/* Heap assert: prints the failed expression with its source position, dumps pHeap when it is set (else the NIL text),
 * then stops.
 *
 * The header line names the comment of the check (make block, init-2): its format has a %s that the original filled
 * from the comment, which its call happened to leave in the right place. The port passes it. The original stopped by
 * spinning for ever. The port reports the trap and returns, as its other traps do. */
void x3__Error(const char *pExpression, const void *comment, struct RgHeap *pHeap, const char *pSourceFile, int line) {
    printf("-------- Heap Assert %s ---------\n", comment != 0 ? (const char *)comment : "");
    printf("%s (in %s at %d)\n\n", pExpression, pSourceFile, line);
    if (pHeap != 0) {
        printf("heap = %p top = %p size = %d\n\n", (void *)pHeap, (void *)pHeap->top, pHeap->arenaSize);
        x3_RgHeapDump_sub(pHeap, "heap-dump", "test.euc.c", 41);
    } else {
        printf("%s", x3_heapAssertHeapNilFormat);
    }
    DEBUG_BREAK();
}

/* Format of the assert dump when there is no heap; the "gAMe sHoW" stamp at +0x10 is heapMagicStringPtr. */
const char x3_heapAssertHeapNilFormat[40] = "heap = NIL\n\0\0\0\0\0gAMe sHoW 2001.10.15";

/* Sets the chain links of heapBlock: chainPrev = pPre, chainNext = followingBlock. */
void x3__Link(struct RgHeapBlock *heapBlock, struct RgHeapBlock *pPre, struct RgHeapBlock *followingBlock) {
    heapBlock->chainPrev = pPre;
    heapBlock->chainNext = followingBlock;
}

/* Inserts insertedBlock into the circular list just before heapBlock. */
void x3__InsertPre(struct RgHeapBlock *heapBlock, struct RgHeapBlock *insertedBlock) {
    x3__Link(insertedBlock, heapBlock->chainPrev, heapBlock);
    heapBlock->chainPrev->chainNext = insertedBlock;
    heapBlock->chainPrev = insertedBlock;
}

/* Inserts insertedBlock into the circular list just after heapBlock. */
void x3__InsertNext(struct RgHeapBlock *heapBlock, struct RgHeapBlock *insertedBlock) {
    x3__Link(insertedBlock, heapBlock, heapBlock->chainNext);
    heapBlock->chainNext->chainPrev = insertedBlock;
    heapBlock->chainNext = insertedBlock;
}

/* Removes heapBlock from its circular list by joining its two neighbours. */
void x3__Unlink(struct RgHeapBlock *heapBlock) {
    heapBlock->chainNext->chainPrev = heapBlock->chainPrev;
    heapBlock->chainPrev->chainNext = heapBlock->chainNext;
}

/* Sets the allocated mark of a block. */
void x3__MarkAlloc(struct RgHeapBlock *heapBlock) {
    heapBlock->mark = 1;
}

/* Clears the allocated mark of a block. */
void x3__UnmarkAlloc(struct RgHeapBlock *heapBlock) {
    heapBlock->mark = 0;
}

/* Returns nonzero when the mark of the block says it is allocated. */
int x3__IsAllocated(struct RgHeapBlock *heapBlock) {
    return heapBlock->mark != 0;
}

/* Stamps the 15-byte magic (read through the heapMagicStringPtr pointer) into the block header. */
void x3__SetMagicString(struct RgHeapBlock *heapBlock) {
    u8 *pMagic = heapBlock->magic;
    int magicIndex = 0;

    do {
        *pMagic = x3_heapMagicStringPtr[magicIndex];
        magicIndex += 1;
        pMagic += 1;
    } while (magicIndex < HEAP_MAGIC_SIZE);
}

/* Returns 1 when the 15 magic bytes at block+0x30 equal the stamp heapMagicStringPtr points to, else 0. */
int x3__IsCollectMagicString(struct RgHeapBlock *heapBlock) {
    int magicIndex = 0;

    do {
        if (heapBlock->magic[magicIndex] != (signed char)x3_heapMagicStringPtr[magicIndex]) {
            return 0;
        }
        magicIndex += 1;
    } while (magicIndex < HEAP_MAGIC_SIZE);
    return 1;
}

/* Makes heapBlock a one-block circular list of blockLength bytes and returns it; blocks below HEAP_MIN_BLOCK_SIZE
 * assert. */
struct RgHeapBlock *x3__SetHeapHead(struct RgHeapBlock *heapBlock, u32 blockLength) {
    if (blockLength < HEAP_MIN_BLOCK_SIZE) {
        x3__Error("HEAD_SIZE < nBlockSize", x3_heapMakeBlockComment, 0, "test.euc.c", 149);
    }
    x3__Link(heapBlock, heapBlock, heapBlock);
    heapBlock->blockLength = blockLength;
    return heapBlock;
}

/* Block comment of _SetHeapHead; the bytes after it are the other rodata strings the original keeps here. */
const char x3_heapMakeBlockComment[48] = "make block\0\0\0\0\0\0(HEAD_SIZE & 0xf) == 0\0\0init-1";

/*
 * Walks the circular free list once and folds every block that ends exactly
 * where its successor starts into that block.
 */
void x3__MergeBlocks(struct RgHeapBlock *pHead) {
    struct RgHeapBlock *heapBlock = pHead;
    struct RgHeapBlock *mergeNextBlock;

    if (pHead == 0) {
        return;
    }
    do {
        mergeNextBlock = heapBlock->chainNext;
        while ((u8 *)heapBlock + heapBlock->blockLength == (u8 *)mergeNextBlock) {
            heapBlock->chainNext = mergeNextBlock->chainNext;
            heapBlock->blockLength += mergeNextBlock->blockLength;
            mergeNextBlock->chainNext->chainPrev = heapBlock;
            mergeNextBlock = heapBlock->chainNext;
        }
        heapBlock = mergeNextBlock;
    } while (heapBlock != pHead);
}

/* Returns heap heapId; its arena (heapArenas[heapId]) is set up by the first call. */
struct RgHeap *x3_InstanceOfRgHeapById(u32 heapId) {
    if (x3_heapArenaInitialized[heapId] == 0) {
        x3_heapArenaInitialized[heapId] = 1;
        x3_InitRgHeap(&heapInstances[heapId], heapArenas[heapId], HEAP_ARENA_SIZE);
    }
    return &heapInstances[heapId];
}

/* Resets pHeap to one free block that covers its whole arena. */
void x3_ClearRgHeap(struct RgHeap *pHeap) {
    pHeap->freeHead = x3__SetHeapHead(pHeap->top, pHeap->arenaSize);
}

/* Sets up pHeap over pMemory: clears the arena, makes it one free block with no allocations, and stores
 * HEAP_MAP_STRIDE_DEFAULT as its map stride. The arena size must be a multiple of 16. */
void x3_InitRgHeap(struct RgHeap *pHeap, void *pMemory, int arenaSize) {
    struct RgHeapBlock *initialFreeBlock;

    if (arenaSize & (HEAP_PAYLOAD_ALIGN - 1)) {
        x3__Error("(nBufSize & 0xf) == 0", "init-2", 0, "test.euc.c", 201);
    }
    memset(pMemory, 0, arenaSize);
    pHeap->arenaSize = arenaSize;
    pHeap->top = pMemory;
    initialFreeBlock = x3__SetHeapHead(pMemory, arenaSize);
    pHeap->allocHead = 0;
    pHeap->freeHead = initialFreeBlock;
    pHeap->mapStride = HEAP_MAP_STRIDE_DEFAULT;
}


/* The result is unused here. */

/* Best-fit allocation from heap heapId: takes the smallest free block that holds the request (payload rounded up to 64
 * bytes plus the 0x40-byte header), splits off the rest when it is large enough, records the call site and returns the
 * payload just after the header. */
void *x3_RgHeapAllocById(u32 heapId, u32 requestedBytes, const char *pSourceFile, int line) {
    char dumpComment[32];
    struct RgHeap *pHeap;
    struct RgHeapBlock *pFreeHead;
    struct RgHeapBlock *heapBlock;
    struct RgHeapBlock *pFit;
    struct RgHeapBlock *pSplit;
    u32 bestSize;
    u32 requiredBlockSize;
    u32 remainder;
    void *payloadAddress;

    pHeap = x3_InstanceOfRgHeapById(heapId);
    if (requestedBytes == 0) {
        printf("size <= 0 error allocated at %s,%d", pSourceFile, line);
    }
    if (pHeap == 0) {
        x3__Error("(pHeap != NIL)", "alloc-entry-heap-ptr", 0, "test.euc.c", 227);
    }
    pFreeHead = pHeap->freeHead;
    if (pFreeHead == 0) {
        printf("there is no heap for allocation at %s,%d", pSourceFile, line);
        return 0;
    }
    pFit = 0;
    requiredBlockSize = ((requestedBytes + HEAP_BLOCK_GRANULE - 1) & -HEAP_BLOCK_GRANULE) + sizeof(struct RgHeapBlock);
    bestSize = 0;
    heapBlock = pFreeHead;
    do {
        if (heapBlock->blockLength >= requiredBlockSize) {
            if (heapBlock->blockLength < bestSize || bestSize == 0) {
                bestSize = heapBlock->blockLength;
                pFit = heapBlock;
            }
        }
        heapBlock = heapBlock->chainNext;
    } while (heapBlock != pFreeHead);
    if (pFit == 0) {
        sprintf(dumpComment, "no heap %d\n", heapId);
        x3_RgHeapDump_sub(pHeap, dumpComment, "test.euc.c", 255);
        printf("too big size (%d) of allocation\nat %s,%d\nfrom data heap", requestedBytes, pSourceFile, line);
        return 0;
    }
    if (bestSize < requiredBlockSize) {
        x3__Error("(nMatchBlockSiz >= nNeedBlockSiz)", "block align", pHeap, "test.euc.c", 265);
    }
    remainder = bestSize - requiredBlockSize;
    if (remainder >= HEAP_MIN_BLOCK_SIZE) {
        pSplit = (struct RgHeapBlock *)BYTE_OFFSET(pFit, requiredBlockSize);
        x3__SetHeapHead(pSplit, remainder);
    } else {
        requiredBlockSize = bestSize;
        pSplit = 0;
    }
    if (pSplit != 0) {
        x3__InsertNext(pFit, pSplit);
    }
    if (pFit == pFreeHead) {
        pHeap->freeHead = (pFit->chainNext == pFit) ? 0 : pFit->chainNext;
    }
    x3__Unlink(pFit);
    x3__SetHeapHead(pFit, requiredBlockSize);
    x3__MarkAlloc(pFit);
    if (pSourceFile != 0) {
        strncpy(pFit->module + 1, pSourceFile, 30);
        pFit->module[31] = 0;
        pFit->line = line;
    } else {
        pFit->module[1] = 0;
        pFit->line = 0;
    }
    x3__SetMagicString(pFit);
    pFit->module[0] = heapId;
    if (pHeap->allocHead == 0) {
        pHeap->allocHead = pFit;
        x3__Link(pFit, pFit, pFit);
    } else {
        x3__InsertNext(pHeap->allocHead, pFit);
    }
    payloadAddress = pFit + 1;
    if (((uintptr_t)payloadAddress & (HEAP_PAYLOAD_ALIGN - 1)) != 0) {
        x3__Error("(((int)(u_char*)pAlloc + HEAD_SIZE) & 0xf) == 0", "not aligned block", pHeap, "test.euc.c", 309);
    }
    return payloadAddress;
}

/* Frees a payload: unlinks its block from the allocated chain, puts it back into the free chain in address order and
 * merges adjacent free blocks. */
void x3_RgHeapFree(void *payloadAddress, const char *pSourceFile, int line) {
    struct RgHeapBlock *heapBlock;
    struct RgHeap *pHeap;
    struct RgHeapBlock *pAllocHead;
    struct RgHeapBlock *blockAfterAllocHead;
    struct RgHeapBlock *freeChainCursor;

    heapBlock = (struct RgHeapBlock *)payloadAddress - 1;
    pHeap = x3_InstanceOfRgHeapById(heapBlock->module[0]);
    if (pHeap == 0) {
        x3__Error("pHeap != NIL", "free entry", 0, "test.euc.c", 323);
    }
    if (payloadAddress == 0) {
        printf("free NIL address at %s,%d", pSourceFile, line);
    }
    if (x3__IsAllocated(heapBlock) == 0) {
        if (x3__IsCollectMagicString(heapBlock) != 0) {
            x3_RgHeapDump_sub(pHeap, "heap error", "test.euc.c", 336);
            printf("%p is already free at %s,%d\n(MAYBE allocated at %s,%d !?)", payloadAddress, pSourceFile, line,
                   heapBlock->module + 1, heapBlock->line);
        } else {
            printf("not allocated %p free at %s,%d", payloadAddress, pSourceFile, line);
        }
    }
    if (x3__IsCollectMagicString(heapBlock) == 0) {
        printf("heap block is destroyed or not in heap %p free at %s,%d", payloadAddress, pSourceFile, line);
    }
    if (x3_RgHeapIsInSelf(pHeap, heapBlock) == 0) {
        printf("%s is not in %p HEAP memory area\nfree at %s %d", pSourceFile, pHeap, pSourceFile, line);
    }
    pAllocHead = pHeap->allocHead;
    blockAfterAllocHead = pAllocHead->chainNext;
    if (blockAfterAllocHead == pAllocHead) {
        if (heapBlock != blockAfterAllocHead) {
            printf("alloc list node 1 && free block is not this");
        }
        pHeap->allocHead = 0;
    } else {
        if (pAllocHead == heapBlock) {
            x3__Unlink(heapBlock);
            pHeap->allocHead = blockAfterAllocHead;
        } else {
            x3__Unlink(heapBlock);
        }
    }
    x3__UnmarkAlloc(heapBlock);
    if (pHeap->freeHead == 0) {
        pHeap->freeHead = x3__SetHeapHead(heapBlock, heapBlock->blockLength);
        return;
    }
    freeChainCursor = pHeap->freeHead;
    x3__Link(heapBlock, 0, 0);
    do {
        if (heapBlock < freeChainCursor) {
            x3__InsertPre(freeChainCursor, heapBlock);
            if (heapBlock < pHeap->freeHead) {
                pHeap->freeHead = heapBlock;
            }
            break;
        }
        freeChainCursor = freeChainCursor->chainNext;
    } while (freeChainCursor != pHeap->freeHead);
    if (heapBlock->chainNext == 0) {
        x3__InsertPre(pHeap->freeHead, heapBlock);
    }
    x3__MergeBlocks(pHeap->freeHead);
}

/* Returns 1 when payloadAddress lies inside the arena of pHeap, else 0. */
int x3_RgHeapIsInSelf(struct RgHeap *pHeap, void *payloadAddress) {
    if (payloadAddress < pHeap->top || (u8 *)payloadAddress >= (u8 *)pHeap->top + pHeap->arenaSize) {
        return 0;
    }
    return 1;
}

/* Returns 1 when payloadAddress is NULL, is not an allocated block, has no valid magic stamp or is outside pHeap; else
 * 0. */
int x3_RgHeapIsInvalidMemory(struct RgHeap *pHeap, void *payloadAddress) {
    struct RgHeapBlock *heapBlock;

    if (payloadAddress == 0) {
        return 1;
    }
    heapBlock = (struct RgHeapBlock *)payloadAddress - 1;
    if (x3__IsAllocated(heapBlock) == 0) {
        return 1;
    }
    if (x3__IsCollectMagicString(heapBlock) == 0) {
        return 1;
    }
    return x3_RgHeapIsInSelf(pHeap, heapBlock) == 0;
}

/* Prints the free chain and then the allocated chain of pHeap, labelled with pComment and the calling site. */
void x3_RgHeapDump_sub(struct RgHeap *pHeap, const char *pComment, const char *pSourceFile, int line) {
    struct RgHeapBlock *heapBlock;

    heapBlock = pHeap->freeHead;
    printf("\n\n---------------------------------\n");
    printf("HEAD DUMP %p from %s %d\n", pHeap, pSourceFile, line);
    printf("***** FREE MAP top %p (comment %s)\n", heapBlock, pComment);
    if (heapBlock != 0) {
        do {
            printf("%p : size = %x(%d) next:%p\n", heapBlock, heapBlock->blockLength, heapBlock->blockLength,
                   heapBlock->chainNext);
            heapBlock = heapBlock->chainNext;
        } while (heapBlock != pHeap->freeHead);
    }
    heapBlock = pHeap->allocHead;
    printf("***** ALLOC MAP top %p (comment %s)\n", heapBlock, pComment);
    if (heapBlock != 0) {
        do {
            printf("%p : size = %x(%d) next:%p allocated at %s,%d\n", heapBlock,
                   (unsigned int)(heapBlock->blockLength - sizeof(struct RgHeapBlock)), heapBlock->blockLength,
                   (void *)heapBlock->chainNext,
                   heapBlock->module + 1, heapBlock->line);
            heapBlock = heapBlock->chainNext;
        } while (heapBlock != pHeap->allocHead);
    }
}

/* Prints the chain links, size, mark and allocation site of the block of payloadAddress, or that it is not in pHeap. */
void x3_RgHeapDumpBlock(struct RgHeap *pHeap, void *payloadAddress) {
    struct RgHeapBlock *heapBlock;

    printf("------------ dump %p\n", payloadAddress);
    heapBlock = (struct RgHeapBlock *)payloadAddress - 1;
    if (x3_RgHeapIsInSelf(pHeap, payloadAddress) != 0) {
        printf("pre %p next %p\n", heapBlock->chainPrev, heapBlock->chainNext);
        printf("size %d mark %d\n", heapBlock->blockLength, heapBlock->mark);
        printf("module '%s' line %d\n", heapBlock->module + 1, heapBlock->line);
        return;
    }
    printf("  this block is not in heap %p\n", pHeap);
}

/* Formats the heap id ("heapId %d") and dumps the heap under that comment. */

void x3_RgHeapDumpById(u32 heapId) {
    char comment[0x80];
    struct RgHeap *pHeap;

    if (heapId < HEAP_MAX) {
        pHeap = x3_InstanceOfRgHeapById(heapId);
        sprintf(comment, "heapId %d", heapId);
        x3_RgHeapDump_sub(pHeap, comment, "test.euc.c", 491);
    }
}

/* Window callback of a heap window: the pad doubles (0x10) or halves (0x80) the map stride of the window's heap, which
 * zooms its map, kept within HEAP_MAP_STRIDE_MIN..HEAP_MAP_STRIDE_MAX. */
void x3_heapWindowMapZoom(int window) {
    struct RgHeap *pHeap;
    u16 pressedButtons;

    pHeap = x3_testWindowGetUserData(window);
    pressedButtons = x3_PadData[0].pressed;
    if ((pressedButtons & HEAP_MAP_ZOOM_DOUBLE_BUTTON) != 0) {
        pHeap->mapStride = pHeap->mapStride * 2;
    }
    if ((pressedButtons & HEAP_MAP_ZOOM_HALVE_BUTTON) != 0) {
        pHeap->mapStride = pHeap->mapStride / 2;
    }
    if (pHeap->mapStride <= 0) {
        pHeap->mapStride = HEAP_MAP_STRIDE_MIN;
    }
    if (pHeap->mapStride > HEAP_MAP_STRIDE_MAX) {
        pHeap->mapStride = HEAP_MAP_STRIDE_MAX;
    }
}

/*
 * Paints the heap map of a window. The arena is first filled in map rows
 * numbered from 1 with colour 0x80000080; a map row is mapStride cells wide
 * (InitRgHeap stores 0x100 there) and a cell is mapStride bytes, so the
 * partial last row is scaled to its share of the 256-pixel width. Every block
 * of the allocated chain (allocHead) is then painted over it with colour
 * 0x80008080, one run per map row. testWindowGetInfo supplies the row count in
 * mapLayout.rowCount.
 */
void x3_heapWindowPaintMap(int window) {
    struct HeapMapLayout mapLayout;
    struct RgHeap *pHeap;
    struct RgHeapBlock *heapBlock;
    int arenaCells;
    int blockRow;
    u32 blockCells;
    int mapRow = 1;
    u32 blockCol;
    u32 runCells;
    u32 arenaOffset;
    u32 cellIndex;

    pHeap = x3_testWindowGetUserData(window);
    x3_testWindowGetInfo(window, &mapLayout);

    arenaCells = pHeap->arenaSize / pHeap->mapStride;
    if (arenaCells != 0) {
        do {
            if (arenaCells >= pHeap->mapStride) {
                x3_testWindowDrawLine(window, 0, mapRow, HEAP_MAP_WIDTH, mapRow, HEAP_MAP_ARENA_COLOR);
                arenaCells -= pHeap->mapStride;
            } else {
                x3_testWindowDrawLine(window, 0, mapRow, (arenaCells * HEAP_MAP_WIDTH) / pHeap->mapStride, mapRow,
                                   HEAP_MAP_ARENA_COLOR);
                arenaCells = 0;
            }
            mapRow += 1;
        } while (mapRow < mapLayout.rowCount && arenaCells != 0);
    }

    heapBlock = pHeap->allocHead;
    if (heapBlock != 0) {
        do {
            arenaOffset = (u32)((u8 *)heapBlock - (u8 *)pHeap->top);
            cellIndex = arenaOffset / pHeap->mapStride;
            blockCells = heapBlock->blockLength / pHeap->mapStride;
            blockRow = cellIndex / pHeap->mapStride;
            blockCol = cellIndex % pHeap->mapStride;

            runCells = pHeap->mapStride - blockCol;
            if (blockCells < runCells) {
                runCells = blockCells;
            }
            x3_testWindowDrawLine(window, blockCol, blockRow, ((blockCol + runCells) * HEAP_MAP_WIDTH) / pHeap->mapStride,
                               blockRow, HEAP_MAP_BLOCK_COLOR);
            blockCells -= runCells;
            blockRow += 1;

            do {
                runCells = pHeap->mapStride;
                if (blockCells < runCells) {
                    runCells = blockCells;
                }
                x3_testWindowDrawLine(window, 0, blockRow, (runCells * HEAP_MAP_WIDTH) / pHeap->mapStride, blockRow,
                                   HEAP_MAP_BLOCK_COLOR);
                blockCells -= runCells;
                blockRow += 1;
            } while (blockRow <= mapLayout.rowCount && blockCells != 0);
            heapBlock = heapBlock->chainNext;
        } while (heapBlock != pHeap->allocHead);
    }
}

/*
 * One window row per allocated block of heap 0. Every row starts as a copy of
 * the heapWindowAllocRowTemplate template; pModuleName points at module[1] (module[0] holds the
 * owning heap id, see RgHeapFree) and pLine at the block's line field.
 */
void x3_heapWindowAddAllocRows(int window) {
    struct HeapWindowRow row = x3_heapWindowAllocRowTemplate.row;
    struct RgHeap *pHeap = x3_InstanceOfRgHeapById(0);
    struct RgHeapBlock *heapBlock = pHeap->allocHead;

    if (heapBlock != 0) {
        do {
            row = x3_heapWindowAllocRowTemplate.row;
            row.pModuleName = &heapBlock->module[1];
            row.pLine = &heapBlock->line;
            x3_testWindowAddRow(window, &row);
            heapBlock = heapBlock->chainNext;
        } while (heapBlock != pHeap->allocHead);
    }
}

/* Window callback registered by heapWindowOpen: calls testWindowClearRows on the window, then rebuilds its heap
 * contents with heapWindowAddAllocRows, the same call heapWindowOpen makes once when it opens the window. */
void x3_heapWindowRefresh(int window) {
    x3_testWindowClearRows();
    x3_heapWindowAddAllocRows(window);
}

extern char *x3_heapWindowTitles[8];
extern struct HeapWindowRowTemplate x3_heapWindowRowTemplate;
extern char x3_heapWindowEmptyModuleName[4];


/* Shows the window of one heap (heap id from the user data of parentWindow) or creates it with one row bound to that
 * heap. */
void x3_heapWindowCreate(int parentWindow) {
    struct WindowCreateParam windowSpec;
    struct HeapWindowRow row;
    u32 heapId;
    int window;

    /* The window user data of a heap list entry is the heap id itself, stored in the pointer-sized slot. */
    heapId = (u32)(uintptr_t)x3_testWindowGetUserData(parentWindow);
    if (heapId >= HEAP_MAX) {
        x3_assertFailed("nId>=0 && nId < HEAP_MAX", "test.euc.c", 680);
    }
    window = x3_testWindowFindByName(parentWindow, x3_heapWindowTitles[heapId]);
    if (window >= 0) {
        x3_testWindowShow(window);
        return;
    }
    windowSpec.x = 100;
    windowSpec.y = 80;
    windowSpec.width = 256;
    windowSpec.height = 300;
    strcpy(windowSpec.name, x3_heapWindowTitles[heapId]);
    window = x3_testWindowCreate(&windowSpec, parentWindow);
    row = x3_heapWindowRowTemplate.row;
    row.pModuleName = x3_heapWindowEmptyModuleName;
    row.userData = x3_InstanceOfRgHeapById(heapId);
    x3_testWindowAddRow(window, &row);
}

/* Shows the allocation position window of parentWindow, or creates it with a refresh callback and one row per allocated
 * block of heap 0. */
void x3_heapWindowOpen(int parentWindow) {
    const char *pName = x3_heapWindowAllocTitle;
    struct WindowCreateParam windowSpec;
    int window;

    window = x3_testWindowFindByName(parentWindow, pName);
    if (window >= 0) {
        x3_testWindowShow(window);
    } else {
        windowSpec.x = HEAP_ALLOC_WINDOW_X;
        windowSpec.y = HEAP_ALLOC_WINDOW_Y;
        windowSpec.width = HEAP_ALLOC_WINDOW_WIDTH;
        windowSpec.height = HEAP_ALLOC_WINDOW_HEIGHT;
        strcpy(windowSpec.name, pName);
        window = x3_testWindowCreate(&windowSpec, parentWindow);
        x3_testWindowSetRefreshCallback(window, x3_heapWindowRefresh);
        x3_heapWindowAddAllocRows(window);
    }
}

extern char x3_heapOverviewTitle[8];
extern char x3_heapWindowTitleHeapZero[24];
extern char x3_heapWindowTitleHeapOne[24];
extern char x3_heapWindowTitleHeapTwo[24];
extern char x3_heapWindowTitleHeapThree[24];
extern char x3_heapWindowTitleSystem[24];
extern char x3_heapWindowTitleMatrix[24];
extern struct HeapWindowRowTemplate x3_heapOverviewWindowColumnTable;
extern struct HeapWindowRowTemplate x3_heapOverviewRowTemplate;

void x3_testWindowSetColumnTable(int window, const unsigned char *pTable);
/* A debug-overlay message call: no overlay on the disc starts a function at 0x00AB46E8 (it falls inside OV02's
 * roboThinkAnimaOrSpecial), so the overlay this debug tool expects is not shipped. */
void x3_debugWindowPrintf(const char *pText, int window);

/* Shows the heap overview window of parentWindow, or creates it with one row per heap (ids 0 to 5) and then calls
 * debugWindowPrintf with the close message. */
void x3_heapOverviewWindowOpen(int parentWindow) {
    struct WindowCreateParam windowSpec;
    struct HeapWindowRow row;
    int window;

    window = x3_testWindowFindByName(parentWindow, x3_heapOverviewTitle);
    if (window >= 0) {
        x3_testWindowShow(window);
        return;
    }
    windowSpec.x = 100;
    windowSpec.y = 100;
    windowSpec.width = 200;
    windowSpec.height = 140;
    strcpy(windowSpec.name, x3_heapOverviewTitle);
    window = x3_testWindowCreate(&windowSpec, parentWindow);
    x3_testWindowSetColumnTable(window, (const unsigned char *)&x3_heapOverviewWindowColumnTable);
    row = x3_heapOverviewRowTemplate.row;
    row.pModuleName = x3_heapWindowTitleHeapZero;
    row.userData = (void *)(uintptr_t)0;
    x3_testWindowAddRow(window, &row);
    row = x3_heapOverviewRowTemplate.row;
    row.pModuleName = x3_heapWindowTitleHeapOne;
    row.userData = (void *)(uintptr_t)1;
    x3_testWindowAddRow(window, &row);
    row = x3_heapOverviewRowTemplate.row;
    row.pModuleName = x3_heapWindowTitleHeapTwo;
    row.userData = (void *)(uintptr_t)2;
    x3_testWindowAddRow(window, &row);
    row = x3_heapOverviewRowTemplate.row;
    row.pModuleName = x3_heapWindowTitleHeapThree;
    row.userData = (void *)(uintptr_t)3;
    x3_testWindowAddRow(window, &row);
    row = x3_heapOverviewRowTemplate.row;
    row.pModuleName = x3_heapWindowTitleSystem;
    row.userData = (void *)(uintptr_t)4;
    x3_testWindowAddRow(window, &row);
    row = x3_heapOverviewRowTemplate.row;
    row.pModuleName = x3_heapWindowTitleMatrix;
    row.userData = (void *)(uintptr_t)5;
    x3_testWindowAddRow(window, &row);
    x3_debugWindowPrintf("window close not %d", window);
}

/* Heap windows: the heap-state flags, the window titles and the row templates the windows copy. */
int x3_heapArenaInitialized[HEAP_MAX] = {0};

/* JP: メモリ
 * EN: Memory */
char x3_heapOverviewTitle[8] = "\xa5"
                            "\xe1"
                            "\xa5"
                            "\xe2"
                            "\xa5"
                            "\xea"
                            "";
/* JP: メモリ確保位置
 * EN: Memory allocation position */
char x3_heapWindowAllocTitle[16] = "\xa5"
                                "\xe1"
                                "\xa5"
                                "\xe2"
                                "\xa5"
                                "\xea"
                                "\xb3"
                                "\xce"
                                "\xca"
                                "\xdd"
                                "\xb0"
                                "\xcc"
                                "\xc3"
                                "\xd6"
                                "";
/* JP: メモリ０配置状況
 * EN: Memory 0 layout status */
char x3_heapWindowTitleHeapZero[24] = "\xa5"
                                   "\xe1"
                                   "\xa5"
                                   "\xe2"
                                   "\xa5"
                                   "\xea"
                                   "\xa3"
                                   "\xb0"
                                   "\xc7"
                                   "\xdb"
                                   "\xc3"
                                   "\xd6"
                                   "\xbe"
                                   "\xf5"
                                   "\xb6"
                                   "\xb7"
                                   "";
/* JP: メモリ１配置状況
 * EN: Memory 1 layout status */
char x3_heapWindowTitleHeapOne[24] = "\xa5"
                                  "\xe1"
                                  "\xa5"
                                  "\xe2"
                                  "\xa5"
                                  "\xea"
                                  "\xa3"
                                  "\xb1"
                                  "\xc7"
                                  "\xdb"
                                  "\xc3"
                                  "\xd6"
                                  "\xbe"
                                  "\xf5"
                                  "\xb6"
                                  "\xb7"
                                  "";
/* JP: メモリ２配置状況
 * EN: Memory 2 layout status */
char x3_heapWindowTitleHeapTwo[24] = "\xa5"
                                  "\xe1"
                                  "\xa5"
                                  "\xe2"
                                  "\xa5"
                                  "\xea"
                                  "\xa3"
                                  "\xb2"
                                  "\xc7"
                                  "\xdb"
                                  "\xc3"
                                  "\xd6"
                                  "\xbe"
                                  "\xf5"
                                  "\xb6"
                                  "\xb7"
                                  "";
/* JP: メモリ３配置状況
 * EN: Memory 3 layout status */
char x3_heapWindowTitleHeapThree[24] = "\xa5"
                                    "\xe1"
                                    "\xa5"
                                    "\xe2"
                                    "\xa5"
                                    "\xea"
                                    "\xa3"
                                    "\xb3"
                                    "\xc7"
                                    "\xdb"
                                    "\xc3"
                                    "\xd6"
                                    "\xbe"
                                    "\xf5"
                                    "\xb6"
                                    "\xb7"
                                    "";
/* JP: システム配置状況
 * EN: System layout status */
char x3_heapWindowTitleSystem[24] = "\xa5"
                                 "\xb7"
                                 "\xa5"
                                 "\xb9"
                                 "\xa5"
                                 "\xc6"
                                 "\xa5"
                                 "\xe0"
                                 "\xc7"
                                 "\xdb"
                                 "\xc3"
                                 "\xd6"
                                 "\xbe"
                                 "\xf5"
                                 "\xb6"
                                 "\xb7"
                                 "";
/* JP: マトリクス配置状況
 * EN: Matrix layout status */
char x3_heapWindowTitleMatrix[24] = "\xa5"
                                 "\xde"
                                 "\xa5"
                                 "\xc8"
                                 "\xa5"
                                 "\xea"
                                 "\xa5"
                                 "\xaf"
                                 "\xa5"
                                 "\xb9"
                                 "\xc7"
                                 "\xdb"
                                 "\xc3"
                                 "\xd6"
                                 "\xbe"
                                 "\xf5"
                                 "\xb6"
                                 "\xb7"
                                 "";
char *x3_heapWindowTitles[8] = {
    x3_heapWindowTitleHeapZero,
    x3_heapWindowTitleHeapOne,
    x3_heapWindowTitleHeapTwo,
    x3_heapWindowTitleHeapThree,
    x3_heapWindowTitleSystem,
    x3_heapWindowTitleMatrix,
    0,
    0,
};

/* Row templates: a HeapWindowRow (callbacks, module name, line pointer, the bytes the code does not read,
 * the window callback at +0x40) followed by 0x50 more bytes; the -1 word at +0x58 is in that tail. */
struct HeapWindowRowTemplate x3_heapWindowAllocRowTemplate = {
    {{0, 0}, x3_heapWindowEmptyModuleName, (u16 *)&x3_heapWindowEmptyModuleName[2], {4}, 0, {0}, 0, {0}},
    {0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff},
};

struct HeapWindowRowTemplate x3_heapOverviewMenuColumnTable = {
    {{0, 0}, x3_heapOverviewTitle, 0, {18}, 0, {0}, x3_heapOverviewWindowOpen, {0}},
    {0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff},
};

struct HeapWindowRowTemplate x3_heapOverviewWindowColumnTable = {
    {{0, 0}, x3_heapWindowAllocTitle, 0, {18}, 0, {0}, x3_heapWindowOpen, {0}},
    {0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff},
};

struct HeapWindowRowTemplate x3_heapOverviewRowTemplate = {
    {{0, 0}, x3_heapWindowTitleHeapZero, 0, {18}, 0, {0}, x3_heapWindowCreate, {0}},
    {0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff},
};

struct HeapWindowRowTemplate x3_heapWindowRowTemplate = {
    {{x3_heapWindowMapZoom, x3_heapWindowPaintMap}, x3_heapWindowTitleHeapZero, 0, {20}, 0, {0}, 0, {0}},
    {0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff},
};

/* Magic stamp of the block headers: the 15 bytes at heapAssertHeapNilFormat + 0x10. */
unsigned char *x3_heapMagicStringPtr = (unsigned char *)&x3_heapAssertHeapNilFormat[0x10];
char x3_heapWindowEmptyModuleName[4] = "";
