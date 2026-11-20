#ifndef INCLUDE_MAIN_XGL_FLAGS_H
#define INCLUDE_MAIN_XGL_FLAGS_H

/* Functions of src/main/xgl_flags.c that other files call: the packed game-flag bit array. */

void x2_xglFlagsInitial(void);

/* Reads or writes bit_count bits of the array starting at bit_offset. */
int x2_xglFlagsGet(int bit_offset, int bit_count);
int x2_xglFlagsSet(int bit_offset, int bit_count, int value);

/* The fixed-width forms: the width in bits is the digit of the name. */
int x2_xglFlagsGet1(int bit_offset);
int x2_xglFlagsGet2(int bit_offset);
int x2_xglFlagsGet4(int bit_offset);
int x2_xglFlagsGet8(int bit_offset);
int x2_xglFlagsGet16(int bit_offset);
int x2_xglFlagsGet32(int bit_offset);
unsigned long long x2_xglFlagsGet64(int bit_offset);
int x2_xglFlagsSet1(int bit_offset, int value);
int x2_xglFlagsSet2(int bit_offset, int value);
int x2_xglFlagsSet4(int bit_offset, int value);
int x2_xglFlagsSet8(int bit_offset, int value);
int x2_xglFlagsSet16(int bit_offset, int value);
int x2_xglFlagsSet32(int bit_offset, int value);
long long x2_xglFlagsSet64(int bit_offset, long long value);

#endif /* INCLUDE_MAIN_XGL_FLAGS_H */
