#include "common.h"
#include "main/cfe_node_pool.h"


/* cfeNodePool points to a table of CFE_POOL_NODE_COUNT track nodes. cfeNodeAlloc allocates the first free
 * node, cfeNodeRelease frees one and cfeNodePoolCountInUse counts the nodes in use (CFE_TRACK_IN_USE). */
#define CFE_POOL_NODE_COUNT 6144

extern CfeTrackNode *x2_cfeNodePool;

/* Returns the last node of the chain that starts at node, or 0 for a null node. */
CfeTrackNode *x2_cfeListTail(CfeTrackNode *node) {
    CfeTrackNode *last = 0;
    CfeTrackNode *next;
    CfeTrackNode *current;
    CfeTrackNode *following;

    if (node != 0) {
        next = node->next;
        last = node;
        if (next != 0) {
            do {
                current = next;
                following = current->next;
                next = following;
            } while (following != 0);
            last = current;
        }
    }
    return last;
}

/* Points the pool at a table of CFE_POOL_NODE_COUNT nodes (allocated by cfe_init.c). */
void x2_cfeNodePoolSet(CfeTrackNode *records) {
    x2_cfeNodePool = records;
}

/* Clears every node of the pool, freeing all of them. */
void x2_cfeNodePoolClear(void) {
    memset(x2_cfeNodePool, 0, CFE_POOL_NODE_COUNT * sizeof(CfeTrackNode));
}

/* Allocates the first free pool node: clears it, unlinks it and marks it in use. Returns 0 when all
 * CFE_POOL_NODE_COUNT nodes are in use. */
CfeTrackNode *x2_cfeNodeAlloc(void) {
    int i;

    for (i = 0; i < CFE_POOL_NODE_COUNT; i++) {
        if ((x2_cfeNodePool[i].flags & CFE_TRACK_IN_USE) == 0) {
            memset(&x2_cfeNodePool[i], 0, sizeof(CfeTrackNode));
            x2_cfeNodePool[i].prev = 0;
            x2_cfeNodePool[i].next = 0;
            x2_cfeNodePool[i].flags |= CFE_TRACK_IN_USE;
            return &x2_cfeNodePool[i];
        }
    }
    return 0;
}

/* Frees a pool node: clears its in-use bit (cfeNodeRelease). */
void x2_cfeNodeRelease(CfeTrackNode *record) {
    record->flags &= ~CFE_TRACK_IN_USE;
}

/* Resets the pool: every node becomes free. */
void x2_cfeNodePoolReset(void) {
    x2_cfeNodePoolClear();
}

/* Number of pool nodes in use (bit 0 set). */
int x2_cfeNodePoolCountInUse(void) {
    CfeTrackNode *record;
    int inUseCount;
    int index;
    int flags;

    inUseCount = 0;
    record = x2_cfeNodePool;
    for (index = 0; index < CFE_POOL_NODE_COUNT; index++) {
        flags = record->flags;
        record++;
        inUseCount += flags & CFE_TRACK_IN_USE;
    }
    return inUseCount;
}

CfeTrackNode *x2_cfeNodePool = 0;
