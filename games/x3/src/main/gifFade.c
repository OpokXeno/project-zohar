#include "common.h"

#include "shared.h"
#include "main/Packet.h"
typedef int s32;

void sceVif1PkCnt(void *packet, unsigned int count);
void sceVif1PkOpenDirectHLCode(XglPacket *packet, unsigned int count);
void sceVif1PkCloseDirectHLCode(XglPacket *packet);
void x3_gifStateReset(void);
void x3_gifStateAddReg(int gifAddress, u64 gifData);
void x3_gifStateFlush(void);
extern int x3_gGtestEffectFrames;
extern u16 x3_gRenderStateBlock[];

/* Final callback 17 of Gtest: while gGtestEffectFrames is positive it blends the previous picture over the current one
 * (one GIF A+D block, fixed alpha = frame count) and counts the frames down by 3. */
void x3_gifFadeFrameCallback(XglPacket *packet) {
    if (x3_gGtestEffectFrames > 0) {
        sceVif1PkCnt(packet, 0);
        sceVif1PkOpenDirectHLCode(packet, 0);
        x3_gifStateReset();
        x3_gifStateAddReg(63, 0);
        x3_gifStateAddReg(8, 5);
        x3_gifStateAddReg(78, (u64)0x9880 << 17);
        x3_gifStateAddReg(74, 1);
        x3_gifStateAddReg(71, 0x30000);
        x3_gifStateAddReg(66, ((u64)x3_gGtestEffectFrames << 32) | 100);
        x3_gifStateAddReg(20, 96);
        x3_gifStateAddReg(76, (u64)x3_gRenderStateBlock[11] | 0xff00000000080000ULL);
        x3_gifStateAddReg(6, 0x24020000ULL | ((u64)(x3_gRenderStateBlock[12] << 5)) | ((u64)0xc800 << 19));
        x3_gifStateAddReg(1, (u64)x3_gGtestEffectFrames | ((u64)x3_gGtestEffectFrames << 8) | ((u64)x3_gGtestEffectFrames << 16) |
                              ((u64)x3_gGtestEffectFrames << 24) | 0x3f80000000000000ULL);
        x3_gifStateAddReg(0, 342);
        x3_gifStateAddReg(3, 0x00700070);
        x3_gifStateAddReg(4, 0x71F76FF8);
        x3_gifStateAddReg(3, 0x1B901F90);
        x3_gifStateAddReg(4, 0x8DF78FF8);
        x3_gifStateFlush();
        sceVif1PkCloseDirectHLCode(packet);
        x3_gGtestEffectFrames -= 3;
    }
}

extern u16 gPad0HeldButtons[];
void x3_xglRenderScaledModeSet(int active);

/* Calls xglRenderScaledModeSet(0) when bit 0x2 of gPad0HeldButtons[0] is set. */
void x3_renderScaledModeOffOnPad(void) {
    if (gPad0HeldButtons[0] & 0x2) {
        /* kept: the do/while(0) keeps the call in its own block. */
        do {
            x3_xglRenderScaledModeSet(0);
        } while (0);
    }
}

/* Five corners (0-3 one quad, 4 the extra corner) and the enable word. */
typedef struct QuadVertexSlot {
    Vector4 corner[5];
    s32 unk_50;
    unsigned char unmodeled_54[4];
    s32 enabled;
} QuadVertexSlot;

/* Resets a QuadVertexSlot to the unit quad (x,y,z 0; w 1) and clears unk_50 and
 * sets enabled; the corner stores keep the order of the original. */
void x3_quadVertexSlotReset(QuadVertexSlot *slot) {
    f32 zeroFloat;
    f32 oneFloat;
    zeroFloat = 0.0f;
    oneFloat = 1.0f;
    slot->enabled = 1;
    slot->corner[3].z = zeroFloat;
    slot->corner[3].w = oneFloat;
    slot->corner[0].x = zeroFloat;
    slot->corner[4].x = zeroFloat;
    slot->corner[0].y = zeroFloat;
    slot->corner[4].y = zeroFloat;
    slot->corner[0].z = zeroFloat;
    slot->corner[4].z = zeroFloat;
    slot->corner[0].w = oneFloat;
    slot->corner[4].w = oneFloat;
    slot->corner[1].x = zeroFloat;
    slot->corner[2].x = zeroFloat;
    slot->corner[1].y = zeroFloat;
    slot->corner[2].y = zeroFloat;
    slot->corner[1].z = zeroFloat;
    slot->corner[2].z = zeroFloat;
    slot->corner[1].w = oneFloat;
    slot->corner[2].w = oneFloat;
    /* kept: the do/while(0) is needed by the match (removing it changes the code). */
    do {
        slot->corner[3].x = oneFloat;
        slot->corner[3].y = zeroFloat;
        slot->unk_50 = 0;
    } while (0);
}
