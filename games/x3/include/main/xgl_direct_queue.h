/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_MAIN_XGL_DIRECT_QUEUE_H
#define INCLUDE_MAIN_XGL_DIRECT_QUEUE_H

/* One A+D entry of the direct GS queue: the register value and its address (the queue head reuses the words as
 * the GIF tag). */
typedef union XglDirectQueueEntry {
    struct {
        u64 registerValue;
        u64 registerAddress;
    };
    u32 tagAndHeaderWords[4];
} XglDirectQueueEntry;

/* Views of the queue count and the queue buffer pointer: a struct member has its own alias set, so the scheduler
 * orders the queue stores against these accesses differently than against the plain globals. */
typedef struct QueueCounter {
    int queuedRecords;
} QueueCounter;

#define QUEUE_COUNT (((QueueCounter *)&x3_xglDirectQueueCount)->queuedRecords)

typedef struct QueueBufferView {
    XglDirectQueueEntry *records;
} QueueBufferView;

#define QUEUE_BUFFER (((QueueBufferView *)&x3_xglDirectQueueBuffer)->records)

#endif /* INCLUDE_MAIN_XGL_DIRECT_QUEUE_H */
