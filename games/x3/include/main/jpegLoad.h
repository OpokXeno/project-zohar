#ifndef INCLUDE_MAIN_JPEGLOAD_H
#define INCLUDE_MAIN_JPEGLOAD_H

#include "shared.h"

/* Reserves and releases the buffers of the picture decoder. */
void x3_jpegBuffersAlloc(void);
void x3_jpegBuffersFree(void);

#endif /* INCLUDE_MAIN_JPEGLOAD_H */
