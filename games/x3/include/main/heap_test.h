#ifndef INCLUDE_MAIN_HEAP_TEST_H
#define INCLUDE_MAIN_HEAP_TEST_H

#include "shared.h"

/* The RgHeap allocator of src/main/heap_test.c: six heaps of best-fit blocks, each block with a header that records
 * the allocating file and line. Heap 5 holds the actor matrices (XenoActorInitHeap). */
struct RgHeap;

struct RgHeap *x3_InstanceOfRgHeapById(u32 heapId);
void x3_ClearRgHeap(struct RgHeap *pHeap);
/* Sets up pHeap over pMemory (arenaSize bytes, a multiple of 16). A fixed address of the original's callers is a place
 * of x3_memory.h (x3_memUpperAt). */
void x3_InitRgHeap(struct RgHeap *pHeap, void *pMemory, int arenaSize);
void *x3_RgHeapAllocById(u32 heapId, u32 requestedBytes, const char *pSourceFile, int line);
void x3_RgHeapFree(void *payloadAddress, const char *pSourceFile, int line);
int x3_RgHeapIsInSelf(struct RgHeap *pHeap, void *payloadAddress);
int x3_RgHeapIsInvalidMemory(struct RgHeap *pHeap, void *payloadAddress);
void x3_RgHeapDump_sub(struct RgHeap *pHeap, const char *pComment, const char *pSourceFile, int line);
void x3_RgHeapDumpBlock(struct RgHeap *pHeap, void *payloadAddress);
void x3_RgHeapDumpById(u32 heapId);

/* The heap viewer's windows (debug windows of the developers' test menu). */
void x3_heapWindowMapZoom(int window);
void x3_heapWindowPaintMap(int window);
void x3_heapWindowAddAllocRows(int window);
void x3_heapWindowRefresh(int window);
void x3_heapWindowCreate(int parentWindow);
void x3_heapWindowOpen(int parentWindow);
void x3_heapOverviewWindowOpen(int parentWindow);

#endif
