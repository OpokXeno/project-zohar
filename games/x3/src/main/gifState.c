#include "common.h"
#include "shared.h"
#define GS_TEX0_1 0x06
#define GS_CLAMP_1 0x08
#define GS_TEX1_1 0x14
#define GS_TEXFLUSH 0x3F
#define GS_SCISSOR_1 0x40
#define GS_ALPHA_1 0x42
#define GS_TEST_1 0x47
#define GS_FBA_1 0x4A
#define GS_FRAME_1 0x4C
#define GS_ZBUF_1 0x4E
/* GIFtag register descriptor of an A+D (address plus data) register. */
#define GIF_AD 0x0E
/* GIFtag EOP bit (bit 15 of the NLOOP/EOP word). */
#define GIF_TAG_EOP 0x8000
#define GS_SET_TEX0(tbp, tbw, psm, tw, th, tcc, tfx, cbp, cpsm, csm, csa, cld)                                         \
    ((u64)(tbp) | ((u64)(tbw) << 14) | ((u64)(psm) << 20) | ((u64)(tw) << 26) | ((u64)(th) << 30) |                    \
     ((u64)(tcc) << 34) | ((u64)(tfx) << 35) | ((u64)(cbp) << 37) | ((u64)(cpsm) << 51) | ((u64)(csm) << 55) |         \
     ((u64)(csa) << 56) | ((u64)(cld) << 61))
#define GS_SET_TEX1(lcm, mxl, mmag, mmin, mtba, l, k)                                                                  \
    ((u64)(lcm) | ((u64)(mxl) << 2) | ((u64)(mmag) << 5) | ((u64)(mmin) << 6) | ((u64)(mtba) << 9) |                   \
     ((u64)(l) << 19) | ((u64)(k) << 32))
#define GS_SET_CLAMP(wms, wmt, minu, maxu, minv, maxv)                                                                 \
    ((u64)(wms) | ((u64)(wmt) << 2) | ((u64)(minu) << 4) | ((u64)(maxu) << 14) | ((u64)(minv) << 24) |                 \
     ((u64)(maxv) << 34))
#define GS_SET_SCISSOR(x0, x1, y0, y1) ((u64)(x0) | ((u64)(x1) << 16) | ((u64)(y0) << 32) | ((u64)(y1) << 48))
#define GS_SET_ALPHA(a, b, c, d, fix)                                                                                  \
    ((u64)(a) | ((u64)(b) << 2) | ((u64)(c) << 4) | ((u64)(d) << 6) | ((u64)(fix) << 32))
#define GS_SET_TEST(ate, atst, aref, afail, date, datm, zte, ztst)                                                     \
    ((u64)(ate) | ((u64)(atst) << 1) | ((u64)(aref) << 4) | ((u64)(afail) << 12) | ((u64)(date) << 14) |               \
     ((u64)(datm) << 15) | ((u64)(zte) << 16) | ((u64)(ztst) << 17))
#define GS_SET_FRAME(fbp, fbw, psm, fbmsk) ((u64)(fbp) | ((u64)(fbw) << 16) | ((u64)(psm) << 24) | ((u64)(fbmsk) << 32))
#define GS_SET_ZBUF(zbp, psm, zmsk) ((u64)(zbp) | ((u64)(psm) << 24) | ((u64)(zmsk) << 32))
#define GS_PRIM 0x00
#define GS_RGBAQ 0x01
#define GS_UV 0x03
#define GS_XYZF2 0x04
#define GS_SET_PRIM(prim, iip, tme, fge, abe, aa1, fst, ctxt, fix)                                                     \
    ((u64)(prim) | ((u64)(iip) << 3) | ((u64)(tme) << 4) | ((u64)(fge) << 5) | ((u64)(abe) << 6) | ((u64)(aa1) << 7) | \
     ((u64)(fst) << 8) | ((u64)(ctxt) << 9) | ((u64)(fix) << 10))
#define GS_SET_RGBAQ(r, g, b, a, q)                                                                                    \
    ((u64)(r) | ((u64)(g) << 8) | ((u64)(b) << 16) | ((u64)(a) << 24) | ((u64)(q) << 32))
#define GS_SET_UV(u, v) ((u64)(u) | ((u64)(v) << 16))
#define GS_SET_XYZ(x, y, z) ((u64)(x) | ((u64)(y) << 16) | ((u64)(z) << 32))
/* Pixel storage modes. */

#include "main/Packet.h"
#include "main/gifState.h"
#include "main/xgl_render.h"

extern GifStatusBlock x3_gifStatus;
struct XglPacket;
void x3_gifStateAddReg(int gifAddress, u64 gifData);
void x3_gifStateReset(void);
void x3_gifStateFlush(void);
unsigned short x3_xglSRand(void);
void x3_assertFailed(const char *message, const char *file, int line);
XglPacket *x3_xglPacketGetCurrent(void);
void sceVif1PkCnt(XglPacket *packet, unsigned int count);
void sceVif1PkAddDataN(XglPacket *packet, const void *data, unsigned int qwc);
void sceVif1PkOpenDirectHLCode(XglPacket *packet, unsigned int count);
void sceVif1PkAddDirectDataN(XglPacket *packet, const void *data, unsigned int qwc);
void sceVif1PkCloseDirectHLCode(XglPacket *packet);
extern XglRenderState sRender;

void x3_gifStateSetupContext(XglPacket *packet, signed char alphaFix);
extern int x3_gifStateOriginX;
extern int x3_gifStateOriginY;

/* The 512x448 frame buffer in pixels. */
#define GIF_STATE_WIDTH 512
#define GIF_STATE_HEIGHT 448
/* The quarter-size copy of the page: 128x112 pixels. */
#define GIF_QUARTER_WIDTH (GIF_STATE_WIDTH / 4)
#define GIF_QUARTER_HEIGHT (GIF_STATE_HEIGHT / 4)

/* One quadword of gifStatePacket: a data/address pair (A+D) or four raw words (the tag). */
typedef union GifStateQword {
    u64 adPair[2]; /* A+D: the data, then the register address */
    u32 rawBits[4];
} GifStateQword;

/* The setup packet: 15 quadwords (60 words) sent as one transfer; its qwords 6 and 7 get the frame and the
 * texture of the page each call. */
extern GifStateQword x3_gifStateSetupPacket[15];

#define GIF_SETUP_PACKET_WORDS 60

extern int x3_gifStateRingCount;
/* The GIF tag template of the ring (the vertex count is or-ed in); no symbol name yet. */
extern u32 x3_gifRingGifTag[4];

#define GIF_X(x) ((x3_gifStateOriginX + (x)) * 16 - 8)
#define GIF_Y(y) ((x3_gifStateOriginY + (y)) * 16 - 9)

/* The packet the redraws build on the scratchpad: the GIF tag, then vertices of UV and XYZ2 (as many as
 * fit its 16 KB). */
typedef struct GifVertex {
    u32 uv[4];
    u32 xyz[4];
} GifVertex;

#define GIF_PACKET_VERTICES ((0x4000 - 0x10) / sizeof(GifVertex))

typedef struct GifPacket {
    u32 tag[4];
    GifVertex vertex[GIF_PACKET_VERTICES];
} GifPacket;

#define GIF_PACKET ((GifPacket *)0x70000000)

/* Spacing of the jitter grid in pixels. */
extern int x3_gifStateGridStep;
/* GIF tag templates of the first strip and of each redrawn row (the vertex count is or-ed in). */
extern u32 x3_gifGridFirstRowTag[4];
extern u32 x3_gifGridRowTag[4];
/* The GIF tag template of the fade quad (the vertex count is or-ed in). */
extern u32 x3_gifFadeQuadTag[4];
/*
 * GIF state packet. gifStateNumPacket (numPacket) counts the register pairs queued in
 * gifStatePacket; entry 0 is the GIF tag word, the pairs follow in packed mode (A+D).
 * The assert text "numPacket < (STATEPACKET_MAX - 1)" names both.
 */
static unsigned int gifStateNumPacket;

#define GIF_TAG_NREG_1 0x10000000

/* The assert text and the file name of the packet queue asserts (no config name: splat names). */

/* The queue size the assert names: numPacket < (STATEPACKET_MAX - 1); the compare is against 63 in this build. */
#define STATEPACKET_MAX 0x40

/* Scaffold u16 words at 0x004C8390 (no config name): the frame-buffer pages of the render state, in 32-word
 * units (filter.c reads the same words as workBase +0x0E, frameBase +0x12 and displayBase +0x16). */
extern u16 x3_gRenderStateBlock[];

#define GIF_PAGE_WORK x3_gRenderStateBlock[7]
#define GIF_PAGE_GLOW_SOURCE x3_gRenderStateBlock[9]
#define GIF_PAGE_SCREEN x3_gRenderStateBlock[11]
/* The render state block at gRenderStateBlock, read as the struct (its page slots are the GIF_PAGE_* indices above). */
#define gRenderState (*(XglRenderStateBlock *)x3_gRenderStateBlock)
/* The frame register and the texture register that address a page (PSMCT32, 512 pixels wide, 512x512 texture). */
#define GIF_PAGE_FRAME(page) GS_SET_FRAME(page, 8, GS_PRIM, 0xFF000000)
#define GIF_PAGE_TEX0(page) GS_SET_TEX0((page) << 5, 8, GS_PRIM, 9, 9, 1, 0, 0, 0, 0, 0, 0)
/* Alpha blend source * fixed alpha + destination * (1 - fixed alpha). */
#define GIF_BLEND_FIXED_ALPHA(fixedAlpha) GS_SET_ALPHA(0, 2, 2, 1, fixedAlpha)
/* Vertex colors: 0x80 is the neutral texture modulation; Q is 1.0f. */
#define GIF_RGBAQ_NEUTRAL GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, 0x3F800000)
#define GIF_RGBAQ_BLACK GS_SET_RGBAQ(0, 0, 0, 0, 0x3F800000)

/* Writes the setup packet for the page each call (its frame and texture words), sends it, then queues the
 * context registers: clamp, frame, the alpha blend picked by the effect state, texture, test and z buffer. */
void x3_gifStateSetupContext(XglPacket *packet, signed char alphaFix) {
    x3_gifStateSetupPacket[6].adPair[0] = GS_SET_FRAME(x3_gRenderStateBlock[7], 8, GS_PRIM, 0);
    switch (x3_gifStatus.fbp) {
    case 0: x3_gifStateSetupPacket[7].adPair[0] = GIF_PAGE_TEX0(GIF_PAGE_SCREEN); break;
    case 1:
        x3_gifStateSetupPacket[7].adPair[0] =
            GS_SET_TEX0(x3_gRenderStateBlock[12] << 5, 8, GS_PRIM, 9, 9, 1, 0, 0, 0, 0, 0, 0);
        break;
    default: x3_gifStateSetupPacket[7].adPair[0] = GIF_PAGE_TEX0(GIF_PAGE_SCREEN); break;
    }
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(1, 1, 0, 0, 0, 0));
    x3_gifStateFlush();
    sceVif1PkAddDataN(packet, x3_gifStateSetupPacket, GIF_SETUP_PACKET_WORDS);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_FBA_1, 1);
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_SCREEN));
    if (x3_gifStatus.state == 1) {
        switch (x3_gifStatus.effectAlphaType) {
        case 1: x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 0, 1, 0)); break;
        case 2: x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(2, 0, 0, 1, 0)); break;
        case 0:
        default: x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 0, 1, 0)); break;
        }
    } else {
        switch (x3_gifStatus.effectAlphaType) {
        case 1: x3_gifStateAddReg(GS_ALPHA_1, ((((long long)alphaFix) << 56) >> 24) | GIF_BLEND_FIXED_ALPHA(0)); break;
        case 2: x3_gifStateAddReg(GS_ALPHA_1, ((((long long)alphaFix) << 56) >> 24) | GS_SET_ALPHA(2, 0, 2, 1, 0)); break;
        case 0: x3_gifStateAddReg(GS_ALPHA_1, ((((long long)alphaFix) << 56) >> 24) | GS_SET_ALPHA(0, 1, 2, 1, 0)); break;
        default: x3_gifStateAddReg(GS_ALPHA_1, ((((long long)alphaFix) << 56) >> 24) | GS_SET_ALPHA(0, 1, 2, 1, 0)); break;
        }
    }
    x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(2, 2, 0, GIF_STATE_WIDTH - 1, 0, GIF_STATE_HEIGHT - 1));
    x3_gifStateAddReg(GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
    x3_gifStateAddReg(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock[7] << 5, 8, GS_PRIM, 9, 9, 0, 0, 0, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, 0x31, 1));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
}

/* Draws the shown page again as a ring of sprite points around the effect centre, in two passes: the
 * outer points at the sub-window radii, then the second ring at the radius of subWindow[1] plus subWindow[3]
 * with its ratio-scaled start angle. Nothing is drawn while the ratio is 0; then the ratio is lowered by its
 * step. */
void x3_gifStateDrawRing(XglPacket *packet) {
    int trailAlpha;
    int ringAlpha;
    float angleStep;
    float angle = 0.0f;
    float cosine;
    float sine;
    u32 *cursor;
    u32 *ring;
    u32 *gifTag;
    unsigned int i;
    int outerVertexCount;
    int innerVertexCount;
    int innerSpan;
    int trailSpan;
    int outerRadius;
    int outerX;
    int outerY;
    int trailX;
    int trailY;
    int blurX;
    int blurY;

    angleStep = 6.2831855f / x3_gifStateRingCount;
    if (x3_gifStatus.ratio == 0.0f) {
        return;
    }
    if (x3_gifStatus.modeParams[0] == 0) {
        trailAlpha = x3_gifStatus.ratio * x3_gifStatus.effectAlpha;
        ringAlpha = 0;
    } else {
        ringAlpha = x3_gifStatus.ratio * x3_gifStatus.effectAlpha;
        trailAlpha = 0;
    }
    x3_gifStatus.ratio -= x3_gifStatus.ratioStep;
    outerRadius = x3_gifStatus.modeParams[1];
    trailSpan = x3_gifStatus.modeParams[2];
    innerSpan = x3_gifStatus.modeParams[3];
    if (x3_gifStatus.ratio < 0.0f) {
        x3_gifStatus.ratio = 0.0f;
    }
    x3_gifStateSetupContext(packet, 0);

    /* The outer ring: per angleStep one point at the radius outerRadius and one at outerRadius + trailSpan pulled in by
     * the blur. */
    outerVertexCount = 0;
    cursor = GIF_PACKET->vertex[0].uv;
    angle = 0.0f;
    for (i = 0; i < 2 * x3_gifStateRingCount; i += 2) {
        cosine = cosf(angle);
        sine = sinf(angle);
        outerX = cosine * outerRadius + x3_gifStatus.centerX;
        outerY = sine * outerRadius + x3_gifStatus.centerY;
        trailX = cosine * (outerRadius + trailSpan) + x3_gifStatus.centerX;
        trailY = sine * (outerRadius + trailSpan) + x3_gifStatus.centerY;
        angle += angleStep;
        outerX = outerX < 0 ? 0 : outerX;
        outerY = outerY < 0 ? 0 : outerY;
        outerX = outerX >= GIF_STATE_WIDTH ? GIF_STATE_WIDTH - 1 : outerX;
        outerY = outerY >= GIF_STATE_HEIGHT ? GIF_STATE_HEIGHT - 1 : outerY;
        cursor[0] = 0x80;
        cursor[1] = 0x80;
        cursor[2] = 0x80;
        cursor[3] = ringAlpha;
        cursor[6] = 0;
        cursor[7] = 0;
        cursor[4] = outerX << 4;
        cursor[5] = outerY << 4;
        cursor[8] = GIF_X(outerX);
        cursor[9] = GIF_Y(outerY);
        cursor[10] = x3_gifStatus.depth;
        cursor[11] = 0;
        cursor += 12;

        cursor[0] = 0x80;
        cursor[1] = 0x80;
        cursor[2] = 0x80;
        cursor[3] = trailAlpha;
        cosine *= x3_gifStatus.blur;
        blurX = trailX - (int)cosine;
        blurY = trailY - (int)(sine * x3_gifStatus.blur);
        blurY = blurY < 0 ? 0 : blurY;
        blurX = blurX < 0 ? 0 : blurX;
        blurY = blurY >= GIF_STATE_HEIGHT ? GIF_STATE_HEIGHT - 1 : blurY;
        blurX = blurX >= GIF_STATE_WIDTH ? GIF_STATE_WIDTH - 1 : blurX;
        cursor[6] = 0;
        cursor[7] = 0;
        cursor[5] = blurY << 4;
        cursor[4] = blurX << 4;
        cursor[8] = GIF_X(trailX);
        cursor[9] = GIF_Y(trailY);
        cursor[10] = x3_gifStatus.depth;
        cursor[11] = 0;
        cursor += 12;
        outerVertexCount += 2;
    }
    outerVertexCount += 2;
    i = 0;
    innerVertexCount = 0;
    gifTag = GIF_PACKET->tag;
    gifTag[0] = x3_gifRingGifTag[0] | outerVertexCount;
    gifTag[1] = x3_gifRingGifTag[1];
    gifTag[2] = x3_gifRingGifTag[2];
    gifTag[3] = x3_gifRingGifTag[3];
    /* Close the strip: the first two points again. */
    gifTag += 4;
    cursor[0] = gifTag[0];
    cursor[1] = gifTag[1];
    cursor[2] = gifTag[2];
    cursor[3] = gifTag[3];
    cursor[4] = gifTag[4];
    cursor[5] = gifTag[5];
    cursor[6] = gifTag[6];
    cursor[7] = gifTag[7];
    cursor[8] = gifTag[8];
    cursor[9] = gifTag[9];
    cursor[10] = gifTag[10];
    cursor[11] = gifTag[11];
    cursor += 12;
    gifTag += 12;
    cursor[0] = gifTag[0];
    cursor[1] = gifTag[1];
    cursor[2] = gifTag[2];
    cursor[3] = gifTag[3];
    cursor[4] = gifTag[4];
    cursor[5] = gifTag[5];
    cursor[6] = gifTag[6];
    cursor[7] = gifTag[7];
    cursor[8] = gifTag[8];
    cursor[9] = gifTag[9];
    cursor[10] = gifTag[10];
    cursor[11] = gifTag[11];
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    sceVif1PkAddDirectDataN(packet, GIF_PACKET, outerVertexCount * 3 + 1);
    sceVif1PkCloseDirectHLCode(packet);

    ring = GIF_PACKET->vertex[0].uv;
    /* Move each outer point onto its inner neighbour. */
    for (; i < 2 * x3_gifStateRingCount + 2; i += 2) {
        ring[0] = ring[12];
        ring[1] = ring[13];
        ring[2] = ring[14];
        ring[3] = ring[15];
        ring[4] = ring[16];
        ring[5] = ring[17];
        ring[6] = ring[18];
        ring[7] = ring[19];
        ring[8] = ring[20];
        ring[9] = ring[21];
        ring[10] = ring[22];
        ring[11] = ring[23];
        ring += 24;
    }

    /* The inner ring: the outer points again at the radius outerRadius + innerSpan, from the ratio-scaled start angle.
     */
    angle = angleStep * x3_gifStatus.ratio;
    ring = GIF_PACKET->vertex[0].uv;
    for (i = 0; i < 2 * x3_gifStateRingCount; i += 2) {
        int innerX;
        int innerY;

        ring += 12;
        cosine = cosf(angle);
        sine = sinf(angle);
        cosine *= outerRadius + innerSpan;
        cosine += x3_gifStatus.centerX;
        innerY = sine * (outerRadius + innerSpan) + x3_gifStatus.centerY;
        innerX = cosine;
        angle += angleStep;
        innerY = innerY < 0 ? 0 : innerY;
        innerX = innerX < 0 ? 0 : innerX;
        innerX = innerX >= GIF_STATE_WIDTH ? GIF_STATE_WIDTH - 1 : innerX;
        innerY = innerY >= GIF_STATE_HEIGHT ? GIF_STATE_HEIGHT - 1 : innerY;
        ring[3] = ringAlpha;
        ring[5] = innerY << 4;
        ring[4] = innerX << 4;
        ring[8] = GIF_X(innerX);
        ring[9] = GIF_Y(innerY);
        ring[10] = x3_gifStatus.depth;
        ring += 12;
        innerVertexCount += 2;
    }
    innerVertexCount += 2;
    gifTag = GIF_PACKET->tag;
    gifTag[0] = x3_gifRingGifTag[0] | innerVertexCount;
    gifTag[1] = x3_gifRingGifTag[1];
    gifTag[2] = x3_gifRingGifTag[2];
    gifTag[3] = x3_gifRingGifTag[3];
    gifTag += 4;
    ring[0] = gifTag[0];
    ring[1] = gifTag[1];
    ring[2] = gifTag[2];
    ring[3] = gifTag[3];
    ring[4] = gifTag[4];
    ring[5] = gifTag[5];
    ring[6] = gifTag[6];
    ring[7] = gifTag[7];
    ring[8] = gifTag[8];
    ring[9] = gifTag[9];
    ring[10] = gifTag[10];
    ring[11] = gifTag[11];
    ring += 12;
    gifTag += 12;
    ring[0] = gifTag[0];
    ring[1] = gifTag[1];
    ring[2] = gifTag[2];
    ring[3] = gifTag[3];
    ring[4] = gifTag[4];
    ring[5] = gifTag[5];
    ring[6] = gifTag[6];
    ring[7] = gifTag[7];
    ring[8] = gifTag[8];
    ring[9] = gifTag[9];
    ring[10] = gifTag[10];
    ring[11] = gifTag[11];
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    sceVif1PkAddDirectDataN(packet, GIF_PACKET, innerVertexCount * 3 + 1);
    sceVif1PkCloseDirectHLCode(packet);
}

#include "main/xgl_2.h"

XglCamera *x3_xglStudioSelectGetActiveCamera(int studio_index);
void x3_tiVu0LoadIdentityMatrix(void);
void x3_xglCurMulRotateX(float angle);
void x3_xglCurMulRotateY(float angle);
void x3_xglCurMulRotateZ(float angle);
void x3_xglCurMatrixGet(Matrix4 matrix);
void x3_xglMatrixInverse(Matrix *destination, Matrix *source);
void x3_xglVectorScale(Vector4 *destination, const Vector4 *source, float scale);
void x3_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, const Vector4 *vector);
/* The GIF tag template of the camera quad (the vertex count is or-ed in). */
extern u32 x3_gifCameraQuadTag[4];
/* Gp-relative float cell the radial blur keeps its minimum scale in. */
extern float x3_gifBlurMinScale;
/* The scaffold float cells the radial blur reads: 0.9 and 0.01. */
/* The per-edge scales of the radial blur (512 floats; the splat label ends before the table does). */
static float gifBlurScales[512];
static GifStateQword gifStatePacket[64];
/* The GIF tag template of the radial blur fan (the vertex count is or-ed in). */
extern u32 x3_gifBlurFanTag[4];

/* The fan's edge points are this far apart at least. */
#define GIF_BLUR_MIN_STEP 4

/* Draws the shown page again as a triangle fan from the effect centre to points around the screen edge, every
 * subWindow[0] pixels; each edge point samples the texture at a random scale between 0.9 and 1.0 of the ratio
 * towards the centre, so the picture blurs radially. The scales are drawn anew and the ratio lowered by its
 * step. Nothing is drawn while the ratio is 0. */
void x3_gifStateDrawRadialBlur(XglPacket *packet) {
    u32 *cursor;
    u32 *fanTag = 0;
    int scaleIndex;
    int fanVertexCount;
    int edgeSpacing;
    int edgePos;
    float edgeScale = 0.0f;

    if (x3_gifStatus.ratio == edgeScale) {
        return;
    }
    x3_gifBlurMinScale = x3_gifStatus.ratio * 0.9f;
    for (edgePos = 0; edgePos < 512; edgePos++) {
        gifBlurScales[edgePos] = (x3_xglSRand() % 10U) * 0.01f + x3_gifBlurMinScale;
    }
    scaleIndex = 0;
    fanVertexCount = 1;
    edgePos = 0;
    x3_gifStateSetupContext(packet, x3_gifStatus.effectAlpha * x3_gifStatus.ratio);
    edgeSpacing = x3_gifStatus.modeParams[0];
    if (edgeSpacing < GIF_BLUR_MIN_STEP) {
        edgeSpacing = GIF_BLUR_MIN_STEP;
    }
    cursor = GIF_PACKET->vertex[0].uv;
    cursor[0] = x3_gifStatus.centerX << 4;
    cursor[1] = x3_gifStatus.centerY << 4;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = ((x3_gifStateOriginX + x3_gifStatus.centerX) << 4) - 8;
    cursor[5] = ((x3_gifStateOriginY + x3_gifStatus.centerY) << 4) - 9;
    cursor[6] = x3_gifStatus.depth;
    cursor[7] = 0;
    cursor = GIF_PACKET->vertex[1].uv;
    do {
        edgeScale = gifBlurScales[scaleIndex++];
        cursor[0] = (x3_gifStatus.centerX + (edgePos - x3_gifStatus.centerX) * edgeScale) * 16.0f;
        cursor[1] = (x3_gifStatus.centerY + (0 - x3_gifStatus.centerY) * edgeScale) * 16.0f;
        cursor[2] = 0;
        cursor[3] = 0;
        fanVertexCount++;
        cursor[4] = ((x3_gifStateOriginX + edgePos) << 4) - 8;
        edgePos += edgeSpacing;
        cursor[5] = ((x3_gifStateOriginY + 0) << 4) - 9;
        cursor[6] = x3_gifStatus.depth;
        cursor[7] = 0;
        cursor += 8;
    } while (edgePos < GIF_STATE_WIDTH);
    for (edgePos = 0; edgePos < GIF_STATE_HEIGHT; edgePos += edgeSpacing) {
        edgeScale = gifBlurScales[scaleIndex++];
        cursor[0] = (x3_gifStatus.centerX + ((GIF_STATE_WIDTH - 1) - x3_gifStatus.centerX) * edgeScale) * 16.0f;
        cursor[1] = (x3_gifStatus.centerY + (edgePos - x3_gifStatus.centerY) * edgeScale) * 16.0f;
        cursor[2] = 0;
        cursor[3] = 0;
        fanVertexCount++;
        cursor[4] = ((x3_gifStateOriginX + (GIF_STATE_WIDTH - 1)) << 4) - 8;
        cursor[5] = ((x3_gifStateOriginY + edgePos) << 4) - 9;
        cursor[6] = x3_gifStatus.depth;
        cursor[7] = 0;
        cursor += 8;
    }
    for (edgePos = GIF_STATE_WIDTH - 1; edgePos >= 0; edgePos -= edgeSpacing) {
        edgeScale = gifBlurScales[scaleIndex++];
        cursor[0] = (x3_gifStatus.centerX + (edgePos - x3_gifStatus.centerX) * edgeScale) * 16.0f;
        cursor[1] = (x3_gifStatus.centerY + ((GIF_STATE_HEIGHT - 1) - x3_gifStatus.centerY) * edgeScale) * 16.0f;
        cursor[2] = 0;
        cursor[3] = 0;
        fanVertexCount++;
        cursor[4] = ((x3_gifStateOriginX + edgePos) << 4) - 8;
        cursor[5] = ((x3_gifStateOriginY + (GIF_STATE_HEIGHT - 1)) << 4) - 9;
        cursor[6] = x3_gifStatus.depth;
        cursor[7] = 0;
        cursor += 8;
    }
    for (edgePos = GIF_STATE_HEIGHT - 1; edgePos >= 0; edgePos -= edgeSpacing) {
        edgeScale = gifBlurScales[scaleIndex++];
        cursor[0] = (x3_gifStatus.centerX + (0 - x3_gifStatus.centerX) * edgeScale) * 16.0f;
        cursor[1] = (x3_gifStatus.centerY + (edgePos - x3_gifStatus.centerY) * edgeScale) * 16.0f;
        cursor[2] = 0;
        cursor[3] = 0;
        fanVertexCount++;
        cursor[4] = ((x3_gifStateOriginX + 0) << 4) - 8;
        cursor[5] = ((x3_gifStateOriginY + edgePos) << 4) - 9;
        cursor[6] = x3_gifStatus.depth;
        cursor[7] = 0;
        cursor += 8;
    }
    fanVertexCount++;
    fanTag = GIF_PACKET->tag;
    fanTag[0] = x3_gifBlurFanTag[0] | fanVertexCount;
    fanTag[1] = x3_gifBlurFanTag[1];
    fanTag[2] = x3_gifBlurFanTag[2];
    fanTag[3] = x3_gifBlurFanTag[3];
    /* The fan closes on its first edge point: past the tag come vertex 0 (the centre) and vertex 1, whose
     * eight words go once more to the end. */
    fanTag += 4;
    cursor[0] = fanTag[8];
    cursor[1] = fanTag[9];
    cursor[2] = fanTag[10];
    cursor[3] = fanTag[11];
    cursor[4] = fanTag[12];
    cursor[5] = fanTag[13];
    cursor[6] = fanTag[14];
    cursor[7] = fanTag[15];
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    sceVif1PkAddDirectDataN(packet, GIF_PACKET, fanVertexCount * 2 + 1);
    sceVif1PkCloseDirectHLCode(packet);
    x3_gifStatus.ratio -= x3_gifStatus.ratioStep;
    if (x3_gifStatus.ratio < 0.0f) {
        x3_gifStatus.ratio = 0.0f;
    }
}

/* Draws the shown page again as a 512x448 sprite, offset on the screen by the blur direction turned into
 * the active camera's view and scaled by the blur amount, with the effect alpha faded by the ratio; then
 * lowers the ratio by its step unless the decrease gate is set. Nothing is drawn once the ratio is down to 0. */
void x3_gifStateDrawCameraQuad(XglPacket *packet) {
    Vector4 blurVector;
    Vector4 blurOffset;
    Matrix matrix;
    int corners[4][2];
    XglCamera *camera = x3_xglStudioSelectGetActiveCamera(0);
    u32 *cursor;
    u32 *gifTag = 0;
    int shiftX;
    int shiftY;

    if (x3_gifStatus.ratio <= 0.0f) {
        return;
    }
    x3_tiVu0LoadIdentityMatrix();
    x3_xglCurMulRotateY(camera->travel.rotation.y);
    x3_xglCurMulRotateX(camera->travel.rotation.x);
    x3_xglCurMulRotateZ(camera->travel.rotation.z);
    x3_xglCurMatrixGet(matrix.rows);
    x3_xglMatrixInverse(&matrix, &matrix);
    x3_xglVectorScale(&blurVector, &x3_gifStatus.blurDirection, x3_gifStatus.blur);
    x3_xglVectorMulMat(&blurOffset, matrix.rows, &blurVector);
    shiftX = -blurOffset.x;
    shiftY = blurOffset.y;
    corners[0][0] = shiftX;
    corners[0][1] = shiftY;
    corners[1][0] = shiftX;
    corners[1][1] = shiftY;
    corners[2][0] = shiftX;
    corners[2][1] = shiftY;
    corners[3][0] = shiftX;
    corners[3][1] = shiftY;
    x3_gifStateSetupContext(packet, x3_gifStatus.ratio * x3_gifStatus.effectAlpha);
    cursor = GIF_PACKET->vertex[0].uv;
    cursor[0] = 0;
    cursor[1] = 0;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = ((x3_gifStateOriginX + corners[0][0]) << 4) - 8;
    cursor[5] = ((x3_gifStateOriginY + corners[0][1]) << 4) - 9;
    cursor[6] = x3_gifStatus.depth;
    cursor[7] = 0;
    cursor = GIF_PACKET->vertex[1].uv;
    cursor[0] = (GIF_STATE_WIDTH - 1) << 4;
    cursor[1] = 0;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = ((x3_gifStateOriginX + corners[1][0] + (GIF_STATE_WIDTH - 1)) << 4) - 8;
    cursor[5] = ((x3_gifStateOriginY + corners[1][1]) << 4) - 9;
    cursor[6] = x3_gifStatus.depth;
    cursor[7] = 0;
    cursor = GIF_PACKET->vertex[2].uv;
    cursor[0] = 0;
    cursor[1] = (GIF_STATE_HEIGHT - 1) << 4;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = ((x3_gifStateOriginX + corners[2][0]) << 4) - 8;
    cursor[5] = ((x3_gifStateOriginY + corners[2][1] + (GIF_STATE_HEIGHT - 1)) << 4) - 9;
    cursor[6] = x3_gifStatus.depth;
    cursor[7] = 0;
    cursor = GIF_PACKET->vertex[3].uv;
    cursor[0] = (GIF_STATE_WIDTH - 1) << 4;
    cursor[1] = (GIF_STATE_HEIGHT - 1) << 4;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = ((x3_gifStateOriginX + corners[3][0] + (GIF_STATE_WIDTH - 1)) << 4) - 8;
    cursor[5] = ((x3_gifStateOriginY + corners[3][1] + (GIF_STATE_HEIGHT - 1)) << 4) - 9;
    cursor[6] = x3_gifStatus.depth;
    cursor[7] = 0;
    gifTag = GIF_PACKET->tag;
    gifTag[0] = x3_gifCameraQuadTag[0] | 4;
    gifTag[1] = x3_gifCameraQuadTag[1];
    gifTag[2] = x3_gifCameraQuadTag[2];
    gifTag[3] = x3_gifCameraQuadTag[3];
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    sceVif1PkAddDirectDataN(packet, GIF_PACKET, 9);
    sceVif1PkCloseDirectHLCode(packet);
    if (x3_gifStatus.decreaseGate == 0) {
        x3_gifStatus.ratio -= x3_gifStatus.ratioStep;
    }
}

/* Draws the shown page as a grid of vertices whose texture coordinates are shifted by a random amount scaled by
 * the ratio (never on the left column or the top row): the first pass builds a strip of the first two rows,
 * every later row copies the lower vertex of the strip above and adds a new one, each strip sent as its own
 * packet. The ratio is then lowered by its step and clamped at 0. The cursor walks the scratchpad packet
 * eight words (one vertex) at a time; the second vertex of the first pass tests the left column through a
 * flag, which the original keeps as a separate compare. */
void x3_gifStateDrawJitterGrid(XglPacket *packet) {
    u32 *cursor;
    int gridX;
    int gridY;
    int stripVertexCount = 0;
    int jitter;
    int leftColumn;
    u32 *tag = 0;
    u32 *rowTag = 0;

    if (x3_gifStatus.ratio != 0.0f) {
        gridY = 0;
        gridX = gridY;
        stripVertexCount = gridX;
        cursor = GIF_PACKET->vertex[0].uv;
        x3_gifStateSetupContext(packet, x3_gifStatus.effectAlpha * x3_gifStatus.ratio);
        if (x3_gifStatus.blur == 0) {
            x3_gifStatus.blur = 1;
        }
        do {
            if (gridX == 0) {
                jitter = 0;
            } else {
                jitter = (int)((float)(x3_xglSRand() % x3_gifStatus.blur) * x3_gifStatus.ratio);
            }
            cursor[0] = (gridX + jitter) << 4;
            cursor[1] = gridY << 4;
            cursor[2] = 0;
            cursor[3] = 0;
            cursor[4] = ((x3_gifStateOriginX + gridX) << 4) - 8;
            cursor[5] = ((x3_gifStateOriginY + gridY) << 4) - 9;
            cursor[6] = x3_gifStatus.depth;
            cursor[7] = 0;
            stripVertexCount++;
            cursor += 8;
            gridY += x3_gifStateGridStep;
            leftColumn = gridX == 0;
            if (leftColumn) {
                jitter = gridX;
            } else {
                jitter = (int)((float)(x3_xglSRand() % x3_gifStatus.blur) * x3_gifStatus.ratio);
            }
            cursor[0] = (gridX + jitter) << 4;
            cursor[1] = gridY << 4;
            cursor[2] = 0;
            cursor[3] = 0;
            cursor[4] = ((x3_gifStateOriginX + gridX) << 4) - 8;
            cursor[5] = ((x3_gifStateOriginY + gridY) << 4) - 9;
            cursor[6] = x3_gifStatus.depth;
            cursor[7] = 0;
            stripVertexCount++;
            cursor += 8;
            gridY -= x3_gifStateGridStep;
            gridX += x3_gifStateGridStep;
        } while (gridX < GIF_STATE_WIDTH);
        tag = GIF_PACKET->tag;
        tag[0] = x3_gifGridFirstRowTag[0] | stripVertexCount;
        tag[1] = x3_gifGridFirstRowTag[1];
        tag[2] = x3_gifGridFirstRowTag[2];
        tag[3] = x3_gifGridFirstRowTag[3];
        sceVif1PkCnt(packet, 0);
        sceVif1PkOpenDirectHLCode(packet, 0);
        sceVif1PkAddDirectDataN(packet, GIF_PACKET, stripVertexCount * 2 + 1);
        sceVif1PkCloseDirectHLCode(packet);

        for (gridY += x3_gifStateGridStep; gridY < GIF_STATE_HEIGHT; gridY += x3_gifStateGridStep) {
            gridX = 0;
            stripVertexCount = 0;
            cursor = GIF_PACKET->vertex[0].uv;
            do {
                cursor[0] = cursor[8];
                cursor[1] = cursor[9];
                cursor[2] = cursor[10];
                cursor[3] = cursor[11];
                cursor[4] = cursor[12];
                cursor[5] = cursor[13];
                cursor[6] = cursor[14];
                cursor[7] = cursor[15];
                stripVertexCount++;
                cursor += 8;
                gridY += x3_gifStateGridStep;
                if (gridX == 0) {
                    jitter = 0;
                } else {
                    jitter = (int)((float)(x3_xglSRand() % x3_gifStatus.blur) * x3_gifStatus.ratio);
                }
                cursor[0] = (gridX + jitter) << 4;
                if (gridY == 0) {
                    jitter = 0;
                } else {
                    jitter = (int)((float)(x3_xglSRand() % x3_gifStatus.blur) * x3_gifStatus.ratio);
                }
                cursor[1] = (gridY + jitter) << 4;
                cursor[2] = 0;
                cursor[3] = 0;
                cursor[4] = ((x3_gifStateOriginX + gridX) << 4) - 8;
                cursor[5] = ((x3_gifStateOriginY + gridY) << 4) - 9;
                cursor[6] = x3_gifStatus.depth;
                cursor[7] = 0;
                stripVertexCount++;
                cursor += 8;
                gridX += x3_gifStateGridStep;
                gridY -= x3_gifStateGridStep;
            } while (gridX < GIF_STATE_WIDTH);
            rowTag = GIF_PACKET->tag;
            rowTag[0] = x3_gifGridRowTag[0] | stripVertexCount;
            rowTag[1] = x3_gifGridRowTag[1];
            rowTag[2] = x3_gifGridRowTag[2];
            rowTag[3] = x3_gifGridRowTag[3];
            sceVif1PkCnt(packet, 0);
            sceVif1PkOpenDirectHLCode(packet, 0);
            sceVif1PkAddDirectDataN(packet, GIF_PACKET, stripVertexCount * 2 + 1);
            sceVif1PkCloseDirectHLCode(packet);
        }
        x3_gifStatus.ratio -= x3_gifStatus.ratioStep;
        if (x3_gifStatus.ratio < 0.0f) {
            x3_gifStatus.ratio = 0.0f;
        }
    }
}

/* Draws the shown page again as a 512x448 sprite whose corners move by the sub-window offsets scaled by
 * the ratio, with the effect alpha faded by the ratio; then lowers the ratio by its step. Nothing is
 * drawn once the ratio is down to 0. */
void x3_gifStateDrawFadeQuad(XglPacket *packet) {
    u32 *cursor;
    u32 *gifTag = 0;
    int vertexCount;

    if (x3_gifStatus.ratio <= 0.0f) {
        return;
    }
    x3_gifStateSetupContext(packet, x3_gifStatus.ratio * x3_gifStatus.effectAlpha);
    cursor = GIF_PACKET->vertex[0].uv;
    vertexCount = 0;
    cursor[0] = 0;
    cursor[1] = 0;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = (x3_gifStateOriginX + x3_gifStatus.modeParams[0] * x3_gifStatus.ratio) * 16.0f - 8.0f;
    cursor[5] = (x3_gifStateOriginY + x3_gifStatus.modeParams[1] * x3_gifStatus.ratio) * 16.0f - 9.0f;
    cursor[6] = x3_gifStatus.depth;
    cursor[7] = 0;
    cursor += 8;
    vertexCount++;
    cursor[0] = (GIF_STATE_WIDTH - 1) << 4;
    cursor[1] = 0;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = (x3_gifStateOriginX + (GIF_STATE_WIDTH - 1) + x3_gifStatus.modeParams[0] * x3_gifStatus.ratio) * 16.0f - 8.0f;
    cursor[5] = (x3_gifStateOriginY + x3_gifStatus.modeParams[1] * x3_gifStatus.ratio) * 16.0f - 9.0f;
    cursor[6] = x3_gifStatus.depth;
    cursor[7] = 0;
    cursor += 8;
    vertexCount++;
    cursor[0] = 0;
    cursor[1] = (GIF_STATE_HEIGHT - 1) << 4;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = (x3_gifStateOriginX + x3_gifStatus.modeParams[2] * x3_gifStatus.ratio) * 16.0f - 8.0f;
    cursor[5] = (x3_gifStateOriginY + (GIF_STATE_HEIGHT - 1) + x3_gifStatus.modeParams[3] * x3_gifStatus.ratio) * 16.0f - 9.0f;
    cursor[6] = x3_gifStatus.depth;
    cursor[7] = 0;
    cursor += 8;
    vertexCount++;
    cursor[0] = (GIF_STATE_WIDTH - 1) << 4;
    cursor[1] = (GIF_STATE_HEIGHT - 1) << 4;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = (x3_gifStateOriginX + (GIF_STATE_WIDTH - 1) + x3_gifStatus.modeParams[2] * x3_gifStatus.ratio) * 16.0f - 8.0f;
    cursor[5] = (x3_gifStateOriginY + (GIF_STATE_HEIGHT - 1) + x3_gifStatus.modeParams[3] * x3_gifStatus.ratio) * 16.0f - 9.0f;
    cursor[6] = x3_gifStatus.depth;
    cursor[7] = 0;
    vertexCount++;
    gifTag = GIF_PACKET->tag;
    gifTag[0] = x3_gifFadeQuadTag[0] | vertexCount;
    gifTag[1] = x3_gifFadeQuadTag[1];
    gifTag[2] = x3_gifFadeQuadTag[2];
    gifTag[3] = x3_gifFadeQuadTag[3];
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    sceVif1PkAddDirectDataN(packet, gifTag, vertexCount * 2 + 1);
    sceVif1PkCloseDirectHLCode(packet);
    x3_gifStatus.ratio -= x3_gifStatus.ratioStep;
}

/* Draw routine of effect mode 5 (the last entry of gifStateEffectDraws): draws nothing. */
void x3_gifStateDrawNone(XglPacket *packet) {}

/* Three small-data words the timing setters below write (no config name yet: splat names): the echo pattern
 * (switch of gifStateDrawEchoBlur), the numerator of its alpha (alpha = gifStateEchoAlphaBase / gifStateEchoPassCount)
 * and the pass count. */
extern int x3_gifStateEchoPattern;
extern int x3_gifStateEchoAlphaBase;
extern int x3_gifStateEchoPassCount;

/* Restores the echo timings to their defaults: pattern 0, alpha base 90, pass count 6. */
void x3_gifStateResetTimings(void) {
    x3_gifStateEchoAlphaBase = 90;
    x3_gifStateEchoPassCount = 6;
    x3_gifStateEchoPattern = 0;
}

/* Sets the echo pattern and alpha base; a pass count of zero or less becomes 1. */
void x3_gifStateSetTimings(int echoPattern, int echoAlphaBase, int echoPassCount) {
    x3_gifStateEchoPattern = echoPattern;
    x3_gifStateEchoAlphaBase = echoAlphaBase;
    if (echoPassCount <= 0) {
        x3_gifStateEchoPassCount = 1;
    } else {
        x3_gifStateEchoPassCount = echoPassCount;
    }
}

/* Queues the quad the shown page is drawn as: the setup registers, the texture of the display page, and four
 * vertices at the origin of the page and its half-size corner, sent as one transfer. */
void x3_gifStateDrawQuad(XglPacket *packet, unsigned int width, unsigned int height, int offsetX, int offsetY, int alpha) {
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(2, 2, 100, width + 99, 100, height + 99));
    x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(alpha));
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_GLOW_SOURCE));
    x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_WORK));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(offsetX * 16 + 1600, offsetY * 16 + 1600));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV((width + offsetX) * 16 + 1600, (height + offsetY) * 16 + 1600));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(128), GIF_Y(112), 0));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
}

/* Queues the shown page as one quad like gifStateDrawQuad, its texture window one texel wider and the far texel
 * corner moved back by the offset instead of forward. */
void x3_gifStateDrawPageQuadInset(XglPacket *packet, unsigned int width, unsigned int height, int offsetX, int offsetY,
                               int alpha) {
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(2, 2, 100, width + 100, 100, height + 100));
    x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(alpha));
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_GLOW_SOURCE));
    x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_WORK));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(offsetX * 16 + 1600, offsetY * 16 + 1600));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV((width - offsetX) * 16 + 1600, (height - offsetY) * 16 + 1600));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(GIF_QUARTER_WIDTH), GIF_Y(GIF_QUARTER_HEIGHT), 0));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
}

/* Copies the other page back at full size: black border strips below and right of the width x height area,
 * then the 128x112 page as one textured sprite. */
void x3_gifStateRestorePageBorder(XglPacket *packet, int width, int height) {
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(2, 2, 0, GIF_QUARTER_WIDTH, 0, GIF_QUARTER_HEIGHT));
    x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(0x80));
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_WORK));
    x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_GLOW_SOURCE));
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_BLACK);
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(100), GIF_Y(height + 95), 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(width + 105), GIF_Y(height + 105), 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(width + 105), GIF_Y(100), 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(width + 105), GIF_Y(height + 105), 0));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(100), GIF_Y(100), 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(GIF_QUARTER_WIDTH * 16, GIF_QUARTER_HEIGHT * 16));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(width + 100), GIF_Y(height + 100), 0));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
}

/* Two more small-data words of the echo blur (no config name yet: splat names): the offset step of one echo
 * pass and the divisor of the darkening alpha (the darkening quad uses 40 / divisor). */
extern int x3_gifStateEchoOffsetStep;
extern int x3_gifStateEchoDarkenDivisor;

/* Echo blur of the camera window: copies the window shrunk into the 256x224 corner of another page, darkens it,
 * then draws the copy over itself in four shifted directions per pass with offsets growing every pass (the
 * pattern is picked by gifStateEchoPattern, the pass count is gifStateEchoPassCount), shrinking the copy between
 * passes, and finally stretches the result back over the window. */
void x3_gifStateDrawEchoBlur(XglPacket *packet) {
    int echoAlpha = 15;
    int fullWidth;
    int fullHeight;
    XglCamera *camera = x3_xglStudioSelectGetActiveCamera(0);
    /* One counter (kept as one variable): the strip column of the first copy, then the echo pass number. */
    int stripOrPass;
    int echoWidth;
    int echoHeight;

    if (x3_gifStateEchoPattern != 0) {
        echoAlpha = x3_gifStateEchoAlphaBase / x3_gifStateEchoPassCount;
    }
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_SCISSOR_1, GS_SET_SCISSOR(camera->screen.window.vector.x, camera->screen.window.vector.z,
                                                camera->screen.window.vector.y, camera->screen.window.vector.w));
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(1, 1, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, 0x31, 1));
    x3_gifStateAddReg(GS_FBA_1, 1);
    x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(0x80));
    x3_gifStateAddReg(GS_TEX1_1, GS_SET_TEX1(0, 0, 0, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_SCREEN));
    x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_WORK));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    for (stripOrPass = 0; stripOrPass < GIF_STATE_WIDTH; stripOrPass += 64) {
        x3_gifStateAddReg(GS_UV, GS_SET_UV(stripOrPass * 16, camera->screen.window.vector.y * 16.0f));
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(stripOrPass), GIF_Y(camera->screen.window.vector.y), 0));
        x3_gifStateAddReg(GS_UV, GS_SET_UV((stripOrPass + 64) * 16, camera->screen.window.vector.w * 16.0f));
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(stripOrPass + 64), GIF_Y(camera->screen.window.vector.w), 0));
    }
    x3_gifStateAddReg(GS_SCISSOR_1, GS_SET_SCISSOR(0, GIF_STATE_WIDTH, 0, GIF_STATE_HEIGHT));
    x3_gifStateAddReg(GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    fullWidth = (camera->screen.window.vector.z - camera->screen.window.vector.x) / GIF_STATE_WIDTH * 256.0f;
    fullHeight = (camera->screen.window.vector.w - camera->screen.window.vector.y) * (1.0f / GIF_STATE_HEIGHT) * 224.0f;
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(0x80));
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_GLOW_SOURCE));
    x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_WORK));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(camera->screen.window.vector.x * 16.0f, camera->screen.window.vector.y * 16.0f));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(camera->screen.window.vector.z * 16.0f, camera->screen.window.vector.w * 16.0f));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(fullWidth), GIF_Y(fullHeight), 0));
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_WORK));
    x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_GLOW_SOURCE));
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_BLACK);
    /* The original takes the echoWidth for both coordinates of these border strips. */
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(100), GIF_Y(fullWidth + 99), 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(fullWidth + 101), GIF_Y(fullWidth + 101), 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(fullWidth + 99), GIF_Y(100), 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(fullWidth + 101), GIF_Y(fullWidth + 101), 0));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(100), GIF_Y(100), 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(fullWidth * 16, fullHeight * 16));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(fullWidth + 100), GIF_Y(fullHeight + 100), 0));
    x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(echoAlpha));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(40 / x3_gifStateEchoDarkenDivisor));
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_GLOW_SOURCE));
    x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_WORK));
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_BLACK);
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(129), GIF_Y(113), 0));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    echoWidth = fullWidth;
    echoHeight = fullHeight;
    switch (x3_gifStateEchoPattern) {
    case 0:
        for (stripOrPass = 1; stripOrPass < 6; stripOrPass++) {
            int passScale = stripOrPass / 2;

            if (passScale == 0) {
                passScale = 1;
            }
            if (stripOrPass >= 3) {
                x3_gifStateDrawQuad(packet, echoWidth, echoHeight, x3_gifStateEchoOffsetStep * passScale, 0, echoAlpha);
                x3_gifStateDrawQuad(packet, echoWidth, echoHeight, -x3_gifStateEchoOffsetStep * passScale, 0, echoAlpha);
                x3_gifStateDrawQuad(packet, echoWidth, echoHeight, 0, x3_gifStateEchoOffsetStep * passScale, echoAlpha);
                x3_gifStateDrawQuad(packet, echoWidth, echoHeight, 0, -x3_gifStateEchoOffsetStep * passScale, echoAlpha);
            }
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, x3_gifStateEchoOffsetStep * passScale,
                             x3_gifStateEchoOffsetStep * passScale, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, -x3_gifStateEchoOffsetStep * passScale,
                             x3_gifStateEchoOffsetStep * passScale, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, x3_gifStateEchoOffsetStep * passScale,
                             -x3_gifStateEchoOffsetStep * passScale, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, -x3_gifStateEchoOffsetStep * passScale,
                             -x3_gifStateEchoOffsetStep * passScale, echoAlpha);
            echoWidth = fullWidth / stripOrPass;
            if (echoWidth < 64) {
                echoWidth = 64;
            }
            echoHeight = fullHeight / stripOrPass;
            if (echoHeight < 56) {
                echoHeight = 56;
            }
            if (stripOrPass + 1 < 6) {
                x3_gifStateRestorePageBorder(packet, echoWidth, echoHeight);
            }
        }
        break;
    case 1:
        for (stripOrPass = 1; stripOrPass < x3_gifStateEchoPassCount; stripOrPass++) {
            int passScale = stripOrPass / 2;

            if (passScale == 0) {
                passScale = 1;
            }
            if (stripOrPass >= 3) {
                x3_gifStateDrawQuad(packet, echoWidth, echoHeight, x3_gifStateEchoOffsetStep * passScale, 0, echoAlpha);
                x3_gifStateDrawQuad(packet, echoWidth, echoHeight, -x3_gifStateEchoOffsetStep * passScale, 0, echoAlpha);
                x3_gifStateDrawQuad(packet, echoWidth, echoHeight, 0, x3_gifStateEchoOffsetStep * passScale, echoAlpha);
                x3_gifStateDrawQuad(packet, echoWidth, echoHeight, 0, -x3_gifStateEchoOffsetStep * passScale, echoAlpha);
            }
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, x3_gifStateEchoOffsetStep * passScale,
                             x3_gifStateEchoOffsetStep * passScale, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, -x3_gifStateEchoOffsetStep * passScale,
                             x3_gifStateEchoOffsetStep * passScale, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, x3_gifStateEchoOffsetStep * passScale,
                             -x3_gifStateEchoOffsetStep * passScale, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, -x3_gifStateEchoOffsetStep * passScale,
                             -x3_gifStateEchoOffsetStep * passScale, echoAlpha);
            echoWidth = fullWidth / stripOrPass;
            if (echoWidth < 64) {
                echoWidth = 64;
            }
            echoHeight = fullHeight / stripOrPass;
            if (echoHeight < 56) {
                echoHeight = 56;
            }
            if (stripOrPass + 1 < x3_gifStateEchoPassCount) {
                x3_gifStateRestorePageBorder(packet, echoWidth, echoHeight);
            }
        }
        break;
    case 2:
        for (stripOrPass = 1; stripOrPass < x3_gifStateEchoPassCount; stripOrPass++) {
            int passScale = stripOrPass / 2;

            if (passScale == 0) {
                passScale = 1;
            }
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, x3_gifStateEchoOffsetStep * passScale,
                             x3_gifStateEchoOffsetStep * passScale, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, -x3_gifStateEchoOffsetStep * passScale,
                             x3_gifStateEchoOffsetStep * passScale, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, x3_gifStateEchoOffsetStep * passScale,
                             -x3_gifStateEchoOffsetStep * passScale, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, -x3_gifStateEchoOffsetStep * passScale,
                             -x3_gifStateEchoOffsetStep * passScale, echoAlpha);
            echoWidth = fullWidth / stripOrPass;
            if (echoWidth < 64) {
                echoWidth = 64;
            }
            echoHeight = fullHeight / stripOrPass;
            if (echoHeight < 56) {
                echoHeight = 56;
            }
            if (stripOrPass + 1 < x3_gifStateEchoPassCount) {
                x3_gifStateRestorePageBorder(packet, echoWidth, echoHeight);
            }
        }
        break;
    case 3:
        for (stripOrPass = 1; stripOrPass < x3_gifStateEchoPassCount; stripOrPass++) {
            int passScale = stripOrPass / 2;

            if (passScale == 0) {
                passScale = 1;
            }
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, x3_gifStateEchoOffsetStep * passScale, 0, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, -x3_gifStateEchoOffsetStep * passScale, 0, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, x3_gifStateEchoOffsetStep * passScale, 0, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, -x3_gifStateEchoOffsetStep * passScale, 0, echoAlpha);
            echoWidth = fullWidth / stripOrPass;
            if (echoWidth < 64) {
                echoWidth = 64;
            }
            echoHeight = fullHeight / stripOrPass;
            if (echoHeight < 56) {
                echoHeight = 56;
            }
            if (stripOrPass + 1 < x3_gifStateEchoPassCount) {
                x3_gifStateRestorePageBorder(packet, echoWidth, echoHeight);
            }
        }
        break;
    case 4:
        for (stripOrPass = 1; stripOrPass < x3_gifStateEchoPassCount; stripOrPass++) {
            int passScale = stripOrPass / 2;

            if (passScale == 0) {
                passScale = 1;
            }
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, 0, x3_gifStateEchoOffsetStep * passScale, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, 0, -x3_gifStateEchoOffsetStep * passScale, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, 0, x3_gifStateEchoOffsetStep * passScale, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, 0, -x3_gifStateEchoOffsetStep * passScale, echoAlpha);
            echoWidth = fullWidth / stripOrPass;
            if (echoWidth < 64) {
                echoWidth = 64;
            }
            echoHeight = fullHeight / stripOrPass;
            if (echoHeight < 56) {
                echoHeight = 56;
            }
            if (stripOrPass + 1 < x3_gifStateEchoPassCount) {
                x3_gifStateRestorePageBorder(packet, echoWidth, echoHeight);
            }
        }
        break;
    case 5:
        for (stripOrPass = 1; stripOrPass < x3_gifStateEchoPassCount; stripOrPass++) {
            int passScale = stripOrPass / 2;

            if (passScale == 0) {
                passScale = 1;
            }
            x3_gifStateDrawPageQuadInset(packet, echoWidth, echoHeight, x3_gifStateEchoOffsetStep * passScale,
                                      x3_gifStateEchoOffsetStep * passScale, 2.0f * echoAlpha);
            x3_gifStateDrawPageQuadInset(packet, echoWidth, echoHeight, x3_gifStateEchoOffsetStep * passScale,
                                      x3_gifStateEchoOffsetStep * passScale, 2.0f * echoAlpha);
            echoWidth = fullWidth / stripOrPass;
            if (echoWidth < 128) {
                echoWidth = 128;
            }
            echoHeight = fullHeight / stripOrPass;
            if (echoHeight < 112) {
                echoHeight = 112;
            }
            if (stripOrPass + 1 < x3_gifStateEchoPassCount) {
                x3_gifStateRestorePageBorder(packet, echoWidth, echoHeight);
            }
        }
        break;
    }

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_SCISSOR_1, GS_SET_SCISSOR(camera->screen.window.vector.x, camera->screen.window.vector.z,
                                                camera->screen.window.vector.y, camera->screen.window.vector.w));
    x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(2, 2, 0, GIF_QUARTER_WIDTH, 0, GIF_QUARTER_HEIGHT));
    x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(0x80));
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_SCREEN));
    x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_GLOW_SOURCE));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x3_gifStateAddReg(GS_XYZF2,
                   GS_SET_XYZ(GIF_X(camera->screen.window.vector.x), GIF_Y(camera->screen.window.vector.y), 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(GIF_QUARTER_WIDTH * 16, GIF_QUARTER_HEIGHT * 16));
    x3_gifStateAddReg(GS_XYZF2,
                   GS_SET_XYZ(GIF_X(camera->screen.window.vector.z), GIF_Y(camera->screen.window.vector.w), 0));
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_SCREEN));
    x3_gifStateAddReg(GS_SCISSOR_1, GS_SET_SCISSOR(0, GIF_STATE_WIDTH, 0, GIF_STATE_HEIGHT));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
}

/*
 * A depth of field (not a fade), in five GIF direct packets: the screen is copied into the work page at half size, a
 * black quad is drawn at the far depth and a white quad at depth = ratio * 0xFFFFFF, the work page is blended back onto
 * the screen where the alpha MSB is still 0, and the last packet restores the screen frame.
 */
void x3_gifStateDrawDepthFade(XglPacket *packet, float ratio) {
    u32 depth = ratio * 16777215.0f;

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(1, 1, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, 0x31, 1));
    x3_gifStateAddReg(GS_FBA_1, 0);
    x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(0x80));
    x3_gifStateAddReg(GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_WORK));
    x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_SCREEN));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(GIF_STATE_WIDTH << 4, GIF_STATE_HEIGHT << 4));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(256), GIF_Y(224), 0));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, 0x31, 1));
    x3_gifStateAddReg(GS_FBA_1, 0);
    x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(GIF_PAGE_SCREEN, 8, GS_PRIM, 0xFFFFFF));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_BLACK);
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0xFFFFFF));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(GIF_STATE_WIDTH), GIF_Y(GIF_STATE_HEIGHT), 0xFFFFFF));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_FBA_1, 1);
    x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
    x3_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, 0x31, 1));
    x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(GIF_PAGE_SCREEN, 8, GS_PRIM, 0xFFFFFF));
    x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0xFF, 0xFF, 0xFF, 0xFF, 0x3F800000));
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), depth));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(GIF_STATE_WIDTH), GIF_Y(GIF_STATE_HEIGHT), depth));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 1, 0, 1, 1));
    x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, 0x80));
    x3_gifStateAddReg(GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_SCREEN));
    x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_WORK));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(256 << 4, 224 << 4));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(GIF_STATE_WIDTH), GIF_Y(GIF_STATE_HEIGHT), 0));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_SCREEN));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
}

/*
 * Glow copy in passCount passes: pass p shrinks the glow source into the work page at 1/(p + 2) of the
 * state size and copies it back, then one blended copy at depth = ratio * 0xFFFFFF closes the sequence.
 */
void x3_gifStateDrawGlowPasses(XglPacket *packet, int passCount, float ratio) {
    u32 depth = ratio * 16777215.0f;
    int pass;

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_CLAMP_1, 0);
    x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    x3_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, 0x31, 1));
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_GLOW_SOURCE));
    x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_SCREEN));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(GIF_STATE_WIDTH << 4, GIF_STATE_HEIGHT << 4));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(256), GIF_Y(224), 0));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    for (pass = 1; pass <= passCount; pass++) {
        int divisor = pass + 2;
        int width = GIF_STATE_WIDTH / divisor;
        int height = GIF_STATE_HEIGHT / divisor;

        sceVif1PkCnt(packet, 0);
        sceVif1PkOpenDirectHLCode(packet, 0);
        x3_gifStateReset();
        x3_gifStateAddReg(GS_TEXFLUSH, 0);
        x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_WORK));
        x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_GLOW_SOURCE));
        x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
        x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
        x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0));
        x3_gifStateAddReg(GS_UV, GS_SET_UV(256 << 4, 224 << 4));
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(width), GIF_Y(height), 0));
        x3_gifStateFlush();
        sceVif1PkCloseDirectHLCode(packet);

        sceVif1PkCnt(packet, 0);
        sceVif1PkOpenDirectHLCode(packet, 0);
        x3_gifStateReset();
        x3_gifStateAddReg(GS_TEXFLUSH, 0);
        x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_GLOW_SOURCE));
        x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_WORK));
        x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
        x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
        x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0));
        x3_gifStateAddReg(GS_UV, GS_SET_UV(width << 4, height << 4));
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(256), GIF_Y(224), 0));
        x3_gifStateFlush();
        sceVif1PkCloseDirectHLCode(packet);
    }

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
    x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, 0x40));
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_SCREEN));
    x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_GLOW_SOURCE));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), depth));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(256 << 4, 224 << 4));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(GIF_STATE_WIDTH), GIF_Y(GIF_STATE_HEIGHT), depth));
    x3_gifStateFlush();
    /* kept: the do-while(0) around the last close decides the emitted order (removing it is NOTSTRICT). */
    do {
        sceVif1PkCloseDirectHLCode(packet);
    } while (0);
}

/* Offset step of the copies drawn by gifStateDrawCustomEchoBlur (no config name yet: splat name). */
extern int x3_gifStateEchoPassOffsetStep;

/* Echo blur of the camera window with explicit parameters (the counterpart of gifStateDrawEchoBlur): shrinks the window
 * into the corner of another page, darkens it, then draws the copy over itself echoPassCount - 1 times with
 * offsets growing by gifStateEchoPassOffsetStep per pass (the shifts picked by echoPattern), shrinking it again after
 * every pass, and finally stretches the result back over the window. */
void x3_gifStateDrawCustomEchoBlur(XglPacket *packet, int echoPattern, int echoAlpha, int echoPassCount) {
    XglCamera *camera = x3_xglStudioSelectGetActiveCamera(0);
    int fullWidth = (camera->screen.window.vector.z - camera->screen.window.vector.x) / GIF_STATE_WIDTH * 256.0f;
    int fullHeight =
        (camera->screen.window.vector.w - camera->screen.window.vector.y) * (1.0f / GIF_STATE_HEIGHT) * 224.0f;
    int echoWidth;
    int echoHeight;
    int passIndex;

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(1, 1, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(0x80));
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_GLOW_SOURCE));
    x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_SCREEN));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(camera->screen.window.vector.x * 16.0f, camera->screen.window.vector.y * 16.0f));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(camera->screen.window.vector.z * 16.0f, camera->screen.window.vector.w * 16.0f));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(fullWidth), GIF_Y(fullHeight), 0));
    x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(echoAlpha));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(40 / x3_gifStateEchoDarkenDivisor));
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_WORK));
    x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_GLOW_SOURCE));
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_BLACK);
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(148), GIF_Y(132), 0));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    echoWidth = fullWidth;
    echoHeight = fullHeight;
    switch (echoPattern) {
    case 0:
        for (passIndex = 1; passIndex < echoPassCount; passIndex++) {
            if (passIndex >= 3) {
                x3_gifStateDrawQuad(packet, echoWidth, echoHeight, x3_gifStateEchoPassOffsetStep * passIndex, 0, echoAlpha);
                x3_gifStateDrawQuad(packet, echoWidth, echoHeight, -x3_gifStateEchoPassOffsetStep * passIndex, 0, echoAlpha);
                x3_gifStateDrawQuad(packet, echoWidth, echoHeight, 0, x3_gifStateEchoPassOffsetStep * passIndex, echoAlpha);
                x3_gifStateDrawQuad(packet, echoWidth, echoHeight, 0, -x3_gifStateEchoPassOffsetStep * passIndex, echoAlpha);
            }
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, x3_gifStateEchoPassOffsetStep * passIndex,
                             x3_gifStateEchoPassOffsetStep * passIndex, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, -x3_gifStateEchoPassOffsetStep * passIndex,
                             x3_gifStateEchoPassOffsetStep * passIndex, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, x3_gifStateEchoPassOffsetStep * passIndex,
                             -x3_gifStateEchoPassOffsetStep * passIndex, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, -x3_gifStateEchoPassOffsetStep * passIndex,
                             -x3_gifStateEchoPassOffsetStep * passIndex, echoAlpha);
            echoWidth = fullWidth / passIndex;
            if (echoWidth < 64) {
                echoWidth = 64;
            }
            echoHeight = fullHeight / passIndex;
            if (echoHeight < 56) {
                echoHeight = 56;
            }
            sceVif1PkCnt(packet, 0);
            sceVif1PkOpenDirectHLCode(packet, 0);
            x3_gifStateReset();
            x3_gifStateAddReg(GS_TEXFLUSH, 0);
            x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(0x80));
            x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_GLOW_SOURCE));
            x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_WORK));
            x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
            x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
            x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
            x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0));
            x3_gifStateAddReg(GS_UV, GS_SET_UV(GIF_QUARTER_WIDTH * 16, GIF_QUARTER_HEIGHT * 16));
            x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(echoWidth), GIF_Y(echoHeight), 0));
            x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(echoAlpha));
            x3_gifStateFlush();
            sceVif1PkCloseDirectHLCode(packet);
        }
        break;
    case 1:
        for (passIndex = 1; passIndex < echoPassCount; passIndex++) {
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, x3_gifStateEchoPassOffsetStep * passIndex,
                             x3_gifStateEchoPassOffsetStep * passIndex, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, -x3_gifStateEchoPassOffsetStep * passIndex,
                             x3_gifStateEchoPassOffsetStep * passIndex, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, x3_gifStateEchoPassOffsetStep * passIndex,
                             -x3_gifStateEchoPassOffsetStep * passIndex, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, -x3_gifStateEchoPassOffsetStep * passIndex,
                             -x3_gifStateEchoPassOffsetStep * passIndex, echoAlpha);
            echoWidth = fullWidth / passIndex;
            if (echoWidth < 64) {
                echoWidth = 64;
            }
            echoHeight = fullHeight / passIndex;
            if (echoHeight < 56) {
                echoHeight = 56;
            }
            sceVif1PkCnt(packet, 0);
            sceVif1PkOpenDirectHLCode(packet, 0);
            x3_gifStateReset();
            x3_gifStateAddReg(GS_TEXFLUSH, 0);
            x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(0x80));
            x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_GLOW_SOURCE));
            x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_WORK));
            x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
            x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
            x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
            x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0));
            x3_gifStateAddReg(GS_UV, GS_SET_UV(GIF_QUARTER_WIDTH * 16, GIF_QUARTER_HEIGHT * 16));
            x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(echoWidth), GIF_Y(echoHeight), 0));
            x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(echoAlpha));
            x3_gifStateFlush();
            sceVif1PkCloseDirectHLCode(packet);
        }
        break;
    case 2:
        for (passIndex = 1; passIndex < echoPassCount; passIndex++) {
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, x3_gifStateEchoPassOffsetStep * passIndex, 0, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, -x3_gifStateEchoPassOffsetStep * passIndex, 0, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, x3_gifStateEchoPassOffsetStep * passIndex, 0, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, -x3_gifStateEchoPassOffsetStep * passIndex, 0, echoAlpha);
            echoWidth = fullWidth / passIndex;
            if (echoWidth < 64) {
                echoWidth = 64;
            }
            echoHeight = fullHeight / passIndex;
            if (echoHeight < 56) {
                echoHeight = 56;
            }
            sceVif1PkCnt(packet, 0);
            sceVif1PkOpenDirectHLCode(packet, 0);
            x3_gifStateReset();
            x3_gifStateAddReg(GS_TEXFLUSH, 0);
            x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(0x80));
            x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_GLOW_SOURCE));
            x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_WORK));
            x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
            x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
            x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
            x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0));
            x3_gifStateAddReg(GS_UV, GS_SET_UV(GIF_QUARTER_WIDTH * 16, GIF_QUARTER_HEIGHT * 16));
            x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(echoWidth), GIF_Y(echoHeight), 0));
            x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(echoAlpha));
            x3_gifStateFlush();
            sceVif1PkCloseDirectHLCode(packet);
        }
        break;
    case 3:
        for (passIndex = 1; passIndex < echoPassCount; passIndex++) {
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, 0, x3_gifStateEchoPassOffsetStep * passIndex, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, 0, -x3_gifStateEchoPassOffsetStep * passIndex, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, 0, x3_gifStateEchoPassOffsetStep * passIndex, echoAlpha);
            x3_gifStateDrawQuad(packet, echoWidth, echoHeight, 0, -x3_gifStateEchoPassOffsetStep * passIndex, echoAlpha);
            echoWidth = fullWidth / passIndex;
            if (echoWidth < 64) {
                echoWidth = 64;
            }
            echoHeight = fullHeight / passIndex;
            if (echoHeight < 56) {
                echoHeight = 56;
            }
            sceVif1PkCnt(packet, 0);
            sceVif1PkOpenDirectHLCode(packet, 0);
            x3_gifStateReset();
            x3_gifStateAddReg(GS_TEXFLUSH, 0);
            x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(0x80));
            x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_GLOW_SOURCE));
            x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_WORK));
            x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
            x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
            x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
            x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0));
            x3_gifStateAddReg(GS_UV, GS_SET_UV(GIF_QUARTER_WIDTH * 16, GIF_QUARTER_HEIGHT * 16));
            x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(echoWidth), GIF_Y(echoHeight), 0));
            x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(echoAlpha));
            x3_gifStateFlush();
            sceVif1PkCloseDirectHLCode(packet);
        }
        break;
    }

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_SCISSOR_1, GS_SET_SCISSOR(camera->screen.window.vector.x, camera->screen.window.vector.z,
                                                camera->screen.window.vector.y, camera->screen.window.vector.w));
    x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(2, 2, 0, GIF_QUARTER_WIDTH, 0, GIF_QUARTER_HEIGHT));
    x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(0x80));
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_SCREEN));
    x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_WORK));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x3_gifStateAddReg(GS_XYZF2,
                   GS_SET_XYZ(GIF_X(camera->screen.window.vector.x), GIF_Y(camera->screen.window.vector.y), 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(GIF_QUARTER_WIDTH * 16, GIF_QUARTER_HEIGHT * 16));
    x3_gifStateAddReg(GS_XYZF2,
                   GS_SET_XYZ(GIF_X(camera->screen.window.vector.z), GIF_Y(camera->screen.window.vector.w), 0));
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_SCREEN));
    x3_gifStateAddReg(GS_SCISSOR_1, GS_SET_SCISSOR(0, GIF_STATE_WIDTH, 0, GIF_STATE_HEIGHT));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
}

/*
 * Draws the flip page into the work page, then count + 1 copies (i from count down to 0) from the work page
 * into the display page, moved by offset[] * i and with the alpha fix alphaFix.
 */
void x3_gifStateDrawOffsetCopies(XglPacket *packet, f32 *offsetPerCopy, int maxCopyIndex, int alphaFix) {
    extern u64 __fixunssfdi(f32 value);
    int i;
    f32 scale;
    u64 cornerX;
    u64 cornerY;

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(1, 1, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, 0x31, 1));
    x3_gifStateAddReg(GS_FBA_1, 0);
    x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    x3_gifStateAddReg(GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(gRenderState.work_buffer_base));
    x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(gRenderState.flip_base));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(GIF_STATE_WIDTH << 4, GIF_STATE_HEIGHT << 4));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(GIF_STATE_WIDTH), GIF_Y(GIF_STATE_HEIGHT), 0));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    for (i = maxCopyIndex; i >= 0; i--) {
        scale = i;
        sceVif1PkCnt(packet, 0);
        sceVif1PkOpenDirectHLCode(packet, 0);
        x3_gifStateReset();
        x3_gifStateAddReg(GS_TEXFLUSH, 0);
        x3_gifStateAddReg(GS_ALPHA_1, ((long long)alphaFix << 32) | GS_SET_ALPHA(0, 1, 2, 1, 0));
        x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(gRenderState.display_buffer_base));
        x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(gRenderState.work_buffer_base));
        x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
        x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
        x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
        cornerX = __fixunssfdi(((f32)x3_gifStateOriginX + offsetPerCopy[0] * scale) * 16.0f - 8.0f);
        cornerY = __fixunssfdi(((f32)x3_gifStateOriginY + offsetPerCopy[1] * scale) * 16.0f - 9.0f);
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(cornerX, cornerY, 0));
        x3_gifStateAddReg(GS_UV, GS_SET_UV(GIF_STATE_WIDTH << 4, GIF_STATE_HEIGHT << 4));
        cornerX = __fixunssfdi(((f32)(x3_gifStateOriginX + GIF_STATE_WIDTH) + offsetPerCopy[0] * scale) * 16.0f - 8.0f);
        cornerY = __fixunssfdi(((f32)(x3_gifStateOriginY + GIF_STATE_HEIGHT) + offsetPerCopy[1] * scale) * 16.0f - 9.0f);
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(cornerX, cornerY, 0));
        x3_gifStateFlush();
        sceVif1PkCloseDirectHLCode(packet);
    }
}

/*
 * Keeps the camera travel position as the previous one (gifStateCameraPrevPosition), rebuilds the camera rotation and
 * its inverse, then draws two packets: a work-page copy (texture gRenderStateBlock[12], the previous picture) and an
 * alpha pass with gifStateTravelAlpha. A motion blur from camera travel.
 */
void x3_gifStateDrawCameraTravelBlur(XglPacket *packet) {
    extern XglCamera *x3_xglStudioSelectGetActiveCamera(int studio_index);
    extern void x3_tiVu0LoadIdentityMatrix(void);
    extern void x3_xglCurMatrixGet(Matrix4 matrix);
    extern void x3_xglMatrixInverse(Matrix * inverseMatrix, Matrix * matrix);
    extern void x3_xglVectorMulMat(Vector4 * transformedVector, Matrix4 matrix, const Vector4 *vector);
    extern f32 x3_gifStateTravelScale;
    extern f32 x3_gifStateCameraPrevPosition[12];
    extern int x3_gifStateTravelAlpha;
    XglCamera *camera;
    Vector4Elements delta;
    Matrix inverse;
    f32 *position;
    int i;

    camera = x3_xglStudioSelectGetActiveCamera(0);
    i = 0;
    position = (f32 *)&camera->travel.position;
    for (; i < 3; i++) {
        delta.component[i] = (*position++ - x3_gifStateCameraPrevPosition[i]) * x3_gifStateTravelScale;
    }
    for (i = 0; i < 3; i++) {
        x3_gifStateCameraPrevPosition[i] = ((f32 *)&camera->travel.position)[i];
    }
    x3_tiVu0LoadIdentityMatrix();
    x3_xglCurMulRotateY(camera->travel.rotation.y);
    x3_xglCurMulRotateX(camera->travel.rotation.x);
    x3_xglCurMulRotateZ(camera->travel.rotation.z);
    x3_xglCurMatrixGet(inverse.rows);
    x3_xglMatrixInverse(&inverse, &inverse);
    x3_xglVectorMulMat(&delta.vector, inverse.rows, &delta.vector);
    __builtin_sqrtf(delta.component[0] * delta.component[0] + delta.component[1] * delta.component[1] +
                    delta.component[2] * delta.component[2]);

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(1, 1, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, 0x31, 1));
    x3_gifStateAddReg(GS_FBA_1, 1);
    x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    x3_gifStateAddReg(GS_ALPHA_1, GIF_BLEND_FIXED_ALPHA(0x80));
    x3_gifStateAddReg(GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_WORK));
    x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(x3_gRenderStateBlock[12]));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(GIF_STATE_WIDTH << 4, GIF_STATE_HEIGHT << 4));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(GIF_STATE_WIDTH), GIF_Y(GIF_STATE_HEIGHT), 0));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, x3_gifStateTravelAlpha));
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(GIF_PAGE_SCREEN));
    x3_gifStateAddReg(GS_TEX0_1, GIF_PAGE_TEX0(GIF_PAGE_WORK));
    x3_gifStateAddReg(GS_RGBAQ, GIF_RGBAQ_NEUTRAL);
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(GIF_STATE_WIDTH << 4, GIF_STATE_HEIGHT << 4));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(GIF_STATE_WIDTH), GIF_Y(GIF_STATE_HEIGHT), 0));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
}

/* Empties the queue and writes the tag header: one register per loop, A+D descriptor. */
void x3_gifStateReset(void) {
    gifStateNumPacket = 0;
    gifStatePacket[0].rawBits[0] = GIF_TAG_EOP;
    gifStatePacket[0].rawBits[1] = GIF_TAG_NREG_1;
    gifStatePacket[0].rawBits[2] = GIF_AD;
    gifStatePacket[0].rawBits[3] = 0;
}

/* Queues the A+D pair (gifAddress, gifData) as the next quadword of gifStatePacket (asserts while the
 * packet is not full). */
void x3_gifStateAddReg(int gifAddress, u64 gifData) {
    if (gifStateNumPacket >= STATEPACKET_MAX - 1) {
        x3_assertFailed("numPacket < (STATEPACKET_MAX - 1)", "gifState.euc.c", 37);
    }
    gifStateNumPacket++;
    gifStatePacket[gifStateNumPacket].adPair[0] = gifData;
    gifStatePacket[gifStateNumPacket].adPair[1] = gifAddress;
}

/* Queues four raw words as one quadword of gifStatePacket (asserts while the packet is not full). */
void x3_gifStateAddRawQword(u32 qwordLowBits, u32 qwordLowMidBits, u32 qwordHighMidBits, u32 qwordHighBits) {
    if (gifStateNumPacket >= STATEPACKET_MAX - 1) {
        x3_assertFailed("numPacket < (STATEPACKET_MAX - 1)", "gifState.euc.c", 50);
    }
    gifStateNumPacket++;
    gifStatePacket[gifStateNumPacket].rawBits[0] = qwordLowBits;
    gifStatePacket[gifStateNumPacket].rawBits[1] = qwordLowMidBits;
    gifStatePacket[gifStateNumPacket].rawBits[2] = qwordHighMidBits;
    gifStatePacket[gifStateNumPacket].rawBits[3] = qwordHighBits;
}

/* Sends the queued pairs as one direct VIF transfer of count+1 quadwords (tag + pairs). */
void x3_gifStateFlush(void) {
    XglPacket *packet;
    int queuedPairs;
    int tagWord;
    unsigned int transferBytes;

    packet = x3_xglPacketGetCurrent();
    queuedPairs = gifStateNumPacket;
    tagWord = queuedPairs | GIF_TAG_EOP;
    transferBytes = (queuedPairs * 0x10) + 0x10;
    if (queuedPairs != 0) {
        gifStatePacket[0].rawBits[0] = tagWord;
        sceVif1PkAddDirectDataN(packet, gifStatePacket, transferBytes >> 4);
        gifStateNumPacket = 0;
    }
}

/* GS TEXFLUSH with no data. */
void x3_gifStateTexFlush(void) {
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
}

/* GS ALPHA_1: (Cs - Cd) * FIX + Cd with a fixed alpha. */
void x3_gifStateSetAlphaFix(int fixedAlpha) {
    x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, fixedAlpha));
}

/* Sets the drawing scissor rectangle (SCISSOR_1). */
void x3_gifStateSetScissor(int minX, int minY, int maxX, int maxY) {
    x3_gifStateAddReg(GS_SCISSOR_1, GS_SET_SCISSOR(minX, maxX, minY, maxY));
}

/* GS ZBUF_1 at page 0 with the Z format code 0x31 in the PSM field. */
void x3_gifStateSetZBufFormat(void) {
    x3_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, 0x31, 0));
}

extern int x3_gifStateGlowHold;

/* Sets gifStateGlowHold: the next gifStateUpdateGlowCallback skips arming the echo blur and clears the hold. */
void x3_gifStateEnableFlag(void) {
    x3_gifStateGlowHold = 1;
}

/*
 * Per-frame glow hook: with a glow pending and gifStateGlowHold clear it arms gifStateDrawEchoBlur as fade callback 0;
 * otherwise it clears final packet callback 2, draws the display page frame and clears gifStateGlowHold.
 */
void x3_gifStateUpdateGlowCallback(void) {
    XglPacket *packet;
    extern int x3_pxyGlowPendingGet(void);
    extern XglRenderFadeCallback gRenderFadeCallbacks[7];

    if (x3_pxyGlowPendingGet() != 0 && x3_gifStateGlowHold == 0) {
        gRenderFadeCallbacks[0] = x3_gifStateDrawEchoBlur;
        return;
    }
    packet = x3_xglPacketGetCurrent();
    gRenderState.finalPacketCallbacks[2] = 0;
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_FRAME_1, GIF_PAGE_FRAME(gRenderState.display_buffer_base));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
    x3_gifStateGlowHold = 0;
}

GifStateQword x3_gifStateSetupPacket[15] = {{{0x0ULL, 0x5100000E00000000ULL}},
                                         {{0xD08B400000008001ULL, 0xEE53531EEEEEEULL}},
                                         {{0x131000000ULL, 0x4EULL}},
                                         {{0x71001ULL, 0x47ULL}},
                                         {{0x0ULL, 0x14ULL}},
                                         {{0x1ULL, 0x4AULL}},
                                         {{0x0ULL, 0x4CULL}},
                                         {{0x0ULL, 0x6ULL}},
                                         {{0x8000000080ULL, 0x80ULL}},
                                         {{0x0ULL, 0x0ULL}},
                                         {{0x71F700006FF8ULL, 0xFFFFFFFFULL}},
                                         {{0x1C0000002000ULL, 0x0ULL}},
                                         {{0x8DF700008FF8ULL, 0xFFFFFFFFULL}},
                                         {{0x0ULL, 0x3FULL}},
                                         {{0x0ULL, 0x4AULL}}};

unsigned int x3_gifRingGifTag[4] = {32768, 0x30AE4000u, 1329, 0};
unsigned int x3_gifBlurFanTag[4] = {32768, 0x20AEC000u, 83, 0};
unsigned int x3_gifCameraQuadTag[4] = {32768, 0x20AE4000u, 83, 0};
unsigned int x3_gifGridFirstRowTag[4] = {32768, 0x20AE4000u, 83, 0};
unsigned int x3_gifGridRowTag[4] = {32768, 0x20AE4000u, 83, 0};
unsigned int x3_gifFadeQuadTag[4] = {32768, 0x20AE4000u, 83, 0};
float x3_gifStateCameraPrevPosition[12] = {0};

int x3_gifStateOriginX = 0x700;
int x3_gifStateOriginY = 0x720;
int x3_gifStateRingCount = 90;
float x3_gifBlurMinScale = 0.800000012f;
int x3_gifStateGridStep = 10;
int x3_gifStateEchoDarkenDivisor = 3;
int x3_gifStateEchoPattern = 0;
int x3_gifStateEchoAlphaBase = 90;
int x3_gifStateEchoPassCount = 6;
int x3_gifStateEchoOffsetStep = 1;
int x3_gifStateEchoUnreadWord = 0; /* no reader */
int x3_gifStateEchoPassOffsetStep = 1;
f32 x3_gifStateTravelScale = 20.0f;
int x3_gifStateTravelUnreadWord = 16; /* no reader */
int x3_gifStateTravelAlpha = 42;
int x3_gFontDebugPrefixValue = 0x319; /* no reader */
