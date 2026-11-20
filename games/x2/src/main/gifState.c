#include "common.h"
#include "shared.h"
#include "gs.h"
#include "quadword.h"
#include "main/gifState.h"
#include "main/game_camera.h"
#include "main/nml_model_set.h"
#include "main/TiWater.h"
#include "main/assert_fail.h"
#include "main/msg_state.h"
#include "main/xgl_cur_matrix.h"
#include "main/xgl_cur_mul.h"
#include "main/xgl_2.h"
#include "main/xgl_render.h"
#include "main/xgl_camera.h"
#include "main/xgl_vector_ops.h"
#include "main/xgl_studio.h"
#include "main/game_data.h"
#include "main/xgl_packet.h"
#include "main/gr_screen.h"

/* Sets up the frame context of the next draw: the display frame and the texture page in the setup packet, * then the
 * clamp, the texture, the alpha blend and the test state, and sends the queued registers. */
void x2_gifStateSetupContext(XglPacket *packet, signed char alphaFix);
extern int x2_gifStateOriginX;
extern int x2_gifStateOriginY;

/* The 512x448 frame buffer in pixels. */
#define GIF_STATE_WIDTH 512
#define GIF_STATE_HEIGHT 448
#define NML_WINDOW_COUNT 4

/* One quadword of gifStatePacket: a data/address pair (A+D) or four raw words (the tag). */
typedef union GifStateQword {
    u64 pair[2]; /* A+D: the data, then the register address */
    u32 word[4];
} GifStateQword;

/* The setup packet: 15 quadwords (60 words) sent as one transfer; its qwords 6 and 7 get the frame and the
 * texture of the page each call. */
extern GifStateQword x2_gifStateSetupPacket[15];

#define GIF_SETUP_PACKET_WORDS 60

/* Sets up the frame context of the next draw: the display frame and the texture page in the setup packet,
 * then the clamp, the texture, the alpha blend and the test state, and sends the queued registers. */
void x2_gifStateSetupContext(XglPacket *packet, signed char alphaFix) {
    unsigned int page;

    x2_gifStateSetupPacket[6].pair[0] = GS_SET_FRAME(x2_sRender.vram.work_buffer_base, 8, GS_PSMCT32, 0);
    switch (x2_gifStatus.fbp) {
    case 0:
        x2_gifStateSetupPacket[7].pair[0] =
            GS_SET_TEX0(x2_sRender.display_buffer_base << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0);
        break;
    case 1:
        x2_gifStateSetupPacket[7].pair[0] =
            GS_SET_TEX0(x2_sRender.draw_buffer_base << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0);
        break;
    default:
        x2_gifStateSetupPacket[7].pair[0] =
            GS_SET_TEX0(x2_sRender.display_buffer_base << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0);
        break;
    }
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x2_gifStateReset();
    x2_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(1, 1, 0, 0, 0, 0));
    x2_gifStateFlush();
    sceVif1PkAddDataN(packet, x2_gifStateSetupPacket, GIF_SETUP_PACKET_WORDS);
    x2_gifStateReset();
    x2_gifStateAddReg(GS_FBA_1, 1);
    x2_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(x2_sRender.display_buffer_base, 8, GS_PSMCT32, 0));
    if (x2_gifStatus.state == 1) {
        switch (x2_gifStatus.effectAlphaType) {
        case 1: x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 0, 1, 0)); break;
        case 2: x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(2, 0, 0, 1, 0)); break;
        case 0:
        default: x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 0, 1, 0)); break;
        }
    } else {
        switch (x2_gifStatus.effectAlphaType) {
        case 1: x2_gifStateAddReg(GS_ALPHA_1, ((((long long)alphaFix) << 56) >> 24) | GS_SET_ALPHA(0, 2, 2, 1, 0)); break;
        case 2: x2_gifStateAddReg(GS_ALPHA_1, ((((long long)alphaFix) << 56) >> 24) | GS_SET_ALPHA(2, 0, 2, 1, 0)); break;
        case 0: x2_gifStateAddReg(GS_ALPHA_1, ((((long long)alphaFix) << 56) >> 24) | GS_SET_ALPHA(0, 1, 2, 1, 0)); break;
        default: x2_gifStateAddReg(GS_ALPHA_1, ((((long long)alphaFix) << 56) >> 24) | GS_SET_ALPHA(0, 1, 2, 1, 0)); break;
        }
    }
    x2_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(2, 2, 0, GIF_STATE_WIDTH - 1, 0, GIF_STATE_HEIGHT - 1));
    x2_gifStateAddReg(GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
    x2_gifStateAddReg(GS_TEX0_1,
                   GS_SET_TEX0(x2_sRender.vram.work_buffer_base << 5, 8, GS_PSMCT32, 9, 9, 0, 0, 0, 0, 0, 0, 0));
    x2_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
    x2_gifStateAddReg(GS_TEXFLUSH, 0);
    x2_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, 0x31, 1));
    x2_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
}

extern int x2_gifStateRingCount;
/* The GIF tag template of the ring (the vertex count is or-ed in); no symbol name yet. */
extern u32 x2_gifRingGifTag[4];

/* One ring point: three quadwords, RGBAQ, UV and XYZ2, in the order the ring tag lists them. */
typedef struct GifRingVertex {
    u32 rgbaq[4];
    u32 uv[4];
    u32 xyz[4];
} GifRingVertex;

typedef struct GifRingPacket {
    u32 tag[4];
    GifRingVertex vertex[(0x4000 - 0x10) / sizeof(GifRingVertex)];
} GifRingPacket;

#define GIF_RING_PACKET ((GifRingPacket *)0x70000000)
/* Scratchpad RAM staging area of the ring packet. */
#define GIF_SCRATCHPAD 0x70000000
#define GIF_X(x) ((x2_gifStateOriginX + (x)) * 16 - 8)
#define GIF_Y(y) ((x2_gifStateOriginY + (y)) * 16 - 9)

/* Draws the shown page again as a ring of sprite points around the effect centre, in two passes: the
 * outer points at the sub-window radii, then the second ring at the radius of subWindow[1] plus subWindow[3]
 * with its ratio-scaled start angle. Nothing is drawn while the ratio is 0; then the ratio is lowered by its
 * step. */
void x2_gifStateDrawRing(XglPacket *packet) {
    int trailAlpha;
    int ringAlpha;
    float step;
    float angle = 0.0f;
    float cosine;
    float sine;
    u32 *cursor;
    u32 *ring;
    u32 *gifTag;
    unsigned int i;
    int count;
    int innerCount;
    int sub3;
    int sub2;
    int sub1;
    int x;
    int y;
    int x2;
    int y2;
    int u;
    int v;

    step = 6.2831855f / x2_gifStateRingCount;
    if (x2_gifStatus.ratio == 0.0f) {
        return;
    }
    if (x2_gifStatus.subWindow[0] == 0) {
        trailAlpha = x2_gifStatus.ratio * x2_gifStatus.effectAlpha;
        ringAlpha = 0;
    } else {
        ringAlpha = x2_gifStatus.ratio * x2_gifStatus.effectAlpha;
        trailAlpha = 0;
    }
    x2_gifStatus.ratio -= x2_gifStatus.ratioStep;
    sub1 = x2_gifStatus.subWindow[1];
    sub2 = x2_gifStatus.subWindow[2];
    sub3 = x2_gifStatus.subWindow[3];
    if (x2_gifStatus.ratio < 0.0f) {
        x2_gifStatus.ratio = 0.0f;
    }
    x2_gifStateSetupContext(packet, 0);

    /* The outer ring: per step one point at the radius sub1 and one at sub1 + sub2 pulled in by the blur. */
    count = 0;
    cursor = (void *)(GIF_SCRATCHPAD + 0x10);
    angle = 0.0f;
    for (i = 0; i < 2 * x2_gifStateRingCount; i += 2) {
        cosine = cosf(angle);
        sine = sinf(angle);
        x = cosine * sub1 + x2_gifStatus.centerX;
        y = sine * sub1 + x2_gifStatus.centerY;
        x2 = cosine * (sub1 + sub2) + x2_gifStatus.centerX;
        y2 = sine * (sub1 + sub2) + x2_gifStatus.centerY;
        angle += step;
        x = x < 0 ? 0 : x;
        y = y < 0 ? 0 : y;
        x = x >= GIF_STATE_WIDTH ? GIF_STATE_WIDTH - 1 : x;
        y = y >= GIF_STATE_HEIGHT ? GIF_STATE_HEIGHT - 1 : y;
        cursor[0] = 0x80;
        cursor[1] = 0x80;
        cursor[2] = 0x80;
        cursor[3] = ringAlpha;
        cursor[6] = 0;
        cursor[7] = 0;
        cursor[4] = x << 4;
        cursor[5] = y << 4;
        cursor[8] = GIF_X(x);
        cursor[9] = GIF_Y(y);
        cursor[10] = x2_gifStatus.depth;
        cursor[11] = 0;
        cursor += 12;

        cursor[0] = 0x80;
        cursor[1] = 0x80;
        cursor[2] = 0x80;
        cursor[3] = trailAlpha;
        cosine *= x2_gifStatus.blur;
        u = x2 - (int)cosine;
        v = y2 - (int)(sine * x2_gifStatus.blur);
        v = v < 0 ? 0 : v;
        u = u < 0 ? 0 : u;
        v = v >= GIF_STATE_HEIGHT ? GIF_STATE_HEIGHT - 1 : v;
        u = u >= GIF_STATE_WIDTH ? GIF_STATE_WIDTH - 1 : u;
        cursor[6] = 0;
        cursor[7] = 0;
        cursor[5] = v << 4;
        cursor[4] = u << 4;
        cursor[8] = GIF_X(x2);
        cursor[9] = GIF_Y(y2);
        cursor[10] = x2_gifStatus.depth;
        cursor[11] = 0;
        cursor += 12;
        count += 2;
    }
    count += 2;
    i = 0;
    innerCount = 0;
    gifTag = (void *)GIF_SCRATCHPAD;
    gifTag[0] = x2_gifRingGifTag[0] | count;
    gifTag[1] = x2_gifRingGifTag[1];
    gifTag[2] = x2_gifRingGifTag[2];
    gifTag[3] = x2_gifRingGifTag[3];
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
    sceVif1PkAddDirectDataN(packet, (void *)GIF_SCRATCHPAD, count * 3 + 1);
    sceVif1PkCloseDirectHLCode(packet);

    ring = (void *)(GIF_SCRATCHPAD + 0x10);
    /* Move each outer point onto its inner neighbour. */
    for (; i < 2 * x2_gifStateRingCount + 2; i += 2) {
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

    /* The inner ring: the outer points again at the radius sub1 + sub3, from the ratio-scaled start angle. */
    angle = step * x2_gifStatus.ratio;
    ring = (void *)(GIF_SCRATCHPAD + 0x10);
    for (i = 0; i < 2 * x2_gifStateRingCount; i += 2) {
        int innerX;
        int innerY;

        ring += 12;
        cosine = cosf(angle);
        sine = sinf(angle);
        cosine *= sub1 + sub3;
        cosine += x2_gifStatus.centerX;
        innerY = sine * (sub1 + sub3) + x2_gifStatus.centerY;
        innerX = cosine;
        angle += step;
        innerY = innerY < 0 ? 0 : innerY;
        innerX = innerX < 0 ? 0 : innerX;
        innerX = innerX >= GIF_STATE_WIDTH ? GIF_STATE_WIDTH - 1 : innerX;
        innerY = innerY >= GIF_STATE_HEIGHT ? GIF_STATE_HEIGHT - 1 : innerY;
        ring[3] = ringAlpha;
        ring[5] = innerY << 4;
        ring[4] = innerX << 4;
        ring[8] = GIF_X(innerX);
        ring[9] = GIF_Y(innerY);
        ring[10] = x2_gifStatus.depth;
        ring += 12;
        innerCount += 2;
    }
    innerCount += 2;
    gifTag = (void *)GIF_SCRATCHPAD;
    gifTag[0] = x2_gifRingGifTag[0] | innerCount;
    gifTag[1] = x2_gifRingGifTag[1];
    gifTag[2] = x2_gifRingGifTag[2];
    gifTag[3] = x2_gifRingGifTag[3];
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
    sceVif1PkAddDirectDataN(packet, (void *)GIF_SCRATCHPAD, innerCount * 3 + 1);
    sceVif1PkCloseDirectHLCode(packet);
}

/* The smallest texture scale of the blur, 0.9 of the ratio. */
extern f32 x2_gifBlurMinScale;
/* The texture scale of each edge point of the blur fan. */
static f32 gifBlurScales[512];
/* The GIF tag template of the blur fan (the vertex count is or-ed in). */
extern u32 x2_gifBlurFanTag[4];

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
/* The edge points are this far apart at least. */
#define GIF_BLUR_MIN_STEP 4

/* Draws the shown page again as a triangle fan from the effect centre to points around the screen edge, every
 * subWindow[0] pixels; each edge point samples the texture at a random scale between 0.9 and 1.0 of the ratio
 * towards the centre, so the picture blurs radially. The scales are drawn anew and the ratio lowered by its
 * step only while the game is not paused. Nothing is drawn while the ratio is 0. */
void x2_gifStateDrawRadialBlur(XglPacket *packet) {
    u32 *cursor;
    u32 *tag = 0;
    int k;
    int count;
    int step;
    int pos;
    float scale = 0.0f;

    if (x2_gifStatus.ratio == scale) {
        return;
    }
    x2_gifBlurMinScale = x2_gifStatus.ratio * 0.9f;
    if (!(x2_gameWork.control & CONTROL_PAUSED)) {
        for (pos = 0; pos < 512; pos++) {
            gifBlurScales[pos] = (x2_xglSRand() % 10U) * 0.01f + x2_gifBlurMinScale;
        }
    }
    k = 0;
    count = 1;
    pos = 0;
    x2_gifStateSetupContext(packet, x2_gifStatus.effectAlpha * x2_gifStatus.ratio);
    step = x2_gifStatus.subWindow[0];
    if (step < GIF_BLUR_MIN_STEP) {
        step = GIF_BLUR_MIN_STEP;
    }
    cursor = GIF_PACKET->vertex[0].uv;
    cursor[0] = x2_gifStatus.centerX << 4;
    cursor[1] = x2_gifStatus.centerY << 4;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = ((x2_gifStateOriginX + x2_gifStatus.centerX) << 4) - 8;
    cursor[5] = ((x2_gifStateOriginY + x2_gifStatus.centerY) << 4) - 9;
    cursor[6] = x2_gifStatus.depth;
    cursor[7] = 0;
    cursor = GIF_PACKET->vertex[1].uv;
    do {
        scale = gifBlurScales[k++];
        cursor[0] = (x2_gifStatus.centerX + (pos - x2_gifStatus.centerX) * scale) * 16.0f;
        cursor[1] = (x2_gifStatus.centerY + (0 - x2_gifStatus.centerY) * scale) * 16.0f;
        cursor[2] = 0;
        cursor[3] = 0;
        count++;
        cursor[4] = ((x2_gifStateOriginX + pos) << 4) - 8;
        pos += step;
        cursor[5] = ((x2_gifStateOriginY + 0) << 4) - 9;
        cursor[6] = x2_gifStatus.depth;
        cursor[7] = 0;
        cursor += 8;
    } while (pos < GIF_STATE_WIDTH);
    for (pos = 0; pos < GIF_STATE_HEIGHT; pos += step) {
        scale = gifBlurScales[k++];
        cursor[0] = (x2_gifStatus.centerX + ((GIF_STATE_WIDTH - 1) - x2_gifStatus.centerX) * scale) * 16.0f;
        cursor[1] = (x2_gifStatus.centerY + (pos - x2_gifStatus.centerY) * scale) * 16.0f;
        cursor[2] = 0;
        cursor[3] = 0;
        count++;
        cursor[4] = ((x2_gifStateOriginX + (GIF_STATE_WIDTH - 1)) << 4) - 8;
        cursor[5] = ((x2_gifStateOriginY + pos) << 4) - 9;
        cursor[6] = x2_gifStatus.depth;
        cursor[7] = 0;
        cursor += 8;
    }
    for (pos = GIF_STATE_WIDTH - 1; pos >= 0; pos -= step) {
        scale = gifBlurScales[k++];
        cursor[0] = (x2_gifStatus.centerX + (pos - x2_gifStatus.centerX) * scale) * 16.0f;
        cursor[1] = (x2_gifStatus.centerY + ((GIF_STATE_HEIGHT - 1) - x2_gifStatus.centerY) * scale) * 16.0f;
        cursor[2] = 0;
        cursor[3] = 0;
        count++;
        cursor[4] = ((x2_gifStateOriginX + pos) << 4) - 8;
        cursor[5] = ((x2_gifStateOriginY + (GIF_STATE_HEIGHT - 1)) << 4) - 9;
        cursor[6] = x2_gifStatus.depth;
        cursor[7] = 0;
        cursor += 8;
    }
    for (pos = GIF_STATE_HEIGHT - 1; pos >= 0; pos -= step) {
        scale = gifBlurScales[k++];
        cursor[0] = (x2_gifStatus.centerX + (0 - x2_gifStatus.centerX) * scale) * 16.0f;
        cursor[1] = (x2_gifStatus.centerY + (pos - x2_gifStatus.centerY) * scale) * 16.0f;
        cursor[2] = 0;
        cursor[3] = 0;
        count++;
        cursor[4] = ((x2_gifStateOriginX + 0) << 4) - 8;
        cursor[5] = ((x2_gifStateOriginY + pos) << 4) - 9;
        cursor[6] = x2_gifStatus.depth;
        cursor[7] = 0;
        cursor += 8;
    }
    count++;
    tag = GIF_PACKET->tag;
    tag[0] = x2_gifBlurFanTag[0] | count;
    tag[1] = x2_gifBlurFanTag[1];
    tag[2] = x2_gifBlurFanTag[2];
    tag[3] = x2_gifBlurFanTag[3];
    /* The fan closes on its first edge point: past the tag come vertex 0 (the centre) and vertex 1, whose
     * eight words (tag words 8-15 from here) go once more to the end. */
    tag += 4;
    cursor[0] = tag[8];
    cursor[1] = tag[9];
    cursor[2] = tag[10];
    cursor[3] = tag[11];
    cursor[4] = tag[12];
    cursor[5] = tag[13];
    cursor[6] = tag[14];
    cursor[7] = tag[15];
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    sceVif1PkAddDirectDataN(packet, GIF_PACKET, count * 2 + 1);
    sceVif1PkCloseDirectHLCode(packet);
    if (!(x2_gameWork.control & CONTROL_PAUSED)) {
        x2_gifStatus.ratio -= x2_gifStatus.ratioStep;
        if (x2_gifStatus.ratio < 0.0f) {
            x2_gifStatus.ratio = 0.0f;
        }
    }
}

/* The GIF tag template of the camera quad (the vertex count is or-ed in). */
extern u32 x2_gifCameraQuadTag[4];

/* Draws the shown page again as a 512x448 sprite, offset on the screen by the blur direction turned into
 * the active camera's view and scaled by the blur amount, with the effect alpha faded by the ratio; then
 * lowers the ratio by its step. Nothing is drawn once the ratio is down to 0. */
void x2_gifStateDrawCameraQuad(XglPacket *packet) {
    Vector4 scaled;
    Vector4 offset;
    Matrix matrix;
    int corners[4][2];
    XglCamera *camera = x2_xglStudioSelectGetActiveCamera(0);
    u32 *cursor;
    u32 *gifTag = 0;
    int x;
    int y;

    if (x2_gifStatus.ratio <= 0.0f) {
        return;
    }
    x2_tiVu0LoadIdentityMatrix();
    x2_xglCurMulRotateY(camera->travel.rotation.y);
    x2_xglCurMulRotateX(camera->travel.rotation.x);
    x2_xglCurMulRotateZ(camera->travel.rotation.z);
    x2_xglCurMatrixGet(matrix.rows);
    x2_xglMatrixInverse(&matrix, &matrix);
    x2_xglVectorScale(&scaled, &x2_gifStatus.mulColor, x2_gifStatus.blur);
    x2_xglVectorMulMat(&offset, matrix.rows, &scaled);
    x = -offset.x;
    y = offset.y;
    corners[0][0] = x;
    corners[0][1] = y;
    corners[1][0] = x;
    corners[1][1] = y;
    corners[2][0] = x;
    corners[2][1] = y;
    corners[3][0] = x;
    corners[3][1] = y;
    x2_gifStateSetupContext(packet, x2_gifStatus.ratio * x2_gifStatus.effectAlpha);
    cursor = GIF_PACKET->vertex[0].uv;
    cursor[0] = 0;
    cursor[1] = 0;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = ((x2_gifStateOriginX + corners[0][0]) << 4) - 8;
    cursor[5] = ((x2_gifStateOriginY + corners[0][1]) << 4) - 9;
    cursor[6] = x2_gifStatus.depth;
    cursor[7] = 0;
    cursor = GIF_PACKET->vertex[1].uv;
    cursor[0] = (GIF_STATE_WIDTH - 1) << 4;
    cursor[1] = 0;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = ((x2_gifStateOriginX + corners[1][0] + (GIF_STATE_WIDTH - 1)) << 4) - 8;
    cursor[5] = ((x2_gifStateOriginY + corners[1][1]) << 4) - 9;
    cursor[6] = x2_gifStatus.depth;
    cursor[7] = 0;
    cursor = GIF_PACKET->vertex[2].uv;
    cursor[0] = 0;
    cursor[1] = (GIF_STATE_HEIGHT - 1) << 4;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = ((x2_gifStateOriginX + corners[2][0]) << 4) - 8;
    cursor[5] = ((x2_gifStateOriginY + corners[2][1] + (GIF_STATE_HEIGHT - 1)) << 4) - 9;
    cursor[6] = x2_gifStatus.depth;
    cursor[7] = 0;
    cursor = GIF_PACKET->vertex[3].uv;
    cursor[0] = (GIF_STATE_WIDTH - 1) << 4;
    cursor[1] = (GIF_STATE_HEIGHT - 1) << 4;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = ((x2_gifStateOriginX + corners[3][0] + (GIF_STATE_WIDTH - 1)) << 4) - 8;
    cursor[5] = ((x2_gifStateOriginY + corners[3][1] + (GIF_STATE_HEIGHT - 1)) << 4) - 9;
    cursor[6] = x2_gifStatus.depth;
    cursor[7] = 0;
    gifTag = GIF_PACKET->tag;
    gifTag[0] = x2_gifCameraQuadTag[0] | 4;
    gifTag[1] = x2_gifCameraQuadTag[1];
    gifTag[2] = x2_gifCameraQuadTag[2];
    gifTag[3] = x2_gifCameraQuadTag[3];
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    sceVif1PkAddDirectDataN(packet, GIF_PACKET, 9);
    sceVif1PkCloseDirectHLCode(packet);
    x2_gifStatus.ratio -= x2_gifStatus.ratioStep;
}

/* Spacing of the jitter grid in pixels. */
extern int x2_gifStateGridStep;
/* GIF tag templates of the first strip and of each redrawn row (the vertex count is or-ed in). */
extern u32 x2_gifGridFirstRowTag[4];
extern u32 x2_gifGridRowTag[4];

/* Draws the shown page as a grid of vertices whose texture coordinates are shifted by a random amount scaled by
 * the ratio (never on the left column or the top row): the first pass builds a strip of the first two rows,
 * every later row copies the lower vertex of the strip above and adds a new one, each strip sent as its own
 * packet. The ratio is then lowered by its step and clamped at 0. The cursor walks the scratchpad packet
 * eight words (one vertex) at a time; the second vertex of the first pass tests the left column through a
 * flag, which the original keeps as a separate compare. */
void x2_gifStateDrawJitterGrid(XglPacket *packet) {
    u32 *cursor;
    int x;
    int y;
    int count = 0;
    int jitter;
    int leftColumn;
    u32 *tag = 0;
    u32 *rowTag = 0;

    if (x2_gifStatus.ratio != 0.0f) {
        y = 0;
        x = y;
        count = x;
        cursor = GIF_PACKET->vertex[0].uv;
        x2_gifStateSetupContext(packet, x2_gifStatus.effectAlpha * x2_gifStatus.ratio);
        if (x2_gifStatus.blur == 0) {
            x2_gifStatus.blur = 1;
        }
        do {
            if (x == 0) {
                jitter = 0;
            } else {
                jitter = (int)((float)(x2_xglSRand() % x2_gifStatus.blur) * x2_gifStatus.ratio);
            }
            cursor[0] = (x + jitter) << 4;
            cursor[1] = y << 4;
            cursor[2] = 0;
            cursor[3] = 0;
            cursor[4] = ((x2_gifStateOriginX + x) << 4) - 8;
            cursor[5] = ((x2_gifStateOriginY + y) << 4) - 9;
            cursor[6] = x2_gifStatus.depth;
            cursor[7] = 0;
            count++;
            cursor += 8;
            y += x2_gifStateGridStep;
            leftColumn = x == 0;
            if (leftColumn) {
                jitter = x;
            } else {
                jitter = (int)((float)(x2_xglSRand() % x2_gifStatus.blur) * x2_gifStatus.ratio);
            }
            cursor[0] = (x + jitter) << 4;
            cursor[1] = y << 4;
            cursor[2] = 0;
            cursor[3] = 0;
            cursor[4] = ((x2_gifStateOriginX + x) << 4) - 8;
            cursor[5] = ((x2_gifStateOriginY + y) << 4) - 9;
            cursor[6] = x2_gifStatus.depth;
            cursor[7] = 0;
            count++;
            cursor += 8;
            y -= x2_gifStateGridStep;
            x += x2_gifStateGridStep;
        } while (x < GIF_STATE_WIDTH);
        tag = GIF_PACKET->tag;
        tag[0] = x2_gifGridFirstRowTag[0] | count;
        tag[1] = x2_gifGridFirstRowTag[1];
        tag[2] = x2_gifGridFirstRowTag[2];
        tag[3] = x2_gifGridFirstRowTag[3];
        sceVif1PkCnt(packet, 0);
        sceVif1PkOpenDirectHLCode(packet, 0);
        sceVif1PkAddDirectDataN(packet, GIF_PACKET, count * 2 + 1);
        sceVif1PkCloseDirectHLCode(packet);

        for (y += x2_gifStateGridStep; y < GIF_STATE_HEIGHT; y += x2_gifStateGridStep) {
            x = 0;
            count = 0;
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
                count++;
                cursor += 8;
                y += x2_gifStateGridStep;
                if (x == 0) {
                    jitter = 0;
                } else {
                    jitter = (int)((float)(x2_xglSRand() % x2_gifStatus.blur) * x2_gifStatus.ratio);
                }
                cursor[0] = (x + jitter) << 4;
                if (y == 0) {
                    jitter = 0;
                } else {
                    jitter = (int)((float)(x2_xglSRand() % x2_gifStatus.blur) * x2_gifStatus.ratio);
                }
                cursor[1] = (y + jitter) << 4;
                cursor[2] = 0;
                cursor[3] = 0;
                cursor[4] = ((x2_gifStateOriginX + x) << 4) - 8;
                cursor[5] = ((x2_gifStateOriginY + y) << 4) - 9;
                cursor[6] = x2_gifStatus.depth;
                cursor[7] = 0;
                count++;
                cursor += 8;
                x += x2_gifStateGridStep;
                y -= x2_gifStateGridStep;
            } while (x < GIF_STATE_WIDTH);
            rowTag = GIF_PACKET->tag;
            rowTag[0] = x2_gifGridRowTag[0] | count;
            rowTag[1] = x2_gifGridRowTag[1];
            rowTag[2] = x2_gifGridRowTag[2];
            rowTag[3] = x2_gifGridRowTag[3];
            sceVif1PkCnt(packet, 0);
            sceVif1PkOpenDirectHLCode(packet, 0);
            sceVif1PkAddDirectDataN(packet, GIF_PACKET, count * 2 + 1);
            sceVif1PkCloseDirectHLCode(packet);
        }
        x2_gifStatus.ratio -= x2_gifStatus.ratioStep;
        if (x2_gifStatus.ratio < 0.0f) {
            x2_gifStatus.ratio = 0.0f;
        }
    }
}

/* The GIF tag template of the fade quad (the vertex count is or-ed in). */
extern u32 x2_gifFadeQuadTag[4];

/* Draws the shown page again as a 512x448 sprite whose corners move by the sub-window offsets scaled by
 * the ratio, with the effect alpha faded by the ratio; then lowers the ratio by its step. Nothing is
 * drawn once the ratio is down to 0. */
void x2_gifStateDrawFadeQuad(XglPacket *packet) {
    u32 *cursor;
    u32 *gifTag = 0;
    int count;

    if (x2_gifStatus.ratio <= 0.0f) {
        return;
    }
    x2_gifStateSetupContext(packet, x2_gifStatus.ratio * x2_gifStatus.effectAlpha);
    cursor = GIF_PACKET->vertex[0].uv;
    count = 0;
    cursor[0] = 0;
    cursor[1] = 0;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = (x2_gifStateOriginX + x2_gifStatus.subWindow[0] * x2_gifStatus.ratio) * 16.0f - 8.0f;
    cursor[5] = (x2_gifStateOriginY + x2_gifStatus.subWindow[1] * x2_gifStatus.ratio) * 16.0f - 9.0f;
    cursor[6] = x2_gifStatus.depth;
    cursor[7] = 0;
    cursor += 8;
    count++;
    cursor[0] = (GIF_STATE_WIDTH - 1) << 4;
    cursor[1] = 0;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = (x2_gifStateOriginX + (GIF_STATE_WIDTH - 1) + x2_gifStatus.subWindow[0] * x2_gifStatus.ratio) * 16.0f - 8.0f;
    cursor[5] = (x2_gifStateOriginY + x2_gifStatus.subWindow[1] * x2_gifStatus.ratio) * 16.0f - 9.0f;
    cursor[6] = x2_gifStatus.depth;
    cursor[7] = 0;
    cursor += 8;
    count++;
    cursor[0] = 0;
    cursor[1] = (GIF_STATE_HEIGHT - 1) << 4;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = (x2_gifStateOriginX + x2_gifStatus.subWindow[2] * x2_gifStatus.ratio) * 16.0f - 8.0f;
    cursor[5] = (x2_gifStateOriginY + (GIF_STATE_HEIGHT - 1) + x2_gifStatus.subWindow[3] * x2_gifStatus.ratio) * 16.0f - 9.0f;
    cursor[6] = x2_gifStatus.depth;
    cursor[7] = 0;
    cursor += 8;
    count++;
    cursor[0] = (GIF_STATE_WIDTH - 1) << 4;
    cursor[1] = (GIF_STATE_HEIGHT - 1) << 4;
    cursor[2] = 0;
    cursor[3] = 0;
    cursor[4] = (x2_gifStateOriginX + (GIF_STATE_WIDTH - 1) + x2_gifStatus.subWindow[2] * x2_gifStatus.ratio) * 16.0f - 8.0f;
    cursor[5] = (x2_gifStateOriginY + (GIF_STATE_HEIGHT - 1) + x2_gifStatus.subWindow[3] * x2_gifStatus.ratio) * 16.0f - 9.0f;
    cursor[6] = x2_gifStatus.depth;
    cursor[7] = 0;
    count++;
    gifTag = GIF_PACKET->tag;
    gifTag[0] = x2_gifFadeQuadTag[0] | count;
    gifTag[1] = x2_gifFadeQuadTag[1];
    gifTag[2] = x2_gifFadeQuadTag[2];
    gifTag[3] = x2_gifFadeQuadTag[3];
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    sceVif1PkAddDirectDataN(packet, gifTag, count * 2 + 1);
    sceVif1PkCloseDirectHLCode(packet);
    x2_gifStatus.ratio -= x2_gifStatus.ratioStep;
}

void x2_gifStateDrawNone(XglPacket *packet) {}

extern int x2_gifStateBlurDivisor;
/* blur divisor of the xglFontCmdAlpha (3) */
extern int x2_gifStateBlurOffset;

/* blur offset in pixels */
/* IEEE-754 1.0f as the raw Q word of RGBAQ. */
#define GIF_STATE_ONE_BITS 0x3F800000
/* XYZ2 of a sprite corner at (x, y) pixels from the GS origin. */
#define GIF_STATE_XY(x, y) GS_SET_XYZ(((x2_gifStateOriginX + (x)) << 4) - 8, ((x2_gifStateOriginY + (y)) << 4) - 9, 0)
/* FRAME_1 of a 512-pixel-wide page with the alpha channel masked. */
#define GIF_STATE_FRAME(base) GS_SET_FRAME(base, 8, GS_PSMCT32, 0xFF000000)
/* TEX0_1 of a 512x512 PSMCT32 page used as a texture. */
#define GIF_STATE_TEX0(base) GS_SET_TEX0((base) << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0)

/* Size in pixels of the area gifStateCopyDisplayToWork copies. */
extern int x2_gifCopyWidth;
extern int x2_gifCopyHeight;

/* Copies the gifCopyWidth x gifCopyHeight pixels at the origin of the shown page into the work page. */
void x2_gifStateCopyDisplayToWork(XglPacket *packet) {
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x2_gifStateReset();
    x2_gifStateAddReg(GS_FRAME_1, GIF_STATE_FRAME(x2_sRender.vram.texture_base));
    x2_gifStateAddReg(GS_TEX0_1, GIF_STATE_TEX0(x2_sRender.vram.work_buffer_base));
    x2_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x7F, 0x7F, 0x7F, 0x7F, GIF_STATE_ONE_BITS));
    x2_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
    x2_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x2_gifStateAddReg(GS_XYZF2, GIF_STATE_XY(0, 0));
    x2_gifStateAddReg(GS_UV, GS_SET_UV(x2_gifCopyWidth << 4, x2_gifCopyHeight << 4));
    x2_gifStateAddReg(GS_XYZF2, GIF_STATE_XY(x2_gifCopyWidth, x2_gifCopyHeight));
    x2_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
}

void x2_gifStateFlushEmptyPacket(XglPacket *packet) {
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x2_gifStateReset();
    x2_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
}

/* Draws a sprite of width x height texels at (offsetX, offsetY), textured from the second page and added with the
 * fixed alpha into the work page (FRAME_1 is work_buffer_base). */
void x2_gifStateDrawQuad(XglPacket *packet, unsigned int width, unsigned int height, int offsetX, int offsetY, int alpha) {
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x2_gifStateReset();
    x2_gifStateAddReg(GS_TEXFLUSH, 0);
    x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, alpha));
    x2_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(x2_sRender.vram.work_buffer_base, 8, GS_PSMCT32, 0));
    x2_gifStateAddReg(GS_TEX0_1, GIF_STATE_TEX0(x2_sRender.vram.texture_base));
    x2_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x7F, 0x7F, 0x7F, 0x7F, GIF_STATE_ONE_BITS));
    x2_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    x2_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x2_gifStateAddReg(GS_XYZF2, GIF_STATE_XY(offsetX, offsetY));
    x2_gifStateAddReg(GS_UV, GS_SET_UV(width << 4, height << 4));
    x2_gifStateAddReg(GS_XYZF2, GIF_STATE_XY(offsetX + 256, offsetY + 224));
    x2_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
}

void x2_gifStateDrawBlurFrame(XglPacket *packet) {
    int alpha = 0x28 / x2_gifStateBlurDivisor;
    float alphaScale = alpha;
    int halfWidth = 256 / 2;
    int halfHeight = 224 / 2;

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x2_gifStateReset();
    x2_gifStateAddReg(GS_TEXFLUSH, 0);
    x2_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(1, 1, 0, 0, 0, 0));
    x2_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, 0x31, 1));
    x2_gifStateAddReg(GS_FBA_1, 1);
    x2_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 0, 1));
    x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, 0x7F));
    x2_gifStateAddReg(GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
    x2_gifStateAddReg(GS_FRAME_1, GIF_STATE_FRAME(x2_sRender.display_buffer_base));
    x2_gifStateAddReg(GS_TEX0_1, GIF_STATE_TEX0(x2_sRender.vram.work_buffer_base));
    x2_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x7F, 0x7F, 0x7F, 0x7F, GIF_STATE_ONE_BITS));
    x2_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    x2_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x2_gifStateAddReg(GS_XYZF2, GIF_STATE_XY(0, 0));
    x2_gifStateAddReg(GS_UV, GS_SET_UV(GIF_STATE_WIDTH << 4, GIF_STATE_HEIGHT << 4));
    x2_gifStateAddReg(GS_XYZF2, GIF_STATE_XY(GIF_STATE_WIDTH, GIF_STATE_HEIGHT));
    x2_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x2_gifStateReset();
    x2_gifStateAddReg(GS_TEXFLUSH, 0);
    x2_gifStateAddReg(GS_FRAME_1, GIF_STATE_FRAME(x2_sRender.vram.texture_base));
    x2_gifStateAddReg(GS_TEX0_1, GIF_STATE_TEX0(x2_sRender.vram.work_buffer_base));
    x2_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x7F, 0x7F, 0x7F, 0x7F, GIF_STATE_ONE_BITS));
    x2_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
    x2_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x2_gifStateAddReg(GS_XYZF2, GIF_STATE_XY(0, 0));
    x2_gifStateAddReg(GS_UV, GS_SET_UV(GIF_STATE_WIDTH << 4, GIF_STATE_HEIGHT << 4));
    x2_gifStateAddReg(GS_XYZF2, GIF_STATE_XY(256, 224));
    x2_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x2_gifStateReset();
    x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, 0x28 / x2_gifStateBlurDivisor));
    x2_gifStateAddReg(GS_FRAME_1, GIF_STATE_FRAME(x2_sRender.vram.work_buffer_base));
    x2_gifStateAddReg(GS_TEX0_1, GIF_STATE_TEX0(x2_sRender.vram.texture_base));
    x2_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
    x2_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0, 0, 0, 0, GIF_STATE_ONE_BITS));
    x2_gifStateAddReg(GS_XYZF2, GIF_STATE_XY(0, 0));
    x2_gifStateAddReg(GS_XYZF2, GIF_STATE_XY(276, 244));
    x2_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    x2_gifStateDrawQuad(packet, 256, 224, x2_gifStateBlurOffset, 0, alpha);
    x2_gifStateDrawQuad(packet, 256, 224, -x2_gifStateBlurOffset, 0, alpha);
    x2_gifStateDrawQuad(packet, 256, 224, 0, x2_gifStateBlurOffset, alpha);
    x2_gifStateDrawQuad(packet, 256, 224, 0, -x2_gifStateBlurOffset, alpha);
    x2_gifStateDrawQuad(packet, 256, 224, x2_gifStateBlurOffset, x2_gifStateBlurOffset, alpha);
    x2_gifStateDrawQuad(packet, 256, 224, -x2_gifStateBlurOffset, x2_gifStateBlurOffset, alpha);
    x2_gifStateDrawQuad(packet, 256, 224, x2_gifStateBlurOffset, -x2_gifStateBlurOffset, alpha);
    x2_gifStateDrawQuad(packet, 256, 224, -x2_gifStateBlurOffset, -x2_gifStateBlurOffset, alpha);

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x2_gifStateReset();
    x2_gifStateAddReg(GS_FRAME_1, GIF_STATE_FRAME(x2_sRender.vram.texture_base));
    x2_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
    x2_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0, 0, 0, 0, GIF_STATE_ONE_BITS));
    x2_gifStateAddReg(GS_XYZF2, GIF_STATE_XY(0, 0));
    x2_gifStateAddReg(GS_XYZF2, GIF_STATE_XY(256, 224));
    x2_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x2_gifStateReset();
    x2_gifStateAddReg(GS_TEXFLUSH, 0);
    x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, 0x80));
    x2_gifStateAddReg(GS_FRAME_1, GIF_STATE_FRAME(x2_sRender.vram.texture_base));
    x2_gifStateAddReg(GS_TEX0_1, GIF_STATE_TEX0(x2_sRender.vram.work_buffer_base));
    x2_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x7F, 0x7F, 0x7F, 0x7F, GIF_STATE_ONE_BITS));
    x2_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
    x2_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x2_gifStateAddReg(GS_XYZF2, GIF_STATE_XY(0, 0));
    x2_gifStateAddReg(GS_UV, GS_SET_UV(256 << 4, 224 << 4));
    x2_gifStateAddReg(GS_XYZF2, GIF_STATE_XY(halfWidth, halfHeight));
    x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, 0x30 / x2_gifStateBlurDivisor));
    x2_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    x2_gifStateDrawQuad(packet, 128, 112, x2_gifStateBlurOffset * 2, 0, (int)(alphaScale * 1.5f));
    x2_gifStateDrawQuad(packet, 128, 112, -x2_gifStateBlurOffset * 2, 0, (int)(alphaScale * 1.5f));
    x2_gifStateDrawQuad(packet, 128, 112, 0, x2_gifStateBlurOffset * 2, (int)(alphaScale * 1.5f));
    x2_gifStateDrawQuad(packet, 128, 112, 0, -x2_gifStateBlurOffset * 2, (int)(alphaScale * 1.5f));
    x2_gifStateDrawQuad(packet, 128, 112, x2_gifStateBlurOffset * 2, x2_gifStateBlurOffset * 2, (int)(alphaScale * 1.5f));
    x2_gifStateDrawQuad(packet, 128, 112, -x2_gifStateBlurOffset * 2, x2_gifStateBlurOffset * 2, (int)(alphaScale * 1.5f));
    x2_gifStateDrawQuad(packet, 128, 112, x2_gifStateBlurOffset * 2, -x2_gifStateBlurOffset * 2, (int)(alphaScale * 1.5f));
    x2_gifStateDrawQuad(packet, 128, 112, -x2_gifStateBlurOffset * 2, -x2_gifStateBlurOffset * 2, (int)(alphaScale * 1.5f));

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x2_gifStateReset();
    x2_gifStateAddReg(GS_FRAME_1, GIF_STATE_FRAME(x2_sRender.vram.texture_base));
    x2_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
    x2_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0, 0, 0, 0, GIF_STATE_ONE_BITS));
    x2_gifStateAddReg(GS_XYZF2, GIF_STATE_XY(0, 0));
    x2_gifStateAddReg(GS_XYZF2, GIF_STATE_XY(halfWidth, halfHeight));
    x2_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x2_gifStateReset();
    x2_gifStateAddReg(GS_TEXFLUSH, 0);
    x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, 0x80));
    x2_gifStateAddReg(GS_FRAME_1, GIF_STATE_FRAME(x2_sRender.vram.texture_base));
    x2_gifStateAddReg(GS_TEX0_1, GIF_STATE_TEX0(x2_sRender.vram.work_buffer_base));
    x2_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x7F, 0x7F, 0x7F, 0x7F, GIF_STATE_ONE_BITS));
    x2_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
    x2_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x2_gifStateAddReg(GS_XYZF2, GIF_STATE_XY(0, 0));
    x2_gifStateAddReg(GS_UV, GS_SET_UV(256 << 4, 224 << 4));
    x2_gifStateAddReg(GS_XYZF2, GIF_STATE_XY(85, 74));
    x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, 0x30 / x2_gifStateBlurDivisor));
    x2_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    x2_gifStateDrawQuad(packet, 85, 74, x2_gifStateBlurOffset * 2, x2_gifStateBlurOffset * 2, (int)(alphaScale * 2.0f));
    x2_gifStateDrawQuad(packet, 85, 74, -x2_gifStateBlurOffset * 2, x2_gifStateBlurOffset * 2, (int)(alphaScale * 2.0f));
    x2_gifStateDrawQuad(packet, 85, 74, x2_gifStateBlurOffset * 2, -x2_gifStateBlurOffset * 2, (int)(alphaScale * 2.0f));
    x2_gifStateDrawQuad(packet, 85, 74, -x2_gifStateBlurOffset * 2, -x2_gifStateBlurOffset * 2, (int)(alphaScale * 2.0f));

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x2_gifStateReset();
    x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, 0x7F));
    x2_gifStateAddReg(GS_FRAME_1, GIF_STATE_FRAME(x2_sRender.display_buffer_base));
    x2_gifStateAddReg(GS_TEX0_1, GIF_STATE_TEX0(x2_sRender.vram.work_buffer_base));
    x2_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x7F, 0x7F, 0x7F, 0x7F, GIF_STATE_ONE_BITS));
    x2_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    x2_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x2_gifStateAddReg(GS_XYZF2, GIF_STATE_XY(0, 0));
    x2_gifStateAddReg(GS_UV, GS_SET_UV(256 << 4, 224 << 4));
    x2_gifStateAddReg(GS_XYZF2, GIF_STATE_XY(GIF_STATE_WIDTH, GIF_STATE_HEIGHT));
    x2_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(x2_sRender.display_buffer_base, 8, GS_PSMCT32, 0));
    x2_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
}

/* A screen position of the break effect, in pixels. */
typedef struct GifBreakXY {
    f32 x;
    f32 y;
} GifBreakXY;

#define GIF_SCREEN_RIGHT 511.0f
#define GIF_SCREEN_BOTTOM 447.0f
#define GIF_SET_POINT(point, px, py) ((point)[0].f = (px), (point)[1].f = (py))
#define GIF_SET_VERTEX(vertex, source) ((vertex)[0].f = (source)[0].f, (vertex)[1].f = (source)[1].f)

/* Breaks the screen into 24 shards around the impact triangle `points`: the triangle's top,
 * left, bottom and right corners are joined to the screen corners, giving eight triangles, and
 * each of them is split at its centroid into three shards. */
void x2_gifStateBuildBreakShards(GifBreakShard *shards, GifBreakPoint *points) {
    GifQuad wedge[8][3];
    GifBreakXY center;
    int i;
    int top;
    int left;
    int bottom;
    int right;
    int otherPoint;
    f32 angle;

    top = 0;
    otherPoint = 0;
    for (i = 0; i < 3; i++) {
        if (points[i].y < points[top].y) {
            top = i;
        }
    }
    left = 0;
    for (i = 0; i < 3; i++) {
        if (points[i].x < points[left].x) {
            left = i;
        }
    }
    bottom = 0;
    for (i = 0; i < 3; i++) {
        if (points[bottom].y < points[i].y) {
            bottom = i;
        }
    }
    right = 0;
    for (i = 0; i < 3; i++) {
        if (points[right].x < points[i].x) {
            right = i;
        }
    }

    if ((top == left && bottom == right) || (top == right && bottom == left)) {
        if ((top == 0 && bottom == 1) || (top == 1 && bottom == 0)) {
            otherPoint = 2;
        }
        if ((top == 1 && bottom == 2) || (top == 2 && bottom == 1)) {
            otherPoint = 0;
        }
        if ((top == 2 && bottom == 0) || (top == 0 && bottom == 2)) {
            otherPoint = 1;
        }
    }

    GIF_SET_POINT(wedge[0][0], points[top].x, points[top].y);
    GIF_SET_POINT(wedge[0][1], 0.0f, 0.0f);
    GIF_SET_POINT(wedge[0][2], GIF_SCREEN_RIGHT, 0.0f);
    GIF_SET_POINT(wedge[1][0], points[left].x, points[left].y);
    GIF_SET_POINT(wedge[1][1], 0.0f, 0.0f);
    GIF_SET_POINT(wedge[1][2], 0.0f, GIF_SCREEN_BOTTOM);
    GIF_SET_POINT(wedge[2][0], points[bottom].x, points[bottom].y);
    GIF_SET_POINT(wedge[2][1], 0.0f, GIF_SCREEN_BOTTOM);
    GIF_SET_POINT(wedge[2][2], GIF_SCREEN_RIGHT, GIF_SCREEN_BOTTOM);
    GIF_SET_POINT(wedge[3][0], points[right].x, points[right].y);
    GIF_SET_POINT(wedge[3][1], GIF_SCREEN_RIGHT, 0.0f);
    GIF_SET_POINT(wedge[3][2], GIF_SCREEN_RIGHT, GIF_SCREEN_BOTTOM);

    if (left == top && right != bottom) {
        GIF_SET_POINT(wedge[4][0], points[right].x, points[right].y);
        GIF_SET_POINT(wedge[4][1], points[top].x, points[top].y);
        GIF_SET_POINT(wedge[4][2], GIF_SCREEN_RIGHT, 0.0f);
        GIF_SET_POINT(wedge[5][0], points[bottom].x, points[bottom].y);
        GIF_SET_POINT(wedge[5][1], points[top].x, points[top].y);
        GIF_SET_POINT(wedge[5][2], 0.0f, GIF_SCREEN_BOTTOM);
        GIF_SET_POINT(wedge[6][0], points[right].x, points[right].y);
        GIF_SET_POINT(wedge[6][1], points[bottom].x, points[bottom].y);
        GIF_SET_POINT(wedge[6][2], GIF_SCREEN_RIGHT, GIF_SCREEN_BOTTOM);
    } else if (left == bottom && right != top) {
        GIF_SET_POINT(wedge[4][0], points[top].x, points[top].y);
        GIF_SET_POINT(wedge[4][1], points[bottom].x, points[bottom].y);
        GIF_SET_POINT(wedge[4][2], 0.0f, 0.0f);
        GIF_SET_POINT(wedge[5][0], points[bottom].x, points[bottom].y);
        GIF_SET_POINT(wedge[5][1], points[right].x, points[right].y);
        GIF_SET_POINT(wedge[5][2], GIF_SCREEN_RIGHT, GIF_SCREEN_BOTTOM);
        GIF_SET_POINT(wedge[6][0], points[right].x, points[right].y);
        GIF_SET_POINT(wedge[6][1], points[top].x, points[top].y);
        GIF_SET_POINT(wedge[6][2], GIF_SCREEN_RIGHT, 0.0f);
    } else if (left == top && right == bottom) {
        angle = x2_tiWaterVectorAngle(points[left].x - points[bottom].x, points[left].y - points[bottom].y);
        if (x2_tiWaterVectorAngle(points[otherPoint].x - points[bottom].x, points[otherPoint].y - points[bottom].y) <
            angle) {
            GIF_SET_POINT(wedge[4][0], points[bottom].x, points[bottom].y);
            GIF_SET_POINT(wedge[4][1], points[left].x, points[left].y);
            GIF_SET_POINT(wedge[4][2], GIF_SCREEN_RIGHT, 0.0f);
            GIF_SET_POINT(wedge[5][0], points[left].x, points[left].y);
            GIF_SET_POINT(wedge[5][1], points[otherPoint].x, points[otherPoint].y);
            GIF_SET_POINT(wedge[5][2], 0.0f, GIF_SCREEN_BOTTOM);
            GIF_SET_POINT(wedge[6][0], points[otherPoint].x, points[otherPoint].y);
            GIF_SET_POINT(wedge[6][1], points[bottom].x, points[bottom].y);
            GIF_SET_POINT(wedge[6][2], 0.0f, GIF_SCREEN_BOTTOM);
        } else {
            GIF_SET_POINT(wedge[4][0], points[bottom].x, points[bottom].y);
            GIF_SET_POINT(wedge[4][1], points[otherPoint].x, points[otherPoint].y);
            GIF_SET_POINT(wedge[4][2], GIF_SCREEN_RIGHT, 0.0f);
            GIF_SET_POINT(wedge[5][0], points[otherPoint].x, points[otherPoint].y);
            GIF_SET_POINT(wedge[5][1], points[left].x, points[left].y);
            GIF_SET_POINT(wedge[5][2], GIF_SCREEN_RIGHT, 0.0f);
            GIF_SET_POINT(wedge[6][0], points[left].x, points[left].y);
            GIF_SET_POINT(wedge[6][1], points[bottom].x, points[bottom].y);
            GIF_SET_POINT(wedge[6][2], 0.0f, GIF_SCREEN_BOTTOM);
        }
    } else if (left == bottom && right == top) {
        angle = x2_tiWaterVectorAngle(points[right].x - points[bottom].x, points[right].y - points[bottom].y);
        if (angle <
            x2_tiWaterVectorAngle(points[otherPoint].x - points[bottom].x, points[otherPoint].y - points[bottom].y)) {
            GIF_SET_POINT(wedge[4][0], points[right].x, points[right].y);
            GIF_SET_POINT(wedge[4][1], points[bottom].x, points[bottom].y);
            GIF_SET_POINT(wedge[4][2], 0.0f, 0.0f);
            GIF_SET_POINT(wedge[5][0], points[bottom].x, points[bottom].y);
            GIF_SET_POINT(wedge[5][1], points[otherPoint].x, points[otherPoint].y);
            GIF_SET_POINT(wedge[5][2], GIF_SCREEN_RIGHT, GIF_SCREEN_BOTTOM);
            GIF_SET_POINT(wedge[6][0], points[otherPoint].x, points[otherPoint].y);
            GIF_SET_POINT(wedge[6][1], points[right].x, points[right].y);
            GIF_SET_POINT(wedge[6][2], GIF_SCREEN_RIGHT, GIF_SCREEN_BOTTOM);
        } else {
            GIF_SET_POINT(wedge[4][0], points[right].x, points[right].y);
            GIF_SET_POINT(wedge[4][1], points[otherPoint].x, points[otherPoint].y);
            GIF_SET_POINT(wedge[4][2], 0.0f, 0.0f);
            GIF_SET_POINT(wedge[5][0], points[otherPoint].x, points[otherPoint].y);
            GIF_SET_POINT(wedge[5][1], points[bottom].x, points[bottom].y);
            GIF_SET_POINT(wedge[5][2], 0.0f, 0.0f);
            GIF_SET_POINT(wedge[6][0], points[bottom].x, points[bottom].y);
            GIF_SET_POINT(wedge[6][1], points[right].x, points[right].y);
            GIF_SET_POINT(wedge[6][2], GIF_SCREEN_RIGHT, GIF_SCREEN_BOTTOM);
        }
    } else if (right == bottom) {
        GIF_SET_POINT(wedge[4][0], points[bottom].x, points[bottom].y);
        GIF_SET_POINT(wedge[4][1], points[top].x, points[top].y);
        GIF_SET_POINT(wedge[4][2], GIF_SCREEN_RIGHT, 0.0f);
        GIF_SET_POINT(wedge[5][0], points[top].x, points[top].y);
        GIF_SET_POINT(wedge[5][1], points[left].x, points[left].y);
        GIF_SET_POINT(wedge[5][2], 0.0f, 0.0f);
        GIF_SET_POINT(wedge[6][0], points[left].x, points[left].y);
        GIF_SET_POINT(wedge[6][1], points[bottom].x, points[bottom].y);
        GIF_SET_POINT(wedge[6][2], 0.0f, GIF_SCREEN_BOTTOM);
    } else if (right == top) {
        GIF_SET_POINT(wedge[4][0], points[right].x, points[right].y);
        GIF_SET_POINT(wedge[4][1], points[left].x, points[left].y);
        GIF_SET_POINT(wedge[4][2], 0.0f, 0.0f);
        GIF_SET_POINT(wedge[5][0], points[bottom].x, points[bottom].y);
        GIF_SET_POINT(wedge[5][1], points[left].x, points[left].y);
        GIF_SET_POINT(wedge[5][2], 0.0f, GIF_SCREEN_BOTTOM);
        GIF_SET_POINT(wedge[6][0], points[right].x, points[right].y);
        GIF_SET_POINT(wedge[6][1], points[bottom].x, points[bottom].y);
        GIF_SET_POINT(wedge[6][2], GIF_SCREEN_RIGHT, GIF_SCREEN_BOTTOM);
    }

    GIF_SET_POINT(wedge[7][0], points[0].x, points[0].y);
    GIF_SET_POINT(wedge[7][1], points[1].x, points[1].y);
    GIF_SET_POINT(wedge[7][2], points[2].x, points[2].y);

    for (i = 0; i < 8; i++) {
        center = (GifBreakXY){(wedge[i][0][0].f + wedge[i][1][0].f + wedge[i][2][0].f) / 3.0f,
                              (wedge[i][0][1].f + wedge[i][1][1].f + wedge[i][2][1].f) / 3.0f};
        GIF_SET_POINT(shards[i * 3].vertex[0], center.x, center.y);
        GIF_SET_VERTEX(shards[i * 3].vertex[1], wedge[i][0]);
        GIF_SET_VERTEX(shards[i * 3].vertex[2], wedge[i][1]);
        GIF_SET_POINT(shards[i * 3 + 1].vertex[0], center.x, center.y);
        GIF_SET_VERTEX(shards[i * 3 + 1].vertex[1], wedge[i][1]);
        GIF_SET_VERTEX(shards[i * 3 + 1].vertex[2], wedge[i][2]);
        GIF_SET_POINT(shards[i * 3 + 2].vertex[0], center.x, center.y);
        GIF_SET_VERTEX(shards[i * 3 + 2].vertex[1], wedge[i][2]);
        GIF_SET_VERTEX(shards[i * 3 + 2].vertex[2], wedge[i][0]);
    }

    for (i = 0; i < 24; i++) {
        shards[i].center[0].f = (shards[i].vertex[0][0].f + shards[i].vertex[1][0].f + shards[i].vertex[2][0].f) / 3.0f;
        shards[i].center[1].f = (shards[i].vertex[0][1].f + shards[i].vertex[1][1].f + shards[i].vertex[2][1].f) / 3.0f;
        shards[i].center[2].f = 0.0f;
        shards[i].center[3].f = 1.0f;
        shards[i].vertex[0][2].f = 0.0f;
        shards[i].vertex[0][3].f = 1.0f;
        shards[i].vertex[1][2].f = 0.0f;
        shards[i].vertex[1][3].f = 1.0f;
        shards[i].vertex[2][2].f = 0.0f;
        shards[i].vertex[2][3].f = 1.0f;
        shards[i].vertex[0][0].f = (int)(shards[i].vertex[0][0].f - shards[i].center[0].f);
        shards[i].vertex[0][1].f = (int)(shards[i].vertex[0][1].f - shards[i].center[1].f);
        shards[i].vertex[1][0].f = (int)(shards[i].vertex[1][0].f - shards[i].center[0].f);
        shards[i].vertex[1][1].f = (int)(shards[i].vertex[1][1].f - shards[i].center[1].f);
        shards[i].vertex[2][0].f = (int)(shards[i].vertex[2][0].f - shards[i].center[0].f);
        shards[i].vertex[2][1].f = (int)(shards[i].vertex[2][1].f - shards[i].center[1].f);
        {
            int sign[2] = {1, -1};

            shards[i].spin[0].f = (x2_xglSRand() % 20 + 30) * sign[x2_xglSRand() & 1] * 3.141592 / 180.0;
            shards[i].spin[1].f = (x2_xglSRand() % 20 + 30) * sign[x2_xglSRand() & 1] * 3.141592 / 180.0;
        }
        shards[i].spin[2].f = 0.0f;
        shards[i].spin[3].f = 1.0f;
        if (shards[i].center[0].f >= 256.0f) {
            shards[i].speed.f = ((512.0f - shards[i].center[0].f) / 256.0f * 30.0f + 5.0f) * 0.01f;
        } else {
            shards[i].speed.f = (shards[i].center[0].f / 256.0f * 30.0f + 5.0f) * 0.01f;
        }
        shards[i].fall.f = 0.0f;
    }

    for (i = 0; i < 24; i++) {
        QuadwordCopy(shards[i].vertex[3], shards[i].vertex[0]);
        QuadwordCopy(shards[i].vertex[4], shards[i].vertex[1]);
        QuadwordCopy(shards[i].vertex[5], shards[i].vertex[2]);
        shards[i].vertex[3][2].f -= 10.0f;
        shards[i].vertex[4][2].f -= 10.0f;
        shards[i].vertex[5][2].f -= 10.0f;
        QuadwordCopy(shards[i].vertex[6], shards[i].vertex[0]);
        QuadwordCopy(shards[i].vertex[7], shards[i].vertex[3]);
        QuadwordCopy(shards[i].vertex[8], shards[i].vertex[4]);
        QuadwordCopy(shards[i].vertex[9], shards[i].vertex[0]);
        QuadwordCopy(shards[i].vertex[10], shards[i].vertex[4]);
        QuadwordCopy(shards[i].vertex[11], shards[i].vertex[1]);
        QuadwordCopy(shards[i].vertex[12], shards[i].vertex[0]);
        QuadwordCopy(shards[i].vertex[13], shards[i].vertex[3]);
        QuadwordCopy(shards[i].vertex[14], shards[i].vertex[5]);
        QuadwordCopy(shards[i].vertex[15], shards[i].vertex[0]);
        QuadwordCopy(shards[i].vertex[16], shards[i].vertex[5]);
        QuadwordCopy(shards[i].vertex[17], shards[i].vertex[2]);
        QuadwordCopy(shards[i].vertex[18], shards[i].vertex[1]);
        QuadwordCopy(shards[i].vertex[19], shards[i].vertex[2]);
        QuadwordCopy(shards[i].vertex[20], shards[i].vertex[4]);
        QuadwordCopy(shards[i].vertex[21], shards[i].vertex[2]);
        QuadwordCopy(shards[i].vertex[22], shards[i].vertex[4]);
        QuadwordCopy(shards[i].vertex[23], shards[i].vertex[5]);
    }
}

#define GIF_BREAK_VERTICES 24
/* Projection depth of the shards: a vertex at z is scaled by (z + depth) / depth. */
#define GIF_BREAK_DEPTH 300.0f
/* The part of the break (1 - ratio) over which the shards spin up. */
#define GIF_BREAK_SPIN_UP 0.05f
/* How fast the spin grows once a shard falls. */
#define GIF_BREAK_SPIN_GROWTH 8.0f
/* Above this ratio the falling shards speed up; below it they come back. */
#define GIF_BREAK_TURN_RATIO 0.5f

/* Moves one shard for the break ratio (1 down to 0). The shard spins up over the first part of the
 * break and then keeps its angle; once 1 - ratio passes its speed it falls: the spin grows and the
 * fall count goes up each frame while the ratio is above one half, below it the angle is reset and
 * the count goes down again while sub-window 0 is on. Its vertices are rotated (X, then Y), projected
 * and moved to its centre, sideways away from the screen middle by twice the squared fall count. */
void x2_gifBreakShardUpdate(GifBreakShard *shard, f32 ratio) {
    Matrix4 matrix;
    Vector4 angle;
    float progress = 1.0f - ratio;
    float depth;
    int i;

    if (shard->speed.f < progress) {
        if (GIF_BREAK_TURN_RATIO < ratio) {
            float scale = (progress - shard->speed.f) * GIF_BREAK_SPIN_GROWTH + 1.0f;

            shard->angle[3].f = 1.0f;
            angle.w = 1.0f;
            shard->fall.i++;
            angle.x = shard->angle[0].f = shard->spin[0].f * scale;
            angle.y = shard->angle[1].f = shard->spin[1].f * scale;
            angle.z = shard->angle[2].f = shard->spin[2].f * scale;
        } else {
            if (shard->fall.i > 0 && x2_gifStatus.subWindow[0] != 0) {
                shard->fall.i--;
            }
            angle.x = 0.0f;
            angle.y = 0.0f;
            angle.z = 0.0f;
        }
    } else if (GIF_BREAK_SPIN_UP < progress) {
        angle.x = shard->angle[0].f;
        angle.y = shard->angle[1].f;
        angle.z = shard->angle[2].f;
        angle.w = shard->angle[3].f;
    } else {
        float scale = progress / GIF_BREAK_SPIN_UP;

        shard->angle[3].f = 1.0f;
        angle.w = 1.0f;
        angle.x = shard->angle[0].f = shard->spin[0].f * scale;
        angle.y = shard->angle[1].f = shard->spin[1].f * scale;
        angle.z = shard->angle[2].f = shard->spin[2].f * scale;
    }
    x2_xglCurSetRotateX(angle.x);
    x2_xglCurMulRotateY(angle.y);
    x2_xglCurMatrixGet(matrix);
    for (i = 0; i < GIF_BREAK_VERTICES; i++) {
        /* A GifQuad has the layout of a Vector4. */
        x2_xglCurApplyVector((Vector4 *)shard->projected[i], (Vector4 *)shard->vertex[i]);
        depth = (shard->projected[i][2].f + GIF_BREAK_DEPTH) / GIF_BREAK_DEPTH;
        shard->projected[i][0].f *= depth;
        shard->projected[i][1].f *= depth;
    }
    if (shard->fall.i != 0) {
        if (GIF_STATE_WIDTH / 2 <= shard->center[0].f) {
            for (i = 0; i < GIF_BREAK_VERTICES; i++) {
                shard->projected[i][0].f += shard->center[0].f + (float)(shard->fall.i * shard->fall.i) * 2;
                shard->projected[i][1].f += shard->center[1].f;
            }
        } else {
            for (i = 0; i < GIF_BREAK_VERTICES; i++) {
                shard->projected[i][0].f += shard->center[0].f - (float)(shard->fall.i * shard->fall.i) * 2;
                shard->projected[i][1].f += shard->center[1].f;
            }
        }
    } else {
        for (i = 0; i < GIF_BREAK_VERTICES; i++) {
            shard->projected[i][0].f += shard->center[0].f;
            shard->projected[i][1].f += shard->center[1].f;
        }
    }
}

#define GIF_BREAK_SHARDS 24

static GifBreakPoint gifBreakPoints[3];
static GifBreakShard gifBreakShards[GIF_BREAK_SHARDS];
extern char x2_gifBreakFaceBlueTable[8];
extern u32 x2_gifBreakGifTagTemplate[12];

void x2_gifStateDrawBreakShards(XglPacket *packet) {
    int i;
    int j;
    int vertexCount;
    u32 *cursor;
    u32 *gifTag = (void *)GIF_SCRATCHPAD;
    u32 finalAlpha;
    int faceIndex;

    /* ratio runs from 1.0 down to 0: the shards are built at 1.0 and the screen is cleared below 0.5 */
    if (x2_gifStatus.ratio <= 0.0f) {
        x2_gifStateEffectHook[0] = 0;
        return;
    }
    if (x2_gifStatus.ratio == 1.0f || x2_gifStatus.ratio < 0.5f) {
        if (x2_gifStatus.ratio == 1.0f) {
            x2_xglRenderClearDepth();
            gifBreakPoints[0].x = x2_xglSRand() % 200 + 150;
            gifBreakPoints[0].y = x2_xglSRand() % 80 + 70;
            gifBreakPoints[0].z = 0;
            gifBreakPoints[1].x = x2_xglSRand() % 100 + 50;
            gifBreakPoints[1].y = x2_xglSRand() % 100 + 250;
            gifBreakPoints[1].z = 0;
            gifBreakPoints[2].x = x2_xglSRand() % 100 + 350;
            gifBreakPoints[2].y = x2_xglSRand() % 100 + 250;
            gifBreakPoints[2].z = 0;
            memset(gifBreakShards, 0, sizeof(gifBreakShards));
            x2_gifStateBuildBreakShards(gifBreakShards, gifBreakPoints);
        } else {
            x2_xglRenderClearFrame();
            sceVif1PkCnt(packet, 0);
            sceVif1PkOpenDirectHLCode(packet, 0);
            x2_gifStateReset();
            x2_gifStateAddReg(GS_TEXFLUSH, 0);
            x2_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, 0x31, 1));
            x2_gifStateAddReg(GS_TEST_1, 0);
            x2_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(1, 1, 0, 0, 0, 0));
            x2_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(x2_sRender.vram.work_buffer_base, 8, GS_PSMCT32, 0));
            x2_gifStateAddReg(GS_TEX0_1, GIF_STATE_TEX0(x2_sRender.display_buffer_base));
            x2_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, GIF_STATE_ONE_BITS));
            x2_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
            x2_gifStateAddReg(GS_UV, 0);
            x2_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0xFFFFFF));
            x2_gifStateAddReg(GS_UV, GS_SET_UV(0x2000, 0x1C00));
            x2_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(GIF_STATE_WIDTH), GIF_Y(GIF_STATE_HEIGHT), 0xFFFFFF));
            x2_gifStateFlush();
            sceVif1PkCloseDirectHLCode(packet);
        }
    }

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x2_gifStateReset();
    x2_gifStateAddReg(GS_TEXFLUSH, 0);
    x2_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, 0x31, 0));
    x2_gifStateAddReg(GS_TEST_1, 0);
    x2_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(1, 1, 0, 0, 0, 0));
    x2_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(x2_sRender.display_buffer_base, 8, GS_PSMCT32, 0));
    x2_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x28, 0x30, 0x78, 0, GIF_STATE_ONE_BITS));
    x2_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
    x2_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0));
    x2_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(GIF_STATE_WIDTH), GIF_Y(GIF_STATE_HEIGHT), 0));
    x2_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x2_gifStateReset();
    x2_gifStateAddReg(GS_TEXFLUSH, 0);
    x2_gifStateAddReg(GS_FBA_1, 1);
    x2_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
    x2_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(1, 1, 0, 0, 0, 0));
    x2_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(x2_sRender.display_buffer_base, 8, GS_PSMCT32, 0));
    x2_gifStateAddReg(GS_TEX0_1, GIF_STATE_TEX0(x2_sRender.vram.work_buffer_base));
    x2_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, GIF_STATE_ONE_BITS));
    {
        u32 address = (u32)&x2_gifStatus;
        /* the offset is always 0; it keeps a second register copy of the address as the original */
        GifStatusBlock *status = (GifStatusBlock *)(address + ((address & 0xFF) >> 8));
        switch (status->effectAlphaType) {
        case 0: x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, status->effectAlpha)); break;
        case 1: x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, status->effectAlpha)); break;
        case 2: x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(2, 0, 2, 1, x2_gifStatus.effectAlpha)); break;
        default: x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, x2_gifStatus.effectAlpha)); break;
        }
    }
    x2_gifStateAddReg(GS_TEX1_1, 0);
    x2_gifStateAddReg(GS_TEXFLUSH, 0);
    x2_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    for (i = 0; i < GIF_BREAK_SHARDS; i++) {
        cursor = (void *)(GIF_SCRATCHPAD + 0x10);
        vertexCount = 0;
        x2_gifBreakShardUpdate(&gifBreakShards[i], x2_gifStatus.ratio);
        if (gifBreakShards[i].projected[0][0].f < 0.0f && gifBreakShards[i].projected[1][0].f < 0.0f &&
            gifBreakShards[i].projected[2][0].f < 0.0f) {
            continue;
        }
        if (gifBreakShards[i].projected[0][0].f >= 512.0f && gifBreakShards[i].projected[1][0].f >= 512.0f &&
            gifBreakShards[i].projected[2][0].f >= 512.0f) {
            continue;
        }
        for (j = 0; j < GIF_BREAK_VERTICES; j++) {
            faceIndex = j / 3;
            cursor[0] = 0x80;
            cursor[1] = 0x80;
            cursor[2] = x2_gifBreakFaceBlueTable[faceIndex];
            cursor[3] = 0x80;
            cursor[4] = (gifBreakShards[i].vertex[j][0].f + gifBreakShards[i].center[0].f) * 16.0f;
            cursor[5] = (gifBreakShards[i].vertex[j][1].f + gifBreakShards[i].center[1].f) * 16.0f;
            cursor[6] = 0;
            cursor[7] = 0;
            cursor[8] = (x2_gifStateOriginX + gifBreakShards[i].projected[j][0].f) * 16.0f - 8.0f;
            cursor[9] = (x2_gifStateOriginY + gifBreakShards[i].projected[j][1].f) * 16.0f - 9.0f;
            cursor[10] = (u32)gifBreakShards[i].projected[j][2].f + 0xFF0000;
            cursor[11] = 0;
            cursor += 12;
            vertexCount++;
        }
        gifTag = (void *)GIF_SCRATCHPAD;
        gifTag[0] = x2_gifBreakGifTagTemplate[0] | vertexCount;
        gifTag[1] = x2_gifBreakGifTagTemplate[1];
        gifTag[2] = x2_gifBreakGifTagTemplate[2];
        gifTag[3] = x2_gifBreakGifTagTemplate[3];
        sceVif1PkCnt(packet, 0);
        sceVif1PkOpenDirectHLCode(packet, 0);
        sceVif1PkAddDirectDataN(packet, (void *)GIF_SCRATCHPAD, vertexCount * 3 + 1);
        sceVif1PkCloseDirectHLCode(packet);
    }

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x2_gifStateReset();
    x2_gifStateAddReg(GS_TEXFLUSH, 0);
    x2_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, 0x31, 1));
    x2_gifStateAddReg(GS_TEST_1, 0);
    x2_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(1, 1, 0, 0, 0, 0));
    x2_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(x2_sRender.vram.texture_base, 8, GS_PSMCT32, 0));
    x2_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0, 0, 0, 0, GIF_STATE_ONE_BITS));
    x2_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
    x2_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0xFFFFFF));
    x2_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(351), GIF_Y(153), 0xFFFFFF));
    x2_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x2_gifStateReset();
    x2_gifStateAddReg(GS_TEXFLUSH, 0);
    x2_gifStateAddReg(GS_FBA_1, 0);
    x2_gifStateAddReg(GS_TEST_1, GS_SET_TEST(1, 3, 1, 0, 0, 0, 0, 0));
    x2_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(GS_REGION_CLAMP, GS_REGION_CLAMP, 0, 511, 0, 447));
    x2_gifStateAddReg(GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
    x2_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(x2_sRender.vram.texture_base, 8, GS_PSMCT32, 0));
    x2_gifStateAddReg(GS_TEX0_1, GIF_STATE_TEX0(x2_sRender.display_buffer_base));
    x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, 0x80));
    x2_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, GIF_STATE_ONE_BITS));
    x2_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
    x2_gifStateAddReg(GS_UV, 0);
    x2_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0xFFFFFF));
    x2_gifStateAddReg(GS_UV, GS_SET_UV(0x2000, 0x1C00));
    x2_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(175), GIF_Y(153), 0xFFFFFF));
    x2_gifStateAddReg(GS_TEXFLUSH, 0);
    x2_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    for (i = 1; i < 9; i++) {
        int offset[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};

        sceVif1PkCnt(packet, 0);
        sceVif1PkOpenDirectHLCode(packet, 0);
        x2_gifStateReset();
        x2_gifStateAddReg(GS_TEST_1, GS_SET_TEST(1, 3, 0, 0, 0, 0, 0, 0));
        x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, 0x10));
        for (j = 0; j < 4; j++) {
            x2_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
            x2_gifStateAddReg(GS_UV, 0);
            x2_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(offset[j][0] * i), GIF_Y(offset[j][1] * i), 0xFFFFFF));
            x2_gifStateAddReg(GS_UV, GS_SET_UV(0x2000, 0x1C00));
            x2_gifStateAddReg(GS_XYZF2,
                           GS_SET_XYZ(GIF_X(offset[j][0] * i + 175), GIF_Y(offset[j][1] * i + 153), 0xFFFFFF));
        }
        x2_gifStateFlush();
        sceVif1PkCloseDirectHLCode(packet);
    }

    finalAlpha = 0x40;
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x2_gifStateReset();
    x2_gifStateAddReg(GS_TEXFLUSH, 0);
    x2_gifStateAddReg(GS_TEST_1, 0);
    x2_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(1, 1, 0, 0, 0, 0));
    x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, 0x80));
    x2_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(x2_sRender.display_buffer_base, 8, GS_PSMCT32, 0));
    x2_gifStateAddReg(GS_TEX0_1, GIF_STATE_TEX0(x2_sRender.vram.texture_base));
    x2_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, GIF_STATE_ONE_BITS));
    x2_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    x2_gifStateAddReg(GS_UV, GS_SET_UV(0x10, 0x10));
    x2_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0xFFFFFF));
    x2_gifStateAddReg(GS_UV, GS_SET_UV(0xAE0, 0x980));
    x2_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(GIF_STATE_WIDTH), GIF_Y(GIF_STATE_HEIGHT), 0xFFFFFF));
    x2_gifStateAddReg(GS_TEXFLUSH, 1);
    x2_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    /* in the second half of the effect the final blend fades in with the ratio */
    if (!(x2_gifStatus.ratio > 0.5)) {
        finalAlpha = x2_gifStatus.ratio * 64.0f * 2.0f;
    }
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x2_gifStateReset();
    x2_gifStateAddReg(GS_TEXFLUSH, 0);
    x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, 0x40));
    x2_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(x2_sRender.display_buffer_base, 8, GS_PSMCT32, 0));
    x2_gifStateAddReg(GS_TEX0_1, GIF_STATE_TEX0(x2_sRender.draw_buffer_base));
    x2_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0, GIF_STATE_ONE_BITS) | ((u64)finalAlpha << 24));
    x2_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    x2_gifStateAddReg(GS_UV, 0x40);
    x2_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(0), GIF_Y(0), 0xFFFFFF));
    x2_gifStateAddReg(GS_UV, GS_SET_UV(0x1FC0, 0x1C00));
    x2_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(GIF_X(GIF_STATE_WIDTH), GIF_Y(GIF_STATE_HEIGHT), 0xFFFFFF));
    x2_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    if (0.5f < x2_gifStatus.ratio || x2_gifStatus.subWindow[0] != 0) {
        x2_gifStatus.ratio -= x2_gifStatus.ratioStep;
    }
}

int sceGsSyncPath(int, int);

void x2_gifStateClearDepthAndFlip(void) {
    sceGsSyncPath(0, 0);
    x2_xglRenderClearDepth();
    x2_xglRenderCopyDisp2Flip();
}

/*
 * GIF state packet. gifStateNumPacket (numPacket) counts the register pairs queued in
 * gifStatePacket; entry 0 is the GIF tag word, the pairs follow in packed mode (A+D).
 * The assert text "numPacket < (STATEPACKET_MAX - 1)" names both.
 */
static int gifStateNumPacket;
static GifStateQword gifStatePacket[128];

/* GIF tag words: end-of-packet flag in the low word, one register descriptor (NREG = 1) in word 1. */
#define GIF_TAG_EOP 0x8000
#define GIF_TAG_NREG_1 0x10000000

/* Empties the queue and writes the tag header: one register per loop, A+D descriptor. */
void x2_gifStateReset(void) {
    gifStateNumPacket = 0;
    gifStatePacket[0].word[0] = GIF_TAG_EOP;
    gifStatePacket[0].word[1] = GIF_TAG_NREG_1;
    gifStatePacket[0].word[2] = GIF_AD;
    gifStatePacket[0].word[3] = 0;
}

/* The assert text and the file name of the packet queue asserts. */
const char x2_gifStatePacketAssert[40] = "numPacket < (STATEPACKET_MAX - 1)";
const char x2_gifStateSourceFile[24] = "../gifState.euc.c";

/* The queue size the assert names: numPacket < (STATEPACKET_MAX - 1). */
#define STATEPACKET_MAX 0x80

/* Queues the A+D pair (gifAddress, gifData) as the next quadword of gifStatePacket (asserts while the
 * packet is not full). */
void x2_gifStateAddReg(int gifAddress, u64 gifData) {
    if ((unsigned int)gifStateNumPacket >= STATEPACKET_MAX - 1) {
        x2_assertFailed(x2_gifStatePacketAssert, x2_gifStateSourceFile, 37);
    }
    gifStateNumPacket++;
    gifStatePacket[gifStateNumPacket].pair[0] = gifData;
    gifStatePacket[gifStateNumPacket].pair[1] = gifAddress;
}

/* Queues four raw words as one quadword of gifStatePacket (asserts while the packet is not full). */
void x2_gifStateAddRawQword(u32 word0, u32 word1, u32 word2, u32 word3) {
    if ((unsigned int)gifStateNumPacket >= STATEPACKET_MAX - 1) {
        x2_assertFailed(x2_gifStatePacketAssert, x2_gifStateSourceFile, 50);
    }
    gifStateNumPacket++;
    gifStatePacket[gifStateNumPacket].word[0] = word0;
    gifStatePacket[gifStateNumPacket].word[1] = word1;
    gifStatePacket[gifStateNumPacket].word[2] = word2;
    gifStatePacket[gifStateNumPacket].word[3] = word3;
}

/* Sends the queued pairs as one direct VIF transfer of count+1 quadwords (tag + pairs). */
void x2_gifStateFlush(void) {
    XglPacket *packet;
    int count;
    int tag;
    unsigned int byteCount;

    packet = x2_xglPacketGetCurrent();
    count = gifStateNumPacket;
    tag = count | GIF_TAG_EOP;
    byteCount = (count * 0x10) + 0x10;
    if (count != 0) {
        gifStatePacket[0].word[0] = tag;
        sceVif1PkAddDirectDataN(packet, gifStatePacket, byteCount >> 4);
        gifStateNumPacket = 0;
    }
}

/* GS TEXFLUSH with no data. */
void x2_gifStateTexFlush(void) {
    x2_gifStateAddReg(GS_TEXFLUSH, 0);
}

/* GS ALPHA_1: (Cs - Cd) * FIX + Cd with a fixed alpha. */
void x2_gifStateSetAlphaFix(int fixedAlpha) {
    x2_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, fixedAlpha));
}

/* Sets the drawing scissor rectangle (SCISSOR_1). */
void x2_gifStateSetScissor(int minX, int minY, int maxX, int maxY) {
    x2_gifStateAddReg(GS_SCISSOR_1, GS_SET_SCISSOR(minX, maxX, minY, maxY));
}

/* GS ZBUF_1 at page 0 with the Z format code 0x31 in the PSM field. */
void x2_gifStateSetZBufFormat(void) {
    x2_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, 0x31, 0));
}

/* Sets the direction vector of the camera quad effect (a quadword copy into gifStatus.mulColor). */
void x2_nmlModelSetMulColor(Vector4 *color) {
    QuadwordCopy(&x2_gifStatus.mulColor, color);
}

/* Sets the alpha type and the alpha value of the effect (gifStatus +0x0C/+0x10). */
void x2_gifStateSetEffectAlpha(int alphaType, int alpha) {
    x2_gifStatus.effectAlphaType = alphaType;
    x2_gifStatus.effectAlpha = alpha;
}

/* Sets the ratio step of the effect: the draw functions lower the ratio by it each frame. */
void x2_gifStateSetDecrease(f32 decrease) {
    x2_gifStatus.ratioStep = decrease;
}

/* Sets the centre of the effect (gifStatus +0x04/+0x08). */
void x2_gifStateSetCenter(int centerX, int centerY) {
    x2_gifStatus.centerX = centerX;
    x2_gifStatus.centerY = centerY;
}

/* Stores the Z of the camera quad (gifStatus +0x1C). */
void x2_gifStateSetDepth(int value) {
    x2_gifStatus.depth = value;
}

/* Selects the source page of the effect texture: 0 is the display page, 1 the draw page (gifStateSetupContext). */
void x2_gifStateSetFbp(int fbp) {
    x2_gifStatus.fbp = fbp;
}

/* Stores the blur amount of the effect. */
void x2_gifStateSetBlur(int blur) {
    x2_gifStatus.blur = blur;
}

void x2_nmlModelUseSubWindow(unsigned int index, int enabled) {
    if (index < NML_WINDOW_COUNT) {
        x2_gifStatus.subWindow[index] = enabled;
    }
}

void x2_nmlModelSetSubWindowValue(u32 index, f32 value) {
    if (index < 4U) {
        x2_gifStatus.subWindowValue[index] = value;
    }
}

/* The draw function of each effect mode. */
extern GifEffectDraw x2_gifStateEffectDraws[];

/* Selects one of the seven GIF effects: its draw function becomes the effect hook, the state word and a
 * full ratio. */
void x2_gifStateSetMode(int mode) {
    if (mode < GIF_EFFECT_COUNT) {
        x2_gifStatus.state = mode;
        gifStateModeHook = x2_gifStateEffectDraws[mode];
        x2_gifStatus.ratio = 1.0f;
    }
}

void x2_gifStateClearModeHook(void) {
    gifStateModeHook = 0;
}

void x2_gifStateClearScreenAndMessages(void) {
    x2_pxySkipOverlayDraw();
    x2_gifStateClearDepthAndFlip();
    x2_msgStateReset();
}

/* Starts the screen effect: full effect alpha, the decrease rate, source page 1 (draw page), the sub window off,
 * the break shard hook, state GIF_EFFECT_BREAK_SHARDS and ratio 1, then shows panel entry 0x151 at x 0x151, y 0x4E
 * (msg_state.c's msgPanelShowDefault shows the same entry at y 8). */
void x2_gifStateEnableEffect(void) {
    x2_pxySkipOverlayDraw();
    x2_gifStateSetEffectAlpha(0, 0x80);
    x2_gifStateSetDecrease(0.01334f);
    x2_gifStateSetFbp(1);
    x2_nmlModelUseSubWindow(0, 0);
    x2_gifStatus.state = GIF_EFFECT_BREAK_SHARDS;
    x2_gifStatus.ratio = 1.0f;
    x2_gifStateEffectHook[0] = x2_gifStateDrawBreakShards;
    x2_msgPanelShow(0x151, 0x4E);
}

void x2_nmlModelEnableSubWindow0(void) {
    x2_nmlModelUseSubWindow(0U, 1);
}

int x2_gifStateEffectReady(void) {
    if (x2_gifStateEffectHook[0] != 0 && x2_gifStatus.state == GIF_EFFECT_BREAK_SHARDS) {
        if (!(0.5f <= x2_gifStatus.ratio)) {
            return 1;
        }
        return 0;
    }
    return 1;
}

void x2_gifStateDisableEffect(void) {
    x2_gifStatus.ratio = 0.0f;
    x2_gifStateEffectHook[0] = 0;
}

/* The colour of the white screen effect (RGB). */
#define GIF_STATE_WHITE 0xFFFFFF

/* Starts the white screen effect for an actor and sets up its move state (XenoActorUpdateClipSweep, state 3). */
void x2_gifStateStartWhiteShake(struct XenoActor *actor) {
    x2_gifStateSetDepth(GIF_STATE_WHITE);
    x2_gifStateSetCenter(0x100, 0xE0);
    x2_gifStateSetEffectAlpha(0, 100);
    x2_gifStateSetDecrease(0.006f);
    x2_gifStateSetFbp(1);
    x2_gifStateSetBlur(1);
    x2_nmlModelUseSubWindow(0, 0);
    x2_nmlModelUseSubWindow(1, 0);
    x2_gifStateSetMode(GIF_EFFECT_RADIAL_BLUR);
    actor->sweepPhase = -0.6f;
    actor->clipPlaneValue = 3.019999f;
    actor->sweepSpeed = 0.6f;
    actor->clipPlaneCount = 4;
    actor->clipPlaneValue3 = 1.0f;
    actor->moveState = 3;
}

extern int x2_gifStateDrawHookSuppressed;

void x2_gifStateSuppressDrawHook(void) {
    x2_gifStateDrawHookSuppressed = 1;
}

extern void (*gifStateDrawHook)(XglPacket *packet);

void x2_gifStateUpdateDrawHook(void) {
    if (x2_pxyGlowPendingGet() != 0 && x2_gifStateDrawHookSuppressed == 0) {
        gifStateDrawHook = x2_gifStateDrawBlurFrame;
        return;
    }
    x2_gifStateDrawHookSuppressed = 0;
    gifStateDrawHook = 0;
}

/* .data of this file, in address order. */
int x2_gifStateOriginX = 0x700;
int x2_gifStateOriginY = 0x720;
u32 x2_gifStateReservedWords[2] = {0, 0};
GifStateQword x2_gifStateSetupPacket[15] = {
    {{0x0000000000000000ULL, 0x5100000E00000000ULL}}, {{0xD08B400000008001ULL, 0x000EE53531EEEEEEULL}},
    {{0x0000000131000000ULL, 0x000000000000004EULL}}, {{0x0000000000071001ULL, 0x0000000000000047ULL}},
    {{0x0000000000000000ULL, 0x0000000000000014ULL}}, {{0x0000000000000001ULL, 0x000000000000004AULL}},
    {{0x0000000000000000ULL, 0x000000000000004CULL}}, {{0x0000000000000000ULL, 0x0000000000000006ULL}},
    {{0x0000008000000080ULL, 0x0000000000000080ULL}}, {{0x0000000000000000ULL, 0x0000000000000000ULL}},
    {{0x000071F700006FF8ULL, 0x00000000FFFFFFFFULL}}, {{0x00001C0000002000ULL, 0x0000000000000000ULL}},
    {{0x00008DF700008FF8ULL, 0x00000000FFFFFFFFULL}}, {{0x0000000000000000ULL, 0x000000000000003FULL}},
    {{0x0000000000000000ULL, 0x000000000000004AULL}}};
u32 x2_gifRingGifTag[4] = {0x00008000, 0x30AE4000, 0x00000531, 0x00000000};
int x2_gifStateRingCount = 0x5A;
f32 x2_gifBlurMinScale = 0.8f;
u32 x2_gifBlurFanTag[4] = {0x00008000, 0x20AEC000, 0x00000053, 0x00000000};
u32 x2_gifCameraQuadTag[4] = {0x00008000, 0x20AE4000, 0x00000053, 0x00000000};
int x2_gifStateGridStep = 0xA;
u32 x2_gifGridFirstRowTag[4] = {0x00008000, 0x20AE4000, 0x00000053, 0x00000000};
u32 x2_gifGridRowTag[4] = {0x00008000, 0x20AE4000, 0x00000053, 0x00000000};
u32 x2_gifFadeQuadTag[4] = {0x00008000, 0x20AE4000, 0x00000053, 0x00000000};
int x2_gifStateBlurDivisor = 3;
int x2_gifCopyWidth = 0xCC;
int x2_gifCopyHeight = 0xB3;
int x2_gifStateBlurOffset = 1;
int x2_gifStateReservedPad[2] = {0, 0};
char x2_gifBreakFaceBlueTable[] = {-128, -16, -96, -96, -64, -64, -32, -32};
u32 x2_gifBreakGifTagTemplate[12] = {0x00008000, 0x30ADC000, 0x00000531};
GifEffectDraw x2_gifStateEffectDraws[16] = {x2_gifStateDrawRadialBlur, x2_gifStateDrawRing,     x2_gifStateDrawCameraQuad,
                                         x2_gifStateDrawJitterGrid, x2_gifStateDrawFadeQuad, x2_gifStateDrawBreakShards,
                                         x2_gifStateDrawNone};
GifStatusBlock x2_gifStatus = {0};
int x2_gifStateDrawHookSuppressed = 0;
int x2_gifStateSpareFlag = 0;
