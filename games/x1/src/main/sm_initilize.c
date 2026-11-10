#include "common.h"
#include "main/sm_initilize.h"

#define MC_TAG_FREE 0x1234
#define MC_TAG_USED 0x5678
#define SM_ALLOC_ALIGNMENT 2048U

/*
 * Header of one block of the pool, and the unit the pool counts in. The header holds
 * real pointers, so it is larger than the original's 16 bytes, and it is aligned so
 * that block data keeps the original's 16-byte alignment. Every count below is in
 * cells of sizeof(MemCell) bytes, as in the original, where a cell was 16 bytes.
 *
 * The capacity in blocks is unchanged. A request is rounded up to SM_ALLOC_ALIGNMENT
 * bytes, which is a whole number of cells for either cell size, and each block costs
 * one more cell for its header. A pool of N alignment units therefore holds N - 1 units
 * of data as long as fewer blocks are live than cells fit in one unit: 128 blocks in the
 * original, 64 here. The effect library keeps at most 34 blocks.
 */
typedef struct MemCell {
    int tag;
    unsigned int cellCount;
    struct MemCell *prev;
    struct MemCell *next;
} __attribute__((aligned(16))) MemCell;

_Static_assert(SM_ALLOC_ALIGNMENT % sizeof(MemCell) == 0, "a request is a whole number of cells");

typedef struct SmMemInfo {
    MemCell *freeList;
    unsigned int totalCells;
    unsigned int allocatedCells;
    unsigned int totalBytes;
    unsigned int allocatedBytes;
    unsigned int largestBlockBytes;
} SmMemInfo;

static MemCell *pmcHead;

static unsigned int nMemCell;

static SmMemInfo stMemInfo;

/* Fills the statistics for an all-free pool, whose whole size is the largest block. */
static void smInitMemInfo(SmMemInfo *info) {
    unsigned int pool_bytes = (nMemCell + 1) * sizeof(MemCell);

    info->freeList = pmcHead;
    info->totalCells = nMemCell;
    info->allocatedCells = 0;
    info->totalBytes = pool_bytes;
    info->allocatedBytes = 0;
    info->largestBlockBytes = pool_bytes;
}

/*
 * Turns pool, poolSize bytes counted in cells, into one free block and resets the
 * statistics. The pool must be aligned to 16 bytes.
 */
void x1_smInitilize(void *poolMemory, unsigned int poolSize) {
    MemCell *pool = poolMemory;
    unsigned int totalCells = poolSize / sizeof(MemCell);

    nMemCell = totalCells;
    pmcHead = pool;

    pool->tag = MC_TAG_FREE;
    pool->cellCount = totalCells - 1;
    pool->prev = 0;
    pool->next = 0;

    smInitMemInfo(&stMemInfo);
}

/*
 * Allocates size bytes, rounded up to SM_ALLOC_ALIGNMENT. Uses the smallest
 * free block that fits (stopping at an exact fit) and splits off the rest.
 * Returns 0, after printing the info, when no block fits.
 */
void *x1_smAlloc(unsigned int size) {
    unsigned int requested_cell_count;
    unsigned int best_cell_count;
    MemCell *cell;
    MemCell *best_cell;

    size = (size + SM_ALLOC_ALIGNMENT - 1) & ~(SM_ALLOC_ALIGNMENT - 1);
    requested_cell_count = size / sizeof(MemCell);
    best_cell = 0;
    best_cell_count = nMemCell;
    cell = pmcHead;

    for (; cell != 0; cell = cell->next) {
        if (cell->tag != MC_TAG_FREE) {
            continue;
        }
        if (cell->cellCount < requested_cell_count) {
            continue;
        }
        if (cell->cellCount < best_cell_count) {
            best_cell_count = cell->cellCount;
            best_cell = cell;
            if (best_cell_count == requested_cell_count) {
                break;
            }
        }
    }

    if (best_cell == 0) {
        x1_smPrintInfo();
        return 0;
    }

    best_cell->tag = MC_TAG_USED;
    if (best_cell->cellCount != requested_cell_count) {
        cell = &best_cell[requested_cell_count + 1];

        cell->tag = MC_TAG_FREE;
        cell->prev = best_cell;
        cell->cellCount = best_cell->cellCount - requested_cell_count - 1;
        cell->next = best_cell->next;
        if (cell->next != 0) {
            cell->next->prev = cell;
        }
        best_cell->cellCount = requested_cell_count;
        best_cell->next = cell;
    }

    return &best_cell[1];
}

/* Frees an allocation and merges it with free neighbours. A null pointer is ignored. */
void x1_smFree(void *allocation) {
    MemCell *cell;
    MemCell *neighbor;

    if (allocation == 0) {
        return;
    }

    cell = (MemCell *)allocation - 1;
    cell->tag = MC_TAG_FREE;

    neighbor = cell->next;
    if (neighbor != 0 && neighbor->tag == MC_TAG_FREE) {
        cell->cellCount += neighbor->cellCount + 1;
        cell->next = neighbor->next;
        if (cell->next != 0) {
            cell->next->prev = cell;
        }
    }

    neighbor = cell->prev;
    if (neighbor != 0 && neighbor->tag == MC_TAG_FREE) {
        unsigned int merged_count = neighbor->cellCount + cell->cellCount + 1;
        MemCell *successor = cell->next;

        neighbor->next = successor;
        neighbor->cellCount = merged_count;
        if (successor != 0) {
            successor->prev = neighbor;
        }
    }
}

/* Walks the cell list, stopping at the first cell whose tag is neither free nor used. */
void x1_smPrintInfo(void) {
    MemCell *cell = pmcHead;

    if (cell != 0) {
        do {
            if (cell->tag != MC_TAG_FREE && cell->tag != MC_TAG_USED) {
                break;
            }
            cell = cell->next;
        } while (cell != 0);
    }
}

/*
 * Counts the pool's blocks for the port's tests and diagnostics. The walk stops at a
 * cell whose tag is neither free nor used, as smPrintInfo does, and reports that as
 * damage.
 */
void x1_smGetInfo(X1SmInfo *info) {
    MemCell *cell;

    memset(info, 0, sizeof(*info));
    info->cellBytes = sizeof(MemCell);
    info->totalCells = nMemCell;
    for (cell = pmcHead; cell != 0; cell = cell->next) {
        if (cell->tag == MC_TAG_FREE) {
            info->freeBlocks++;
            info->freeCells += cell->cellCount;
            if (cell->cellCount > info->largestFreeCells) {
                info->largestFreeCells = cell->cellCount;
            }
        } else if (cell->tag == MC_TAG_USED) {
            info->usedBlocks++;
            info->usedCells += cell->cellCount;
        } else {
            info->damaged = 1;
            break;
        }
        if (cell->next != 0 && cell->next->prev != cell) {
            info->damaged = 1;
            break;
        }
    }
}
