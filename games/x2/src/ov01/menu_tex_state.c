#include "common.h"
#include "ov01/data_file_load.h"
#include "ov01/menu_tex_state.h"
#include "ov01/unit_cmd.h"
#include "gs.h"
#include "main/xgl_packet.h"

typedef int s32;

int x2_menuTexCellIndex(int key) {
    StatBlock *unit = x2_batUnitRecordGet(key);
    unsigned short flags = unit->flags;

    if (key >= 1 && key <= 10) {
        return key - 1;
    }
    if (key >= 11 && key <= 15) {
        return key - 4;
    }
    if (key >= 16) {
        switch (flags & 3) {
        case 0: return 11;
        case 1: return 10;
        case 2: return 12;
        }
    }
    return 0;
}

/*
 * Texture flush for the menu: waits on the value of dataStatBufGet, then sends
 * one GS write to register GS_TEXFLUSH with 1.
 */
void x2_menuTexFlush(void) {
    GrPacket packet;
    s32 result;

    result = x2_dataStatBufGet();
    x2_xglPacketTextureTrans((XglTextureTransSet *)result); /* dataStatBufGet holds the set address as an int */
    x2_grGpInit(&packet);
    x2_grGsRegSet(&packet, GS_TEXFLUSH, 1);
    x2_grPacketSend(&packet);
}

/* GIF tag of the record: NLOOP 5, EOP set, NREG 1 (the five A+D pairs that follow). */
#define GIF_TAG_FIVE_AD_EOP 0x1000000000008005ULL

/* One 16-byte texture state record: TEX0 bits 0..15 at +0, TEX0 bits 37..52 at +2, ALPHA_1 at +8. */
typedef struct TexStateRecord {
    unsigned short tex0Low;
    unsigned short tex0Clut;
    unsigned char unmodeled_04[0x8 - 0x4];
    u64 alpha;
} TexStateRecord;

/*
 * Emits one 16-byte texture state record into the packet: GS TEX0 from the
 * halfwords at +0 and +2, ALPHA from the word at +8, then TEST, CLAMP and TEX1.
 */
void x2_grPacketTexState(GrPacket *packet, void *record) {
    TexStateRecord *texState = record;

    x2_GS_REG_SET(packet, GIF_AD, GIF_TAG_FIVE_AD_EOP);
    x2_GS_REG_SET(packet, GS_TEX0_1, texState->tex0Low | ((u64)texState->tex0Clut << 37) | 0x2000000629340000ULL);
    x2_GS_REG_SET(packet, GS_ALPHA_1, texState->alpha);
    x2_GS_REG_SET(packet, GS_TEST_1, 0x3000dULL);
    x2_GS_REG_SET(packet, GS_CLAMP_1, 0);
    x2_GS_REG_SET(packet, GS_TEX1_1, 0);
}

extern TexStateRecord x2_menuTexStateTable[];

/* Emits the record of table menuTexStateTable chosen by key. */
void x2_menuTexStateByKey(GrPacket *packet, s32 key) {
    s32 cellIndex = x2_menuTexCellIndex(key);
    x2_grPacketTexState(packet, x2_menuTexStateTable + cellIndex);
}

extern TexStateRecord x2_menuTexStateAltTable[];

/* The same record chosen by key from the sibling table menuTexStateAltTable (0xA0 further on). */
void x2_menuTexStateAltByKey(GrPacket *packet, s32 key) {
    s32 cellIndex = x2_menuTexCellIndex(key);
    x2_grPacketTexState(packet, x2_menuTexStateAltTable + cellIndex);
}

extern TexStateRecord x2_menuSmallCellTexRecord[];

/* Texture state of the small cell sprites (the 24 x 28 grid), one fixed record. */
void x2_menuSmallCellTexState(GrPacket *packet) {
    x2_grPacketTexState(packet, x2_menuSmallCellTexRecord);
}

extern TexStateRecord x2_menuNumTexRecord[];

void x2_menuNumTexState(GrPacket *packet) {
    x2_grPacketTexState(packet, x2_menuNumTexRecord);
}

extern TexStateRecord x2_menuNumStyle1TexRecord[];

void x2_menuNumStyle1TexState(GrPacket *packet) {
    x2_grPacketTexState(packet, x2_menuNumStyle1TexRecord);
}

extern TexStateRecord x2_menuIconTexRecord[];

void x2_menuIconTexState(GrPacket *packet) {
    x2_grPacketTexState(packet, x2_menuIconTexRecord);
}

extern TexStateRecord x2_menuGaugeTexRecord[];

void x2_menuGaugeTexState(GrPacket *packet) {
    x2_grPacketTexState(packet, x2_menuGaugeTexRecord);
}

extern TexStateRecord x2_dataObjSpriteTexRecord[];

void x2_dataObjSpriteTexState(GrPacket *packet) {
    x2_grPacketTexState(packet, x2_dataObjSpriteTexRecord);
}

extern TexStateRecord x2_menuUnitSlotTexRecord[];

void x2_menuUnitSlotTexState(GrPacket *packet) {
    x2_grPacketTexState(packet, x2_menuUnitSlotTexRecord);
}

extern TexStateRecord x2_menuHighlightTexRecord[];

void x2_menuHighlightTexState(GrPacket *packet) {
    x2_grPacketTexState(packet, x2_menuHighlightTexRecord);
}

extern TexStateRecord x2_menuPanelTexRecord[];

void x2_menuPanelTexState(GrPacket *packet) {
    x2_grPacketTexState(packet, x2_menuPanelTexRecord);
}

extern TexStateRecord x2_menuStepIconTexRecord[];

void x2_menuStepIconTexState(GrPacket *packet) {
    x2_grPacketTexState(packet, x2_menuStepIconTexRecord);
}

extern TexStateRecord x2_menuRowCursorTexRecord[];

void x2_menuRowCursorTexState(GrPacket *packet) {
    x2_grPacketTexState(packet, x2_menuRowCursorTexRecord);
}

extern TexStateRecord x2_menuStatusIconsTexRecord[];

void x2_menuStatusIconsTexState(GrPacket *packet) {
    x2_grPacketTexState(packet, x2_menuStatusIconsTexRecord);
}

/* Ten texture state records of the menu cells (see menuTexCellIndex). */
TexStateRecord x2_menuTexStateTable[10] = {
    {0x3880, 0x3b80, {0x00, 0x00, 0x00, 0x00}, 0x44}, {0x3880, 0x3b84, {0x00, 0x00, 0x00, 0x00}, 0x44},
    {0x3880, 0x3b90, {0x00, 0x00, 0x00, 0x00}, 0x44}, {0x3880, 0x3b94, {0x00, 0x00, 0x00, 0x00}, 0x44},
    {0x3880, 0x3ba0, {0x00, 0x00, 0x00, 0x00}, 0x44}, {0x3880, 0x3b88, {0x00, 0x00, 0x00, 0x00}, 0x44},
    {0x3880, 0x3b8c, {0x00, 0x00, 0x00, 0x00}, 0x44}, {0x3880, 0x3b98, {0x00, 0x00, 0x00, 0x00}, 0x44},
    {0x3880, 0x3b9c, {0x00, 0x00, 0x00, 0x00}, 0x44}, {0x3880, 0x3ba8, {0x00, 0x00, 0x00, 0x00}, 0x44},
};

/* The same ten records as menuTexStateTable with other texture bases. */
TexStateRecord x2_menuTexStateAltTable[10] = {
    {0x3880, 0x3b80, {0x00, 0x00, 0x00, 0x00}, 0x44}, {0x38c0, 0x3bc4, {0x00, 0x00, 0x00, 0x00}, 0x44},
    {0x38c0, 0x3bd0, {0x00, 0x00, 0x00, 0x00}, 0x44}, {0x3880, 0x3b94, {0x00, 0x00, 0x00, 0x00}, 0x44},
    {0x3880, 0x3ba0, {0x00, 0x00, 0x00, 0x00}, 0x44}, {0x38c0, 0x3bc8, {0x00, 0x00, 0x00, 0x00}, 0x44},
    {0x3880, 0x3b8c, {0x00, 0x00, 0x00, 0x00}, 0x44}, {0x3880, 0x3b98, {0x00, 0x00, 0x00, 0x00}, 0x44},
    {0x3880, 0x3b9c, {0x00, 0x00, 0x00, 0x00}, 0x44}, {0x3880, 0x3ba8, {0x00, 0x00, 0x00, 0x00}, 0x44},
};

/* Texture state record menuSmallCellTexRecord. */
TexStateRecord x2_menuSmallCellTexRecord[1] = {
    {0x3800, 0x3b18, {0x00, 0x00, 0x00, 0x00}, 0x0},
};

/* Texture state record menuNumTexRecord. */
TexStateRecord x2_menuNumTexRecord[1] = {
    {0x3800, 0x3b08, {0x00, 0x00, 0x00, 0x00}, 0x44},
};

/* Texture state record menuNumStyle1TexRecord. */
TexStateRecord x2_menuNumStyle1TexRecord[1] = {
    {0x3800, 0x3b0c, {0x00, 0x00, 0x00, 0x00}, 0x44},
};

/* Texture state record menuIconTexRecord. */
TexStateRecord x2_menuIconTexRecord[1] = {
    {0x3800, 0x3b28, {0x00, 0x00, 0x00, 0x00}, 0x0},
};

/* Texture state record menuGaugeTexRecord. */
TexStateRecord x2_menuGaugeTexRecord[1] = {
    {0x3800, 0x3b1c, {0x00, 0x00, 0x00, 0x00}, 0x44},
};

/* Texture state record dataObjSpriteTexRecord. */
TexStateRecord x2_dataObjSpriteTexRecord[1] = {
    {0x3800, 0x3b2c, {0x00, 0x00, 0x00, 0x00}, 0x44},
};

/* Texture state record menuUnitSlotTexRecord. */
TexStateRecord x2_menuUnitSlotTexRecord[1] = {
    {0x3800, 0x3b3c, {0x00, 0x00, 0x00, 0x00}, 0x44},
};

/* Texture state record menuHighlightTexRecord. */
TexStateRecord x2_menuHighlightTexRecord[1] = {
    {0x3800, 0x3b38, {0x00, 0x00, 0x00, 0x00}, 0x44},
};

/* Texture state record menuPanelTexRecord. */
TexStateRecord x2_menuPanelTexRecord[1] = {
    {0x3800, 0x3b48, {0x00, 0x00, 0x00, 0x00}, 0x44},
};

/* Texture state record menuStepIconTexRecord. */
TexStateRecord x2_menuStepIconTexRecord[1] = {
    {0x3800, 0x3b4c, {0x00, 0x00, 0x00, 0x00}, 0x0},
};

/* Texture state record menuRowCursorTexRecord. */
TexStateRecord x2_menuRowCursorTexRecord[1] = {
    {0x3800, 0x3b58, {0x00, 0x00, 0x00, 0x00}, 0x44},
};

/* Texture state of the status icons. */
TexStateRecord x2_menuStatusIconsTexRecord[1] = {
    {0x3800, 0x3bac, {0x00, 0x00, 0x00, 0x00}, 0x44},
};
