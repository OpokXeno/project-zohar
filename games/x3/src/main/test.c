#include "common.h"
#include "shared.h"

void x3_sjisToEuc(unsigned char *leadByte, unsigned char *trailByte);
/* Bump pointer of the test heap. */
static int testHeapCursor;
int x3_xglDebFileSize(const char *name);
int x3_xglDebFileRead(const char *name, void *loadAddress);
void x3_assertFailed(const char *message, const char *file, int line);
extern const char x3_gTestSourceFileName[];

/* Reads the named debug file into the test heap at the cursor and returns its address, or 0 when the file is empty. */
int x3_testLoadFile(int *bufferCursor, const char *name) {
    int loadAddress;
    int fileSize;

    loadAddress = 0;
    fileSize = x3_xglDebFileSize(name);
    if (fileSize > 0) {
        loadAddress = *bufferCursor;
        *bufferCursor = (loadAddress + fileSize + 0xF) & ~0xF;
        if (loadAddress == 0) {
            x3_assertFailed("pData", x3_gTestSourceFileName, 159);
        }
        x3_xglDebFileRead(name, (void *)loadAddress);
    }
    return loadAddress;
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
void x3_testHeapSetCursor(int newCursor) {
    testHeapCursor = newCursor;
}

/* Bump allocation: returns the next 16-byte aligned address and moves the cursor past allocationBytes bytes. */
int x3_testHeapAlloc(int allocationBytes) {
    int allocAddress;
    int cursorAfter;

    allocAddress = (testHeapCursor + 0xF) & ~0xF;
    cursorAfter = allocAddress + allocationBytes;
    testHeapCursor = cursorAfter;
    return allocAddress;
}

const char x3_gTestSourceFileName[328] = "test.euc.c\0\0\0\0\0\0"
                                      "host0:/home/xeno/work/iwase/nep.pxy\0\0\0\0\0"
                                      "host0:/home/xeno/work/iwase/nep.txy\0\0\0\0\0"
                                      "host0:/home/xeno/work/iwase/nep.xhr\0\0\0\0\0"
                                      "host0:/home/xeno/work/iwase/kosmos01.xap\0\0\0\0\0\0\0\0"
                                      "host0:/home/xeno/work/iwase/shionH00.pxy\0\0\0\0\0\0\0\0"
                                      "host0:/home/xeno/work/iwase/shionH00.txy\0\0\0\0\0\0\0\0"
                                      "host0:/home/xeno/work/iwase/shionH00.xhr\0\0\0\0\0\0\0\0";
