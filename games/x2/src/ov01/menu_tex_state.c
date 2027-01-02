#include "common.h"
#include "ov01/data_file_load.h"
#include "ov01/menu_tex_state.h"
#include "ov01/unit_cmd.h"
#include "main/xgl_packet.h"
#include "x2_draw.h"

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
 * Texture flush for the menu: uploads the texture set of dataStatBufGet (xglPacketTextureTrans), so that the menu's
 * texture states find its pictures. The original then flushed the texture cache of the graphics chip, which the port
 * has no counterpart of.
 */
void x2_menuTexFlush(void) {
    x2_xglPacketTextureTrans(x2_dataStatBufGet());
}

/* The fixed part of the texture word of every record: a buffer 16 units of 64 texels wide, 8-bit indexed texels, a
 * 1024 x 256 texture whose alpha takes part, modulated by the vertex colour, the palette loaded with it. The record
 * gives the texture base (bits 0 to 15) and the palette base (from bit 37). */
#define MENU_TEX0_FIXED 0x2000000629340000ULL
/* The tests of every record: alpha test on, a texel passes when its alpha is greater than 0; the depth test always
 * passes. */
#define MENU_TEX_TEST 0x3000DU

/* One 16-byte texture state record: the texture base in blocks at +0, the palette base in blocks at +2 and the blend
 * word at +8 (the original's four blend selectors in its low byte, the constant from bit 32). */
typedef struct TexStateRecord {
    unsigned short tex0Low;
    unsigned short tex0Clut;
    unsigned char unmodeled_04[0x8 - 0x4];
    u64 alpha;
} TexStateRecord;

/*
 * Gives the packet the state of one 16-byte texture state record: the texture of the stat set at the record's texture
 * and palette bases, the blend of the record's word at +8 (the original's four selectors in its low byte, the constant
 * from bit 32), the alpha test of MENU_TEX_TEST, repeating texels, nearest sampling and no depth write. A texture that
 * no uploaded set holds leaves the state without one, and the sprites that follow are not drawn.
 */
void x2_grPacketTexState(GrPacket *packet, void *record) {
    TexStateRecord *texState = record;
    ZrState state;
    u64 alpha = texState->alpha;

    x2_draw_state(&state);
    x2_draw_depth_write(&state, 0);
    x2_draw_texture_word(&state, texState->tex0Low | ((u64)texState->tex0Clut << 37) | MENU_TEX0_FIXED, 0, 0);
    x2_draw_blend(&state, (int)(alpha & 3), (int)((alpha >> 2) & 3), (int)((alpha >> 4) & 3), (int)((alpha >> 6) & 3),
                  (int)((alpha >> 32) & 0xFF));
    x2_draw_test_word(&state, MENU_TEX_TEST);
    x2_draw_filter(&state, 0);
    state.clamp_u = 0;
    state.clamp_v = 0;
    x2_grSetState(packet, &state);
}

extern TexStateRecord x2_menuTexStateTable[];

/* Emits the record of table menuTexStateTable chosen by key. */
void x2_menuTexStateByKey(GrPacket *packet, s32 key) {
    s32 cellIndex = x2_menuTexCellIndex(key);
    if (cellIndex < 0 || cellIndex >= 10) {
        cellIndex = 0;
    }
    x2_grPacketTexState(packet, x2_menuTexStateTable + cellIndex);
}

extern TexStateRecord x2_menuTexStateAltTable[];

/* The same record chosen by key from the sibling table menuTexStateAltTable (0xA0 further on). */
void x2_menuTexStateAltByKey(GrPacket *packet, s32 key) {
    s32 cellIndex = x2_menuTexCellIndex(key);
    if (cellIndex < 0 || cellIndex >= 10) {
        cellIndex = 0;
    }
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
