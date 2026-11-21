#ifndef INCLUDE_OV01_DATA_UNIT_ORG_GET_H
#define INCLUDE_OV01_DATA_UNIT_ORG_GET_H

/* Functions of src/ov01/data_unit_org_get.c that other files call. */

/* The start of one heap block header (the header is 0x40 bytes; the payload follows it). This struct models only its
   first 8 bytes: word 0 is the flags word (bit 0 set = in use), word 1 the payload size. */
typedef struct Ov01HeapBlock {
    unsigned int flags;
    int size;
} Ov01HeapBlock;

/* Overlay heap: ov01HeapAlloc returns a payload, ov01HeapFree takes a payload, ov01HeapBlockOf maps a payload to
   the address of its block header. */
void *x2_ov01HeapAlloc(int size);
void x2_ov01HeapFree(void *payload);
Ov01HeapBlock *x2_ov01HeapBlockOf(void *payload);
void x2_ov01HeapInit(void);

/* CD reads: dataFileLoad waits for the read; dataFileLoadNB starts one with dataNBreadCB and counts it as pending. */
int x2_dataCdSync(void);
void x2_dataCdSyncClear(void);
unsigned long long x2_dataFileLoad(const char *name, void *buffer);
unsigned long long x2_dataFileLoadNB(const char *name, void *buffer);
/* The resource of a key, or 0 when it lies in the overlay heap (or is not found). */
void *x2_ov01LookupNonHeap(int key);
int x2_ov01HeapProbeLargeAlloc(void);

#endif /* INCLUDE_OV01_DATA_UNIT_ORG_GET_H */
