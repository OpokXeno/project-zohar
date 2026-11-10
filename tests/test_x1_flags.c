/* The game's packed flags in the save block: fields of each width, fields that cross bytes,
 * and the 32-bit case, where the original's shift rule makes the field read as zero. */
#include "shared.h"

#undef printf

int x1_xglFlagsSet(int bit_offset, int bit_count, int value);
int x1_xglFlagsGet(int bit_offset, int bit_count);
int x1_xglFlagsSet1(int bit_offset, int value);
int x1_xglFlagsGet1(int bit_offset);
int x1_xglFlagsSet16(int bit_offset, int value);
int x1_xglFlagsGet16(int bit_offset);
int x1_xglFlagsSet32(int bit_offset, int value);
int x1_xglFlagsGet32(int bit_offset);

/* The save block belongs to the memory card module, which is not in this test. */
unsigned char x1_SaveData[0x163B0];

static int failures;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                             \
        }                                                                                                              \
    } while (0)

int main(void) {
    /* A single bit. Set returns the old value. */
    CHECK(x1_xglFlagsGet1(5) == 0);
    CHECK(x1_xglFlagsSet1(5, 1) == 0);
    CHECK(x1_xglFlagsGet1(5) == 1);
    CHECK(x1_xglFlagsSet1(5, 0) == 1);
    CHECK(x1_SaveData[0x74] == 0);

    /* A field that starts inside a byte and crosses into the next ones. */
    CHECK(x1_xglFlagsSet(13, 11, 0x5A5) == 0);
    CHECK(x1_xglFlagsGet(13, 11) == 0x5A5);
    CHECK(x1_xglFlagsGet(12, 1) == 0 && x1_xglFlagsGet(24, 1) == 0); /* neighbours untouched */
    CHECK(x1_SaveData[0x74 + 1] == ((0x5A5 << 5) & 0xFF));
    CHECK(x1_xglFlagsSet(13, 11, 0xFFFF) == 0x5A5); /* the value is cut to the field */
    CHECK(x1_xglFlagsGet(13, 11) == 0x7FF);

    /* Sixteen bits at a byte position and at an odd position. */
    x1_xglFlagsSet16(64, 0xBEEF);
    CHECK(x1_xglFlagsGet16(64) == 0xBEEF);
    x1_xglFlagsSet16(83, 0x1234);
    CHECK(x1_xglFlagsGet16(83) == 0x1234);
    CHECK(x1_xglFlagsGet16(64) == 0xBEEF);

    /* Thirty-two bits: the mask is built with a shift by 32, which the console's processor
     * treats as a shift by 0. The mask is zero, so the field reads as zero and a write leaves
     * the bytes as they were. The port keeps that. */
    memset(x1_SaveData + 0x74 + 32, 0xA5, 4);
    CHECK(x1_xglFlagsGet32(256) == 0);
    x1_xglFlagsSet32(256, 0x12345678);
    CHECK(x1_SaveData[0x74 + 32] == 0xA5 && x1_SaveData[0x74 + 35] == 0xA5);

    printf("flags: %d failures\n", failures);
    return failures ? 1 : 0;
}
