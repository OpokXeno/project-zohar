#include "common.h"

typedef signed char s8;

typedef unsigned int u32;

/* One lens flare head (0x90 bytes): the motion of one flare. Kept as one byte array: a field split changes the object.
 */
typedef struct SdvFlareHead {
    unsigned char unmodeled_00[0x90];
} SdvFlareHead;

/* One flare image record (0x18 bytes: one sprite picture); sdvFlareImageRelease clears it when it is released. */
typedef struct SdvFlareImage {
    unsigned char unmodeled_00[0x18];
} SdvFlareImage;

/* The flare table (0xF50 bytes of gSdvFlareTable): 16 heads, 64 image records, then their in-use flags. */
typedef struct SdvFlareTable {
    SdvFlareHead heads[16];
    SdvFlareImage imageRecords[64];
    s8 headUsed[16];
    s8 imageUsed[64];
} SdvFlareTable;

extern SdvFlareTable x3_gSdvFlareTable;

/* Returns the flare head at headIndex when its in-use flag is set, otherwise 0. */
void *x3_sdvFlareHeadGet(u32 headIndex) {
    if (headIndex < 16 && x3_gSdvFlareTable.headUsed[headIndex] == 1) {
        return &x3_gSdvFlareTable.heads[headIndex];
    }
    return 0;
}

/* Returns the image record at recordIndex when its in-use flag is set, otherwise 0. */
void *x3_sdvFlareImageGet(u32 recordIndex) {
    if (recordIndex < 64 && x3_gSdvFlareTable.imageUsed[recordIndex] == 1) {
        return &x3_gSdvFlareTable.imageRecords[recordIndex];
    }
    return 0;
}

typedef int s32;

/* Stub: returns 0. No caller, and unrelated to the flare table above. */
s32 x3_sefFlagGetOff(void) {
    return 0;
}

/* Stub: returns 0. No caller, and unrelated to the flare table above. */
s32 x3_sefFlagGetOffB(void) {
    return 0;
}

/* Stub: returns 0. No caller, and unrelated to the flare table above. */
s32 x3_sefFlagGetOffC(void) {
    return 0;
}
