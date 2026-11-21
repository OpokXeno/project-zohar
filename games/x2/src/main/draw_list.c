#include "common.h"
#include "shared.h"
#include "main/sv_get_image_item.h"

/* The draw list of sv_get_image_item.c. The original's symbol svDrawListFlushCode was the flush_code word of this
 * same object, so it is written as that member. */
extern DrawList svDrawList;

void x2_drawListSetFlushCode(int value) {
    svDrawList.flush_code = value;
}

/* Base of the slot table. */
Quadword *x2_drawListGetSlots(void) {
    return svDrawList.entries;
}

/* The slot at end_index, the first one past the queued slots. */
Quadword *x2_drawListGetNextSlot(void) {
    return svDrawList.entries + svDrawList.end_index;
}

/* Advances end_index by one slot. */
void x2_drawListCommitSlot(void) {
    svDrawList.end_index = svDrawList.end_index + 1;
}

/* Advances end_index by increment slots. */
void x2_drawListCommitSlots(int increment) {
    svDrawList.end_index = svDrawList.end_index + increment;
}

/* Appends one slot passed by value. */
void x2_drawListAppendSlot(Quadword value) {
    Quadword *slot;

    slot = &svDrawList.entries[svDrawList.end_index];
    svDrawList.end_index = svDrawList.end_index + 1;
    *slot = value;
}

/* A slot seen as its two doublewords. */
typedef union DrawSlot {
    Quadword quad;
    u64 halves[2];
} DrawSlot;

/* Appends one slot given as its two doublewords, the low one first. */
void x2_drawListAppendSlotHalves(u64 low, u64 high) {
    DrawSlot *slot;

    /* the slot is written as its two doublewords through the DrawSlot union */
    slot = (DrawSlot *)&svDrawList.entries[svDrawList.end_index];
    slot->halves[0] = low;
    slot->halves[1] = high;
    svDrawList.end_index = svDrawList.end_index + 1;
}

/* Appends four consecutive slots copied from src. */
void x2_drawListAppendFourSlots(const Quadword *src) {
    Quadword *dst;

    dst = &svDrawList.entries[svDrawList.end_index];
    svDrawList.end_index = svDrawList.end_index + 4;
    dst[0] = src[0];
    dst[1] = src[1];
    dst[2] = src[2];
    dst[3] = src[3];
}

/* Appends one slot copied from src. */
void x2_drawListAppendSlotCopy(const Quadword *src) {
    svDrawList.entries[svDrawList.end_index++] = *src;
}
