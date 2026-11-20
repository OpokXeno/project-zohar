#ifndef INCLUDE_MAIN_TIWINDBASE_H
#define INCLUDE_MAIN_TIWINDBASE_H

#include "shared.h"
#include "main/TiMRPackage.h"

/* Functions of src/main/TiWindBase.c that other files call. */

/* A record of the link table: a cell header (first node index, link count) is followed by its links (rest length, node
 * index of the other end). */
typedef union TiLinkRecord {
    struct {
        int firstNode;
        int linkCount;
    } cell;
    struct {
        float restLength;
        int node;
    } link;
    unsigned char unmodeled_00[0x10];
} TiLinkRecord;

void x2_tiWindApplyAll(TiHrcDynamics *node, TiSolverState *state);
void x2_tiDynamicsSolveCellPairs(TiMRPackage *world);
void x2_tiDynamicsSolveLink(TiSolverState *node, Matrix4 other, const float *restLength);
void x2_tiWindDirSetEnabled(u32 index, int enabled);
void x2_tiWindDirSetDirection(u32 index, float x, float y, float z);
void x2_tiWindDirSetPosition(u32 index, const float *position);
void x2_tiWindDirSetSpeed(u32 index, float speed);
void x2_tiWindDirSetRange(u32 index, float lowerBound, float upperBound);
void x2_tiWindDirSetRadius(u32 index, float radius, int global);
void x2_tiWindPointSetEnabled(u32 index, int enabled);
void x2_tiWindPointSetPosition(u32 index, const float *position);
void x2_tiWindPointSetSpeed(u32 index, float speed);
void x2_tiWindPointSetRange(u32 index, float lowerBound, float upperBound);
void x2_tiWindPointSetRadius(u32 index, float radius, int global);
void x2_tiWindClearTables(void);
void x2_tiWindAdvanceAll(void);
void x2_tiWindDisableAll(void);

#endif /* INCLUDE_MAIN_TIWINDBASE_H */
