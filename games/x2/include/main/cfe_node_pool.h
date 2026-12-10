#ifndef INCLUDE_MAIN_CFE_NODE_POOL_H
#define INCLUDE_MAIN_CFE_NODE_POOL_H

/* Functions of src/main/cfe_node_pool.c that other files call. */

#include "main/cfe_list.h"

#define CFE_POOL_NODE_COUNT 6144

CfeTrackNode *x2_cfeListTail(CfeTrackNode *node);
void x2_cfeNodePoolSet(CfeTrackNode *records);
void x2_cfeNodePoolClear(void);
CfeTrackNode *x2_cfeNodeAlloc(void);
void x2_cfeNodeRelease(CfeTrackNode *record);

#endif /* INCLUDE_MAIN_CFE_NODE_POOL_H */
