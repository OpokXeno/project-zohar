#ifndef INCLUDE_MAIN_XGL_TIMER0_H
#define INCLUDE_MAIN_XGL_TIMER0_H

#include "shared.h"

/* Expands the packed (ARX) stream at src into dest. Returns the expanded size in bytes, or
 * -1 when src holds no valid stream. */
int x1_xglArxExtract(u32 *dest, u32 *src);
/* The same with the sizes of both areas given, which must not overlap. */
int x1_xglArxExtractBounded(u32 *dest, size_t dest_bytes, const u32 *src, size_t src_bytes);

/* Timer 0: a 16-bit counter at the rate that the low two bits of mode select. */
void x1_xglTimer0Reset(int mode);
int x1_xglTimer0Get(void);

#endif /* INCLUDE_MAIN_XGL_TIMER0_H */
