#ifndef INCLUDE_MAIN_XHEAP_H
#define INCLUDE_MAIN_XHEAP_H

#include "shared.h"

/*
 * The script machine's heap: every record the machine creates comes from it (class records,
 * constant pools, method and field tables, objects, arrays, strings, script threads). It is a
 * bump allocator with a stack of marks in place of a garbage collector.
 *
 * The port takes the memory from a linear allocator of the game's memory range, so every
 * block has a 32-bit reference. The heap parameter of xheap_init is not used any more, and
 * the size is the logical limit that the heap reports when it is passed. The stack of marks
 * lives outside the heap.
 */
typedef struct xheap_block xheap_block;

/* Functions and data used by other translation units. */
extern struct JThread *x1_jthreadCurrent;
void *x1_xmalloc(unsigned int size, int category);
void x1_xfree(void *payload);
void x1_xheap_init(int keep_heap, xheap_block *heap, int size);
void *x1_xheap_push(void);
void *x1_xheap_pop(void);
void x1_xheap_current_clear(void);
int x1_xheap_info(int *category_totals);

/* The position of a payload's block in allocation order: the number of heap bytes that were
 * in use when the block was made. Blocks made after a mark have a position at or above it. */
size_t x1_xheap_position(const void *payload);
/* The position that the next block gets. */
size_t x1_xheap_used(void);
/* The size past which the heap passes the size the game gave it (a limit of the original,
 * scaled for the port's larger records). */
size_t x1_xheap_limit(void);

#endif /* INCLUDE_MAIN_XHEAP_H */
