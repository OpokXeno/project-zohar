#include "common.h"
#include "shared.h"
#include "main/init_vm.h"
#include "main/jni.h"
#include "main/string_utf_get_hash.h"
#include "xheap.h"
#include "main/xheap.h"
#include "x1_script_mem.h"
#include "x1_original_defect.h"
#include "zohar/zlog.h"

extern void x1_reloadClassEntry(void *heap_boundary);

/* A block's category (0 = free) selects one of 32 accounting buckets. */
#define XHEAP_CATEGORY_COUNT 32
#define XHEAP_CATEGORY_MASK (XHEAP_CATEGORY_COUNT - 1)

/* The size the game gives its heap when nothing was installed yet. */
#define XHEAP_DEFAULT_SIZE 0x40000

/*
 * The records of the port hold 8-byte pointers where the original held 4-byte ones, so the
 * same scripts need up to twice the bytes. The limit report compares against the size the
 * game installed times this factor.
 */
#define XHEAP_HOST_SCALE 2

/* The original kept its marks at the end of the heap, 8 bytes each, with no limit but the
 * heap itself. The game never holds more than two. */
#define XHEAP_FRAME_COUNT 16

/* Payloads are aligned for the pointers that the machine's records hold. */
#define XHEAP_ALIGN 8

/* The first block of the heap, or 0 while the heap is empty. */
static xheap_block *heap_top;

/* The size that the game installed: the logical limit of the heap. */
static int heap_size;

static xheap_frame frame_stack[XHEAP_FRAME_COUNT];

static int frame_count;

/* The last allocated block, or 0 while the heap is empty. */
static xheap_block *freeBlock;

static int limit_reported;

struct JThread *x1_jthreadCurrent;

/*
 * Resets the heap to empty. A zero keep_heap installs size as the new limit first. The memory
 * comes from the game's range, so heap is not used.
 */
void x1_xheap_init(int keep_heap, xheap_block *heap, int size) {
    if (keep_heap == 0) {
        heap_size = size;
    }
    if (heap_size <= 0) {
        heap_size = XHEAP_DEFAULT_SIZE;
    }

    /* The reset hands the memory back zeroed for its next use. */
    zmem_linear_reset(x1_script_heap(), 0);
    heap_top = 0;
    freeBlock = 0;
    frame_count = 0;
    limit_reported = 0;
}

/*
 * The original zeroed the unused heap between the allocation point and the marks here. The
 * allocator of the port zeroes what a pop releases, so nothing is left to do.
 */
void x1_xheap_current_clear(void) {}

/* Saves the last block and the current thread on the stack of marks and returns the last block. */
void *x1_xheap_push(void) {
    if (frame_count >= XHEAP_FRAME_COUNT) {
        x1_script_fault("script heap: more than %d marks", XHEAP_FRAME_COUNT);
        return freeBlock;
    }
    frame_stack[frame_count].free_block = freeBlock;
    frame_stack[frame_count].position = zmem_linear_mark(x1_script_heap());
    frame_stack[frame_count].thread = x1_jthreadCurrent;
    frame_count++;
    return freeBlock;
}

/*
 * Restores the last block and the thread saved by xheap_push, lets reloadConstString and
 * reloadClassEntry unlink what lies above the mark, releases the memory above it and returns
 * the last block.
 *
 * The original left the tail of the thread list pointing at the first thread above the mark
 * and relied on that memory being zero afterwards. The port cuts the list at the restored
 * tail, because released memory may not be read.
 */
void *x1_xheap_pop(void) {
    xheap_frame *frame;

    if (frame_count <= 0) {
        x1_script_fault("script heap: pop without a mark");
        return freeBlock;
    }
    frame_count--;
    frame = &frame_stack[frame_count];
    freeBlock = frame->free_block;
    x1_jthreadCurrent = frame->thread;
    if (x1_jthreadCurrent != 0) {
        x1_jthreadCurrent->next = 0;
    } else {
        x1_jthreadTop = 0;
    }
    /* Both take the payload of the last block that stays, or 0 when none stays. */
    x1_reloadConstString(freeBlock != 0 ? freeBlock + 1 : 0);
    x1_reloadClassEntry(freeBlock != 0 ? freeBlock + 1 : 0);
    zmem_linear_reset(x1_script_heap(), frame->position);
    if (freeBlock != 0) {
        freeBlock->next = 0;
    } else {
        heap_top = 0;
    }
    return freeBlock;
}

/*
 * Totals the bytes of every allocated block (payload plus header) per category into
 * category_totals, and returns the overall total.
 */
int x1_xheap_info(int *category_totals) {
    xheap_block *block;
    int total;
    int i;

    for (i = XHEAP_CATEGORY_COUNT - 1; i >= 0; i--) {
        category_totals[i] = 0;
    }

    total = 0;
    for (block = heap_top; block != 0; block = block->next) {
        if (block->category != 0) {
            int size = block->size_words << 2;
            int category = block->category & XHEAP_CATEGORY_MASK;

            total = total + size + (int)sizeof(xheap_block);
            category_totals[category] = category_totals[category] + size + (int)sizeof(xheap_block);
        }
    }
    return total;
}

/*
 * Walks the heap and accumulates the size of each allocated block per category. The totals
 * are not returned or read afterwards.
 */
void x1_infoMemory(void) {
    int totals[XHEAP_CATEGORY_COUNT];

    x1_xheap_info(totals);
}

/*
 * Allocates size bytes, rounded up, behind the last block and tags the block with category.
 * Returns the payload, or 0 for size 0. The memory is zero.
 *
 * The original had no limit check and wrote past the heap when it was full. The port reports
 * once when the heap passes the size the game gave it, and goes on: the allocator adds
 * memory. It returns 0 only when the game's range itself is full.
 */
void *x1_xmalloc(unsigned int size, int category) {
    ZmemLinear *heap = x1_script_heap();
    xheap_block *block;
    size_t position;

    if (size == 0) {
        return 0;
    }

    size = (size + (XHEAP_ALIGN - 1)) & ~(unsigned int)(XHEAP_ALIGN - 1);
    position = zmem_linear_mark(heap);
    block = zmem_linear_alloc(heap, size + sizeof(xheap_block), XHEAP_ALIGN);
    if (block == 0) {
        x1_script_fault("script heap: the game range is full (%u bytes asked)", size);
        return 0;
    }
    if (!limit_reported && position + size + sizeof(xheap_block) > (size_t)heap_size * XHEAP_HOST_SCALE) {
        limit_reported = 1;
        X1_ORIGINAL_LIMIT(B3, "the script heap passed the size the game gave it");
    }
    block->position = (unsigned int)position;
    block->size_words = size >> 2;
    block->category = category;
    block->next = 0;
    if (freeBlock != 0) {
        freeBlock->next = block;
    } else {
        heap_top = block;
    }
    freeBlock = block;
    return block + 1;
}

/* Marks the block of payload free (category 0). A null payload is ignored. */
void x1_xfree(void *payload) {
    xheap_block *block = payload;

    if (payload != 0) {
        (block - 1)->category = 0;
    }
}

size_t x1_xheap_position(const void *payload) {
    const xheap_block *block = payload;

    return (block - 1)->position;
}

size_t x1_xheap_used(void) {
    return zmem_linear_mark(x1_script_heap());
}

size_t x1_xheap_limit(void) {
    return (size_t)(heap_size > 0 ? heap_size : XHEAP_DEFAULT_SIZE) * XHEAP_HOST_SCALE;
}
