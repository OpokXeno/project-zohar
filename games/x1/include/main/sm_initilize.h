#ifndef INCLUDE_MAIN_SM_INITILIZE_H
#define INCLUDE_MAIN_SM_INITILIZE_H

/*
 * The effect library's private pool: a first-fit-by-size list of blocks inside one
 * buffer that the caller provides. Requests are rounded up to 2048 bytes.
 */
void x1_smInitilize(void *pool, unsigned int poolSize);
void *x1_smAlloc(unsigned int size);
void x1_smFree(void *allocation);
void x1_smPrintInfo(void);

/* The state of the pool, counted in cells of cellBytes bytes. Each block has a header of
 * one cell that the counts leave out, so totalCells is the sum of the two cell counts
 * and the two block counts. */
typedef struct X1SmInfo {
    unsigned int cellBytes;
    unsigned int totalCells;
    unsigned int usedBlocks;
    unsigned int usedCells;
    unsigned int freeBlocks;
    unsigned int freeCells;
    unsigned int largestFreeCells;
    int damaged; /* the list holds a cell that is neither free nor used, or a broken link */
} X1SmInfo;

void x1_smGetInfo(X1SmInfo *info);

#endif /* INCLUDE_MAIN_SM_INITILIZE_H */
