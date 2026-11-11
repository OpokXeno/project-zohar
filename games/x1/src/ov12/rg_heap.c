/*
 * OV12 original TU 19: 0x00a13260..0x00a140a0 (22 functions)
 */
#include "common.h"
#include "shared.h"
#include "rg_heap.h"
#include "ov12/assert_prog.h"
#include "ov12/xrg_v_log.h"
#include "ov12/rg_error.h"
#include "x1_overlay.h"
#include "zohar/zmem.h"

#define RG_HEAP_ARENA_SIZE 0x800

/* Defined here: the strings and the heap singletons' arenas (below). */
extern const char x1_heapAllocZeroSizeFormat[];
extern const char x1_heapAssertHeapNotNilParenthesized[];
extern const char x1_heapAllocEntryHeapPtrComment[];
extern const char x1_heapAllocNoHeapFormat[];
extern const char x1_heapNoDataHeapComment[];
extern const char x1_heapAllocTooBigDataHeapFormat[];
extern const char x1_heapNoNormalHeapComment[];
extern const char x1_heapAllocTooBigNormalHeapFormat[];
extern const char x1_heapNoUnknownHeapComment[];
extern const char x1_heapAllocTooBigUnknownHeapFormat[];
extern const char x1_heapAssertMatchBlockSizeEnough[];
extern const char x1_heapBlockAlignComment[];
extern const char x1_heapAssertAllocAligned[];
extern const char x1_heapNotAlignedBlockComment[];
extern const char x1_heapFreeEntryComment[];
extern const char x1_heapFreeNilAddressFormat[];
extern const char x1_heapErrorComment[];
extern const char x1_heapAlreadyFreeFormat[];
extern const char x1_heapNotAllocatedFreeFormat[];
extern const char x1_heapBlockDestroyedFormat[];
extern const char x1_heapPtrNotInAreaFormat[];
extern const char x1_heapAllocListNodeFreeBlockMismatchFormat[];
extern const unsigned char x1_heapMagicString[];

/*
 * _Error logs the tag, then the failed expression with its call site, and
 * when pHeap is not NIL dumps that heap ("heap = %p top = %p size = %d")
 * through RgHeapDump_sub; InitRgHeap has no heap to dump yet and passes NIL.
 */
extern const char x1_heapNoGameMemoryExpression[];

static void _Error(const char *expression, const char *tag, RgHeap *pHeap, const char *source_file, int line);
static struct RgHeapBlock *_SetHeapHead(void *pTop, u32 nBufSize);

const char x1_heapAssertHeaderFormat[40] = "-------- Heap Assert %s ---------\n";

const char x1_heapSourcePath[24] = "../rg_heap.euc.c";

const char x1_heapAssertExpressionFormat[24] = "%s (in %s at %d)\n\n";

const char x1_heapAssertHeapInfoFormat[32] = "heap = %p top = %p size = %d\n\n";

const char x1_heapAssertDumpComment[16] = "heap-dump";

const char x1_heapAssertHeapNilFormat[16] = "heap = NIL\n";

const char x1_heapAssertHeadSizeBelowBlockSize[24] = "HEAD_SIZE < nBlockSize";

const char x1_heapMakeBlockComment[16] = "make block";

/* Three adjacent diagnostics share one 48-byte string pool. */
const struct {
    char heapNotNil[16];
    char alignedHeaderSize[24];
    char initPhase[8];
} x1_heapErrorTexts = {"pHeap != NIL", "(HEAD_SIZE & 0xf) == 0", "init-1"};

/* The port's heaps are blocks of game memory: reported when the memory of one is not there. */
const char x1_heapNoGameMemoryExpression[40] = "no game memory for the heap";

const char x1_heapAssertBufSizeAligned[24] = "(nBufSize & 0xf) == 0";

const char x1_heapInitStageComment[8] = "init-2";

const char x1_heapDumpSeparatorFormat[40] = "\n\n---------------------------------\n";

const char x1_heapDumpHeadFormat[32] = "HEAD DUMP %p from %s %d\n";

const char x1_heapDumpFreeMapFormat[40] = "***** FREE MAP top %p (comment %s)\n";

const char x1_heapDumpFreeBlockFormat[32] = "%p : size = %x(%d) next:%p\n";

const char x1_heapDumpAllocMapFormat[40] = "***** ALLOC MAP top %p (comment %s)\n";

const char x1_heapDumpAllocBlockFormat[48] = "%p : size = %x(%d) next:%p allocated at %s,%d\n";

const char x1_heapAssertHeapAndPtrNotNil[32] = "pHeap != NIL && pPtr != NIL";

const char x1_heapDumpBlockHeaderFormat[24] = "------------ dump %p\n";

const char x1_heapDumpBlockLinksFormat[16] = "pre %p next %p\n";

const char x1_heapDumpBlockSizeMarkFormat[24] = "size %x mark %d\n";

const char x1_heapDumpBlockModuleFormat[24] = "module '%s' line %d\n";

const char x1_heapDumpBlockNotInHeapFormat[32] = "  this block is not in heap %p\n";

static void _Error(const char *expression, const char *tag, RgHeap *pHeap, const char *source_file, int line) {
    x1_XrgLog(x1_heapAssertHeaderFormat, x1_heapSourcePath, 19, tag);
    x1_XrgLog(x1_heapAssertExpressionFormat, x1_heapSourcePath, 20, expression, source_file, line);
    if (pHeap != 0) {
        x1_XrgLog(x1_heapAssertHeapInfoFormat, x1_heapSourcePath, 22, pHeap, pHeap->top, pHeap->size);
        x1_RgHeapDump_sub(pHeap, x1_heapAssertDumpComment, x1_heapSourcePath, 23);
    } else {
        x1_XrgLog(x1_heapAssertHeapNilFormat, x1_heapSourcePath, 25);
    }
    for (;;) {
    }
}

static void _Link(struct RgHeapBlock *pBlock, struct RgHeapBlock *pPre, struct RgHeapBlock *pNext) {
    pBlock->pre = pPre;
    pBlock->next = pNext;
}

static void _InsertPre(struct RgHeapBlock *pBlock, struct RgHeapBlock *pNew) {
    _Link(pNew, pBlock->pre, pBlock);
    pBlock->pre->next = pNew;
    pBlock->pre = pNew;
}

static void _InsertNext(struct RgHeapBlock *pBlock, struct RgHeapBlock *pNew) {
    _Link(pNew, pBlock, pBlock->next);
    pBlock->next->pre = pNew;
    pBlock->next = pNew;
}

static void _Unlink(struct RgHeapBlock *pBlock) {
    pBlock->next->pre = pBlock->pre;
    pBlock->pre->next = pBlock->next;
}

static void _MarkAlloc(struct RgHeapBlock *pBlock) {
    pBlock->mark = 1;
}

static void _UnmarkAlloc(struct RgHeapBlock *pBlock) {
    pBlock->mark = 0;
}

static int _IsAllocated(struct RgHeapBlock *pBlock) {
    return pBlock->mark != 0;
}

/*
 * s_szMagicString is a pointer to the stamp whose first 15 bytes are copied into
 * every block's magic field (it loads the symbol's address, not an inline array).
 */
static const unsigned char *s_szMagicString = x1_heapMagicString;

static void _SetMagicString(struct RgHeapBlock *pBlock) {
    int i;

    for (i = 0; i < RG_HEAP_MAGIC_LENGTH; i++) {
        pBlock->magic[i] = s_szMagicString[i];
    }
}

static int _IsCollectMagicString(struct RgHeapBlock *pBlock) {
    const char *magic_string = (const char *)s_szMagicString;
    int i;

    for (i = 0; i < RG_HEAP_MAGIC_LENGTH; i++) {
        if ((unsigned char)pBlock->magic[i] != magic_string[i]) {
            return 0;
        }
    }
    return 1;
}

/* Makes pTop the only block of a heap of nBufSize bytes and returns it. */
static struct RgHeapBlock *_SetHeapHead(void *pTop, u32 nBufSize) {
    struct RgHeapBlock *pHead;

    pHead = (struct RgHeapBlock *)pTop;
    if (nBufSize <= RG_HEAP_HEAD_SIZE) {
        _Error(x1_heapAssertHeadSizeBelowBlockSize, x1_heapMakeBlockComment, 0, x1_heapSourcePath, 130);
    }
    _Link(pHead, pHead, pHead);
    pHead->size = nBufSize;
    return pHead;
}

/*
 * Walks the circular free list once and folds every block that ends exactly
 * where its successor starts into that block.
 */
static void _MergeBlocks(struct RgHeapBlock *pHead) {
    struct RgHeapBlock *pBlock = pHead;
    struct RgHeapBlock *pNext;

    if (pHead == 0) {
        return;
    }
    do {
        pNext = pBlock->next;
        while ((u8 *)pBlock + pBlock->size == (u8 *)pNext) {
            pBlock->next = pNext->next;
            pBlock->size += pNext->size;
            pNext->next->pre = pBlock;
            pNext = pBlock->next;
        }
        pBlock = pNext;
    } while (pBlock != pHead);
}

/* Attaches a heap to a buffer lent by the caller: nBufSize bytes at pTop, 16-byte aligned. */
static void _AttachHeap(RgHeap *pHeap, void *pTop, u32 nBufSize) {
    struct RgHeapBlock *pHead;

    if (nBufSize & RG_HEAP_ALIGN_MASK) {
        _Error(x1_heapAssertBufSizeAligned, x1_heapInitStageComment, 0, x1_heapSourcePath, 195);
    }
    memset(pTop, 0, nBufSize);
    pHeap->top = pTop;
    pHeap->size = nBufSize;
    pHead = _SetHeapHead(pTop, nBufSize);
    pHeap->pAlloc = 0;
    pHeap->pHead = pHead;
}

/* Returns the normal heap, initializing it over its static arena on first use. */
RgHeap *x1_InstanceOfRgHeap(void) {
    static int s_bInit1 = 0;
    static RgHeap s_inHeap;
    static u8 s_aTmp[RG_HEAP_ARENA_SIZE] __attribute__((aligned(16)));

    if (s_bInit1 == 0) {
        s_bInit1 = 1;
        _AttachHeap(&s_inHeap, s_aTmp, RG_HEAP_ARENA_SIZE);
    }
    return &s_inHeap;
}

/* Returns the data heap, initializing it over its static arena on first use. */
RgHeap *x1_InstanceOfRgHeapData(void) {
    static int s_bInit2 = 0;
    static RgHeap s_inHeap;
    static u8 s_aTmp[RG_HEAP_ARENA_SIZE] __attribute__((aligned(16)));

    if (s_bInit2 == 0) {
        s_bInit2 = 1;
        _AttachHeap(&s_inHeap, s_aTmp, RG_HEAP_ARENA_SIZE);
    }
    return &s_inHeap;
}

void x1_ClearRgHeap(RgHeap *pHeap) {
    if (pHeap == 0) {
        x1_assert_prog(x1_heapErrorTexts.heapNotNil, x1_heapSourcePath, 188);
    }
    pHeap->pHead = _SetHeapHead(pHeap->top, pHeap->size);
}

/*
 * Attaches a heap to nBufSize bytes at pTop, zeroes them and makes them one free
 * block. nBufSize must be a multiple of 16. The original passed the fixed address of
 * its extended memory. Here the heap's bytes are a block of the game memory: pTop is
 * used when it is the start of a game memory block of at least nBufSize bytes, and
 * otherwise the heap takes a block of that size of the overlay's memory. A block the heap
 * took is given back when it is initialized again, and the rest when the field is loaded back
 * after the game (the heap records are cleared by the next load of the overlay).
 */
void x1_InitRgHeap(RgHeap *pHeap, void *pTop, u32 nBufSize) {
    ZmemScope *scope;
    void *pOwned = 0;

    if (pHeap == 0) {
        x1_assert_prog(x1_heapErrorTexts.heapNotNil, x1_heapSourcePath, 193);
    }
    if (nBufSize & RG_HEAP_ALIGN_MASK) {
        _Error(x1_heapAssertBufSizeAligned, x1_heapInitStageComment, 0, x1_heapSourcePath, 195);
    }
    if (pTop == 0 || zmem_block_base(pTop) != pTop || zmem_block_size(pTop) < nBufSize) {
        /* The memory of the overlay: it goes when the field is loaded back over the game,
         * as the original's upper memory did (x1_overlay.h). */
        scope = x1_overlay_scope(12);
        pOwned = scope != 0 ? zmem_alloc(scope, nBufSize, 16, "rg heap") : 0;
        if (pOwned == 0) {
            _Error(x1_heapNoGameMemoryExpression, x1_heapInitStageComment, 0, x1_heapSourcePath, 195);
        }
        pTop = pOwned;
    }
    if (pHeap->owned != 0 && pHeap->owned != pTop) {
        zmem_free(pHeap->owned);
    }
    pHeap->owned = pOwned;
    _AttachHeap(pHeap, pTop, nBufSize);
}

/*
 * Allocates nSize bytes from the smallest free block that fits, splitting off the
 * unused tail. source_file and line are kept in the block for heap dumps. Returns 0
 * when no free block is large enough.
 */
void *x1_RgHeapAlloc(RgHeap *pHeap, u32 nSize, const char *source_file, int line) {
    struct RgHeapBlock *pHead;
    struct RgHeapBlock *pCur;
    struct RgHeapBlock *pBest;
    struct RgHeapBlock *pNew;
    u32 nNeed;
    u32 nBestSize;
    u32 nRemain;
    u32 nBlockSize;
    void *pPtr;

    if (nSize == 0) {
        x1_RgError(x1_heapAllocZeroSizeFormat, x1_heapSourcePath, 217, source_file, line);
    }
    if (pHeap == 0) {
        _Error(x1_heapAssertHeapNotNilParenthesized, x1_heapAllocEntryHeapPtrComment, 0, x1_heapSourcePath, 218);
    }
    pHead = pHeap->pHead;
    if (pHead == 0) {
        x1_RgError(x1_heapAllocNoHeapFormat, x1_heapSourcePath, 223, source_file, line);
        return 0;
    }
    nNeed = ((nSize + RG_HEAP_ALIGN_MASK) & ~RG_HEAP_ALIGN_MASK) + RG_HEAP_HEAD_SIZE;

    /* Find the smallest free block that still holds the request. */
    pBest = 0;
    nBestSize = 0;
    pCur = pHead;
    do {
        if (pCur->size >= nNeed && (pCur->size < nBestSize || nBestSize == 0)) {
            nBestSize = pCur->size;
            pBest = pCur;
        }
        pCur = pCur->next;
    } while (pCur != pHead);

    /* No free block fits: dump the heap, then report the failure. */
    if (pBest == 0) {
        if (pHeap == x1_InstanceOfRgHeapData()) {
            x1_RgHeapDump_sub(pHeap, x1_heapNoDataHeapComment, x1_heapSourcePath, 245);
            x1_RgError(x1_heapAllocTooBigDataHeapFormat, x1_heapSourcePath, 246, nSize, source_file, line);
        } else if (pHeap == x1_InstanceOfRgHeap()) {
            x1_RgHeapDump_sub(pHeap, x1_heapNoNormalHeapComment, x1_heapSourcePath, 248);
            x1_RgError(x1_heapAllocTooBigNormalHeapFormat, x1_heapSourcePath, 249, nSize, source_file, line);
        } else {
            x1_RgHeapDump_sub(pHeap, x1_heapNoUnknownHeapComment, x1_heapSourcePath, 251);
            x1_RgError(x1_heapAllocTooBigUnknownHeapFormat, x1_heapSourcePath, 252, nSize, source_file, line);
        }
        return 0;
    }
    if (nBestSize < nNeed) {
        _Error(x1_heapAssertMatchBlockSizeEnough, x1_heapBlockAlignComment, pHeap, x1_heapSourcePath, 262);
    }
    /* Split off the tail when it can hold a block header; otherwise give out the whole block. */
    nRemain = nBestSize - nNeed;
    if (nRemain > RG_HEAP_HEAD_SIZE) {
        nBlockSize = nNeed;
        pNew = (struct RgHeapBlock *)((u8 *)pBest + nNeed);
        _SetHeapHead(pNew, nRemain);
    } else {
        nBlockSize = nBestSize;
        pNew = 0;
    }
    if (pNew != 0) {
        _InsertNext(pBest, pNew);
    }
    /* The free list head moves on, and becomes empty when the last free block is taken: the
     * "no heap for allocation" and "free into an exhausted heap" paths are for that state. */
    if (pBest == pHead) {
        pHeap->pHead = (pBest->next == pBest) ? 0 : pBest->next;
    }
    _Unlink(pBest);
    _SetHeapHead(pBest, nBlockSize);
    _MarkAlloc(pBest);

    /* Record the call site in the block, or clear it when there is none. */
    if (source_file != 0) {
        strncpy(pBest->module, source_file, RG_HEAP_MODULE_LENGTH);
        pBest->module[RG_HEAP_MODULE_LENGTH] = 0;
        pBest->line = line;
    } else {
        pBest->module[0] = 0;
        pBest->line = 0;
    }
    _SetMagicString(pBest);

    if (pHeap->pAlloc == 0) {
        pHeap->pAlloc = pBest;
        _Link(pBest, pBest, pBest);
    } else {
        _InsertNext(pHeap->pAlloc, pBest);
    }
    pPtr = (void *)(pBest + 1);
    /*
     * The data of a block starts out zero. The original's heap was cleared once when it was
     * initialized and handed out reused blocks with their old contents, which several callers of
     * the overlay (a shot's release callback, for one) read before they write. A cleared block
     * gives every one of them the value a fresh heap gave.
     */
    memset(pPtr, 0, nBlockSize - RG_HEAP_HEAD_SIZE);
    if (((u8 *)pPtr - (u8 *)pHeap->top) & RG_HEAP_ALIGN_MASK) {
        _Error(x1_heapAssertAllocAligned, x1_heapNotAlignedBlockComment, pHeap, x1_heapSourcePath, 304);
    }
    return pPtr;
}

/*
 * Returns a block to the heap. The block leaves the allocated list, goes back into
 * the address-ordered free list and is merged with adjacent free blocks.
 */
void x1_RgHeapFree(RgHeap *pHeap, void *pPtr, const char *source_file, int line) {
    struct RgHeapBlock *pHdr = (struct RgHeapBlock *)pPtr - 1;
    struct RgHeapBlock *pCur;
    struct RgHeapBlock *pAlloc;
    struct RgHeapBlock *pNext;

    if (pHeap == 0) {
        _Error(x1_heapErrorTexts.heapNotNil, x1_heapFreeEntryComment, pHeap, x1_heapSourcePath, 316);
    }
    if (pPtr == 0) {
        x1_RgError(x1_heapFreeNilAddressFormat, x1_heapSourcePath, 320, source_file, line);
    }
    if (!_IsAllocated(pHdr)) {
        if (_IsCollectMagicString(pHdr)) {
            x1_RgHeapDump_sub(pHeap, x1_heapErrorComment, x1_heapSourcePath, 329);
            x1_RgError(x1_heapAlreadyFreeFormat, x1_heapSourcePath, 335, pPtr, source_file, line, pHdr->module, pHdr->line);
        } else {
            x1_RgError(x1_heapNotAllocatedFreeFormat, x1_heapSourcePath, 339, pPtr, source_file, line);
        }
    }
    if (!_IsCollectMagicString(pHdr)) {
        x1_RgError(x1_heapBlockDestroyedFormat, x1_heapSourcePath, 345, pPtr, source_file, line);
    }
    if (!x1_RgHeapIsInSelf(pHeap, pHdr)) {
        x1_RgError(x1_heapPtrNotInAreaFormat, x1_heapSourcePath, 350, pHeap, source_file, line);
    }
    /* Remove the block from the allocated list. */
    pAlloc = pHeap->pAlloc;
    pNext = pAlloc->next;
    if (pNext == pAlloc) {
        if (pHdr != pNext) {
            x1_RgError(x1_heapAllocListNodeFreeBlockMismatchFormat, x1_heapSourcePath, 359);
        }
        pHeap->pAlloc = 0;
    } else {
        if (pAlloc == pHdr) {
            _Unlink(pHdr);
            pHeap->pAlloc = pNext;
        } else {
            _Unlink(pHdr);
        }
    }
    _UnmarkAlloc(pHdr);
    if (pHeap->pHead == 0) {
        pHeap->pHead = _SetHeapHead(pHdr, pHdr->size);
        return;
    }
    /* Find the free-list position that keeps the list in address order. */
    pCur = pHeap->pHead;
    _Link(pHdr, 0, 0);
    do {
        if (pHdr < pCur) {
            _InsertPre(pCur, pHdr);
            if (pHdr < pHeap->pHead) {
                pHeap->pHead = pHdr;
            }
            break;
        }
        pCur = pCur->next;
    } while (pCur != pHeap->pHead);
    if (pHdr->next == 0) {
        _InsertPre(pHeap->pHead, pHdr);
    }
    _MergeBlocks(pHeap->pHead);
}

int x1_RgHeapIsInSelf(RgHeap *pHeap, void *pPtr) {
    if (pHeap == 0) {
        x1_assert_prog(x1_heapErrorTexts.heapNotNil, x1_heapSourcePath, 403);
    }
    if ((u8 *)pPtr >= (u8 *)pHeap->top && (u8 *)pPtr < (u8 *)pHeap->top + pHeap->size) {
        return 1;
    }
    return 0;
}

/* Returns nonzero when pPtr is NIL, not allocated, damaged or outside the heap. */
int x1_RgHeapIsInvalidMemory(RgHeap *pHeap, void *pPtr) {
    struct RgHeapBlock *pBlock;

    if (pPtr == 0) {
        return 1;
    }
    pBlock = (struct RgHeapBlock *)pPtr - 1;
    if (!_IsAllocated(pBlock)) {
        return 1;
    }
    if (!_IsCollectMagicString(pBlock)) {
        return 1;
    }
    return !x1_RgHeapIsInSelf(pHeap, pBlock);
}

/* Logs the free and allocated block lists of a heap under the given comment tag. */
void x1_RgHeapDump_sub(RgHeap *pHeap, const char *comment, const char *source_file, int line) {
    struct RgHeapBlock *pBlock;

    pBlock = pHeap->pHead;
    x1_XrgLog(x1_heapDumpSeparatorFormat, x1_heapSourcePath, 439);
    x1_XrgLog(x1_heapDumpHeadFormat, x1_heapSourcePath, 440, pHeap, source_file, line);
    x1_XrgLog(x1_heapDumpFreeMapFormat, x1_heapSourcePath, 441, pBlock, comment);
    do {
        x1_XrgLog(x1_heapDumpFreeBlockFormat, x1_heapSourcePath, 443, pBlock, pBlock->size, pBlock->size, pBlock->next);
        pBlock = pBlock->next;
    } while (pBlock != pHeap->pHead);
    pBlock = pHeap->pAlloc;
    x1_XrgLog(x1_heapDumpAllocMapFormat, x1_heapSourcePath, 448, pBlock, comment);
    if (pBlock != 0) {
        do {
            x1_XrgLog(x1_heapDumpAllocBlockFormat, x1_heapSourcePath, 453, pBlock, pBlock->size, pBlock->size, pBlock->next,
                   pBlock->module, pBlock->line);
            pBlock = pBlock->next;
        } while (pBlock != pHeap->pAlloc);
    }
}

/* Logs the header fields of the block that holds pPtr, or a note when it is outside the heap. */
void x1_RgHeapDumpBlock(RgHeap *pHeap, void *pPtr) {
    struct RgHeapBlock *pBlock;

    pBlock = (struct RgHeapBlock *)pPtr - 1;
    if (pHeap == 0 || pPtr == 0) {
        x1_assert_prog(x1_heapAssertHeapAndPtrNotNil, x1_heapSourcePath, 463);
    }
    x1_XrgLog(x1_heapDumpBlockHeaderFormat, x1_heapSourcePath, 465, pPtr);
    if (x1_RgHeapIsInSelf(pHeap, pPtr)) {
        x1_XrgLog(x1_heapDumpBlockLinksFormat, x1_heapSourcePath, 467, pBlock->pre, pBlock->next);
        x1_XrgLog(x1_heapDumpBlockSizeMarkFormat, x1_heapSourcePath, 468, pBlock->size, pBlock->mark);
        x1_XrgLog(x1_heapDumpBlockModuleFormat, x1_heapSourcePath, 469, pBlock->module, pBlock->line);
        return;
    }
    x1_XrgLog(x1_heapDumpBlockNotInHeapFormat, x1_heapSourcePath, 471, pHeap);
}

const unsigned char x1_heapMagicString[24] = "gAMe sHoW 2001.10.15";

const char x1_heapAllocZeroSizeFormat[40] = "size <= 0 error allocated at %s,%d";

const char x1_heapAssertHeapNotNilParenthesized[16] = "(pHeap != NIL)";

const char x1_heapAllocEntryHeapPtrComment[24] = "alloc-entry-heap-ptr";

const char x1_heapAllocNoHeapFormat[48] = "there is no heap for allocation at %s,%d";

const char x1_heapNoDataHeapComment[16] = "no heap 1";

const char x1_heapAllocTooBigDataHeapFormat[56] = "too big size (%d) of allocation\nat %s,%d\nfrom data heap";

const char x1_heapNoNormalHeapComment[16] = "no heap 2";

const char x1_heapAllocTooBigNormalHeapFormat[64] = "too big size (%d) of allocation\nat %s,%d\nfrom normal heap";

const char x1_heapNoUnknownHeapComment[16] = "no heap 3";

const char x1_heapAllocTooBigUnknownHeapFormat[64] = "too big size (%d) of allocation\nat %s,%d\nfrom unknown heap";

const char x1_heapAssertMatchBlockSizeEnough[40] = "(nMatchBlockSiz >= nNeedBlockSiz)";

const char x1_heapBlockAlignComment[16] = "block align";

const char x1_heapAssertAllocAligned[48] = "(((int)(BYTE*)pAlloc + HEAD_SIZE) & 0xf) == 0";

const char x1_heapNotAlignedBlockComment[24] = "not aligned block";

const char x1_heapFreeEntryComment[16] = "free entry";

const char x1_heapFreeNilAddressFormat[32] = "free NIL address at %s,%d";

const char x1_heapErrorComment[16] = "heap error";

const char x1_heapAlreadyFreeFormat[64] = "%p is already free at %s,%d\n(MAYBE allocated at %s,%d !\?)";

const char x1_heapNotAllocatedFreeFormat[32] = "not allocated %p free at %s,%d";

const char x1_heapBlockDestroyedFormat[56] = "heap block is destroyed or not in heap %p free at %s,%d";

const char x1_heapPtrNotInAreaFormat[48] = "%p is not in %p HEAP memory area\nfree at %s %d";

const char x1_heapAllocListNodeFreeBlockMismatchFormat[48] = "alloc list node 1 && free block is not this";
