#include "common.h"
#include "shared.h"
#include "main/sv_get_image_item.h"
#include "main/xgl_pad.h"

/* The draw list of sv_get_image_item.c. The original's symbol svDrawListFlushCode was the flush_code word of this
 * same object, so it is written as that member. sv_get_image_item.c defines the object as a DrawListWithCapacity,
 * whose first member is this DrawList. */
extern DrawList x3_svDrawList;

void x3_drawListSetFlushCode(int value) {
    x3_svDrawList.flush_code = value;
}

/* Base of the slot table. */
Quadword *x3_drawListGetSlots(void) {
    return x3_svDrawList.entries;
}

/* The slot at end_index, the first one past the queued slots. */
Quadword *x3_drawListGetNextSlot(void) {
    return x3_svDrawList.entries + x3_svDrawList.end_index;
}

/* Advances end_index by one slot. */
void x3_drawListCommitSlot(void) {
    x3_svDrawList.end_index = x3_svDrawList.end_index + 1;
}

/* Advances end_index by increment slots. */
void x3_drawListCommitSlots(int increment) {
    x3_svDrawList.end_index = x3_svDrawList.end_index + increment;
}

/* Appends one slot passed by value. */
void x3_drawListAppendSlot(Quadword value) {
    Quadword *slot;

    slot = &x3_svDrawList.entries[x3_svDrawList.end_index];
    x3_svDrawList.end_index = x3_svDrawList.end_index + 1;
    *slot = value;
}

/* A slot seen as its two doublewords. */
typedef union DrawSlot {
    Quadword quad;
    u64 halves[2];
} DrawSlot;

/* Appends one slot given as its two doublewords, the low one first. */
void x3_drawListAppendSlotHalves(u64 low, u64 high) {
    DrawSlot *slot;

    /* the slot is written as its two doublewords through the DrawSlot union */
    slot = (DrawSlot *)&x3_svDrawList.entries[x3_svDrawList.end_index];
    slot->halves[0] = low;
    slot->halves[1] = high;
    x3_svDrawList.end_index = x3_svDrawList.end_index + 1;
}

/* Appends four consecutive slots copied from src. */
void x3_drawListAppendFourSlots(const Quadword *src) {
    Quadword *dst;

    dst = &x3_svDrawList.entries[x3_svDrawList.end_index];
    x3_svDrawList.end_index = x3_svDrawList.end_index + 4;
    dst[0] = src[0];
    dst[1] = src[1];
    dst[2] = src[2];
    dst[3] = src[3];
}

/* Appends one slot copied from src. */
void x3_drawListAppendSlotCopy(const Quadword *src) {
    x3_svDrawList.entries[x3_svDrawList.end_index++] = *src;
}

extern PadRecord x3_PadData[2];

void x3_xglSleep(void);
void x3_xglFontDebugPrintf(int x, int y, const char *format, ...);
void x3_xglRenderClearFrame(void);

/* Shows the reset message until SELECT and START are held together on pad 0. */
void x3_resetWaitForPad(void) {
    while ((x3_PadData[0].heldAndPressed & (PAD_SELECT | PAD_START)) != (PAD_SELECT | PAD_START)) {
        x3_xglFontDebugPrintf(8, 8, "RESET");
        x3_xglRenderClearFrame();
        x3_xglSleep();
    }
}
