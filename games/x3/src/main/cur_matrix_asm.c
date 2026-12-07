#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "main/xgl_render.h"
#include "main/pxy_packet_state.h"
#include "gs.h"
#include "main/xgl_pad.h"
#include "main/cur_matrix_asm.h"

void x3__CurSetViewScaleTrans(Vector4 *scale, Vector4 *translation);
void x3__CurMatrixScale(Vector4 *scale);
int x3__CurRotTransPersClipScreen(ScreenVector4 *screenOut, const Vector4 *point);
int x3__CurBoxVisible(Vector4 *boxMin, Vector4 *boxMax);

#include "vu0_macro.h"

/* Row-major 4x4 float matrix. */
void x3__CurMatrixSet(Matrix4 *matrix);
void x3__CurMatrixMul(Matrix4 matrix);

#include "main/Packet.h"

XglPacket *x3_xglPacketGetCurrent(void);
void *x3_xglPacketCopy16(const void *data, unsigned int qwc);
void sceVif1PkCnt(XglPacket *packet, unsigned int count);
void sceVif1PkAddCode(XglPacket *packet, unsigned int code);
void sceVif1PkAddDirectDataN(XglPacket *packet, const void *data, unsigned int qwc);
void sceVif1PkRef(XglPacket *packet, const void *data, unsigned int qwc, unsigned int a, unsigned int b,
                  unsigned int c);
void sceVif1PkOpenDirectCode(XglPacket *packet, unsigned int mode);
void sceVif1PkCloseDirectCode(XglPacket *packet);
void sceGsSetDefLoadImage(u64 *image, short dbp, unsigned int dbw, unsigned int psm, unsigned int x, unsigned int y,
                          unsigned int w, unsigned int h);
extern XglRenderStateBlock x3_gRenderStateBlock;
extern PadRecord x3_PadData[];

/* Uploads the 64x64 PSMT8 circle texture and its 16x16 PSMCT32 palette through two GIF direct blocks. */
void x3_nmlPacketSendCircleTexture(const void *indices, void *palette) {
    XglPacket *packet;
    u64 image[12];

    packet = x3_xglPacketGetCurrent();
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddCode(packet, 0x11000000);
    sceGsSetDefLoadImage(image, (x3_gRenderStateBlock.texture_base << 5), 1, 19, 0, 0, 64, 64);
    image[0] |= 0x8000;
    sceVif1PkOpenDirectCode(packet, 0);
    sceVif1PkAddDirectDataN(packet, image, 5);
    sceVif1PkCloseDirectCode(packet);
    sceVif1PkRef(packet, indices, 258, 0, 0, 0);
    sceVif1PkCnt(packet, 0);
    sceGsSetDefLoadImage(image, ((x3_gRenderStateBlock.texture_base << 5) + 128), 1, 0, 0, 0, 16, 16);
    image[0] |= 0x8000;
    sceVif1PkOpenDirectCode(packet, 0);
    sceVif1PkAddDirectDataN(packet, image, 5);
    sceVif1PkCloseDirectCode(packet);
    sceVif1PkRef(packet, x3_xglPacketCopy16(palette, 66), 66, 0, 0, 0);
}

/* Builds the state packet that makes the previous picture (the flip_base page, 512x448) the texture of the next
 * sprites: a GIF tag, six A+D writes (texture flush, TEX0, CLAMP chosen by CROSS being held on pad 0, TEX1, TEST, ZBUF)
 * and three float vector quadwords, then uploads the ten quadwords to VIF address 0x348. The writes after TEX0 go
 * through a quadword cursor. No function calls it. */
void x3_nmlPacketSendFlipFrameState(void) {
    GifQword packet[12];
    GifQword *q;

    packet[0].tagWords[0] = 0x8006;
    packet[0].tagWords[1] = 0x10000000;
    packet[0].tagWords[2] = GIF_AD;
    packet[0].tagWords[3] = 0;
    packet[1].reg[0] = 0;
    packet[1].reg[1] = GS_TEXFLUSH;
    packet[2].reg[0] = GS_SET_TEX0(x3_gRenderStateBlock.flip_base << 5, 8, 0, 9, 9, 1, 0, 0, 0, 0, 0, 1);
    packet[2].reg[1] = GS_TEX0_1;
    q = &packet[3];
    /* Each arm writes the whole CLAMP pair and advances the cursor (the original's form: the identical arm
     * tails are cross-jumped into the join). */
    if (x3_PadData[0].held & PAD_CROSS) {
        q->reg[0] = GS_SET_CLAMP(0, 1, 511, 0, 447, 0); /* REPEAT u, CLAMP v */
        q->reg[1] = GS_CLAMP_1;
        q++;
    } else {
        q->reg[0] = GS_SET_CLAMP(0, 0, 511, 0, 447, 0); /* REPEAT u and v */
        q->reg[1] = GS_CLAMP_1;
        q++;
    }
    q->reg[0] = GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0); /* bilinear MMAG/MMIN */
    q->reg[1] = GS_TEX1_1;
    q++;
    q->reg[0] = GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2); /* depth test GEQUAL */
    q->reg[1] = GS_TEST_1;
    q++;
    q->reg[0] = GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 0); /* PSMZ24 */
    q->reg[1] = GS_ZBUF_1;
    q++;
    q->floats[0] = (float)x3_gRenderStateBlock.frame_width * 0.5f - 2048.0f;
    q->floats[1] = (float)x3_gRenderStateBlock.frame_height * 0.5f - 2048.0f;
    q->tagWords[2] = 0;
    q->tagWords[3] = 0;
    q++;
    q->floats[0] = 512.0f / (float)x3_gRenderStateBlock.frame_width * (1.0f / 512.0f);
    q->floats[1] = 448.0f / (float)x3_gRenderStateBlock.frame_height * (1.0f / 512.0f);
    q->tagWords[2] = 0;
    q->tagWords[3] = 0;
    q++;
    q->floats[0] = 1.0f;
    q->floats[1] = 1.0f;
    q->tagWords[2] = 0;
    q->tagWords[3] = 0;

    x3_pxyPacketUploadUnpack(packet, 10, 0x348);
}

/* Builds the state of the screen sampled parts: the 128x128 shrunken copy of the screen in the texture page is the
 * texture. A GIF tag, six A+D writes (texture flush, TEX0, CLAMP, TEX1, TEST, ZBUF) and three float vector quadwords,
 * then uploads the ten quadwords to VIF address 0x348. */
void x3_nmlPacketSendScreenSampleState(void) {
    /* Written as A+D doublewords, floats and tag words, so the packet is a union of the three views. */
    union {
        u64 doublewords[24];
        float f[48];
        u32 w[48];
    } packet;

    packet.w[0] = 0x8006;
    packet.w[1] = 0x10000000;
    packet.w[2] = GIF_AD;
    packet.w[3] = 0;
    packet.doublewords[2] = 0;
    packet.doublewords[3] = GS_TEXFLUSH;
    packet.doublewords[4] = GS_SET_TEX0((x3_gRenderStateBlock.texture_base << 5) + 0x80, 8, 0, 9, 9, 1, 0, 0, 0, 0, 0, 1);
    packet.doublewords[5] = GS_TEX0_1;
    packet.doublewords[6] = GS_SET_CLAMP(2, 2, 1, 127, 129, 255); /* REGION_CLAMP u and v on the 128x128 strip */
    packet.doublewords[7] = GS_CLAMP_1;
    packet.doublewords[8] = GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0); /* bilinear MMAG/MMIN */
    packet.doublewords[9] = GS_TEX1_1;
    packet.doublewords[10] = GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2); /* depth test GEQUAL */
    packet.doublewords[11] = GS_TEST_1;
    packet.doublewords[12] = GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 1); /* PSMZ24, no Z write */
    packet.doublewords[13] = GS_ZBUF_1;
    packet.f[28] = (float)x3_gRenderStateBlock.frame_width * 0.5f - 2048.0f;
    packet.f[29] = (float)x3_gRenderStateBlock.frame_height * 0.5f - 2048.0f;
    packet.w[30] = 0;
    packet.w[31] = 0;
    packet.f[32] = 128.0f / (float)x3_gRenderStateBlock.frame_width * (1.0f / 512.0f);
    packet.f[33] = 128.0f / (float)x3_gRenderStateBlock.frame_height * (1.0f / 512.0f);
    packet.w[34] = 0;
    packet.w[35] = 0;
    packet.w[36] = 0;
    packet.f[37] = 0.25f;
    packet.w[38] = 0;
    packet.w[39] = 0;

    x3_pxyPacketUploadUnpack(packet.doublewords, 10, 0x348);
}

typedef int s32;

extern s32 x3_gPxyBlackFogFlag;

/* Stores the black fog flag (draw flag 0x80, which pxyFlush passes as drawFlags & 0x80) in gPxyBlackFogFlag;
 * pxy_packet_state sets state flag 0x800 of the VU1 flag quadword from it. Nothing to do with the current matrix. */
void x3_pxySetBlackFogFlag(s32 drawFlag) {
    x3_gPxyBlackFogFlag = drawFlag;
}

/* Makes matrix the current VU0 matrix (vf27..vf30) through Vu0SetCurrentMatrix. */
void x3__CurMatrixSet(Matrix4 *matrix) {
    Vu0SetCurrentMatrix(matrix);
}

/* Transforms inPoint by the current matrix (vf27..vf30, w lane included) into outPoint, without a perspective divide.
 */
void x3__CurTransformPoint(Vector4 *outPoint, const Vector4 *inPoint) {
    __asm__ __volatile__("lqc2 vf31, 0(%0)" : : "r"(inPoint) : "memory");
    __asm__ __volatile__("vmulax.xyzw ACC, vf27, vf31x" : : : "memory");
    __asm__ __volatile__("vmadday.xyzw ACC, vf28, vf31y" : : : "memory");
    __asm__ __volatile__("vmaddaz.xyzw ACC, vf29, vf31z" : : : "memory");
    __asm__ __volatile__("vmaddw.xyzw vf31, vf30, vf0w" : : : "memory");
    __asm__ __volatile__("sqc2 vf31, 0(%0)" : : "r"(outPoint) : "memory");
}

/* Transforms inDirection by the 3x3 part of the current matrix (vf27..vf29), with no translation term, into
 * outDirection. */
void x3__CurTransformDirection(Vector4 *outDirection, const Vector4 *inDirection) {
    __asm__ __volatile__("lqc2 vf31, 0(%0)" : : "r"(inDirection) : "memory");
    __asm__ __volatile__("vmulax.xyzw ACC, vf27, vf31x" : : : "memory");
    __asm__ __volatile__("vmadday.xyzw ACC, vf28, vf31y" : : : "memory");
    __asm__ __volatile__("vmaddz.xyzw vf31, vf29, vf31z" : : : "memory");
    __asm__ __volatile__("sqc2 vf31, 0(%0)" : : "r"(outDirection) : "memory");
}

/* Multiplies the current matrix (vf27..vf30) by the 4x4 matrix at matrix and leaves the product in vf27..vf30. */
void x3__CurMatrixMul(Matrix4 matrix) {
    __asm__ __volatile__("lqc2 vf2, 0(%0)\n\t"
                         "lqc2 vf3, 16(%0)\n\t"
                         "lqc2 vf4, 32(%0)\n\t"
                         "lqc2 vf5, 48(%0)\n\t"
                         "vmulax.xyzw ACC, vf27, vf2x\n\t"
                         "vmadday.xyzw ACC, vf28, vf2y\n\t"
                         "vmaddaz.xyzw ACC, vf29, vf2z\n\t"
                         "vmaddw.xyzw vf2, vf30, vf2w\n\t"
                         "vmulax.xyzw ACC, vf27, vf3x\n\t"
                         "vmadday.xyzw ACC, vf28, vf3y\n\t"
                         "vmaddaz.xyzw ACC, vf29, vf3z\n\t"
                         "vmaddw.xyzw vf3, vf30, vf3w\n\t"
                         "vmulax.xyzw ACC, vf27, vf4x\n\t"
                         "vmadday.xyzw ACC, vf28, vf4y\n\t"
                         "vmaddaz.xyzw ACC, vf29, vf4z\n\t"
                         "vmaddw.xyzw vf4, vf30, vf4w\n\t"
                         "vmulax.xyzw ACC, vf27, vf5x\n\t"
                         "vmadday.xyzw ACC, vf28, vf5y\n\t"
                         "vmaddaz.xyzw ACC, vf29, vf5z\n\t"
                         "vmaddw.xyzw vf30, vf30, vf5w\n\t"
                         "vmulw.xyzw vf27, vf2, vf0w\n\t"
                         "vmulw.xyzw vf28, vf3, vf0w\n\t"
                         "vmulw.xyzw vf29, vf4, vf0w"
                         :
                         : "r"(matrix)
                         : "memory");
}

/* Loads the VU0 view scale and translation vectors from scale and translation (Vu0SetViewScaleTranslation). */
void x3__CurSetViewScaleTrans(Vector4 *scale, Vector4 *translation) {
    Vu0SetViewScaleTranslation(scale, translation);
}

/* Scales the first three rows of the current matrix (vf27..vf29) by the x, y and z components of scale. */
void x3__CurMatrixScale(Vector4 *scale) {
    __asm__ __volatile__("lqc2 vf31, 0(%0)\n"
                         "vmulx.xyz vf27, vf27, vf31x\n"
                         "vmuly.xyz vf28, vf28, vf31y\n"
                         "vmulz.xyz vf29, vf29, vf31z\n"
                         :
                         : "r"(scale)
                         : "memory");
}

/* Transforms point by the current matrix, perspective-divides it and stores the screen position in screenOut; returns
 * the VU0 clip flags (vi18 & 0x3f). */
int x3__CurRotTransPersClipScreen(ScreenVector4 *screenOut, const Vector4 *point) {
    int clipFlags;

    __asm__ __volatile__("ctc2 $0, $vi18\n"
                         "lqc2 vf31, 0(%2)\n"
                         "vmulax.xyzw ACC, vf27, vf31x\n"
                         "vmadday.xyzw ACC, vf28, vf31y\n"
                         "vmaddaz.xyzw ACC, vf29, vf31z\n"
                         "vmaddw.xyzw vf31, vf30, vf0w\n"
                         "vnop\n"
                         "vnop\n"
                         "vnop\n"
                         "vclipw.xyz vf31, vf31w\n"
                         "vdiv Q, vf0w, vf31w\n"
                         "vwaitq\n"
                         "vmulq.xyzw vf31, vf31, Q\n"
                         "vmulq.w vf23, vf0w, Q\n"
                         "vmulaw.xyzw ACC, vf26, vf0w\n"
                         "vmadd.xyzw vf31, vf31, vf25\n"
                         "vftoi4.xy vf23, vf31\n"
                         "vftoi0.z vf23, vf31\n"
                         "sqc2 vf23, 0(%1)\n"
                         "cfc2 $2, $vi18\n"
                         "nop\n"
                         "andi $2, $2, 0x3f\n"
                         "move %0, $2\n"
                         : "=r"(clipFlags)
                         : "r"(screenOut), "r"(point)
                         : "$2", "memory");

    return clipFlags;
}

/* Projects the eight corners of the box from boxMin and boxMax by the current matrix and runs the min/max compare chain
 * against the constants loaded into f0..f5; returns 1 when no test rejects the box, 0 otherwise. */
int x3__CurBoxVisible(Vector4 *boxMin, Vector4 *boxMax) {
    int visible;

    __asm__ __volatile__(".set noat\n"
                         "lqc2 vf1, 0(%1)\n"
                         "lqc2 vf5, 0(%2)\n"
                         "lui $1, 0x3e00\n"
                         "mtc1 $1, $f0\n"
                         "lui $1, 0xbe00\n"
                         "mtc1 $1, $f1\n"
                         "lui $1, 0x3e00\n"
                         "mtc1 $1, $f2\n"
                         "lui $1, 0xbe00\n"
                         "mtc1 $1, $f3\n"
                         "addiu $1, $0, 0\n"
                         "mtc1 $1, $f5\n"
                         "vadd.xy vf2, vf0, vf1\n"
                         "vadd.z vf2, vf0, vf5\n"
                         "vadd.yz vf3, vf0, vf1\n"
                         "vadd.x vf3, vf0, vf5\n"
                         "vadd.y vf4, vf0, vf1\n"
                         "vadd.xz vf4, vf0, vf5\n"
                         "vadd.xy vf6, vf0, vf5\n"
                         "vadd.z vf6, vf0, vf1\n"
                         "vadd.yz vf7, vf0, vf5\n"
                         "vadd.x vf7, vf0, vf1\n"
                         "vadd.y vf8, vf0, vf5\n"
                         "vadd.xz vf8, vf0, vf1\n"
                         "vmulax.xyzw ACC, vf27, vf1x\n"
                         "vmadday.xyzw ACC, vf28, vf1y\n"
                         "vmaddaz.xyzw ACC, vf29, vf1z\n"
                         "vmaddw.xyzw vf1, vf30, vf0w\n"
                         "vdiv Q, vf0w, vf1w\n"
                         "vwaitq\n"
                         "vmulq.xyzw vf1, vf1, Q\n"
                         "vmulax.xyzw ACC, vf27, vf2x\n"
                         "vmadday.xyzw ACC, vf28, vf2y\n"
                         "vmaddaz.xyzw ACC, vf29, vf2z\n"
                         "vmaddw.xyzw vf2, vf30, vf0w\n"
                         "vdiv Q, vf0w, vf2w\n"
                         "vwaitq\n"
                         "vmulq.xyzw vf2, vf2, Q\n"
                         "vmulax.xyzw ACC, vf27, vf3x\n"
                         "vmadday.xyzw ACC, vf28, vf3y\n"
                         "vmaddaz.xyzw ACC, vf29, vf3z\n"
                         "vmaddw.xyzw vf3, vf30, vf0w\n"
                         "vdiv Q, vf0w, vf3w\n"
                         "vwaitq\n"
                         "vmulq.xyzw vf3, vf3, Q\n"
                         "vmulax.xyzw ACC, vf27, vf4x\n"
                         "vmadday.xyzw ACC, vf28, vf4y\n"
                         "vmaddaz.xyzw ACC, vf29, vf4z\n"
                         "vmaddw.xyzw vf4, vf30, vf0w\n"
                         "vdiv Q, vf0w, vf4w\n"
                         "vwaitq\n"
                         "vmulq.xyzw vf4, vf4, Q\n"
                         "vmulax.xyzw ACC, vf27, vf5x\n"
                         "vmadday.xyzw ACC, vf28, vf5y\n"
                         "vmaddaz.xyzw ACC, vf29, vf5z\n"
                         "vmaddw.xyzw vf5, vf30, vf0w\n"
                         "vdiv Q, vf0w, vf5w\n"
                         "vwaitq\n"
                         "vmulq.xyzw vf5, vf5, Q\n"
                         "vmulax.xyzw ACC, vf27, vf6x\n"
                         "vmadday.xyzw ACC, vf28, vf6y\n"
                         "vmaddaz.xyzw ACC, vf29, vf6z\n"
                         "vmaddw.xyzw vf6, vf30, vf0w\n"
                         "vdiv Q, vf0w, vf6w\n"
                         "vwaitq\n"
                         "vmulq.xyzw vf6, vf6, Q\n"
                         "vmulax.xyzw ACC, vf27, vf7x\n"
                         "vmadday.xyzw ACC, vf28, vf7y\n"
                         "vmaddaz.xyzw ACC, vf29, vf7z\n"
                         "vmaddw.xyzw vf7, vf30, vf0w\n"
                         "vdiv Q, vf0w, vf7w\n"
                         "vwaitq\n"
                         "vmulq.xyzw vf7, vf7, Q\n"
                         "vmulax.xyzw ACC, vf27, vf8x\n"
                         "vmadday.xyzw ACC, vf28, vf8y\n"
                         "vmaddaz.xyzw ACC, vf29, vf8z\n"
                         "vmaddw.xyzw vf8, vf30, vf0w\n"
                         "vdiv Q, vf0w, vf8w\n"
                         "vwaitq\n"
                         "vmulq.xyzw vf8, vf8, Q\n"
                         "vmini.xyz vf10, vf1, vf2\n"
                         "vmax.xyz vf11, vf1, vf2\n"
                         "vmini.xyz vf10, vf10, vf3\n"
                         "vmax.xyz vf11, vf11, vf3\n"
                         "vmini.xyz vf10, vf10, vf4\n"
                         "vmax.xyz vf11, vf11, vf4\n"
                         "vmini.xyz vf10, vf10, vf5\n"
                         "vmax.xyz vf11, vf11, vf5\n"
                         "vmini.xyz vf10, vf10, vf6\n"
                         "vmax.xyz vf11, vf11, vf6\n"
                         "vmini.xyz vf10, vf10, vf7\n"
                         "vmax.xyz vf11, vf11, vf7\n"
                         "vmini.xyz vf10, vf10, vf8\n"
                         "vmax.xyz vf11, vf11, vf8\n"
                         "qmfc2 $2, $vf10\n"
                         "mtc1 $2, $f4\n"
                         "c.lt.s $f0, $f4\n"
                         "bc1t 2f\n"
                         "vmr32.xyzw vf10, vf10\n"
                         "qmfc2 $2, $vf10\n"
                         "mtc1 $2, $f4\n"
                         "c.lt.s $f2, $f4\n"
                         "bc1t 2f\n"
                         "qmfc2 $2, $vf11\n"
                         "mtc1 $2, $f4\n"
                         "c.lt.s $f4, $f1\n"
                         "bc1t 2f\n"
                         "vmr32.xyzw vf11, vf11\n"
                         "qmfc2 $2, $vf11\n"
                         "mtc1 $2, $f4\n"
                         "c.lt.s $f4, $f3\n"
                         "bc1t 2f\n"
                         "vmr32.xyzw vf11, vf11\n"
                         "qmfc2 $2, $vf11\n"
                         "mtc1 $2, $f4\n"
                         "c.lt.s $f4, $f5\n"
                         "bc1t 2f\n"
                         "sub $2, $2, $2\n"
                         "addi $2, $2, 1\n"
                         "j 3f\n"
                         "2: sub $2, $2, $2\n"
                         "3: move %0, $2\n"
                         ".set at\n"
                         : "=r"(visible)
                         : "r"(boxMin), "r"(boxMax)
                         : "$1", "$2", "$f0", "$f1", "$f2", "$f3", "$f4", "$f5", "memory");

    return visible;
}
