#ifndef INCLUDE_OV12_RG_HEAP_H
#define INCLUDE_OV12_RG_HEAP_H

#include "shared.h"

/* Functions and data used by other translation units. */
void x1_InitRgHeap(RgHeap *pHeap, void *pTop, u32 nBufSize);
void x1_ClearRgHeap(RgHeap *pHeap);
RgHeap *x1_InstanceOfRgHeap(void);
RgHeap *x1_InstanceOfRgHeapData(void);
void *x1_RgHeapAlloc(RgHeap *pHeap, u32 nSize, const char *source_file, int line);
void x1_RgHeapFree(RgHeap *pHeap, void *pPtr, const char *source_file, int line);
int x1_RgHeapIsInSelf(RgHeap *pHeap, void *pPtr);
int x1_RgHeapIsInvalidMemory(RgHeap *pHeap, void *pPtr);
void x1_RgHeapDump_sub(RgHeap *pHeap, const char *comment, const char *source_file, int line);
void x1_RgHeapDumpBlock(RgHeap *pHeap, void *pPtr);

#endif /* INCLUDE_OV12_RG_HEAP_H */
