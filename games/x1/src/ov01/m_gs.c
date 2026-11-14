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
#include "main/m_ef_obj.h"
#include "ov01/m_ef_create.h"
#include "zohar/zr_effects.h"

extern MEfObjCamParams x1_mefCamParams;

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

/* The camera of the effect objects (mefCamParams) for the world primitives opened next. */
static void mgsCamera(MEfGsPacket *packet) {
    const StudioCamera *camera = x1_mefCamParams.screen;

    x1_SGsSetWorldCamera(packet, camera, *x1_mefCamParams.matrix, &camera->screenScale, &camera->screenOffset);
}

/* A point of a world primitive. An untextured vertex has the texture position 0, as the
 * original's register list without one left it. */
static void mgsAddVertex(MEfGsPacket *packet, int prim, const MGsVertex *vertex) {
    int textured = (prim & SGS_PRIM_TEXTURED) != 0;

    x1_SGsAddWorldVertex(packet, &vertex->point, textured ? vertex->s : 0.0f, textured ? vertex->t : 0.0f,
                         x1_SGsPackRgba(vertex->rgba));
}

/*
 * A strip in the world. The original marked the two vertices after one outside the view and
 * drew only the triangles closed by unmarked vertices: the render services draw a triangle
 * when its three vertices are inside (zr_effect_strip), which is the same.
 */
void x1_MGsPutStrip(MEfGsPacket *packet, int prim, const MGsVertex *vertices, int count) {
    int v;

    if (count < 3) {
        return;
    }
    mgsCamera(packet);
    x1_SGsOpenWorldPacket(packet, (prim & ~SGS_PRIM_KIND) | SGS_PRIM_STRIP, 0, 0);
    for (v = 0; v < count; v++) {
        mgsAddVertex(packet, prim, &vertices[v]);
    }
    x1_SGsCloseGifPacket(packet);
}

/* The line through the points is drawn as separate segments, each additively blended and
 * shaded from the color of its first point to that of its second. A segment is drawn when
 * both its points are inside the view, as the original's mark of the point after one outside
 * left out the segment it ended. */
void x1_MGsPutLineStrip(MEfGsPacket *packet, const MGsVertex *vertices, int count) {
    int v;

    mgsCamera(packet);
    x1_SGsOpenWorldPacket(packet, SGS_PRIM_LINES | SGS_PRIM_SHADED | SGS_PRIM_BLENDED, 0, 0);
    for (v = 0; v < count; v++) {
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
    /* The original drew the square only when no corner was outside the view. */
    mgsCamera(packet);
    x1_SGsOpenWorldPacket(packet, SGS_PRIM_STRIP | SGS_PRIM_TEXTURED | SGS_PRIM_BLENDED, ZR_EFFECT_DROP_ANY, 0);
    for (i = 0; i < 4; i++) {
        mgsAddVertex(packet, SGS_PRIM_TEXTURED, &vertices[i]);
    }
    x1_SGsCloseGifPacket(packet);
}
