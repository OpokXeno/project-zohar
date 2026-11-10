/*
 * OV12 original TU 92: 0x00a4e488..0x00a4e780 (15 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/xrg_pad.h"

static int s_nPadID = 0;

/*
 * Partial view of XglPadRecord (include/main/xgl_pad.h), 0x68 bytes per pad
 * (measured: with the canonical record's 8-byte alignment XrgPadIsLR no longer
 * folds its +0x20 base offset into one address, so the original's 2-byte
 * aligned prefix is kept).
 */
typedef struct XglPadRecordView {
    u8 unmodeled_00[0x28];
    u16 buttons;
    u16 pressed;
    u16 repeated;
    u8 unmodeled_2e[0x68 - 0x2e];
} XglPadRecordView;

/* The per-pad records of the controller table, indexed by s_nPadID. */
extern XglPadRecordView x1_PadData[2];

void x1_XrgPadSetID(int pad_id) {
    s_nPadID = pad_id;
}

int x1_XrgPadIsUp(void) {
    return x1_PadData[s_nPadID].repeated & PAD_UP;
}

int x1_XrgPadIsDown(void) {
    return x1_PadData[s_nPadID].repeated & PAD_DOWN;
}

int x1_XrgPadIsLeft(void) {
    return x1_PadData[s_nPadID].repeated & PAD_LEFT;
}

int x1_XrgPadIsRight(void) {
    return x1_PadData[s_nPadID].repeated & PAD_RIGHT;
}

int x1_XrgPadIsMaru(void) {
    return x1_PadData[s_nPadID].pressed & PAD_CIRCLE;
}

int x1_XrgPadIsBatu(void) {
    return x1_PadData[s_nPadID].pressed & PAD_CROSS;
}

int x1_XrgPadIsSankaku(void) {
    return x1_PadData[s_nPadID].pressed & PAD_TRIANGLE;
}

int x1_XrgPadIsShikaku(void) {
    return x1_PadData[s_nPadID].pressed & PAD_SQUARE;
}

int x1_XrgPadIsL12(void) {
    return x1_PadData[s_nPadID].pressed & (PAD_L1 | PAD_L2);
}

int x1_XrgPadIsR12(void) {
    return x1_PadData[s_nPadID].pressed & (PAD_R1 | PAD_R2);
}

int x1_XrgPadIsStart(void) {
    return x1_PadData[s_nPadID].pressed & PAD_START;
}

int x1_XrgPadIsSelect(void) {
    return x1_PadData[s_nPadID].pressed & PAD_SELECT;
}

/* Returns 1 while L1 and R1 are both held. */
int x1_XrgPadIsSelectLevelLR(void) {
    return (x1_PadData[s_nPadID].buttons & (PAD_L1 | PAD_R1)) == (PAD_L1 | PAD_R1);
}

/* Returns 1 when L1 was pressed while R1 is held, or R1 was pressed while L1 is held. */
int x1_XrgPadIsLR(void) {
    u16 pressed;
    u16 held;

    pressed = x1_PadData[s_nPadID].pressed;
    held = x1_PadData[s_nPadID].buttons;
    if ((pressed & PAD_L1) != 0 && (held & PAD_R1) != 0) {
        return 1;
    }
    if ((held & PAD_L1) != 0 && (pressed & PAD_R1) != 0) {
        return 1;
    }
    return 0;
}
