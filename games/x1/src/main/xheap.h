/*
 * Declarations local to src/main/xheap.c.
 */

#ifndef SRC_MAIN_XHEAP_H
#define SRC_MAIN_XHEAP_H

#include <stddef.h>

struct JThread;

/* One mark: the last block, the heap position and the tail of the thread list at the push. */
typedef struct {
    struct xheap_block *free_block;
    size_t position;
    struct JThread *thread;
} xheap_frame;

/*
 * The header in front of every payload. The original header had 12 bytes: the address where
 * the next block starts, a word that nothing read, the category and the size in words. The
 * port keeps the link and the accounting fields and uses the free word for the block's
 * position in allocation order.
 */
typedef struct xheap_block {
    struct xheap_block *next;
    unsigned int position;
    unsigned short category;
    unsigned short size_words;
} xheap_block;

#endif /* SRC_MAIN_XHEAP_H */
