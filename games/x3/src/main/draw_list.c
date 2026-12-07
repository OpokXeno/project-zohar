#include "common.h"
#include "shared.h"

#include "main/sv_get_image_item.h"
#include "main/xgl_pad.h"

extern DrawList x3_svDrawList;
extern int svDrawListFlushCode[];

/* A slot seen as its two doublewords. */
typedef union DrawSlot {
    Quadword quadword;
    u64 halves[2];
} DrawSlot;

/* The slot table seen as slots (DrawSlot) or as the Quadword entries of DrawList. */
typedef union DrawSlotView {
    Quadword *quads;
    DrawSlot *asSlots;
} DrawSlotView;

void x3_xglSleep(void);

/* A 128-bit store or load of the +0x30 analog group (a C store of a zero is `por $4,$0,$0; sq $4,0x30(pad)`;
 * QuadwordZero would drop the por and change the register allocation of xglPadRead). */
typedef unsigned int PadQuadword __attribute__((mode(TI)));

extern PadRecord x3_PadData[2];

void x3_xglFontDebugPrintf(int x, int y, const char *format, ...);
void x3_xglRenderClearFrame(void);

/* Writes flushCode to svDrawListFlushCode[0], the word that svDrawListFlush uses as the closing record of the list. */
void x3_drawListSetFlushCode(int flushCode) {
    svDrawListFlushCode[0] = flushCode;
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
void x3_drawListAppendSlot(Quadword appendedSlot) {
    x3_svDrawList.entries[x3_svDrawList.end_index] = appendedSlot;
    x3_svDrawList.end_index = x3_svDrawList.end_index + 1;
}

/* Appends one slot given as its two doublewords, the low one first. */
void x3_drawListAppendSlotHalves(u64 lowDoubleword, u64 highDoubleword) {
    DrawSlotView drawSlotView;

    /* the slot is written through the DrawSlot union drawSlotView (the halves are u64 stores); entries is a Quadword *
     */
    drawSlotView.quads = &x3_svDrawList.entries[x3_svDrawList.end_index];
    drawSlotView.asSlots->halves[0] = lowDoubleword;
    drawSlotView.asSlots->halves[1] = highDoubleword;
    x3_svDrawList.end_index = x3_svDrawList.end_index + 1;
}

/* Appends four consecutive slots copied from inputSlots. */
void x3_drawListAppendFourSlots(const Quadword *inputSlots) {
    int appendStart = x3_svDrawList.end_index;
    x3_svDrawList.end_index = appendStart + 4;
    x3_svDrawList.entries[appendStart] = inputSlots[0];
    x3_svDrawList.entries[appendStart + 1] = inputSlots[1];
    x3_svDrawList.entries[appendStart + 2] = inputSlots[2];
    x3_svDrawList.entries[appendStart + 3] = inputSlots[3];
}

/* Appends one slot copied from inputSlot. */
void x3_drawListAppendSlotCopy(const Quadword *inputSlot) {
    x3_svDrawList.entries[x3_svDrawList.end_index++] = *inputSlot;
}

/* Prints "RESET" and clears the frame every iteration until SELECT and START are held together on pad 0. */
void x3_resetWaitForPad(void) {
    while ((x3_PadData[0].heldAndPressed & (PAD_SELECT | PAD_START)) != (PAD_SELECT | PAD_START)) {
        x3_xglFontDebugPrintf(8, 8, "RESET");
        x3_xglRenderClearFrame();
        x3_xglSleep();
    }
}
