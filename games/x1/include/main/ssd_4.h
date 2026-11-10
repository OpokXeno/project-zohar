#ifndef INCLUDE_MAIN_SSD_4_H
#define INCLUDE_MAIN_SSD_4_H

/* Memory blocks start on 64-byte boundaries and their header is one such unit. */
#define SSD_MEMORY_ALIGN 64

/*
 * One node of the block list of the memory manager in main/ssd_4.c. iSsdNewMemoryPtr,
 * iSsdNewMemoryPtr2 and iSsdDisposeMemoryPtr walk and splice `next`. The pointer that
 * SsdNewMemoryPtr and SsdNewMemoryPtr2 hand back to callers is this header plus its fixed
 * 64-byte size. `end` is the address just past the payload, which SsdGetBlockMemorySize
 * reads back.
 */
typedef struct SsdMemoryBlock {
    struct SsdMemoryBlock *next;
    unsigned char *end;
    unsigned char state; /* allocator state (2 for low, 18 for high, 0x81 for the first node) */
    unsigned char flags; /* cleared when an allocation is created */
    unsigned char _unmodeled_0a[2];
    int tag; /* allocator tag argument */
    unsigned char _unmodeled_10[SSD_MEMORY_ALIGN - 2 * sizeof(void *) - 8];
} SsdMemoryBlock;

/* Functions and data used by other translation units. */
void x1_SsdInitMemoryManager(void *address, int size);
void *x1_SsdNewMemoryPtr(int size, int tag);
void *x1_SsdNewMemoryPtr2(int size, int tag);
void x1_SsdDisposeMemoryPtr(void *ptr);
int x1_SsdGetBlockMemorySize(void *ptr);
int x1_SsdGetMemoryFreeSize(void);
int x1_SsdGetMemoryBlocks(void);
void x1_SsdCopyMemory(void *destination, void *source, int byte_count);
void x1_SsdClearMemory(void *buffer, int size);

#endif /* INCLUDE_MAIN_SSD_4_H */
