#ifndef INCLUDE_OV12_RG_VECTOR_H
#define INCLUDE_OV12_RG_VECTOR_H

#include "shared.h"

/*
 * The growable pointer array the CreateRgVector family operates on (not the
 * four-float RgVector of shared.h). CreateRgVector allocates 0x30 bytes for
 * it; m_szFile and m_nLine record the allocation site for the error
 * messages.
 */
typedef struct RgPtrVector {
    void **m_apList;
    unsigned int m_uCapa;
    unsigned int m_uSize;
    char m_szFile[32];
    int m_nLine;
} RgPtrVector;

/* Functions and data used by other translation units. */
RgPtrVector *x1_CreateRgVector(unsigned int capacity, const char *file, int line);
void x1_DisposeRgVector(RgPtrVector *vector, const char *file, int line);
void x1_RgVectorPush(RgPtrVector *vector, void *element);
void *x1_RgVectorIndex(RgPtrVector *vector, unsigned int index, const char *file, int line);
unsigned int x1_RgVectorSize(RgPtrVector *vector);
unsigned int x1_RgVectorCapacity(RgPtrVector *vector);
int x1_RgVectorRemove(RgPtrVector *vector, void *element, const char *file, int line);
void x1_RgVectorClear(RgPtrVector *vector);
int x1_RgVectorFind_sub(RgPtrVector *vector, void *element, const char *file, int line);
void x1_RgVectorResize(RgPtrVector *vector, unsigned int size);
void x1_RgVectorAssign(RgPtrVector *vector, unsigned int index, void *element);
void x1_RgVectorDup(RgPtrVector *vector, void **dest);
void **x1_RgVectorGetArray(RgPtrVector *vector);
void x1_RgVectorDump(RgPtrVector *vector);

#endif /* INCLUDE_OV12_RG_VECTOR_H */
