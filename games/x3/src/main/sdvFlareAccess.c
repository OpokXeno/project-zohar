/*
 * The two checked accessors of the lens flare table and three functions that return 0.
 *
 * PORT: the accessors use the table's one definition (main/sdvFlare.h) in place of a view of their own with opaque
 * heads and image records, whose sizes no longer agree with the table once a head holds a 64-bit pointer.
 */
#include "common.h"
#include "main/sdvFlare.h"

/* Returns the flare head at headIndex when its in-use flag is set, otherwise 0. The index is compared unsigned, so -1
   is out of range. */
void *x3_sdvFlareHeadGet(unsigned int headIndex) {
    if (headIndex < SDV_FLARE_HEAD_COUNT && x3_gSdvFlareTable.headFlags[headIndex] == 1) {
        return &x3_gSdvFlareTable.heads[headIndex];
    }
    return 0;
}

/* Returns the image record at recordIndex when its in-use flag is set, otherwise 0. */
void *x3_sdvFlareImageGet(unsigned int recordIndex) {
    if (recordIndex < SDV_FLARE_IMAGE_COUNT && x3_gSdvFlareTable.imageFlags[recordIndex] == 1) {
        return &x3_gSdvFlareTable.imageRecords[recordIndex];
    }
    return 0;
}

/* Returns 0. No caller, and unrelated to the flare table above. */
int x3_sefFlagGetOff(void) {
    return 0;
}

/* Returns 0. No caller, and unrelated to the flare table above. */
int x3_sefFlagGetOffB(void) {
    return 0;
}

/* Returns 0. No caller, and unrelated to the flare table above. */
int x3_sefFlagGetOffC(void) {
    return 0;
}
