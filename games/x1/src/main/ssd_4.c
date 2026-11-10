#include "common.h"
#include "main/ssd_4.h"
#include "ssd_4.h"
#include "x1_sound_hw.h"

/*
 * A memory manager over one arena that the caller gives to SsdInitMemoryManager. It belongs
 * to the main program's side of the sound driver calls. Nothing in the game sets the arena
 * up, so every allocation function is guarded against a missing arena.
 *
 * The original disabled interrupts around each walk of the block list. The driver mutex
 * stands in for that here.
 */

#define SSD_MEMORY_ALIGN_MASK (SSD_MEMORY_ALIGN - 1)
/* SsdMemoryBlock.state: 0x81 marks the arena's first node, 2 a block allocated at the low end of a gap, 18 one
 * allocated at its high end. */
#define SSD_MEMORY_STATE_HEAD 0x81
#define SSD_MEMORY_STATE_ALLOC 2
#define SSD_MEMORY_STATE_ALLOC_HIGH 18
/* "MTOP" read as a little-endian word, the tag of the first node. */
#define SSD_MEMORY_HEAD_TAG 0x504f544d

/* The arena: its first node, its end and its aligned size. */
static SsdMemoryBlock *first_block;
static unsigned char *memory_end;
static int memory_size;

static void *iSsdNewMemoryPtr(int size, int tag);
static void *iSsdNewMemoryPtr2(int size, int tag);
static void iSsdDisposeMemoryPtr(void *ptr);

/* The bytes from `address` up to the next 64-byte boundary of the arena, 0 when it is on one. */
static int align_gap(const unsigned char *address) {
    return (int)((SSD_MEMORY_ALIGN - ((address - (const unsigned char *)first_block) & SSD_MEMORY_ALIGN_MASK)) &
                 SSD_MEMORY_ALIGN_MASK);
}

/*
 * Sets up the arena at `address` and writes its head sentinel node. The original aligned
 * the start up to 64 bytes. Here the caller gives memory that is aligned for the block
 * header, and every block lies a multiple of 64 bytes after the start.
 */
void x1_SsdInitMemoryManager(void *address, int size) {
    SsdMemoryBlock *head;

    size &= ~SSD_MEMORY_ALIGN_MASK;
    head = address;
    first_block = head;
    memory_end = (unsigned char *)address + size;
    memory_size = size;
    head->state = SSD_MEMORY_STATE_HEAD;
    head->flags = 0;
    head->tag = SSD_MEMORY_HEAD_TAG;
    head->end = (unsigned char *)(head + 1);
    head->next = 0;
}

void *x1_SsdNewMemoryPtr(int size, int tag) {
    void *ptr;

    x1_sound_hw_lock();
    ptr = iSsdNewMemoryPtr(size, tag);
    x1_sound_hw_unlock();
    return ptr;
}

/*
 * Allocates `size` bytes from the first free gap at the low end of the arena
 * (first fit from the head). `tag` is stored in the block header.
 * Nothing in this file reads it back.
 */
static void *iSsdNewMemoryPtr(int size, int tag) {
    SsdMemoryBlock *previous;
    SsdMemoryBlock *next;
    SsdMemoryBlock *block;
    unsigned char *payload;
    unsigned char *start;
    int needed;
    int gap;

    if (first_block == 0)
        return 0;
    needed = ((size + SSD_MEMORY_ALIGN - 1) & ~SSD_MEMORY_ALIGN_MASK) + SSD_MEMORY_ALIGN;
    previous = first_block;
    do {
        next = previous->next;
        if (next == 0) {
            break;
        }
        start = previous->end;
        gap = (int)((unsigned char *)next - start);
        if (gap >= needed) {
            break;
        }
        previous = next;
    } while (1);
    if (next == 0) {
        start = previous->end;
        gap = (int)(memory_end - start);
        if (gap < needed) {
            return 0;
        }
    }

    block = (SsdMemoryBlock *)(start + align_gap(start));
    payload = (unsigned char *)(block + 1);
    block->tag = tag;
    block->state = SSD_MEMORY_STATE_ALLOC;
    block->end = payload + size;
    block->next = 0;
    block->flags = 0;
    x1_SsdClearMemory(payload, size);
    block->next = previous->next;
    previous->next = block;
    return payload;
}

void *x1_SsdNewMemoryPtr2(int size, int tag) {
    void *ptr;

    x1_sound_hw_lock();
    ptr = iSsdNewMemoryPtr2(size, tag);
    x1_sound_hw_unlock();
    return ptr;
}

/*
 * Allocates `size` bytes from the highest-address gap that fits, placed at
 * the upper end of that gap. The `tag` convention matches iSsdNewMemoryPtr.
 */
static void *iSsdNewMemoryPtr2(int size, int tag) {
    SsdMemoryBlock *current;
    SsdMemoryBlock *next;
    SsdMemoryBlock *bestPrevious;
    SsdMemoryBlock *block;
    unsigned char *payload;
    unsigned char *bestEnd;
    int needed;
    int gap;

    if (first_block == 0)
        return 0;
    bestEnd = 0;
    bestPrevious = 0;
    needed = ((size + SSD_MEMORY_ALIGN - 1) & ~SSD_MEMORY_ALIGN_MASK) + SSD_MEMORY_ALIGN;
    current = first_block;
    do {
        next = current->next;
        if (next == 0) {
            gap = (int)(memory_end - current->end);
            if (gap >= needed) {
                bestPrevious = current;
                bestEnd = memory_end;
            }
            break;
        }
        gap = (int)((unsigned char *)next - current->end);
        if (gap >= needed) {
            bestPrevious = current;
            bestEnd = (unsigned char *)next;
        }
        current = next;
    } while (1);

    if (bestPrevious == 0) {
        return 0;
    }
    bestEnd -= needed;
    block = (SsdMemoryBlock *)(bestEnd + align_gap(bestEnd));
    payload = (unsigned char *)(block + 1);
    block->state = SSD_MEMORY_STATE_ALLOC_HIGH;
    block->tag = tag;
    block->end = payload + size;
    block->next = 0;
    block->flags = 0;
    x1_SsdClearMemory(payload, size);
    block->next = bestPrevious->next;
    bestPrevious->next = block;
    return payload;
}

void x1_SsdDisposeMemoryPtr(void *ptr) {
    x1_sound_hw_lock();
    iSsdDisposeMemoryPtr(ptr);
    x1_sound_hw_unlock();
}

/*
 * Unlinks the block that owns `ptr` from the arena list. `ptr` minus one
 * SsdMemoryBlock is the block header. Nothing happens when the block is not linked.
 */
static void iSsdDisposeMemoryPtr(void *ptr) {
    SsdMemoryBlock *block;
    SsdMemoryBlock *previous;
    SsdMemoryBlock *next;

    if (first_block == 0 || ptr == 0)
        return;
    block = (SsdMemoryBlock *)ptr - 1;
    previous = first_block;
    next = previous->next;
    while (next != block) {
        if (next == 0) {
            return;
        }
        previous = next;
        next = previous->next;
    }
    previous->next = block->next;
}

/*
 * Returns the span from an allocation's header to the end of its payload: `ptr` minus one
 * SsdMemoryBlock is the header and `end` is the address just past the payload, so the
 * result includes the 64-byte header.
 */
int x1_SsdGetBlockMemorySize(void *ptr) {
    SsdMemoryBlock *block;

    block = (SsdMemoryBlock *)ptr - 1;
    return (int)(block->end - (unsigned char *)block);
}

/* Returns the largest free gap between arena blocks, in bytes, rounded down to 64-byte units. */
int x1_SsdGetMemoryFreeSize(void) {
    SsdMemoryBlock *block;
    SsdMemoryBlock *nextBlock;
    SsdMemoryBlock *following;
    int largest;
    int gap;

    if (first_block == 0)
        return 0;
    x1_sound_hw_lock();
    largest = 0;
    block = first_block;
    nextBlock = block->next;
    if (nextBlock != 0) {
        do {
            gap = (int)((unsigned char *)nextBlock - block->end) & ~SSD_MEMORY_ALIGN_MASK;
            block = nextBlock;
            following = block->next;
            if (largest < gap) {
                largest = gap;
            }
            nextBlock = following;
        } while (following != 0);
    }
    gap = (int)(memory_end - block->end) & ~SSD_MEMORY_ALIGN_MASK;
    if (largest < gap) {
        largest = gap;
    }
    x1_sound_hw_unlock();
    return largest;
}

/* Counts the blocks linked after the arena head. */
int x1_SsdGetMemoryBlocks(void) {
    SsdMemoryBlock *block;
    SsdMemoryBlock *nextBlock;
    int count;

    if (first_block == 0)
        return 0;
    x1_sound_hw_lock();
    count = 0;
    block = first_block->next;
    if (block != 0) {
        do {
            nextBlock = block->next;
            count++;
            block = nextBlock;
        } while (nextBlock != 0);
    }
    x1_sound_hw_unlock();
    return count;
}

/* Copies byte_count bytes. The areas do not overlap. */
void x1_SsdCopyMemory(void *destination, void *source, int byte_count) {
    if (byte_count > 0)
        memcpy(destination, source, (size_t)byte_count);
}

/* Zeroes size bytes. */
void x1_SsdClearMemory(void *buffer, int size) {
    if (size > 0)
        memset(buffer, 0, (size_t)size);
}
