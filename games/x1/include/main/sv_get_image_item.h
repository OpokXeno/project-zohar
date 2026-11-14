#ifndef INCLUDE_MAIN_SV_GET_IMAGE_ITEM_H
#define INCLUDE_MAIN_SV_GET_IMAGE_ITEM_H

#include "shared.h"
#include "zohar/zr.h"

/*
 * An item of the image mapper's type lists: one chunk of a loaded effect file. data is the
 * address of the chunk's data inside the file and comes first, because svGetScript hands a
 * script item out as the place of its data pointer. The record is the mapper's own and
 * holds real pointers. The data side repeats it member for member (MissileImage of
 * sc_wait_parse_script.h, SefImageItem of main/sef.h).
 *
 * For an image and for a palette, basePointer is the place the original gave the chunk in
 * the texture memory of its list, in blocks of 256 bytes. The port counts it from the start
 * of the list's area and uses it only to name the chunk: the decoded pictures of a file are
 * found by the pair of an image's and a palette's place (svGetImage).
 */
typedef struct SvTypeListEntry {
    const void *data;
    unsigned char unmodeled_04[4];
    int used;
    short resourceKind; /* the chunk kind: 3 palette, 4 image, 5 script, 6 model or texture set */
    union {
        unsigned short typeFlags;
        struct {
            unsigned char type; /* the id of the chunk inside its file */
            unsigned char unmodeled_0f;
        };
    };
    unsigned char unmodeled_10[2];
    unsigned short basePointer;
    unsigned short bitsPerPixel;
    unsigned short bufferWidthPixels;
    unsigned short width;
    unsigned short height;
    unsigned short textureWidthExponent;
    unsigned short textureHeightExponent;
    const char *name;
} SvTypeListEntry;

/*
 * The picture of an image of the common list found by name (svGetPrmFromName): its
 * resident image and its size in hundredths. The original held the value of the texture
 * selection register of the graphics chip in place of the image.
 */
typedef struct SvImageParameter {
    ZrImage *image;
    float width;
    float height;
} SvImageParameter;

/*
 * The primitives that the effect code draws, collected and handed to the 2D interface of
 * the render services by SGsSendPacket. The original wrote hardware records into a work
 * area and sent them as one transfer. The port keeps the calls and their order and
 * collects vertices:
 *
 *   SGsInitGifPacket   empties the collection
 *   SGsOpenGifPacket   begins a primitive. prim says how it is drawn: the kind in the low
 *                      three bits (SGS_PRIM_ values) and the SGS_PRIM_ flags, whose values
 *                      are those the original's callers pass. registers and nreg are the
 *                      list of values each vertex is given, four bits per value, in the
 *                      order the SGsAddGif calls come (SGS_REG_ values)
 *   SGsSetImage, SGsSetBlend, SGsSetClamp
 *                      the texture, the blend equation and the texture wrap of the
 *                      primitives opened from now on. They stay until SGsInitEnv
 *   SGsAddGifSTQ, SGsAddGifUV, SGsAddGifRGBA
 *                      the texture position and the color of the next vertices
 *   SGsAddGifXYZ2, SGsAddGifData
 *                      the value that comes next in the list: a position adds a vertex
 *   SGsCloseGifPacket  ends the primitive. One without vertices only carried settings
 *   SGsSendPacket      draws the closed primitives into the frame being built
 *
 * The effects placed in the world are collected as world primitives, which the render services
 * project when they are drawn (zohar/zr_effects.h):
 *
 *   SGsSetWorldCamera  the camera of the world primitives opened from now on: the studio
 *                      camera, the world-to-clip matrix and the screen scale and offset the
 *                      original projected them with
 *   SGsOpenWorldPacket opens a world primitive of kind and flags prim with the ZR_EFFECT_ flags:
 *                      with a placement, a quad whose four corners lie in the placement's space
 *                      (SV sprites), without one, a strip or with SGS_PRIM_LINES a line strip
 *                      whose points lie in the world. SGsCloseGifPacket ends it
 *   SGsAddWorldVertex  a corner or a point with its texture position and color
 *
 * count is the number of vertices collected, tagIndex the first vertex of the primitive
 * that is open and loopCount the number of vertices of the primitive closed last. Positions
 * are those of the original's drawing space: sixteenths of a pixel offset by SGS_ORIGIN_X
 * and SGS_ORIGIN_Y.
 */
enum { SGS_PRIM_LINES = 1, SGS_PRIM_LINE_STRIP = 2, SGS_PRIM_TRIANGLES = 3, SGS_PRIM_STRIP = 4, SGS_PRIM_FAN = 5,
       SGS_PRIM_SPRITE = 6 };
#define SGS_PRIM_KIND 0x07
#define SGS_PRIM_SHADED 0x08   /* every vertex has its own color */
#define SGS_PRIM_TEXTURED 0x10 /* drawn with the image of SGsSetImage */
#define SGS_PRIM_FOGGED 0x20
#define SGS_PRIM_BLENDED 0x40 /* drawn with the blend of SGsSetBlend, opaque without */
#define SGS_PRIM_TEXEL 0x100  /* texture positions in texels (SGsAddGifUV) */

enum { SGS_REG_RGBAQ = 1, SGS_REG_ST = 2, SGS_REG_UV = 3, SGS_REG_XYZF2 = 4, SGS_REG_XYZ2 = 5, SGS_REG_NOP = 15 };

#define SGS_ORIGIN_X 0x7000
#define SGS_ORIGIN_Y 0x7200

typedef unsigned int Quadword __attribute__((mode(TI)));

struct SGsPrimitive;

typedef struct SGsPacket {
    int count;
    int tagIndex;
    int loopCount;
    Zr2dVertex *base;
    struct SGsPrimitive *primitives;
    int primitiveCount;
    int open;      /* a primitive is open */
    int prim;      /* of the open primitive */
    unsigned long long registers;
    int registerCount;
    int registerIndex; /* the value of the list that comes next */
    Zr2dVertex pending; /* texture position and color of the next vertex */
    ZrImage *image;
    int imageWidth, imageHeight;
    unsigned char blend, fixedAlpha, clampS, clampT;
} SGsPacket;

void *x1_svGetImageListItem(int type, unsigned int flags);

/*
 * The resident picture of an image item read through a palette item, or null when the two
 * are not an image and a palette of one list or the list's file has no picture of the pair.
 * The original built a texture register value from the two items' places in texture
 * memory, and this is what takes its place wherever a particle, a trail or a missile is
 * given its texture.
 */
ZrImage *x1_svGetImage(const SvTypeListEntry *image, const SvTypeListEntry *clut);
SvImageParameter *x1_svGetPrmFromName(const char *baseName, SvImageParameter *parameter);

/* Functions and data used by other translation units. */
extern SGsPacket x1__packet;
void x1_SGsInitEnv(void);
void x1_SGsRestoreEnv(void);
void x1_SGsSetZTestEnv(int enable);
void x1_SGsInitGifPacket(SGsPacket *packet);
void x1_SGsOpenGifPacket(SGsPacket *packet, int prim, unsigned long long registers, unsigned int nreg);
void x1_SGsCloseGifPacket(SGsPacket *packet);
void x1_SGsSetImage(SGsPacket *packet, ZrImage *image);
/* blend is a ZR_BLEND_ value, fixedAlpha the constant of the fixed equations (128 is 1.0). */
void x1_SGsSetBlend(SGsPacket *packet, int blend, int fixedAlpha);
/* Nonzero clamps the texture position on that axis, zero repeats the texture. */
void x1_SGsSetClamp(SGsPacket *packet, int clampS, int clampT);
void x1_SGsAddGifRGBA(SGsPacket *packet, Quadword rgba);
void x1_SGsAddGifXYZ2(SGsPacket *packet, int x, int y, int z, int fog);
void x1_SGsAddGifData(SGsPacket *packet, Quadword data);
void x1_SGsAddGifSTQ(SGsPacket *packet, float texture_s, float texture_t, float texture_q);
void x1_SGsAddGifUV(SGsPacket *packet, int u_coordinate, int v_coordinate);
void x1_SGsSendPacket(SGsPacket *packet);
void x1_SGsSetWorldCamera(SGsPacket *packet, const StudioCamera *camera, const Matrix4 clip, const Vector4 *scale,
                          const Vector4 *offset);
void x1_SGsOpenWorldPacket(SGsPacket *packet, int prim, unsigned int effectFlags, const Matrix4 *place);
/* rgba has red in the low byte (x1_SGsPackRgba). */
void x1_SGsAddWorldVertex(SGsPacket *packet, const Vector4 *point, float s, float t, unsigned int rgba);
/* The color of the red, green, blue and alpha words of an RGBAQ value, red in the low byte. */
unsigned int x1_SGsPackRgba(const unsigned int words[4]);

#endif /* INCLUDE_MAIN_SV_GET_IMAGE_ITEM_H */
