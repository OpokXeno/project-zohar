#include "common.h"
#include "main/xgl_camera.h"
#include "main/gs_queue.h"
#include "main/gs_make_frame.h"
#include "main/gs_make_tex0.h"
#include "main/xgl_packet.h"
#include "gs.h"

static long long *gsQueueBase;
static int gsQueueCount;
static void (*gsQueueBeginHandler)(GsQueueContext *context);

/* Qword i of the queue buffer. The base pointer is read through a GsAdPair ** view of gsQueueBase: that typed
   read does not alias the u64 queue stores, which lets the scheduler place the base load as the original does. */
#define GS_QUEUE_BASE (*(GsAdPair **)&gsQueueBase)
#define GS_QUEUE_AT(i) (GS_QUEUE_BASE[i])

/* gsQueueCount read and written through an unsigned view: like GS_QUEUE_BASE this gives the access its own alias
   set, which lets the scheduler move the gsQueueBase store ahead of it as the original does. */
#define GS_QUEUE_INDEX (*(unsigned int *)&gsQueueCount)

/* A batch starts in the scratchpad (SCRATCHPAD_BASE) with a GIF tag qword: the tag (NLOOP 0, patched in by
   gsQueueFlush, EOP set, NREG 1) in the low dword and its register list (GIF_AD) in the high dword. */
#define GS_QUEUE_SCRATCHPAD ((GsAdPair *)SCRATCHPAD_BASE)
#define GS_QUEUE_GIFTAG 0x1000000000008000ULL

/* Qword count at which the kick-vertex forms flush the queue (901). */
#define GS_QUEUE_FLUSH_LIMIT 901

/* PRIM values of the triangle-strip batch: tristrip, Gouraud, texture mapping, alpha blend, UV coordinates (FST). */
#define GS_QUEUE_PRIM_TRISTRIP_TEXTURED 0x15C
#define GS_QUEUE_PRIM_TRISTRIP 0x14C

/* A queue qword viewed as two u64 words. An access through a union may alias anything, so these stores keep
   their order against the count and base accesses (the GIF tag qword, the TEX1 register word) as in the original. */
typedef union GsQueueWords {
    GsAdPair qw;
    u64 word[2];
} GsQueueWords;

extern int x2_gsQueueTextured;
void x2_gsQueueSetFrame(int buffer);
void x2_gsQueueSetTest(void);
void x2_gsQueueSetTexA(void);
void x2_gsQueueSetTex0(int value);
void x2_gsQueueSetBlendColor(int kind, unsigned int color, int halveRgb);

/* The direct GS queue: each gsQueue emitter appends one qword (GS register address in the high word, data in the
   low word) at gsQueueBase[gsQueueCount]. gsQueueFlush sends the queued qwords through the VIF1 direct-HL path. */

/* Far depth (the largest 24-bit Z) for the screen quads below. */

/* gsQuadHalfScreenFill: fills a four-vertex screen quad (x, y, z per vertex) for kind 0 or 1. */
#define GS_QUAD_FAR_Z 16777215.0f

void x2_gsQuadHalfScreenFill(int kind, Vector4 *quad) {
    if (kind < 2U) {
        switch (kind) {
        case 0:
            quad[0].x = 0.0f;
            quad[0].y = 224.0f;
            quad[0].z = GS_QUAD_FAR_Z;
            quad[1].x = 128.0f;
            quad[1].y = 0.0f;
            quad[1].z = GS_QUAD_FAR_Z;
            quad[2].x = 128.0f;
            quad[2].y = 448.0f;
            quad[2].z = GS_QUAD_FAR_Z;
            quad[3].x = 256.0f;
            quad[3].y = 224.0f;
            quad[3].z = GS_QUAD_FAR_Z;
            break;
        case 1:
            quad[0].x = 384.0f;
            quad[0].y = 0.0f;
            quad[0].z = GS_QUAD_FAR_Z;
            quad[1].x = 512.0f;
            quad[1].y = 224.0f;
            quad[1].z = GS_QUAD_FAR_Z;
            quad[2].x = 256.0f;
            quad[2].y = 224.0f;
            quad[2].z = GS_QUAD_FAR_Z;
            quad[3].x = 384.0f;
            quad[3].y = 448.0f;
            quad[3].z = GS_QUAD_FAR_Z;
            break;
        }
    }
}

/* gsQueueBeginTriStrip: starts a batch in the scratchpad packet (GIF tag, FRAME, TEST, texture state, blend,
   PRIM type 4, TEXFLUSH) and stores itself as the begin handler. */
void x2_gsQueueBeginTriStrip(GsQueueContext *context) {
    int textured = context->u.queue.textured;
    int frame = context->u.queue.frame;
    int tex0 = context->u.queue.tex0;
    int color = context->u.queue.color;
    int blendKind = context->u.queue.blend_kind;
    GsAdPair *queue = GS_QUEUE_SCRATCHPAD;

    gsQueueCount = 0;
    ((GsQueueWords *)queue)->word[0] = GS_QUEUE_GIFTAG;
    GS_QUEUE_BASE = queue;
    x2_gsQueueTextured = textured;
    ((GsQueueWords *)queue)[GS_QUEUE_INDEX++].word[1] = GIF_AD;
    queue[gsQueueCount].data = 0;
    queue[gsQueueCount++].reg = GS_TEXFLUSH;
    x2_gsQueueSetFrame(frame);
    x2_gsQueueSetTest();
    if (textured) {
        x2_gsQueueSetTexA();
        x2_gsQueueSetTex0(tex0);
    }
    x2_gsQueueSetBlendColor(blendKind, color, textured);
    if (textured) {
        GS_QUEUE_AT(gsQueueCount).data = GS_SET_PRIM(4, 1, 1, 0, 1, 0, 1, 0, 0);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_PRIM;
    } else {
        GS_QUEUE_AT(gsQueueCount).data = GS_SET_PRIM(4, 1, 0, 0, 1, 0, 1, 0, 0);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_PRIM;
    }
    GS_QUEUE_AT(gsQueueCount).data = 0;
    GS_QUEUE_AT(gsQueueCount++).reg = GS_TEXFLUSH;
    gsQueueBeginHandler = x2_gsQueueBeginTriStrip;
}

/* gsQueueAddPrimTriStrip: PRIM for a triangle strip, textured when the argument is nonzero. */
void x2_gsQueueAddPrimTriStrip(int textured) {
    if (textured) {
        GS_QUEUE_AT(gsQueueCount).data = GS_QUEUE_PRIM_TRISTRIP_TEXTURED;
        GS_QUEUE_AT(gsQueueCount++).reg = GS_PRIM;
    } else {
        GS_QUEUE_AT(gsQueueCount).data = GS_QUEUE_PRIM_TRISTRIP;
        GS_QUEUE_AT(gsQueueCount++).reg = GS_PRIM;
    }
}

/* gsQueueBeginTriFan: starts a triangle fan batch (PRIM type 5) in the scratchpad packet: GIF tag, TEXFLUSH, FRAME,
   TEST, texture state when textured, PRIM, blend state; stores itself as the begin handler. */
void x2_gsQueueBeginTriFan(GsQueueContext *context) {
    int textured = context->u.queue.textured;
    int frame = context->u.queue.frame;
    int tex0 = context->u.queue.tex0;
    int color = context->u.queue.color;
    int blendKind = context->u.queue.blend_kind;
    GsAdPair *queue = GS_QUEUE_SCRATCHPAD;

    gsQueueCount = 0;
    ((GsQueueWords *)queue)->word[0] = GS_QUEUE_GIFTAG;
    GS_QUEUE_BASE = queue;
    x2_gsQueueTextured = textured;
    ((GsQueueWords *)queue)[GS_QUEUE_INDEX++].word[1] = GIF_AD;
    queue[gsQueueCount].data = 0;
    queue[gsQueueCount++].reg = GS_TEXFLUSH;
    x2_gsQueueSetFrame(frame);
    x2_gsQueueSetTest();
    if (textured) {
        x2_gsQueueSetTexA();
        x2_gsQueueSetTex0(tex0);
        GS_QUEUE_AT(gsQueueCount).data = GS_SET_PRIM(5, 1, 1, 0, 1, 0, 1, 0, 0);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_PRIM;
    } else {
        GS_QUEUE_AT(gsQueueCount).data = GS_SET_PRIM(5, 1, 0, 0, 1, 0, 1, 0, 0);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_PRIM;
    }
    x2_gsQueueSetBlendColor(blendKind, color, textured);
    gsQueueBeginHandler = x2_gsQueueBeginTriFan;
}

/* gsQueueBeginLines: starts a line batch (PRIM type 1) in the scratchpad packet: GIF tag, TEXFLUSH, FRAME, TEST,
   texture state when textured, PRIM, blend state; stores itself as the begin handler. */
void x2_gsQueueBeginLines(GsQueueContext *context) {
    int textured = context->u.queue.textured;
    int frame = context->u.queue.frame;
    int tex0 = context->u.queue.tex0;
    int color = context->u.queue.color;
    int blendKind = context->u.queue.blend_kind;
    GsAdPair *queue = GS_QUEUE_SCRATCHPAD;

    gsQueueCount = 0;
    ((GsQueueWords *)queue)->word[0] = GS_QUEUE_GIFTAG;
    GS_QUEUE_BASE = queue;
    x2_gsQueueTextured = textured;
    ((GsQueueWords *)queue)[GS_QUEUE_INDEX++].word[1] = GIF_AD;
    queue[gsQueueCount].data = 0;
    queue[gsQueueCount++].reg = GS_TEXFLUSH;
    x2_gsQueueSetFrame(frame);
    x2_gsQueueSetTest();
    if (textured) {
        x2_gsQueueSetTexA();
        x2_gsQueueSetTex0(tex0);
        GS_QUEUE_AT(gsQueueCount).data = GS_SET_PRIM(1, 1, 1, 0, 1, 0, 1, 0, 0);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_PRIM;
    } else {
        GS_QUEUE_AT(gsQueueCount).data = GS_SET_PRIM(1, 1, 0, 0, 1, 0, 1, 0, 0);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_PRIM;
    }
    x2_gsQueueSetBlendColor(blendKind, color, textured);
    gsQueueBeginHandler = x2_gsQueueBeginLines;
}

/* gsQueueBeginSprites: starts a sprite batch (PRIM type 6) in the scratchpad packet: GIF tag, TEXFLUSH, FRAME, TEST,
   texture state when textured, PRIM, blend state; stores itself as the begin handler. */
void x2_gsQueueBeginSprites(GsQueueContext *context) {
    int textured = context->u.queue.textured;
    int frame = context->u.queue.frame;
    int tex0 = context->u.queue.tex0;
    int color = context->u.queue.color;
    int blendKind = context->u.queue.blend_kind;
    GsAdPair *queue = GS_QUEUE_SCRATCHPAD;

    gsQueueCount = 0;
    ((GsQueueWords *)queue)->word[0] = GS_QUEUE_GIFTAG;
    GS_QUEUE_BASE = queue;
    x2_gsQueueTextured = textured;
    ((GsQueueWords *)queue)[GS_QUEUE_INDEX++].word[1] = GIF_AD;
    queue[gsQueueCount].data = 0;
    queue[gsQueueCount++].reg = GS_TEXFLUSH;
    x2_gsQueueSetFrame(frame);
    x2_gsQueueSetTest();
    if (textured) {
        x2_gsQueueSetTexA();
        x2_gsQueueSetTex0(tex0);
        GS_QUEUE_AT(gsQueueCount).data = GS_SET_PRIM(6, 1, 1, 0, 1, 0, 1, 0, 0);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_PRIM;
    } else {
        GS_QUEUE_AT(gsQueueCount).data = GS_SET_PRIM(6, 1, 0, 0, 1, 0, 1, 0, 0);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_PRIM;
    }
    x2_gsQueueSetBlendColor(blendKind, color, textured);
    gsQueueBeginHandler = x2_gsQueueBeginSprites;
}

/* gsQueueAddTexturedQuad: four vertices, UV and XYZ qwords; the second row carries the kick.
   The rows are addressed as *(uv + n) / *(pos + n): the uv[n] / pos[n] / &uv[n][0] / n-index-variable forms compile
   to different operand order (2 to 4 differing rows in this function). */
void x2_gsQueueAddTexturedQuad(XglPacket *packet, float pos[][4], float uv[][4], GsQueueContext *context) {
    int row, col;
    for (row = 0; row < 2; row++) {
        for (col = 0; col < 2; col++) {
            float *u = *(uv + row * 2 + col);
            GS_QUEUE_AT(gsQueueCount).data = (u64)(u[0] * 16.0f) | ((u64)(u[1] * 16.0f) << 16);
            GS_QUEUE_AT(gsQueueCount++).reg = GS_UV;
            if (row == 1) {
                float *p = *(pos + row * 2 + col);
                GS_QUEUE_AT(gsQueueCount).data = (u64)(int)((p[0] + 1792.0f) * 16.0f) |
                                                 ((u64)(int)((p[1] + 1824.0f) * 16.0f) << 16) | ((u64)p[2] << 32);
                GS_QUEUE_AT(gsQueueCount++).reg = GS_XYZF2;
            } else {
                float *p = *(pos + row * 2 + col);
                GS_QUEUE_AT(gsQueueCount).data = (u64)(int)((p[0] + 1792.0f) * 16.0f) |
                                                 ((u64)(int)((p[1] + 1824.0f) * 16.0f) << 16) | ((u64)p[2] << 32);
                GS_QUEUE_AT(gsQueueCount++).reg = GS_XYZ3;
            }
        }
    }
    if (gsQueueCount >= GS_QUEUE_FLUSH_LIMIT) {
        x2_gsQueueFlush(packet);
        x2_gsQueueRestart(context);
    }
}

/* gsQueueAddTriangle: queues a textured triangle, UV then XYZ for each of the three vertices; the third XYZ uses
   XYZF2 (drawing kick), the first two XYZF3 (no kick). Flushes and restarts the batch when the queue is full.
   The vertices are addressed as a byte offset plus the array base, and the positions are read through the
   DoublewordVector4 union view: plain &uv[i] / &pos[i] indexing compiles to a different operand order
   (4 differing rows), so the byte-offset form is kept. */
void x2_gsQueueAddTriangle(XglPacket *packet, DoublewordVector4 *pos, Vector4 *uv, GsQueueContext *context) {
    int i;
    for (i = 0; i < 3; i++) {
        int offset = i * sizeof(Vector4);
        Vector4 *texCoord = (Vector4 *)(offset + (int)uv);
        GS_QUEUE_AT(gsQueueCount).data = (u64)(texCoord->x * 16.0f) | ((u64)(texCoord->y * 16.0f) << 16);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_UV;
        {
            DoublewordVector4 *vertex = (DoublewordVector4 *)(offset + (int)pos);
            GS_QUEUE_AT(gsQueueCount).data = (u64)(int)((vertex->vector.x + 1792.0f) * 16.0f) |
                                             ((u64)(int)((vertex->vector.y + 1824.0f) * 16.0f) << 16) |
                                             ((u64)vertex->vector.z << 32);
        }
        if (i == 2) {
            GS_QUEUE_AT(gsQueueCount++).reg = GS_XYZF2;
        } else {
            GS_QUEUE_AT(gsQueueCount++).reg = GS_XYZ3;
        }
    }
    if (gsQueueCount >= GS_QUEUE_FLUSH_LIMIT) {
        x2_gsQueueFlush(packet);
        x2_gsQueueRestart(context);
    }
}

/* gsQueueBeginPoints: starts a point batch (PRIM type 0): GIF tag, FRAME, TEST (depth test, alpha test off),
   TEX0 and TEX1 when textured, PRIM, blend state; stores itself as the begin handler. */
void x2_gsQueueBeginPoints(GsQueueContext *context) {
    int frame = context->u.queue.frame;
    int tex0 = context->u.queue.tex0;
    int textured = context->u.queue.textured;
    int color = context->u.queue.color;
    int blendKind = context->u.queue.blend_kind;

    GsAdPair *queue = GS_QUEUE_SCRATCHPAD;

    gsQueueCount = 0;
    ((GsQueueWords *)queue)->word[0] = GS_QUEUE_GIFTAG;
    GS_QUEUE_BASE = queue;
    x2_gsQueueTextured = textured;
    ((GsQueueWords *)queue)[GS_QUEUE_INDEX++].word[1] = GIF_AD;
    x2_gsQueueSetFrame(frame);
    ((GsAdPair *)gsQueueBase)[gsQueueCount].data = GS_SET_TEST(0, 0, 0, 1, 0, 0, 1, 3);
    ((GsAdPair *)gsQueueBase)[gsQueueCount++].reg = GS_TEST_1;
    if (textured) {
        x2_gsQueueSetTex0(tex0);
        GS_QUEUE_AT(gsQueueCount).data = GS_SET_TEX1(1, 0, 1, 1, 0, 0, 0);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_TEX1_1;
        GS_QUEUE_AT(gsQueueCount).data = GS_SET_PRIM(0, 1, 1, 0, 1, 0, 1, 0, 0);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_PRIM;
    } else {
        GS_QUEUE_AT(gsQueueCount).data = GS_SET_PRIM(0, 1, 0, 0, 1, 0, 1, 0, 0);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_PRIM;
    }
    x2_gsQueueSetBlendColor(blendKind, color, textured);
    gsQueueBeginHandler = x2_gsQueueBeginPoints;
}

/* gsQueueAddTexturedKickVertex: one kick vertex, UV first when textured, flush at 901 qwords (GS_QUEUE_FLUSH_LIMIT). */
void x2_gsQueueAddTexturedKickVertex(XglPacket *packet, Vector4 *pos, Vector4 *uv, GsQueueContext *context) {
    if (x2_gsQueueTextured) {
        GS_QUEUE_AT(gsQueueCount).data = (u64)(uv->x * 16.0f) | ((u64)(uv->y * 16.0f) << 16);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_UV;
    }
    ((GsAdPair *)gsQueueBase)[gsQueueCount].data =
        (u64)(int)((pos->x + 1792.0f) * 16.0f) | ((u64)(int)((pos->y + 1824.0f) * 16.0f) << 16) | ((u64)pos->z << 32);
    ((GsAdPair *)gsQueueBase)[gsQueueCount++].reg = GS_XYZF2;
    if (gsQueueCount >= GS_QUEUE_FLUSH_LIMIT) {
        x2_gsQueueFlush(packet);
        x2_gsQueueRestart(context);
    }
}

/* gsQueueAddTexturedVertex: one vertex without kick, UV first when textured. */
void x2_gsQueueAddTexturedVertex(XglPacket *unused, Vector4 *pos, Vector4 *uv, GsQueueContext *context) {
    if (x2_gsQueueTextured) {
        GS_QUEUE_AT(gsQueueCount).data = (u64)(uv->x * 16.0f) | ((u64)(uv->y * 16.0f) << 16);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_UV;
    }
    ((GsAdPair *)gsQueueBase)[gsQueueCount].data =
        (u64)(int)((pos->x + 1792.0f) * 16.0f) | ((u64)(int)((pos->y + 1824.0f) * 16.0f) << 16) | ((u64)pos->z << 32);
    ((GsAdPair *)gsQueueBase)[gsQueueCount++].reg = GS_XYZ3;
}

/* gsQueueAddKickVertex: one untextured kick vertex; flushes and restarts the batch when the queue is full. */
void x2_gsQueueAddKickVertex(XglPacket *packet, Vector4 *pos, GsQueueContext *context) {
    int x = (pos->x + 1792.0f) * 16.0f;
    int y = (pos->y + 1824.0f) * 16.0f;

    GS_QUEUE_AT(gsQueueCount).data = (u64)x | ((u64)y << 16) | ((u64)pos->z << 32);
    GS_QUEUE_AT(gsQueueCount++).reg = GS_XYZF2;
    if (gsQueueCount >= GS_QUEUE_FLUSH_LIMIT) {
        x2_gsQueueFlush(packet);
        x2_gsQueueRestart(context);
    }
}

/* gsQueueAddVertex: one untextured vertex without kick. */
void x2_gsQueueAddVertex(XglPacket *unused, Vector4 *pos, GsQueueContext *batch) {
    int x = (pos->x + 1792.0f) * 16.0f;
    int y = (pos->y + 1824.0f) * 16.0f;
    GS_QUEUE_AT(gsQueueCount).data = (u64)x | ((u64)y << 16) | ((u64)pos->z << 32);
    GS_QUEUE_AT(gsQueueCount++).reg = GS_XYZ3;
}

void x2_gsQueueAddRgbaq(unsigned int color, int halveRgb);

/* gsQueueAddColor: appends an RGBAQ color; at 901 qwords it flushes and restarts the batch. */
void x2_gsQueueAddColor(XglPacket *packet, int color, GsQueueContext *context) {
    x2_gsQueueAddRgbaq(color, context->u.queue.textured);
    if (gsQueueCount >= GS_QUEUE_FLUSH_LIMIT) {
        x2_gsQueueFlush(packet);
        x2_gsQueueRestart(context);
    }
}

/* gsQueueAddContextColor: as gsQueueAddColor, the color is taken from the context. */
void x2_gsQueueAddContextColor(XglPacket *packet, GsQueueContext *context) {
    x2_gsQueueAddRgbaq(context->u.queue.color, context->u.queue.textured);
    if (gsQueueCount >= GS_QUEUE_FLUSH_LIMIT) {
        x2_gsQueueFlush(packet);
        x2_gsQueueRestart(context);
    }
}

/* gsQueueRestart: calls the batch-begin handler stored in gsQueueBeginHandler. */
void x2_gsQueueRestart(GsQueueContext *context) {
    gsQueueBeginHandler(context);
}

/* gsQueueFlush: the first qword counts the queued qwords, then the packet is sent in direct-HL mode. */
void x2_gsQueueFlush(XglPacket *packet) {
    *gsQueueBase += gsQueueCount - 1;
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    sceVif1PkAddDirectDataN(packet, gsQueueBase, gsQueueCount);
    sceVif1PkCloseDirectHLCode(packet);
}

/* gsQueueSetFrame: appends the FRAME_1 register (GS_FRAME_1). */
void x2_gsQueueSetFrame(int buffer) {
    u64 frame = x2_gsMakeFrame(buffer, 0);

    GS_QUEUE_AT(gsQueueCount).data = frame;
    GS_QUEUE_AT(gsQueueCount++).reg = GS_FRAME_1;
}

u64 x2_gsQueueTex0Value(int value);

/* gsQueueSetTex0: appends the TEX0_1 register (0x06). */
void x2_gsQueueSetTex0(int value) {
    u64 tex0 = x2_gsQueueTex0Value(value);

    GS_QUEUE_AT(gsQueueCount).data = tex0;
    GS_QUEUE_AT(gsQueueCount++).reg = GS_TEX0_1;
}

/* gsQueueSetBlendColor: appends ALPHA_1 for the blend kind, then gsQueueAddRgbaq. */
void x2_gsQueueSetBlendColor(int kind, unsigned int color, int halveRgb) {
    switch (kind) {
    case 1:
        GS_QUEUE_AT(gsQueueCount).data = GS_SET_ALPHA(0, 2, 0, 1, 0);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_ALPHA_1;
        break;
    case 2:
        GS_QUEUE_AT(gsQueueCount).data = GS_SET_ALPHA(2, 0, 0, 1, 0);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_ALPHA_1;
        break;
    case 3:
        GS_QUEUE_AT(gsQueueCount).data = GS_SET_ALPHA(0, 1, 0, 2, 0);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_ALPHA_1;
        break;
    case 0:
    default:
        GS_QUEUE_AT(gsQueueCount).data = GS_SET_ALPHA(0, 1, 0, 1, 0);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_ALPHA_1;
        break;
    }
    x2_gsQueueAddRgbaq(color, halveRgb);
}

/* gsQueueAddRgbaq: appends an RGBAQ qword; the flag halves R, G and B. */
void x2_gsQueueAddRgbaq(unsigned int color, int halveRgb) {
    if (halveRgb) {
        GS_QUEUE_AT(gsQueueCount).data = (color & 0xFF000000) | (((color & 0xFF0000) >> 1) & 0xFF0000) |
                                         ((color >> 1) & 0x7F00) | ((color & 0xFF) >> 1);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_RGBAQ;
    } else {
        GS_QUEUE_AT(gsQueueCount).data = color;
        GS_QUEUE_AT(gsQueueCount++).reg = GS_RGBAQ;
    }
}

extern int x2_gsQueueAlphaTest;
extern int x2_gsQueueTexAlphaExpand;

/* gsQueueSetAlphaFlags: stores the texture-alpha expand flag and the alpha-test flag. */
void x2_gsQueueSetAlphaFlags(int texAlphaExpand, int alphaTest, int unusedArg) {
    x2_gsQueueTexAlphaExpand = texAlphaExpand;
    x2_gsQueueAlphaTest = alphaTest;
}

/* gsQueueSetTest: appends TEST_1 (0x47), with alpha test when gsQueueAlphaTest is 1. */
void x2_gsQueueSetTest(void) {
    /* The original compares against a zero local before the != 1 test; the byte-exact branch order needs it. */
    int off = 0;

    if (x2_gsQueueAlphaTest == off || x2_gsQueueAlphaTest != 1) {
        GS_QUEUE_AT(gsQueueCount).data = GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 3);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_TEST_1;
    } else {
        GS_QUEUE_AT(gsQueueCount).data = GS_SET_TEST(1, 6, 0, 0, 0, 0, 1, 3);
        GS_QUEUE_AT(gsQueueCount++).reg = GS_TEST_1;
    }
}

/* gsQueueSetClamp: appends CLAMP_1 (0x08). */
void x2_gsQueueSetClamp(XglPacket *unused, int mode, int value) {
    if (mode) {
        gsQueueBase[gsQueueCount * 2] = ((u64)(value ^ 0x3FF) << 24) | 0x1C0F;
    } else {
        gsQueueBase[gsQueueCount * 2] = ((u64)(value ^ 0x3FF) << 4) | 0x20000000FULL;
    }
    gsQueueBase[gsQueueCount++ * 2 + 1] = GS_CLAMP_1;
}

/* gsQueueTex0Value: the TEX0_1 data for a texture word, with the flag from gsQueueAlphaTest. */
u64 x2_gsQueueTex0Value(int value) {
    /* Zero local: 'flag' doubles as the compare operand and the 0 argument, as in the original. */
    int flag = 0;
    if ((x2_gsQueueAlphaTest == flag) || (x2_gsQueueAlphaTest != 1)) {
        return x2_gsMakeTex0(value, flag);
    }
    return x2_gsMakeTex0(value, 1);
}

/* gsQueueSetTexA: appends TEXA (0x3B); bit 15 is set when gsQueueTexAlphaExpand is set. */
void x2_gsQueueSetTexA(void) {
    /* Same zero-local compare as gsQueueSetTest; keeps the original branch order. */
    int off = 0;

    if (x2_gsQueueTexAlphaExpand == off || x2_gsQueueTexAlphaExpand != 1) {
        GS_QUEUE_AT(gsQueueCount).data = 0;
        GS_QUEUE_AT(gsQueueCount++).reg = GS_TEXA;
    } else {
        GS_QUEUE_AT(gsQueueCount).data = 0x8000;
        GS_QUEUE_AT(gsQueueCount++).reg = GS_TEXA;
    }
}

/* gsQueueFlushTexture: appends TEXFLUSH (0x3F). */
void x2_gsQueueFlushTexture(void) {
    GS_QUEUE_AT(gsQueueCount).data = 0;
    GS_QUEUE_AT(gsQueueCount++).reg = GS_TEXFLUSH;
}

/* gsQueueSetTexFilter: appends TEX1_1 (0x14), MMAG and MMIN from the argument. */
void x2_gsQueueSetTexFilter(int filter) {
    GS_QUEUE_BASE[gsQueueCount].data = GS_SET_TEX1(1, 0, filter, filter, 0, 0, 0);
    ((GsQueueWords *)GS_QUEUE_BASE)[gsQueueCount++].word[1] = GS_TEX1_1;
}

int x2_gsQueueAlphaTest = 0;
int x2_gsQueueTexAlphaExpand = 0;
int x2_gsQueueTextured = 0;
