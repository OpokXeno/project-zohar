/*
 * OV12 original TU 50: 0x00a2b5e8..0x00a2be48 (16 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_vector.h"
#include "ov12/rg_error.h"
#include "ov12/xrg_v_log.h"

/* Defined at the end of this file. */
extern const char x1_vectorErrorWithCreationSiteFormat[];
extern const char x1_vectorNilErrorFormat[];
extern const char x1_rg_vector_not_null_message[];
extern const char x1_vectorSourcePath[];             /* "../rg_vector.euc.c", the TU's own __FILE__ */
extern const char x1_vectorAssertCapacityPositive[]; /* "uCapa > 0" */
extern const char x1_vectorAssertListNotNil[];       /* "pVector->m_apList != NIL" */
extern const char x1_vectorAssertVecNotNil[];        /* "pVec != NIL" */
extern const char x1_vectorCapacityOverFormat[];     /* "vec(%p) capa over (capa %d size %d)" */
extern const char x1_rg_vector_index_message[];
extern const char x1_vectorAssertSizeWithinCapacity[];
extern const char x1_vectorAssertIndexWithinSize[]; /* "0 <= uIndex && uIndex < pVector->m_uSize" */
extern const char x1_vectorDumpHeaderFormat[];
extern const char x1_vectorDumpElementFormat[];

/* Reports a failed vector check; a non-null vector also reports its creation site. */
static void _VecAssert(RgPtrVector *vector, const char *message, const char *file, int line) {
    if (vector != 0) {
        x1_RgError(x1_vectorErrorWithCreationSiteFormat, file, line, vector, message, vector->m_szFile, vector->m_nLine);
    } else {
        x1_RgError(x1_vectorNilErrorFormat, file, line, message);
    }
}

/* Allocates the pointer array for a vector and resets its size and creation site. */
static void _InitRgVector(RgPtrVector *vector, unsigned int capacity) {
    if (vector == 0)
        _VecAssert(vector, x1_rg_vector_not_null_message, x1_vectorSourcePath, 31);
    if (capacity == 0)
        _VecAssert(vector, x1_vectorAssertCapacityPositive, x1_vectorSourcePath, 32);
    vector->m_apList = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), capacity * sizeof(void *), x1_vectorSourcePath, 33);
    if (vector->m_apList == 0)
        _VecAssert(vector, x1_vectorAssertListNotNil, x1_vectorSourcePath, 34);
    vector->m_uCapa = capacity;
    vector->m_uSize = 0;
    vector->m_szFile[0] = 0;
    vector->m_nLine = 0;
}

/* Allocates a vector with the given capacity and records file and line as its creation site. */
RgPtrVector *x1_CreateRgVector(unsigned int capacity, const char *file, int line) {
    RgPtrVector *vector;

    vector = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgPtrVector), x1_vectorSourcePath, 45);
    if (vector == 0)
        _VecAssert(vector, x1_vectorAssertVecNotNil, file, line);
    _InitRgVector(vector, capacity);
    strncpy(vector->m_szFile, file, sizeof(vector->m_szFile) - 1);
    vector->m_szFile[sizeof(vector->m_szFile) - 1] = 0;
    vector->m_nLine = line;
    return vector;
}

void x1_DisposeRgVector(RgPtrVector *vector, const char *file, int line) {
    if (vector == 0)
        _VecAssert(vector, x1_rg_vector_not_null_message, file, line);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), vector->m_apList, x1_vectorSourcePath, 60);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), vector, x1_vectorSourcePath, 61);
}

/* Appends element; asserts that the vector has room. */
void x1_RgVectorPush(RgPtrVector *vector, void *element) {
    if (vector == 0)
        _VecAssert(vector, x1_rg_vector_not_null_message, x1_vectorSourcePath, 70);
    if (vector->m_uCapa <= vector->m_uSize) {
        x1_RgError(x1_vectorCapacityOverFormat, x1_vectorSourcePath, 73, vector, vector->m_uCapa, vector->m_uSize);
    }
    vector->m_apList[vector->m_uSize++] = element;
}

/*
 * Returns one element of the pointer array. Asserts that index is below the
 * current size.
 */
void *x1_RgVectorIndex(RgPtrVector *vector, unsigned int index, const char *file, int line) {
    if (vector == 0)
        _VecAssert(vector, x1_rg_vector_not_null_message, file, line);
    if (!(index < vector->m_uSize))
        _VecAssert(vector, x1_rg_vector_index_message, file, line);
    return vector->m_apList[index];
}

unsigned int x1_RgVectorSize(RgPtrVector *vector) {
    if (vector == 0)
        _VecAssert(vector, x1_rg_vector_not_null_message, x1_vectorSourcePath, 89);
    return vector->m_uSize;
}

unsigned int x1_RgVectorCapacity(RgPtrVector *vector) {
    if (vector == 0)
        _VecAssert(vector, x1_rg_vector_not_null_message, x1_vectorSourcePath, 96);
    return vector->m_uCapa;
}

/*
 * Removes every occurrence of element, shifting later entries down.
 * Returns 1 when at least one was removed, 0 otherwise.
 */
int x1_RgVectorRemove(RgPtrVector *vector, void *element, const char *file, int line) {
    unsigned int index;
    unsigned int move;
    int removed;

    removed = 0;
    if (vector == 0)
        _VecAssert(vector, x1_rg_vector_not_null_message, file, line);
    index = 0;
    while (index < vector->m_uSize) {
        if (vector->m_apList[index] == element) {
            for (move = index; move < vector->m_uSize - 1; move++)
                vector->m_apList[move] = vector->m_apList[move + 1];
            vector->m_uSize--;
            removed = 1;
        } else {
            index++;
        }
    }
    return removed;
}

void x1_RgVectorClear(RgPtrVector *vector) {
    if (vector == 0)
        _VecAssert(vector, x1_rg_vector_not_null_message, x1_vectorSourcePath, 125);
    vector->m_uSize = 0;
}

/* Returns the index of the first entry equal to element, or -1 when none is. */
int x1_RgVectorFind_sub(RgPtrVector *vector, void *element, const char *file, int line) {
    unsigned int index;

    if (vector == 0)
        _VecAssert(vector, x1_rg_vector_not_null_message, file, line);
    for (index = 0; index < vector->m_uSize; index++) {
        if (vector->m_apList[index] == element)
            return index;
    }
    return -1;
}

/* Sets the size; slots exposed by growing are set to 0. */
void x1_RgVectorResize(RgPtrVector *vector, unsigned int size) {
    unsigned int index;

    if (vector == 0)
        _VecAssert(vector, x1_rg_vector_not_null_message, x1_vectorSourcePath, 145);
    if (size > vector->m_uCapa)
        _VecAssert(vector, x1_vectorAssertSizeWithinCapacity, x1_vectorSourcePath, 146);
    if (size > vector->m_uSize) {
        for (index = vector->m_uSize; index < size; index++)
            vector->m_apList[index] = 0;
    }
    vector->m_uSize = size;
}

void x1_RgVectorAssign(RgPtrVector *vector, unsigned int index, void *element) {
    if (vector == 0)
        _VecAssert(vector, x1_rg_vector_not_null_message, x1_vectorSourcePath, 158);
    if (index >= vector->m_uSize)
        _VecAssert(vector, x1_vectorAssertIndexWithinSize, x1_vectorSourcePath, 159);
    vector->m_apList[index] = element;
}

/* Copies the entry pointers into dest. */
void x1_RgVectorDup(RgPtrVector *vector, void **dest) {
    void **src;
    int count;

    if (vector == 0)
        _VecAssert(vector, x1_rg_vector_not_null_message, x1_vectorSourcePath, 169);
    count = vector->m_uSize;
    src = vector->m_apList;
    if (count > 0) {
        do {
            *dest++ = *src++;
            count--;
        } while (count > 0);
    }
}

/* Returns the vector's pointer array. */
void **x1_RgVectorGetArray(RgPtrVector *vector) {
    if (vector == 0)
        _VecAssert(vector, x1_rg_vector_not_null_message, x1_vectorSourcePath, 178);
    return vector->m_apList;
}

/* Logs the vector's header and every entry pointer. */
void x1_RgVectorDump(RgPtrVector *vector) {
    unsigned int index;

    if (vector == 0)
        _VecAssert(vector, x1_rg_vector_not_null_message, x1_vectorSourcePath, 187);
    x1_XrgLog(x1_vectorDumpHeaderFormat, x1_vectorSourcePath, 189, vector, vector->m_uCapa, vector->m_uSize);
    for (index = 0; index < vector->m_uSize; index++) {
        x1_XrgLog(x1_vectorDumpElementFormat, x1_vectorSourcePath, 191, index, vector->m_apList[index]);
    }
}

const char x1_vectorErrorWithCreationSiteFormat[40] = "vector(%p) error (%s)\ncreated at %s,%d";
const char x1_vectorNilErrorFormat[24] = "vector nil error (%s)";
const char x1_rg_vector_not_null_message[16] = "pVector != NIL";
const char x1_vectorSourcePath[24] = "../rg_vector.euc.c";
const char x1_vectorAssertCapacityPositive[16] = "uCapa > 0";
const char x1_vectorAssertListNotNil[32] = "pVector->m_apList != NIL";
const char x1_vectorAssertVecNotNil[16] = "pVec != NIL";
const char x1_vectorCapacityOverFormat[40] = "vec(%p) capa over (capa %d size %d)";
const char x1_rg_vector_index_message[32] = "pVector->m_uSize > uIndex";
const char x1_vectorAssertSizeWithinCapacity[48] = "0U <= uSize && uSize <= pVector->m_uCapa";
const char x1_vectorAssertIndexWithinSize[48] = "0 <= uIndex && uIndex < pVector->m_uSize";
const char x1_vectorDumpHeaderFormat[40] = "--- dump vector (%p:capa=%d size=%d)\n";
const char x1_vectorDumpElementFormat[16] = "  [%d] -> %p\n";
