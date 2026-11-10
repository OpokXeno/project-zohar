#ifndef INCLUDE_MAIN_XGL_FLAGS_H
#define INCLUDE_MAIN_XGL_FLAGS_H

extern void x1_xglFlagsInitial(void);

/* Functions and data used by other translation units. */
int x1_xglFlagsGet1(int bit_offset);
int x1_xglFlagsSet1(int bit_offset, int value);
int x1_xglFlagsSet(int bit_offset, int bit_count, int value);

#endif /* INCLUDE_MAIN_XGL_FLAGS_H */
