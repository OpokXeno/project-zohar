#ifndef INCLUDE_OV01_M_EF_CREATE_H
#define INCLUDE_OV01_M_EF_CREATE_H

#include "shared.h"
#include "main/m_ef_obj.h"
#include "main/sc_get.h"
#include "main/sv_get_image_item.h"

/* The creation request of an effect object: the missile spawn record that the script
 * machine's MISSILE command fills (main/sc_get.h). MEfCreate reads its command_value as the
 * effect type and copies the whole record to the start of each object's work area. */
typedef MissileSpawn MEfCreateParam;

/* A pooled object of MEfObjCreate (main/m_ef_obj.c) as MEfCreate fills it: the object's head,
 * then its work area, which starts with the creation request. The constructors lay their
 * own records over the work area. */
typedef struct MEfObjRecord MEfObjRecord;

struct MEfObjRecord {
    MEfObjHead head;
    MEfCreateParam work __attribute__((aligned(16)));
};

_Static_assert(__builtin_offsetof(MEfObjRecord, work) == __builtin_offsetof(MEfObj, work) &&
                   sizeof(MEfCreateParam) <= MEF_OBJ_WORK_BYTES,
               "the request is the start of an effect object's work area");

/* The primitives an effect object draws in its second pass: the collection of the effect
 * drawing code (SGsPacket of main/sv_get_image_item.h), which MGsGPInit empties and
 * MGsGPTerm draws into the frame being built. */
typedef SGsPacket MEfGsPacket;

void x1_MGsGPInit(MEfGsPacket *packet, void *address, int size);
void x1_MGsGPTerm(MEfGsPacket *packet);

/* The drawing state the effect objects give their primitives, which the original wrote as
 * the first records of each packet: additive blending (Cs * As + Cd) and clamped textures.
 * The depth test (nearer or equal passes, no depth write) and the alpha test (alpha above 0)
 * are those of the effect environment of SGsInitEnv. */
void x1_MGsSetAdditive(MEfGsPacket *packet);

/*
 * A vertex of an effect strip: its texture position (0 to 1), its color (red, green, blue
 * and alpha words, 128 is full) and its screen point as MMathRotTransPersClip gives it, whose
 * w word is MGS_VERTEX_MARK for a point outside the view. The original drew a strip whose
 * marked vertices close no triangle. The color words are those of the original's RGBAQ
 * quadwords.
 */
typedef struct MGsVertex {
    float s;
    float t;
    unsigned int rgba[4];
    Vector4 point;
} MGsVertex;

#define MGS_VERTEX_MARK 0x8000

/* Marks a screen point as one that closes no triangle of its strip. */
void x1_MGsMarkVertex(Vector4 *point);

/* Draws a strip of `count` vertices. prim holds the SGS_PRIM_ flags of the strip
 * (SGS_PRIM_TEXTURED with the packet's image, SGS_PRIM_SHADED, SGS_PRIM_BLENDED). */
void x1_MGsPutStrip(MEfGsPacket *packet, int prim, const MGsVertex *vertices, int count);

/* Draws a line through `count` points, shaded and blended (the original's line strips of
 * prim 0x4A). A marked point ends no segment: the segment that ends at it is left out. */
void x1_MGsPutLineStrip(MEfGsPacket *packet, const MGsVertex *vertices, int count);

/* Draws the textured square of the four corners MEfMake4Vertex or MEfMake4Vertex2 made, with
 * the texture corners of McEfSTQtbl and one color, additively blended. */
void x1_MGsPutTexturedQuad(MEfGsPacket *packet, ZrImage *image, const unsigned int rgba[4], const Vector4 corners[4]);

/* The picture of the request's image pair `pair` (0 to 2), or null when the pair is empty or
 * has no picture. The original's request held the texture register value of each pair. */
ZrImage *x1_MEfCreateImage(const MEfCreateParam *request, int pair);

/* Functions and data used by other translation units. */
/* Creates the objects of an effect of type param->command_value. Returns 0 for an unknown
 * type or a full pool. */
int x1_MEfCreate(MEfCreateParam *param);

#endif /* INCLUDE_OV01_M_EF_CREATE_H */
