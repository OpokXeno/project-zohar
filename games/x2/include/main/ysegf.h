#ifndef INCLUDE_MAIN_YSEGF_H
#define INCLUDE_MAIN_YSEGF_H

#include "shared.h"

/* Functions of src/main/ysegf.c that other files call. */

void x2_yg2PathResetAll(void);
/* seg.addrOn flags: one per segment address, index = address number - 1. */
int x2_segGetAddrOn(u32 index);
void x2_segSetAddrOn(u32 index, int value);
void *x2_ysegfAllocFileBuffer(const char *name);
void x2_ysegfReadFile(void **buffer, const char *name, int allocate, int mode);
void x2_ysegfRunMenu(void);
void x2_ysegfResetSelection(void);

#endif /* INCLUDE_MAIN_YSEGF_H */
