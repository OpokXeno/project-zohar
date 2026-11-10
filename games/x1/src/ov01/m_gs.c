/*
 * OV01 original TU 18: 0x00a32db8..0x00a32e78 (2 functions)
 *
 * The packet of an effect object's drawing pass. The original prepared a work area for
 * hardware records (by default the processor's scratchpad, or a buffer of the caller with
 * its size) and sent the records written into it to the graphics chip as one transfer. The
 * port collects the primitives with the effect drawing code of the main program and draws
 * them into the frame being built.
 */
#include "common.h"
#include "shared.h"
#include "ov01/m_ef_create.h"

/* Empties the packet. The caller's buffer and its size located the original's work area,
 * which the collection does not need. */
void x1_MGsGPInit(MEfGsPacket *packet, void *address, int size) {
    (void)address;
    (void)size;
    x1_SGsInitGifPacket(packet);
}

/* Draws what the packet collected, if anything, and empties it. */
void x1_MGsGPTerm(MEfGsPacket *packet) {
    if (packet->count != 0) {
        x1_SGsSendPacket(packet);
    }
}

void x1_MGsSetAdditive(MEfGsPacket *packet) {
    x1_SGsSetBlend(packet, ZR_BLEND_ADD, 0x80);
    x1_SGsSetClamp(packet, 1, 1);
}

void x1_MGsMarkVertex(Vector4 *point) {
    unsigned int mark = MGS_VERTEX_MARK;

    memcpy(&point->w, &mark, sizeof(mark));
}

static int mgsVertexMarked(const MGsVertex *vertex) {
    unsigned int mark;

    memcpy(&mark, &vertex->point.w, sizeof(mark));
    return mark != 0;
}

static void mgsAddVertex(MEfGsPacket *packet, int prim, const MGsVertex *vertex) {
    Quadword color;
    Quadword position;

    memcpy(&color, vertex->rgba, sizeof(color));
    memcpy(&position, &vertex->point, sizeof(position));
    if (prim & SGS_PRIM_TEXTURED) {
        x1_SGsAddGifSTQ(packet, vertex->s, vertex->t, 1.0f);
    }
    x1_SGsAddGifRGBA(packet, color);
    x1_SGsAddGifData(packet, position);
}

/*
 * A strip without marked vertices is drawn as one strip. One with marks is drawn as the
 * triangles that remain: the triangle that a vertex closes is drawn only when that vertex
 * is not marked.
 */
void x1_MGsPutStrip(MEfGsPacket *packet, int prim, const MGsVertex *vertices, int count) {
    unsigned long long registers = (prim & SGS_PRIM_TEXTURED) ? 0x512 : 0x51;
    unsigned int nreg = (prim & SGS_PRIM_TEXTURED) ? 3 : 2;
    int marked = 0;
    int v;

    if (count < 3) {
        return;
    }
    for (v = 2; v < count; v++) {
        marked |= mgsVertexMarked(&vertices[v]);
    }
    if (!marked) {
        x1_SGsOpenGifPacket(packet, (prim & ~SGS_PRIM_KIND) | SGS_PRIM_STRIP, registers, nreg);
        for (v = 0; v < count; v++) {
            mgsAddVertex(packet, prim, &vertices[v]);
        }
    } else {
        x1_SGsOpenGifPacket(packet, (prim & ~SGS_PRIM_KIND) | SGS_PRIM_TRIANGLES, registers, nreg);
        for (v = 2; v < count; v++) {
            if (mgsVertexMarked(&vertices[v])) {
                continue;
            }
            mgsAddVertex(packet, prim, &vertices[v - 2]);
            mgsAddVertex(packet, prim, &vertices[v - 1]);
            mgsAddVertex(packet, prim, &vertices[v]);
        }
    }
    x1_SGsCloseGifPacket(packet);
}

/* The line through the points is drawn as separate segments, each additively blended and
 * shaded from the color of its first point to that of its second. */
void x1_MGsPutLineStrip(MEfGsPacket *packet, const MGsVertex *vertices, int count) {
    int v;

    x1_SGsOpenGifPacket(packet, SGS_PRIM_LINES | SGS_PRIM_SHADED | SGS_PRIM_BLENDED, 0x51, 2);
    for (v = 1; v < count; v++) {
        if (mgsVertexMarked(&vertices[v])) {
            continue;
        }
        mgsAddVertex(packet, SGS_PRIM_LINES, &vertices[v - 1]);
        mgsAddVertex(packet, SGS_PRIM_LINES, &vertices[v]);
    }
    x1_SGsCloseGifPacket(packet);
}

/* The texture corners of the squares of MEfMake4Vertex and MEfMake4Vertex2 (m_ef_create.c). */
extern const float x1_McEfSTQtbl[4][4];

void x1_MGsPutTexturedQuad(MEfGsPacket *packet, ZrImage *image, const unsigned int rgba[4], const Vector4 corners[4]) {
    MGsVertex vertices[4];
    int i;

    for (i = 0; i < 4; i++) {
        vertices[i].s = x1_McEfSTQtbl[i][0];
        vertices[i].t = x1_McEfSTQtbl[i][1];
        memcpy(vertices[i].rgba, rgba, sizeof(vertices[i].rgba));
        vertices[i].point = corners[i];
    }
    x1_SGsSetImage(packet, image);
    x1_MGsPutStrip(packet, SGS_PRIM_STRIP | SGS_PRIM_TEXTURED | SGS_PRIM_BLENDED, vertices, 4);
}
