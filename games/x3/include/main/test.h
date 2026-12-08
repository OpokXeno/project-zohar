#ifndef INCLUDE_MAIN_TEST_H
#define INCLUDE_MAIN_TEST_H

/* Start of the test heap: upper memory, where the original loaded its test files (0xE00000).  Only one test program runs at a time. */
unsigned char *x3_testHeapBase(void);

/* Reads the named debug file at *bufferCursor, moves the cursor to the next 16-byte boundary after it and returns the
 * address of the data, or 0 when the file is empty. */
void *x3_testLoadFile(unsigned char **bufferCursor, const char *name);

/* Converts the Shift-JIS character of the two bytes to EUC in place. */
void x3_sjisToEuc(unsigned char *leadByte, unsigned char *trailByte);

/* Sets the cursor of the bump allocator of the test heap. */
void x3_testHeapSetCursor(unsigned char *newCursor);

/* Bump allocation of allocationBytes bytes, 16-byte aligned. */
void *x3_testHeapAlloc(int allocationBytes);

#endif /* INCLUDE_MAIN_TEST_H */
