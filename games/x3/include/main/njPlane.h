/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_NJPLANE_H
#define INCLUDE_MAIN_NJPLANE_H

#include <stddef.h>

typedef unsigned char u8;
typedef int s32;
typedef unsigned int u32;
typedef float f32;

/* One row of a plane's corner matrix. */
typedef struct NjMatrixRow {
    f32 v[4];
} NjMatrixRow;

typedef struct NjMatrix {
    NjMatrixRow rows[4];
} NjMatrix;

/* Plane record: one rectangle of the screen, 0x80 bytes. Every plane object of the game is followed by a 0x40-byte
 * tail that njPlaneInit fills with a unit matrix and that no draw call reads. */
typedef struct NjPlane {
    f32 offset_x;    /* 0x00 left edge in screen pixels */
    f32 offset_y;    /* 0x04 top edge */
    f32 tint[3];     /* 0x08 red, green and blue, 0 to 255, passed as a vector to njPlaneSetTint */
    f32 level;       /* 0x14 opacity, clamped to 0..127 */
    f32 width;       /* 0x18 plane width in pixels */
    f32 height;      /* 0x1C plane height in pixels */
    s32 depth;       /* 0x20 depth value of the plane, not a colour */
    s32 mode;        /* 0x24 NJ_PLANE_MODE_ bits */
    s32 bounds[4];   /* 0x28 trim rectangle inside a glyph cell: x, y, width, height */
    u8 unk_38[8];    /* 0x38 never read or written by the nj layer */
    NjMatrix matrix; /* 0x40 four corner points for the quad draw calls, only x and y of each row are used */
} NjPlane;

_Static_assert(sizeof(NjPlane) == 0x80, "a plane record is 0x80 bytes");
_Static_assert(offsetof(NjPlane, matrix) == 0x40, "the corner matrix lies at +0x40");

/* A plane with the 0x40-byte tail that follows every plane object. */
typedef struct NjPlaneWithTail {
    NjPlane plane;
    u8 tail[0x40];
} NjPlaneWithTail;

/* Plane mode bits (NjPlane.mode). */
#define NJ_PLANE_MODE_CELL_SIZE 0x2
#define NJ_PLANE_MODE_FLIP_X 0x4
#define NJ_PLANE_MODE_FLIP_Y 0x8
#define NJ_PLANE_MODE_BOUNDS 0x10
#define NJ_PLANE_MODE_ALT_BLEND 0x20

/* One cell of a glyph table: where the picture lies in the menu atlas and where its palette is. */
typedef struct NjFontCell {
    s32 x;
    s32 y;
    s32 width;
    s32 height;
    s32 clutOffset;
} NjFontCell;

/* A point and a colour of the line draw (the same layouts as the arguments of xglDirectQueueLineScaled). */
typedef struct NjLinePoint {
    f32 x;
    f32 y;
} NjLinePoint;

typedef struct NjLineColour {
    f32 red;
    f32 green;
    f32 blue;
    f32 alpha;
} NjLineColour;

void x3_xglDirectQueueLineScaled(NjLinePoint start, NjLinePoint end, NjLineColour colour);
void x3_njPlaneTintVectorSetRgba(f32 *tint, s32 red, s32 green, s32 blue, s32 alpha);

/* Sets the colour of a line draw from whole-number channels (red, green and blue 0 to 255, alpha 0 to 128). */
static inline void x3_njLineColourSet(NjLineColour *colour, s32 red, s32 green, s32 blue, s32 alpha) {
    x3_njPlaneTintVectorSetRgba(&colour->red, red, green, blue, alpha);
}

/* Draws the line (x0, y0) to (x1, y1) in the colour. */
static inline void x3_njLineDraw(f32 x0, f32 y0, f32 x1, f32 y1, NjLineColour colour) {
    NjLinePoint start = {x0, y0};
    NjLinePoint end = {x1, y1};

    x3_xglDirectQueueLineScaled(start, end, colour);
}

/* A text record: the position, the plane mode and font size, the text and the tint of a line drawn glyph by glyph. */
typedef struct NjTextRecord {
    s32 x;            /* 0x00, pen x: moved left by the measured width */
    s32 y;            /* 0x04 */
    s32 planeMode;    /* 0x08 */
    s32 fontSize;     /* 0x0C */
    const char *text; /* 0x10 */
    f32 tint[3];      /* 0x14 */
    f32 level;        /* 0x20 */
} NjTextRecord;

void x3_njPlaneDrawTextRecord(NjTextRecord *record);
void x3_njPlaneDrawTextRecordCentred(NjTextRecord *record);
void x3_njPlaneDrawTextRecordRight(NjTextRecord *record);

void x3_njPlaneInit(NjPlane *plane);
void x3_njPlaneTintVectorSet(f32 *tint, s32 red, s32 green, s32 blue);
void x3_njPlaneSetOffset(NjPlane *plane, f32 x, f32 y);
void x3_njPlaneSetColor(NjPlane *plane, s32 depth);
void x3_njPlaneSetSize(NjPlane *plane, f32 width, f32 height);
void x3_njPlaneSetTint(NjPlane *plane, f32 r, f32 g, f32 b);
void x3_njPlaneSetLevel(NjPlane *plane, f32 level);
void x3_njPlaneSetMode(NjPlane *plane, s32 mode);
void x3_njPlaneDrawGlyph(NjPlane *plane, s32 glyph, s32 cellGroup);
void x3_njPlaneDrawBoxBlend(NjPlane *plane, s32 inset, u32 colour, u32 blendMode);
void x3_njPlaneDrawDefault(NjPlane *plane, s32 level);
void x3_njPlaneDrawRectTwoColors(NjPlane *plane);
void x3_njPlaneSetTintWord(NjPlane *plane, unsigned long long color);
void x3_njPlaneSubmitGsRecords(NjPlane *plane);

/* The cell tables the glyph draws read, by group (0 sprites, 1 large rectangles, 2 small rectangles). */
extern const NjFontCell x3_gNjPlaneSpriteRecordTable[140];
extern const NjFontCell x3_gNjPlaneLargeRectTable[18];
extern const NjFontCell x3_gNjPlaneSmallRectTable[18];

void x3_njPlaneSpawnPair(s32 baseX, s32 baseY, s32 layer);

/* The two draws of the message plane that the database natives install as the last packet hook. */
struct XglPacket;
void x3_njPlaneDrawMessage343(struct XglPacket *packet);
void x3_njPlaneDrawMessageZTest(struct XglPacket *packet);

#endif /* INCLUDE_MAIN_NJPLANE_H */
