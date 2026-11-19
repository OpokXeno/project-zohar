/*
 * Declarations of ov12/tu086 (src/ov12/xrg_paint2d.c), the 2D paint layer of the A.G.W.S. battle.
 *
 * A paint collects requests (rectangles and 3D lines) with their color, blend, texture and
 * offset settings. The draw queue (rg_draw.c) calls its flush for a studio, which turns every
 * request into one or two primitives and hands them to the model library as one drawing
 * function (nmlModelDirectDraw), so that they are drawn with the 2D interface of the render
 * services at the place of the library's flush where the original sent its direct data.
 */

#ifndef INCLUDE_OV12_XRG_PAINT2D_H
#define INCLUDE_OV12_XRG_PAINT2D_H

#include "shared.h"
#include "ov12/rg_bxx.h"
#include "ov12/assert_prog.h"

/*
 * XrgPaint2DAlpha blend modes (the ones callers use): 0 pastes the source
 * over the destination, 1 adds it, 2 subtracts it.
 */
#define XRG_PAINT2D_BLEND_LINEAR 0
#define XRG_PAINT2D_BLEND_ADD 1
#define XRG_PAINT2D_BLEND_SUB 2
#define XRG_PAINT2D_BLEND_ALPHA 3

#define XRG_PAINT2D_MODE_PIC_SIZE 0x20 /* take the size from the bound picture */
#define XRG_PAINT2D_MODE_SCALE 0x40    /* apply XrgPaint2DRect.scale */
#define XRG_PAINT2D_MODE_ANGLE 0x80    /* rotate by XrgPaint2DRect.angle */
#define XRG_PAINT2D_MODE_JITTER 0x100  /* scale the vertical axis by the pixel aspect of the video mode */

/*
 * The 3D line descriptor InitXrgPaint2DLine3D builds and XrgPaint2DDrawLine queues.
 *
 *   mode   the same flags-word shape XrgPaint2DRect's mode has, and bit 0x1 turns the corner
 *          order of the line's quad by one place.
 *   start, the line's two end points, in the world. The caller (RgShotEffectDisp) fills them
 *   end    in after InitXrgPaint2DLine3D cleared them.
 *   width  the line's thickness. XrgPaint2DDrawLine halves it for the request.
 */
typedef struct XrgPaint2DLine3D {
    int mode;
    RgVector x1_start;
    RgVector end;
    float width;
} XrgPaint2DLine3D;

/*
 * The rectangle request the caller fills in and hands to XrgPaint2DDrawRect.
 *
 *   mode    a bit set: bit 0x20 takes the size from the bound picture instead of
 *           width/height, bit 0x40 applies `scale`, bit 0x80 applies `angle`, bit 0x100 the
 *           vertical axis scaled by the pixel aspect of the video mode, and the low four bits are two 2-bit anchor selectors,
 *           one per axis (0 keeps the corner, 1 subtracts half the extent, 2 subtracts the
 *           whole extent). An unknown selector reaches RgError with the game's own message
 *           "unknown XrgPaint2DGeom mode (%x)".
 *   x, y    the position in whole pixels.
 *   width,  the extent in whole pixels.
 *   height
 *   scale   a multiplier on width and height. InitXrgPaint2DRect seeds it with 1.0f.
 *   angle   the rotation about Z applied to the four corners.
 */
typedef struct XrgPaint2DRect {
    int mode;
    int x;
    int y;
    int width;
    int height;
    float scale;
    float angle;
} XrgPaint2DRect;

typedef struct XrgPaint2D XrgPaint2D;
typedef struct XrgPaint2DDrawReq XrgPaint2DDrawReq;

/*
 * One corner of a rectangle in the drawing space of the graphics chip the original drew
 * for: x and y in sixteenths of a pixel, the offset of the window included, and the depth.
 * The corners of a rectangle come in the order top-left, top-right, bottom-left, bottom-right.
 */
typedef struct XrgPaint2DVertex {
    int x;
    int y;
    int z;
} XrgPaint2DVertex;

/*
 * The result block XrgPaint2DOffsetResult stores a pointer to (offset mode bit
 * XRG_PAINT2D_OFFSET_OVERRIDE): the offset calculation fills it with the offset relative
 * to the home position (dx, dy), the final position (cx, cy), a flag telling whether the
 * point was inside the clamp radius, and the direction.
 */
typedef struct XrgPaint2DOffsetOverride {
    int dx;
    int dy;
    int cx;
    int cy;
    int flag;
    RgVector direction;
} XrgPaint2DOffsetOverride;

/*
 * How a request finds its screen position (the XrgPaint2DOffset... setters choose it and
 * a request starts from the offset of the one queued before it).
 */
typedef struct XrgPaint2DOffsetSpec {
    int mode;                         /* XRG_PAINT2D_OFFSET_ kind, with the flag bits */
    int anchorX;                      /* 2D kinds: the offset, in sixteenths of a pixel */
    int anchorY;
    RgVector anchor3D;                /* 3D kinds: the world point */
    float force;                      /* clamped 3D kind: the radius, as a factor of the view */
    int linearX;                      /* linear flag: the pair averaged with the offset */
    int linearY;
    XrgPaint2DOffsetOverride *result; /* override flag: receives the calculation */
} XrgPaint2DOffsetSpec;

/* How a request blends. */
typedef struct XrgPaint2DBlend {
    int equation; /* a ZR_BLEND_ name of zohar/zr.h */
    int fixed;    /* the constant of the fixed equations, 128 is 1.0 */
    int enabled;
} XrgPaint2DBlend;

/* The picture a request is bound to: the image of the picture's rectangle. */
typedef struct XrgPaint2DPicture {
    struct ZrImage *image;
    int left; /* the rectangle's place in the picture's texture, in texels */
    int top;
    int width;
    int height;
} XrgPaint2DPicture;

/* The draw-request object: one rectangle or line with its settings. */
struct XrgPaint2DDrawReq {
    int (*geom)(XrgPaint2DDrawReq *req, XrgPaint2DVertex *corners);
    int mode;
    XrgPaint2DRect rect;      /* a rectangle request */
    RgVector lineStart;       /* a line request */
    RgVector lineEnd;
    float lineHalfWidth;
    XrgPaint2DOffsetSpec offset;
    RgBxxPic *texture;        /* the bound picture, or null */
    XrgPaint2DPicture picture;
    int color[4];             /* red, green, blue, alpha: 128 is full */
    XrgPaint2DBlend blend;
    /* The part of the picture drawn, in sixteenths of a texel of the picture's texture:
     * the corner of the rectangle and its extent, then the explicit overrides of the
     * XrgPaint2DSetUV setters. */
    int uLow;
    int vLow;
    int uHigh;
    int vHigh;
    int uvMode;
    int uOffset;
    int vOffset;
    int uSize;
    int vSize;
    /* Where the request lies across a picture wider than the original's: the anchor current when
     * it was queued (ZR_ANCHOR_ of zohar/zr.h). */
    int anchor;
};

/* The most requests a paint holds before the next flush. */
#define XRG_PAINT2D_MAX_REQUESTS 255

/*
 * The heap-allocated 2D paint renderer CreateXrgPaint2D_sub allocates and
 * DisposeXrgPaint2D_sub releases.
 *
 *   prio    XrgPaint2DSetDrawPrio's draw priority.
 *   drawID  XrgPaint2DSetDrawID's studio selector.
 *   req     the request ring. `request` is the one that receives the next setters and
 *           reqCount the number of requests already queued.
 */
typedef struct XrgPaint2D {
    int prio;
    int drawID;
    XrgPaint2DDrawReq req[XRG_PAINT2D_MAX_REQUESTS + 1];
    unsigned int reqCount;
    XrgPaint2DDrawReq *request;
    /* The allocation site, for the heap's records. */
    char sourceFile[0x40];
    int line;
} XrgPaint2D;

/* Functions and data used by other translation units. */
extern const char x1_paint2dAssertPaintNotNil[];
extern const char x1_paint2dSourcePath[];

XrgPaint2D *x1_CreateXrgPaint2D_sub(const char *sourceFile, int line);
void x1_DisposeXrgPaint2D_sub(XrgPaint2D *paint, const char *sourceFile, int line);
XrgPaint2D *x1_InstanceOfXrgPaint2D(void);
void x1_XrgPaint2DSetDrawID(XrgPaint2D *paint, int drawID);
void x1_XrgPaint2DSetDrawPrio(XrgPaint2D *paint, int prio);
void x1_XrgPaint2DOffset2D(XrgPaint2D *paint, int x, int y);
void x1_XrgPaint2DOffset2DDot(XrgPaint2D *paint, int x, int y);
void x1_XrgPaint2DOffsetCenter(XrgPaint2D *paint);
void x1_XrgPaint2DOffset3D(XrgPaint2D *paint, const RgVector anchor);
void x1_XrgPaint2DOffset3DForce(XrgPaint2D *paint, const RgVector anchor, float force);
void x1_XrgPaint2DOffsetResult(XrgPaint2D *paint, XrgPaint2DOffsetOverride *value);
void x1_XrgPaint2DOffsetLinear(XrgPaint2D *paint, int x, int y);
void x1_XrgPaint2DColor(XrgPaint2D *paint, const XrgPaint2DRGBA *color);
void x1_XrgPaint2DAlpha(XrgPaint2D *paint, unsigned int mode);
void x1_XrgPaint2DUseTexture(XrgPaint2D *paint, RgBxxPic *texture);
void x1_XrgPaint2DSetUVOffset(XrgPaint2D *paint, int uOffset, int vOffset);
void x1_XrgPaint2DSetUVSize(XrgPaint2D *paint, int width, int height);
void x1_InitXrgPaint2DRect(XrgPaint2DRect *rectangle, int mode);
void x1_XrgPaint2DDrawRect(XrgPaint2D *paint, XrgPaint2DRect *rect);
void x1_XrgPaint2DDrawXYWH(XrgPaint2D *paint, int mode, int x, int y, int width, int height);
void x1_InitXrgPaint2DLine3D(XrgPaint2DLine3D *line, int flags, float width);
void x1_XrgPaint2DDrawLine(XrgPaint2D *paint, XrgPaint2DLine3D *line);
void x1_XrgPaint2DFlush(XrgPaint2D *paint);

/* A part of a picture that lies across the original screen: a rectangle in the original
 * picture's coordinates and the anchor (ZR_ANCHOR_) it takes in a wider picture. */
typedef struct XrgPaint2DPart {
    short x0, y0, x1, y1;
    unsigned char anchor;
} XrgPaint2DPart;

/* Draws a picture at (x, y) with the given blend: whole in the original picture, and in a wider
 * one by the given parts, each at its anchor. What no part covers is not drawn there. The
 * anchor is the middle afterwards. */
void x1_XrgPaint2DDrawParts(XrgPaint2D *paint, RgBxxPic *pic, int x, int y, unsigned int blend,
                            const XrgPaint2DPart *parts, unsigned int count);

#endif /* INCLUDE_OV12_XRG_PAINT2D_H */
