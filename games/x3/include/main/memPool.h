#ifndef INCLUDE_MAIN_MEMPOOL_H
#define INCLUDE_MAIN_MEMPOOL_H

#include "shared.h"
#include "main/xc_decode.h"

/* Functions of src/main/memPool.c: the menu pool, the load completion flags and the digit counter.
 *
 * The menu pool is a stack of blocks over one area (the fixed window for the menus, the save
 * screen and the shop: x3_memWindowAt(X3_WIN_MENU_POOL) of x3_memory.h). Each block is aligned on
 * 0x800 bytes and has a header of 0x0C bytes below it. */

/* Number of decimal digits of number (1 for 0 to 9). */
int x3_unsignedDecimalDigits(u32 number);
void x3_memPoolInit(void *address, int size);
void x3_memPoolReset(void);
void *x3_memPoolAlloc(int requestedBytes);
void x3_memPoolFree(void *block);
void x3_memPoolFlush(void);
void x3_memPoolRestoreTop(void);

/* The completion callback of a load command: clears the command's done flag (its callbackParam). */
void x3_completionRequestClearFlag(void *completedRequest);
void x3_completionFlagsReset(void);
void x3_completionFlagsSet(int mask);
int x3_completionFlagsAny(void);
int x3_completionFlagsTest(int mask);
/* Starts the load of file key into buffer. Returns 1 when the load is accepted: doneFlag stays
 * set in the completion flags until the load completes. */
int x3_completionRequestStart(void *buffer, int key, int doneFlag);

/* The cursor of the system message table (systemMessageTable.c). */
extern unsigned char *x3_gBufferCursor;

#endif
