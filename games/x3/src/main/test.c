#include "common.h"
#include "shared.h"
#include "main/assert_fail.h"
#include "main/test.h"

#include <stdint.h>
#include "x3_memory.h"

int x3_xglDebFileSize(const char *name);
int x3_xglDebFileRead(const char *name, void *loadAddress);
extern const char x3_gTestSourceFileName[];

/* Bump pointer of the test heap. */
static unsigned char *testHeapCursor;

/* The test programs load their files into upper memory from its start, as the original did from 0xE00000. */
unsigned char *x3_testHeapBase(void) {
    return x3_memUpperAt(X3_UPPER_POOL);
}

/* Reads the named debug file into the test heap at the cursor and returns its address, or 0 when the file is empty.
 * The host file functions answer as the released game's stubs do. */
void *x3_testLoadFile(unsigned char **bufferCursor, const char *name) {
    unsigned char *buffer;
    int fileSize;

    buffer = 0;
    fileSize = x3_xglDebFileSize(name);
    if (fileSize > 0) {
        buffer = *bufferCursor;
        *bufferCursor = (unsigned char *)(((uintptr_t)buffer + fileSize + 0xF) & ~(uintptr_t)0xF);
        if (buffer == 0) {
            x3_assertFailed("pData", x3_gTestSourceFileName, 159);
        }
        x3_xglDebFileRead(name, buffer);
    }
    return buffer;
}

/* Converts the Shift-JIS two-byte character at leadByte/trailByte to EUC in place: the lead byte is doubled and
 * both bytes are moved into the EUC ranges. No function of this source calls it. */
void x3_sjisToEuc(unsigned char *leadByte, unsigned char *trailByte) {
    unsigned int leadDoubled;
    unsigned char trailCode;

    leadDoubled = *leadByte << 1;
    *leadByte = leadDoubled;
    trailCode = *trailByte;
    if (trailCode < 0x9F) {
        if ((leadDoubled & 0xFE) < 0x3F) {
            *leadByte = leadDoubled + 0x9F;
        } else {
            *leadByte = leadDoubled + 0x1F;
        }
        if (*trailByte >= 0x7F) {
            *trailByte = *trailByte + 0x60;
        } else {
            *trailByte = *trailByte + 0x61;
        }
    } else {
        if ((leadDoubled & 0xFE) < 0x3F) {
            *leadByte = leadDoubled + 0xA0;
        } else {
            *leadByte = leadDoubled + 0x20;
        }
        *trailByte = *trailByte + 2;
    }
}

/* Sets the test heap cursor. */
void x3_testHeapSetCursor(unsigned char *newCursor) {
    testHeapCursor = newCursor;
}

/* Bump allocation: returns the next 16-byte aligned address and moves the cursor past allocationBytes bytes. */
void *x3_testHeapAlloc(int allocationBytes) {
    unsigned char *allocAddress;

    allocAddress = (unsigned char *)(((uintptr_t)testHeapCursor + 0xF) & ~(uintptr_t)0xF);
    testHeapCursor = allocAddress + allocationBytes;
    return allocAddress;
}

/* The source file name the assertions of the test programs name. */
const char x3_gTestSourceFileName[] = "test.euc.c";
