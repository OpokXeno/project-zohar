/*
 * OV12 original TU 86: 0x00a4a620..0x00a4c840 (42 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/xrg_paint2d.h"
#include "ov12/rg_draw.h"
#include "ov12/rg_error.h"
#include "ov12/rg_singleton_id.h"
#include "ov12/xrg_rand_int.h"
#include "ov12/xrg_bxx_pic.h"
#include "ov12/rg_heap.h"
#include "x1_frame.h"
#include "x1_nml.h"
#include "engine/zgs_vec.h"
#include "zohar/zr.h"

/* The model library queues a function that draws with the frame services where it sends direct data. */
extern void x1_nmlModelDirectDraw(int mode, void (*draw)(void *user), void *user);

/* Largest vertex coordinate _CalcRectangle lets the far corners reach. */
#define XRG_PAINT2D_COORD_MAX 0x3FFF

/*
 * XrgPaint2DRect.mode low four bits: one 2-bit anchor selector per axis
 * (_Geom2D): keep the corner, subtract half the extent, subtract the extent.
 */
#define XRG_PAINT2D_ANCHOR_CORNER 0
#define XRG_PAINT2D_ANCHOR_HALF 1
#define XRG_PAINT2D_ANCHOR_FULL 2

/*
 * XrgPaint2DOffsetSpec.mode: the low two bits pick how _CalcOffset derives
 * the screen position and the other bits are flags.
 */
#define XRG_PAINT2D_OFFSET_HOME 0     /* the screen home position */
#define XRG_PAINT2D_OFFSET_2D 1       /* home plus a 2D offset */
#define XRG_PAINT2D_OFFSET_3D 2       /* project a 3D point onto the screen */
#define XRG_PAINT2D_OFFSET_3D_FORCE 3 /* 3D point clamped to a radius */
#define XRG_PAINT2D_OFFSET_KIND_MASK 3
#define XRG_PAINT2D_OFFSET_LINEAR 8      /* average with the explicit linear pair */
#define XRG_PAINT2D_OFFSET_OVERRIDE 0x10 /* the offset's result block is given */

/* XrgPaint2DDrawReq.uvMode bits set by the explicit UV setters. */
#define XRG_PAINT2D_UV_OFFSET 1
#define XRG_PAINT2D_UV_SIZE 2

/*
 * What a geometry callback returns (flags & 3 as the primitive): 0 nothing to draw, 1 a
 * two-corner sprite, 2 a four-corner strip, 6 (strip plus the depth-test bit) a projected line.
 */
#define XRG_PAINT2D_GEOM_SPRITE 1
#define XRG_PAINT2D_GEOM_QUAD 2
#define XRG_PAINT2D_GEOM_PRIMITIVE_MASK 3
#define XRG_PAINT2D_GEOM_DEPTH_TEST 4
#define XRG_PAINT2D_GEOM_LINE (XRG_PAINT2D_GEOM_QUAD | XRG_PAINT2D_GEOM_DEPTH_TEST)

#define XRG_PAINT2D_COLOR_HALF 0x7F

/* The depth every rectangle is drawn at. */
#define XRG_PAINT2D_RECT_DEPTH 0x40000

/*
 * The drawing space of the graphics chip the original drew for has its origin 1792 pixels
 * left of and 1824 pixels above the picture's top left corner (the centre of a space of
 * 4096 pixels, less half the picture). The 2D interface counts from the corner.
 */
#define XRG_PAINT2D_HOME_X 28672
#define XRG_PAINT2D_HOME_Y 29184

/* Dots of the video signal across the picture that the display's pixel width derives from. */
#define XRG_PAINT2D_DISPLAY_DOTS 2560

/* One point of the screen: fixed point sixteenths of pixels or the floats they come from. */
typedef union ScreenPoint {
    struct {
        int x;
        int y;
        int z;
        int w;
    } i;
    struct {
        float x;
        float y;
        float z;
        float w;
    } f;
} ScreenPoint;

/* One primitive of a flush: its state, and two corners (a sprite) or four (a strip). */
typedef struct XrgPaint2DPrim {
    ZrState state;
    int count;
    Zr2dVertex vertex[4];
} XrgPaint2DPrim;

/* What a flush hands to the model library: the primitives, drawn in order. */
typedef struct XrgPaint2DBatch {
    int count;
    XrgPaint2DPrim prim[];
} XrgPaint2DBatch;

/* The current view and its screen metrics, set by _Paint2DFlush. */
static RgDrawView *s_pCurView_00A51220;
static int s_anHomePos[2];
static float s_aSizeRatio[2];
static RgVector s_aCurCenterPos;

/* String constants for the assertions and debug formats below. */
extern const char x1_paint2dUnknownOffsetModeFormat[];
extern const char x1_paint2dUnknownGeomModeFormat[];
extern const char x1_paint2dAssertRequestCountBelowMax[];
extern const char x1_paint2dAssertViewNotNil[];
/* Defined here: paint2dAssertPicNotNil ("pPic != NIL"), further down. */
extern const char x1_paint2dAssertPicNotNil[];

static int _Geom2D(XrgPaint2DDrawReq *req, XrgPaint2DVertex *corners);
static int _Line3D(XrgPaint2DDrawReq *req, XrgPaint2DVertex *corners);
static void _InitReq(XrgPaint2DDrawReq *req);
static void _Paint2DFlush(void *pObject, RgDrawStudio *pStudio);
static void _Paint2DClearReq(void *pObject);

const char x1_paint2dSourcePath[24] = "../xrg_paint2d.euc.c";

const char x1_paint2dAssertPaintNotNil[24] = "pPaint != NIL";

/*
 * Resets a draw request to the defaults: no picture, geometry of a rectangle, zeroed
 * rectangle and offset, half-intensity color and no blending.
 */
static void _InitReq(XrgPaint2DDrawReq *req) {
    memset(req, 0, sizeof(*req));
    req->geom = _Geom2D;
    req->color[3] = XRG_PAINT2D_COLOR_HALF;
    req->color[2] = XRG_PAINT2D_COLOR_HALF;
    req->color[1] = XRG_PAINT2D_COLOR_HALF;
    req->color[0] = XRG_PAINT2D_COLOR_HALF;
    req->blend.equation = ZR_BLEND_NONE;
}

/* A request starts from the offset settings of the one queued before it. */
static void _DeriveInfoReq(XrgPaint2DDrawReq *dst, XrgPaint2DDrawReq *src) {
    dst->offset = src->offset;
}

/*
 * Fills the four corners of a rectangle (x, y, width, height). The far corners are
 * clamped to XRG_PAINT2D_COORD_MAX.
 */
static void _CalcRectangle(int corners[4][2], const int rect[4]) {
    corners[0][0] = rect[0];
    corners[0][1] = rect[1];
    corners[1][0] = rect[0] + rect[2];
    corners[1][1] = rect[1];
    corners[2][0] = rect[0];
    corners[2][1] = rect[1] + rect[3];
    corners[3][0] = rect[0] + rect[2];
    corners[3][1] = rect[1] + rect[3];

    if (corners[2][0] >= XRG_PAINT2D_COORD_MAX)
        corners[2][0] = XRG_PAINT2D_COORD_MAX;
    if (corners[2][1] >= XRG_PAINT2D_COORD_MAX)
        corners[2][1] = XRG_PAINT2D_COORD_MAX;
    if (corners[3][0] >= XRG_PAINT2D_COORD_MAX)
        corners[3][0] = XRG_PAINT2D_COORD_MAX;
    if (corners[3][1] >= XRG_PAINT2D_COORD_MAX)
        corners[3][1] = XRG_PAINT2D_COORD_MAX;
}

/*
 * The texel positions of the four corners of the part of the picture a request draws, in
 * sixteenths of a texel: the picture's rectangle, after up to two explicit overrides. Bit 0
 * of the request's uvMode adds the offset to the rectangle's corner, bit 1 replaces its
 * extent with the explicit size.
 */
static void _CalcUV(int corners[4][2], const XrgPaint2DDrawReq *req) {
    int rect[4];

    rect[0] = req->uLow;
    rect[1] = req->vLow;
    rect[2] = req->uHigh;
    rect[3] = req->vHigh;
    if (req->uvMode & XRG_PAINT2D_UV_OFFSET) {
        rect[0] += req->uOffset;
        rect[1] += req->vOffset;
    }
    if (req->uvMode & XRG_PAINT2D_UV_SIZE) {
        rect[2] = req->uSize;
        rect[3] = req->vSize;
    }
    _CalcRectangle(corners, rect);
}

/*
 * The view of a projection: the current view's matrix, screen scale (axisX) and screen
 * offset (axisY).
 */
static void _CurView(Matrix4 matrix, Vector4 *scale, Vector4 *offset) {
    __builtin_memcpy(matrix, s_pCurView_00A51220->viewMatrix, sizeof(Matrix4));
    *scale = zgs_vec_load(s_pCurView_00A51220->axisX);
    *offset = zgs_vec_load(s_pCurView_00A51220->axisY);
}

/*
 * point through the view matrix as a point, judged against the clip volume and divided by
 * its w on all four lanes, then offset + result * scale. Returns the clip judgement.
 * reciprocal receives the reciprocal of the point's w.
 */
static uint32_t _ProjectPoint(Vector4 *screen, float *reciprocal, const Matrix4 matrix, Vector4 scale, Vector4 offset,
                              const float point[4]) {
    Vector4 projected = zgs_vec_apply_point(matrix, zgs_vec_load(point));
    uint32_t judgement = zgs_vec_clip_judgement(projected, projected.w);
    float quotient = zgs_vec_quotient(1.0f, projected.w);

    *screen = zgs_vec_add(offset, zgs_vec_mul(zgs_vec_scale(projected, quotient), scale));
    *reciprocal = quotient;
    return judgement;
}

/*
 * Projects point through the current view into screen. scaledAxisX receives
 * the view's X axis scaled by 0.375 (x and y). reciprocal receives the reciprocal of the
 * point's w. Returns 1 when the point is not clipped. screen receives x, y and z with 4
 * fraction bits and 0.
 */
static int _CalcPosOnScreen(ScreenPoint *screen, const float point[4], ScreenPoint *scaledAxisX, float *reciprocal) {
    Matrix4 matrix;
    Vector4 scale;
    Vector4 offset;
    Vector4 projected;
    uint32_t clip;

    _CurView(matrix, &scale, &offset);
    zgs_vec_store(scaledAxisX, scale);
    scaledAxisX->f.x *= 0.375f;
    scaledAxisX->f.y *= 0.375f;
    clip = zgs_vec_clip_push(0, _ProjectPoint(&projected, reciprocal, matrix, scale, offset, point));
    screen->i.x = zgs_vec_to_fixed(projected.x, 4);
    screen->i.y = zgs_vec_to_fixed(projected.y, 4);
    screen->i.z = zgs_vec_to_fixed(projected.z, 4);
    screen->i.w = 0;
    return (clip & 0x3f) == 0;
}

/*
 * Projects point through the current view into screen without the clip test. screen
 * receives x, y and z as floats and 0.
 */
static void _CalcPosOnScreenFloat(ScreenPoint *screen, const float point[4]) {
    Matrix4 matrix;
    Vector4 scale;
    Vector4 offset;
    Vector4 projected;
    float reciprocal;

    _CurView(matrix, &scale, &offset);
    _ProjectPoint(&projected, &reciprocal, matrix, scale, offset, point);
    zgs_vec_store(screen, zgs_vec_with_w(projected, 0.0f));
}

/*
 * Computes the screen offset of a draw request into out, from the request's offset
 * settings. With the override flag set, the result block receives the offset. Returns 0
 * when a 3D point is clipped, 1 otherwise.
 */
static int _CalcOffset(ScreenPoint *out, const XrgPaint2DOffsetSpec *spec) {
    int mode = spec->mode;
    XrgPaint2DOffsetOverride *override;
    ScreenPoint screen;
    ScreenPoint scaledAxisX;
    RgVector dir;
    float reciprocal;
    int flag;
    float length;
    float scale;

    flag = 1;
    override = (mode & XRG_PAINT2D_OFFSET_OVERRIDE) ? spec->result : 0;
    switch ((unsigned int)mode & XRG_PAINT2D_OFFSET_KIND_MASK) {
    case XRG_PAINT2D_OFFSET_HOME:
        out->i.x = s_anHomePos[0];
        out->i.y = s_anHomePos[1];
        break;
    case XRG_PAINT2D_OFFSET_2D:
        out->i.x = s_anHomePos[0] + spec->anchorX;
        out->i.y = s_anHomePos[1] + spec->anchorY;
        break;
    case XRG_PAINT2D_OFFSET_3D:
        flag = _CalcPosOnScreen(&screen, spec->anchor3D, &scaledAxisX, &reciprocal);
        out->i.x = screen.i.x;
        out->i.y = screen.i.y;
        break;
    case XRG_PAINT2D_OFFSET_3D_FORCE:
        _CalcPosOnScreenFloat(&screen, spec->anchor3D);
        if (0.0f > screen.f.z) {
            screen.f.x = (s_aCurCenterPos[0] + s_aCurCenterPos[0]) - screen.f.x;
            screen.f.y = (s_aCurCenterPos[1] + s_aCurCenterPos[1]) - screen.f.y;
        }
        x1_XrgSubVectorXYZ(dir, &screen.f.x, s_aCurCenterPos);
        dir[2] = 0.0f;
        dir[3] = 0.0f;
        length = x1_XrgNormalizeVector(dir, dir);
        scale = spec->force * s_aSizeRatio[0];
        if (scale < length) {
            dir[0] = dir[0] * scale;
            dir[1] = dir[1] * scale;
            dir[2] = dir[2] * scale;
            dir[3] = dir[3] * scale;
            screen.f.x = s_aCurCenterPos[0] + dir[0];
            screen.f.y = s_aCurCenterPos[1] + dir[1];
            if (override) {
                override->flag = flag;
            }
        } else {
            if (override) {
                override->flag = 0;
            }
        }
        screen.i.x = zgs_vec_to_fixed(screen.f.x, 4);
        screen.i.y = zgs_vec_to_fixed(screen.f.y, 4);
        out->i.x = screen.i.x;
        out->i.y = screen.i.y;
        if (override) {
            x1_XrgCopyVector(override->direction, dir);
        }
        break;
    default: x1_RgError(x1_paint2dUnknownOffsetModeFormat, x1_paint2dSourcePath, 385, mode);
    }
    /* Records the offset relative to home. LINEAR averages it with the linear pair. */
    if (override) {
        override->dx = out->i.x - s_anHomePos[0];
        override->dy = out->i.y - s_anHomePos[1];
        if (mode & XRG_PAINT2D_OFFSET_LINEAR) {
            int nx;

            nx = (spec->linearX + override->dx) / 2;
            override->cx = nx;
            override->cy = (spec->linearY + override->dy) / 2;

            out->i.x = nx + s_anHomePos[0];
            out->i.y = override->cy + s_anHomePos[1];
        } else {
            override->cx = out->i.x - s_anHomePos[0];
            override->cy = out->i.y - s_anHomePos[1];
        }
    }
    return flag;
}

/*
 * Computes the four corners of a 2D draw request into corners, placed at the
 * request's screen offset and rectangle. Returns XRG_PAINT2D_GEOM_QUAD when an
 * angle is applied, XRG_PAINT2D_GEOM_SPRITE otherwise, or 0 when the offset
 * is clipped.
 */
static int _Geom2D(XrgPaint2DDrawReq *req, XrgPaint2DVertex *corners) {
    float box[4];
    ScreenPoint offset;
    Vector4 quad[4];
    int status;
    int mode;
    unsigned int bits;
    int i;
    float x1;
    float y1;

    mode = req->mode;
    status = XRG_PAINT2D_GEOM_SPRITE;
    if (!_CalcOffset(&offset, &req->offset)) {
        return 0;
    }
    if ((mode & XRG_PAINT2D_MODE_PIC_SIZE) && req->texture != 0) {
        box[2] = (float)req->uHigh;
        box[3] = (float)req->vHigh;
    } else {
        box[2] = (float)(req->rect.width << 4);
        box[3] = (float)(req->rect.height << 4);
    }
    if (mode & XRG_PAINT2D_MODE_SCALE) {
        box[2] = box[2] * req->rect.scale;
        box[3] = box[3] * req->rect.scale;
    }
    box[0] = (float)(req->rect.x << 4);
    box[1] = (float)(req->rect.y << 4);
    /* Applies each axis's anchor selector from the low four mode bits. */
    bits = mode;
    for (i = 0; i < 2; i++) {
        unsigned int action = bits & 3;
        float edge = box[i];

        bits = bits >> 2;
        switch (action) {
        case XRG_PAINT2D_ANCHOR_CORNER: box[i] = edge; break;
        case XRG_PAINT2D_ANCHOR_HALF: box[i] = edge - box[i + 2] * 0.5f; break;
        case XRG_PAINT2D_ANCHOR_FULL: box[i] = edge - box[i + 2]; break;
        default: x1_RgError(x1_paint2dUnknownGeomModeFormat, x1_paint2dSourcePath, 454, mode); break;
        }
    }
    x1 = box[0] + box[2];
    y1 = box[1] + box[3];
    quad[0] = zgs_vec_make(box[0], box[1], 0.0f, 0.0f);
    quad[1] = zgs_vec_make(x1, box[1], 0.0f, 0.0f);
    quad[2] = zgs_vec_make(box[0], y1, 0.0f, 0.0f);
    quad[3] = zgs_vec_make(x1, y1, 0.0f, 0.0f);
    if (mode & XRG_PAINT2D_MODE_ANGLE) {
        RgMatrix matrix;

        x1_XrgUnitMatrix(matrix);
        x1_XrgRotMatrixZ(matrix, matrix, req->rect.angle);
        for (i = 0; i < 4; i++) {
            quad[i] = zgs_vec_apply((const float(*)[4])matrix, quad[i]);
        }
        status = XRG_PAINT2D_GEOM_QUAD;
    }
    if (mode & XRG_PAINT2D_MODE_JITTER) {
        /* The vertical axis is scaled by the pixel aspect of the original's video mode: its
         * display circuit magnified the picture horizontally by the dots per pixel. */
        int dotsPerPixel = (XRG_PAINT2D_DISPLAY_DOTS + ZR_GAME_WIDTH - 1) / ZR_GAME_WIDTH;
        float scale = zgs_console_div(12.272727f, zgs_console_div(54.0f, (float)dotsPerPixel));

        for (i = 0; i < 4; i++) {
            quad[i].y = quad[i].y * scale;
        }
    }
    for (i = 0; i < 4; i++) {
        corners[i].x = zgs_vec_to_fixed(quad[i].x, 0) + offset.i.x;
        corners[i].y = zgs_vec_to_fixed(quad[i].y, 0) + offset.i.y;
        corners[i].z = XRG_PAINT2D_RECT_DEPTH;
    }
    return status;
}

/*
 * Builds the four corners of a line between two projected endpoints, offset
 * to both sides along the screen normal. Returns XRG_PAINT2D_GEOM_LINE when
 * both endpoints are visible, 0 otherwise.
 */
static int _Line3D(XrgPaint2DDrawReq *req, XrgPaint2DVertex *corners) {
    ScreenPoint screen[2];
    ScreenPoint axis[2];
    Vector4 extent[2];
    RgVector delta;
    RgVector normal;
    ScreenPoint offset[2];
    const float *point[2];
    int visible[2];
    int idx[4];
    unsigned int i;
    float reciprocal;

    point[0] = req->lineStart;
    point[1] = req->lineEnd;
    for (i = 0; i < 2; i++) {
        visible[i] = _CalcPosOnScreen(&screen[i], point[i], &axis[i], &reciprocal);
        /* The half width, scaled by the reciprocal of the point's w and then by the view's axis. */
        extent[i] = zgs_vec_scale(zgs_vec_make(req->lineHalfWidth, req->lineHalfWidth, 0.0f, 0.0f), reciprocal);
        extent[i] = zgs_vec_mul(extent[i], zgs_vec_load(&axis[i]));
    }
    /* Both endpoints are visible: offset each corner pair along the normal. */
    if (visible[0] && visible[1]) {
        if (req->mode & 1) {
            for (i = 0; i < 4; i++) {
                idx[i] = (i + 1) & 3;
            }
        } else {
            for (i = 0; i < 4; i++) {
                idx[i] = i;
            }
        }
        delta[0] = zgs_vec_from_fixed(screen[0].i.x - screen[1].i.x, 4);
        delta[1] = zgs_vec_from_fixed(screen[0].i.y - screen[1].i.y, 4);
        delta[2] = 0.0f;
        delta[3] = 0.0f;
        normal[0] = -delta[1];
        normal[1] = delta[0];
        normal[2] = 0.0f;
        normal[3] = 0.0f;
        x1_XrgNormalizeVector(normal, normal);
        for (i = 0; i < 2; i++) {
            float len = x1_XrgLengthVector((float *)&extent[i]);

            offset[i].i.x = zgs_vec_to_fixed(normal[0] * len, 4);
            offset[i].i.y = zgs_vec_to_fixed(normal[1] * len, 4);
        }
        for (i = 0; i < 4; i++) {
            const ScreenPoint *end = &screen[i / 2];

            corners[idx[i]].x = end->i.x;
            corners[idx[i]].y = end->i.y;
            corners[idx[i]].z = end->i.z;
        }
        corners[idx[0]].x += offset[0].i.x;
        corners[idx[0]].y += offset[0].i.y;
        corners[idx[1]].x -= offset[0].i.x;
        corners[idx[1]].y -= offset[0].i.y;
        corners[idx[2]].x += offset[1].i.x;
        corners[idx[2]].y += offset[1].i.y;
        corners[idx[3]].x -= offset[1].i.x;
        corners[idx[3]].y -= offset[1].i.y;
        return XRG_PAINT2D_GEOM_LINE;
    }
    return 0;
}

/* A vertex of the 2D interface at a position of the original's drawing space. */
static void _Vertex(Zr2dVertex *vertex, const XrgPaint2DVertex *corner, uint32_t rgba, float s, float t) {
    memset(vertex, 0, sizeof(*vertex));
    vertex->x = corner->x - XRG_PAINT2D_HOME_X;
    vertex->y = corner->y - XRG_PAINT2D_HOME_Y;
    vertex->z = (uint32_t)corner->z & 0xFFFFFFu;
    vertex->rgba = rgba;
    vertex->s = s;
    vertex->t = t;
    vertex->q = 1.0f;
    vertex->fog = 255;
}

static uint32_t _Rgba(const XrgPaint2DDrawReq *req) {
    return ((uint32_t)req->color[0] & 0xFFu) | ((uint32_t)req->color[1] & 0xFFu) << 8 |
           ((uint32_t)req->color[2] & 0xFFu) << 16 | ((uint32_t)req->color[3] & 0xFFu) << 24;
}

/*
 * The state every primitive of the paint is drawn with: the color written whatever the
 * alpha test says (the original's test never passes and keeps the color on failure), no
 * depth written, the depth test passing always or only for greater depth, and the blend
 * of the request.
 */
static void _PrimState(ZrState *state, const XrgPaint2DDrawReq *req, int depthGreater) {
    zr_state_default(state);
    /* A request placed from a projected point is already in the picture's own space, so it keeps the
     * middle anchor. Every other request lies where the element that queued it put it. */
    if (req->geom != _Line3D) {
        switch ((unsigned int)req->offset.mode & XRG_PAINT2D_OFFSET_KIND_MASK) {
        case XRG_PAINT2D_OFFSET_3D:
        case XRG_PAINT2D_OFFSET_3D_FORCE: break;
        default: state->anchor = (uint8_t)req->anchor; break;
        }
    }
    state->alpha_test = ZR_ATEST_NEVER;
    state->alpha_fail = ZR_AFAIL_COLOR_ONLY;
    state->depth_test = depthGreater ? ZR_DEPTH_GREATER : ZR_DEPTH_ALWAYS;
    state->depth_write = 0;
    state->blend = (uint8_t)req->blend.equation;
    state->fixed_alpha = (uint8_t)req->blend.fixed;
}

/*
 * Makes the primitive of a request from its corners: a flat strip of the four corners
 * without a picture, otherwise the picture's part as a sprite of two corners or as a strip.
 * Returns 0 when the request has nothing to draw.
 */
static int _MakePrim(XrgPaint2DPrim *prim, const XrgPaint2DDrawReq *req, const XrgPaint2DVertex *corners,
                     int primitive, int depthGreater) {
    uint32_t rgba = _Rgba(req);
    int uv[4][2];
    int i;

    _PrimState(&prim->state, req, depthGreater);
    if (req->texture == 0) {
        for (i = 0; i < 4; i++) {
            _Vertex(&prim->vertex[i], &corners[i], rgba, 0.0f, 0.0f);
        }
        prim->count = 4;
        return 1;
    }
    if (req->picture.image == 0) {
        return 0;
    }
    prim->state.texture.kind = ZR_TEXTURE_IMAGE;
    prim->state.texture.image = req->picture.image;
    prim->state.texture_function = ZR_TFX_MODULATE;
    prim->state.texture_alpha = 1;
    prim->state.filter_linear = 0;
    prim->state.clamp_u = 1;
    prim->state.clamp_v = 1;
    _CalcUV(uv, req);
    for (i = 0; i < 4; i++) {
        /* The corners' texel positions are in the texture of the picture's archive. */
        float s = ((float)uv[i][0] / 16.0f - (float)req->picture.left) / (float)req->picture.width;
        float t = ((float)uv[i][1] / 16.0f - (float)req->picture.top) / (float)req->picture.height;

        _Vertex(&prim->vertex[i], &corners[i], rgba, s, t);
    }
    if (primitive == XRG_PAINT2D_GEOM_SPRITE) {
        prim->vertex[1] = prim->vertex[3];
        prim->count = 2;
    } else {
        prim->count = 4;
    }
    return 1;
}

/*
 * Initializes a paint with its source location, no requests yet and a reset
 * request.
 */
static void _InitPaint(XrgPaint2D *paint, const char *sourceFile, int line) {
    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 701);
    }
    strcpy(paint->sourceFile, sourceFile);
    paint->line = line;
    paint->drawID = -2;
    paint->reqCount = 0;
    paint->request = &paint->req[0];
    paint->prio = 3;
    _InitReq(&paint->req[0]);
}

static void _DestructPaint(XrgPaint2D *paint) {
    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 713);
    }
}

XrgPaint2D *x1_CreateXrgPaint2D_sub(const char *sourceFile, int line) {
    XrgPaint2D *paint;

    paint = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(XrgPaint2D), x1_paint2dSourcePath, 720);
    _InitPaint(paint, sourceFile, line);
    return paint;
}

void x1_DisposeXrgPaint2D_sub(XrgPaint2D *paint, const char *sourceFile, int line) {
    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 727);
    }
    _DestructPaint(paint);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), paint, sourceFile, line);
}

static void _WrapperDestruct(void *database) {
    x1_DisposeXrgPaint2D_sub(database, x1_paint2dSourcePath, 0x2DC);
}

XrgPaint2D *x1_InstanceOfXrgPaint2D(void) {
    XrgPaint2D *paint;

    paint = x1_RgSingletonIDGet(RG_SINGLETON_PAINT2D);
    if (paint == 0) {
        paint = x1_CreateXrgPaint2D_sub(x1_paint2dSourcePath, 742);
        x1_XrgPaint2DSetDrawPrio(paint, 3);
        x1_RgSingletonIDEntry(RG_SINGLETON_PAINT2D, paint, _WrapperDestruct);
    }
    return paint;
}

void x1_XrgPaint2DSetDrawID(XrgPaint2D *paint, int drawID) {
    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 757);
    }
    paint->drawID = drawID;
}

void x1_XrgPaint2DSetDrawPrio(XrgPaint2D *paint, int prio) {
    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 765);
    }
    paint->prio = prio;
}

/*
 * XRG_PAINT2D_SUBPIXEL_SHIFT converts whole pixels into sixteenths of a pixel (x << 4).
 * XRG_PAINT2D_SCREEN_CENTER_X/Y are the centre of the 512x448 screen (RgDrawView's own
 * default screenRect) in pixels.
 */
#define XRG_PAINT2D_SUBPIXEL_SHIFT 4
#define XRG_PAINT2D_SCREEN_CENTER_X (512 / 2)
#define XRG_PAINT2D_SCREEN_CENTER_Y (448 / 2)

void x1_XrgPaint2DOffset2D(XrgPaint2D *paint, int x, int y) {
    XrgPaint2DDrawReq *req;

    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 777);
    }
    req = paint->request;
    req->offset.anchorX = x;
    req->offset.mode = XRG_PAINT2D_OFFSET_2D;
    req->offset.anchorY = y;
}

void x1_XrgPaint2DOffset2DDot(XrgPaint2D *paint, int x, int y) {
    XrgPaint2DDrawReq *req;

    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 786);
    }
    req = paint->request;
    req->offset.anchorX = x << XRG_PAINT2D_SUBPIXEL_SHIFT;
    req->offset.mode = XRG_PAINT2D_OFFSET_2D;
    req->offset.anchorY = y << XRG_PAINT2D_SUBPIXEL_SHIFT;
}

void x1_XrgPaint2DOffsetCenter(XrgPaint2D *paint) {
    XrgPaint2DDrawReq *req;

    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 795);
    }
    req = paint->request;
    req->offset.anchorX = XRG_PAINT2D_SCREEN_CENTER_X << XRG_PAINT2D_SUBPIXEL_SHIFT;
    req->offset.mode = XRG_PAINT2D_OFFSET_2D;
    req->offset.anchorY = XRG_PAINT2D_SCREEN_CENTER_Y << XRG_PAINT2D_SUBPIXEL_SHIFT;
}

void x1_XrgPaint2DOffset3D(XrgPaint2D *paint, const RgVector anchor) {
    XrgPaint2DDrawReq *req;

    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 804);
    }
    req = paint->request;
    req->offset.mode = XRG_PAINT2D_OFFSET_3D;
    x1_XrgCopyVector(req->offset.anchor3D, (float *)anchor);
}

void x1_XrgPaint2DOffset3DForce(XrgPaint2D *paint, const RgVector anchor, float force) {
    XrgPaint2DDrawReq *req;

    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 812);
    }
    req = paint->request;
    req->offset.mode = XRG_PAINT2D_OFFSET_3D_FORCE;
    x1_XrgCopyVector(req->offset.anchor3D, (float *)anchor);
    req->offset.force = force;
}

/*
 * XrgPaint2DOffsetResult stores an explicit offset-result block into the
 * bound paint's draw request and flags it as such.
 */
void x1_XrgPaint2DOffsetResult(XrgPaint2D *paint, XrgPaint2DOffsetOverride *value) {
    XrgPaint2DDrawReq *req;

    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 821);
    }
    req = paint->request;
    req->offset.result = value;
    req->offset.mode |= XRG_PAINT2D_OFFSET_OVERRIDE;
}

void x1_XrgPaint2DOffsetLinear(XrgPaint2D *paint, int x, int y) {
    XrgPaint2DDrawReq *request;

    request = paint->request;
    request->offset.linearX = x;
    request->offset.mode |= XRG_PAINT2D_OFFSET_LINEAR;
    request->offset.linearY = y;
}

void x1_XrgPaint2DColor(XrgPaint2D *paint, const XrgPaint2DRGBA *color) {
    int *dst;

    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 843);
    }
    dst = paint->request->color;
    dst[0] = color->r;
    dst[1] = color->g;
    dst[2] = color->b;
    dst[3] = color->a;
}

/*
 * XrgPaint2DAlpha selects the blend of the request by its mode argument: 0 pastes the
 * source over the destination by its alpha, 1 adds it with a constant of 0x80, 3 adds it
 * scaled by its alpha, 2 subtracts it with a constant of 0x60, 5 subtracts it scaled by its
 * alpha and 4 (like an out-of-range mode) draws without blending.
 */
void x1_XrgPaint2DAlpha(XrgPaint2D *paint, unsigned int mode) {
    XrgPaint2DBlend blend = {ZR_BLEND_NONE, 0, 0};

    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 852);
    }
    switch (mode) {
    case 0: blend.equation = ZR_BLEND_NORMAL; break;
    case 1:
        blend.equation = ZR_BLEND_FIXED_ADD;
        blend.fixed = 0x80;
        break;
    case 3: blend.equation = ZR_BLEND_ADD; break;
    case 2:
        blend.equation = ZR_BLEND_FIXED_SUBTRACT;
        blend.fixed = 0x60;
        break;
    case 4: break;
    case 5: blend.equation = ZR_BLEND_SUBTRACT; break;
    }
    blend.enabled = blend.equation != ZR_BLEND_NONE;
    paint->request->blend = blend;
}

const char x1_paint2dAssertPicNotNil[16] = "pPic != NIL";

/*
 * Binds a picture to the current request: takes its image and sets the part of the
 * picture's texture to draw from its position and size, in sixteenths of a texel inset
 * by half a texel.
 */
void x1_XrgPaint2DUseTexture(XrgPaint2D *paint, RgBxxPic *texture) {
    XrgPaint2DDrawReq *req;

    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 887);
    }
    if (texture == 0) {
        x1_assert_prog(x1_paint2dAssertPicNotNil, x1_paint2dSourcePath, 888);
    }
    req = paint->request;
    x1_RgBxxGetHeader(x1_RgBxxPicOwner(texture));
    req->texture = texture;
    req->picture.image = x1_XrgBxxPicImage(texture);
    req->picture.left = texture->x;
    req->picture.top = texture->y;
    req->picture.width = texture->width;
    req->picture.height = texture->height;
    req->uLow = texture->x * 0x10 + 8;
    req->vLow = texture->y * 0x10 + 8;
    req->uHigh = texture->width * 0x10 - 8;
    req->vHigh = texture->height * 0x10 - 8;
}

void x1_XrgPaint2DSetUVOffset(XrgPaint2D *paint, int uOffset, int vOffset) {
    XrgPaint2DDrawReq *req;

    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 913);
    }
    req = paint->request;
    req->vOffset = vOffset * 0x10;
    req->uOffset = uOffset * 0x10;
    req->uvMode |= XRG_PAINT2D_UV_OFFSET;
}

void x1_XrgPaint2DSetUVSize(XrgPaint2D *paint, int width, int height) {
    XrgPaint2DDrawReq *req;

    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 927);
    }
    req = paint->request;
    req->vSize = height * 0x10;
    req->uSize = width * 0x10;
    req->uvMode |= XRG_PAINT2D_UV_SIZE;
}

/*
 * Initializes a rectangle for XrgPaint2DDrawRect or XrgPaint2DDrawXYWH: zero
 * origin and size, scale 1, no rotation, and the given mode.
 */
void x1_InitXrgPaint2DRect(XrgPaint2DRect *rectangle, int mode) {
    rectangle->mode = mode;
    rectangle->scale = 1.0f;
    rectangle->height = 0;
    rectangle->width = 0;
    rectangle->y = 0;
    rectangle->x = 0;
    rectangle->angle = 0.0f;
}

/* Starts the next request from the defaults and the offset settings of the one queued. */
static void _NextReq(XrgPaint2D *paint) {
    XrgPaint2DDrawReq *old;
    unsigned int count;

    count = paint->reqCount + 1;
    old = paint->request;
    paint->reqCount = count;
    paint->request = &paint->req[count];
    _InitReq(paint->request);
    _DeriveInfoReq(paint->request, old);
}

/*
 * Queues rect as the current request, then starts the next request from the
 * defaults and the queued request's offset settings.
 */
void x1_XrgPaint2DDrawRect(XrgPaint2D *paint, XrgPaint2DRect *rect) {
    XrgPaint2DDrawReq *current;

    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 954);
    }
    if (paint->reqCount >= XRG_PAINT2D_MAX_REQUESTS) {
        x1_assert_prog(x1_paint2dAssertRequestCountBelowMax, x1_paint2dSourcePath, 955);
    }
    current = paint->request;
    current->mode = rect->mode;
    current->rect = *rect;
    current->anchor = x1_frame_anchor();
    _NextReq(paint);
}

void x1_XrgPaint2DDrawXYWH(XrgPaint2D *paint, int mode, int x, int y, int width, int height) {
    XrgPaint2DRect rect;

    x1_InitXrgPaint2DRect(&rect, mode);
    rect.x = x;
    rect.y = y;
    rect.width = width;
    rect.height = height;
    x1_XrgPaint2DDrawRect(paint, &rect);
}

void x1_XrgPaint2DDrawParts(XrgPaint2D *paint, RgBxxPic *pic, int x, int y, unsigned int blend,
                            const XrgPaint2DPart *parts, unsigned int count) {
    unsigned int i;

    if (x1_frame_picture_extend() == 0) {
        x1_XrgPaint2DUseTexture(paint, pic);
        x1_XrgPaint2DAlpha(paint, blend);
        x1_XrgPaint2DDrawXYWH(paint, XRG_PAINT2D_MODE_PIC_SIZE, x, y, 0, 0);
        return;
    }
    for (i = 0; i < count; i++) {
        const XrgPaint2DPart *part = &parts[i];
        const int x0 = part->x0 > x ? part->x0 : x;
        const int y0 = part->y0 > y ? part->y0 : y;
        const int x1 = part->x1 < x + pic->width ? part->x1 : x + pic->width;
        const int y1 = part->y1 < y + pic->height ? part->y1 : y + pic->height;

        if (x1 <= x0 || y1 <= y0) {
            continue;
        }
        x1_frame_anchor_set(part->anchor);
        x1_XrgPaint2DUseTexture(paint, pic);
        x1_XrgPaint2DSetUVOffset(paint, x0 - x, y0 - y);
        x1_XrgPaint2DSetUVSize(paint, x1 - x0, y1 - y0);
        x1_XrgPaint2DAlpha(paint, blend);
        x1_XrgPaint2DDrawXYWH(paint, 0, x0, y0, x1 - x0, y1 - y0);
    }
    x1_frame_anchor_set(ZR_ANCHOR_CENTRE);
}

/*
 * Clears a line to a zero-length segment of the given width. flags is not
 * read: mode is always cleared (RgShotEffectDisp passes 1).
 */
void x1_InitXrgPaint2DLine3D(XrgPaint2DLine3D *line, int flags, float width) {
    line->mode = 0;
    x1_XrgClearVector(line->x1_start);
    x1_XrgClearVector(line->end);
    line->width = width;
}

/*
 * Queues line as the current request, then starts the next request from the
 * defaults and the queued request's offset settings.
 */
void x1_XrgPaint2DDrawLine(XrgPaint2D *paint, XrgPaint2DLine3D *line) {
    XrgPaint2DDrawReq *current;

    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 1004);
    }
    if (paint->reqCount >= XRG_PAINT2D_MAX_REQUESTS) {
        x1_assert_prog(x1_paint2dAssertRequestCountBelowMax, x1_paint2dSourcePath, 1005);
    }
    current = paint->request;
    current->anchor = x1_frame_anchor();
    current->geom = _Line3D;
    current->mode = line->mode;
    x1_XrgCopyVector(current->lineStart, line->x1_start);
    x1_XrgCopyVector(current->lineEnd, line->end);
    current->lineHalfWidth = line->width * 0.5f;
    _NextReq(paint);
}

/* Every primitive of a batch in order. */
static void _DrawBatchPrims(void *user) {
    const XrgPaint2DBatch *batch = user;
    ZrFrame *frame = x1_frame_current();
    int i;

    for (i = 0; i < batch->count; i++) {
        const XrgPaint2DPrim *prim = &batch->prim[i];

        zr_2d_set_state(frame, &prim->state);
        if (prim->count == 2) {
            zr_2d_sprite(frame, prim->vertex);
        } else {
            zr_2d_strip(frame, prim->vertex, 4);
        }
    }
}

/* The batch's drawing function, called by the model library's flush. The robot game's gauges and
 * readouts are interface, drawn at their place in the flush of each view. */
static void _DrawBatch(void *user) {
    int anchor = x1_frame_anchor();

    /* Each primitive carries its own anchor: the one that is current here must not add to it. */
    x1_frame_anchor_set(ZR_ANCHOR_CENTRE);
    x1_frame_layer_begin(ZR_LAYER_INTERFACE);
    _DrawBatchPrims(user);
    x1_frame_layer_end();
    x1_frame_anchor_set(anchor);
}

/*
 * Draw callback for a queued paint: sets the view's scale and center, then turns every
 * request into its primitive and queues them as one drawing function with the projection
 * of the studio's view.
 */
static void _Paint2DFlush(void *pObject, RgDrawStudio *pStudio) {
    XrgPaint2D *paint = pObject;
    XrgPaint2DBatch *batch;
    RgRect rect;
    XrgPaint2DVertex corners[4];
    int flags;
    int prevFlags;
    int depthGreater;
    int prim;
    RgDrawView *view;
    XrgPaint2DDrawReq *req;
    unsigned int i;
    int rectX0;
    int rectY1;
    int rectX1;

    prevFlags = 0;
    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 1042);
    }
    if (paint->reqCount == 0) {
        return;
    }
    if (pStudio == 0) {
        return;
    }
    view = x1_RgDrawStudioGetView(pStudio);
    if (view == 0) {
        x1_assert_prog(x1_paint2dAssertViewNotNil, x1_paint2dSourcePath, 1052);
    }
    s_pCurView_00A51220 = view;
    x1_RgDrawViewGetScreenRect(view, &rect);
    rectX0 = rect.x0;
    rectX1 = rect.x1;
    rectY1 = rect.y1;
    /* The view's share of the picture's width (the original's 512 for the original picture), and the
     * middle of its window in the space the projection gives, counted from the picture's middle. */
    s_aSizeRatio[0] = (float)(rectX1 - rectX0) / (float)x1_frame_picture_width();
    s_aCurCenterPos[0] = 2048.0f + (float)(((rectX0 + rectX1) >> 1) - x1_frame_picture_width() / 2);
    s_aCurCenterPos[1] = 2048.0f + (float)(((rect.y0 + rectY1) >> 1) - 224);
    s_aSizeRatio[1] = (float)(rectY1 - rect.y0) / 448.0f;

    batch = x1_nml_frame_alloc(sizeof(*batch) + (size_t)paint->reqCount * sizeof(batch->prim[0]));
    if (batch == 0) {
        return;
    }
    batch->count = 0;
    /* The depth test starts as "always passes" and changes when a primitive asks for the other. */
    depthGreater = 0;
    for (i = 0; i < paint->reqCount; i++) {
        req = &paint->req[i];
        /* The geometry callback picks the primitive and the depth test, and the draw follows it. */
        if (req->geom == 0) {
            continue;
        }
        flags = req->geom(req, corners);
        if ((flags & XRG_PAINT2D_GEOM_DEPTH_TEST) != (prevFlags & XRG_PAINT2D_GEOM_DEPTH_TEST)) {
            depthGreater = (flags & XRG_PAINT2D_GEOM_DEPTH_TEST) != 0;
        }
        prim = flags & XRG_PAINT2D_GEOM_PRIMITIVE_MASK;
        if (prim != 0) {
            if (_MakePrim(&batch->prim[batch->count], req, corners, prim, depthGreater)) {
                batch->count++;
            }
            prevFlags = flags;
        }
    }
    if (batch->count != 0) {
        x1_nmlModelDirectDraw(view->projectionMode, _DrawBatch, batch);
    }
}

static void _Paint2DClearReq(void *pObject) {
    XrgPaint2D *paint = pObject;

    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 0x484);
    }
    paint->reqCount = 0;
    paint->request = &paint->req[0];
    _InitReq(&paint->req[0]);
}

void x1_XrgPaint2DFlush(XrgPaint2D *paint) {
    if (paint == 0) {
        x1_assert_prog(x1_paint2dAssertPaintNotNil, x1_paint2dSourcePath, 1168);
    }
    x1_RgDrawReq(x1_InstanceOfRgDraw(), paint, _Paint2DFlush, _Paint2DClearReq, paint->prio, paint->drawID);
}

static int s_anHomePos[2] = {XRG_PAINT2D_HOME_X, XRG_PAINT2D_HOME_Y};

static float s_aSizeRatio[2] = {1.0f, 1.0f};

static RgVector s_aCurCenterPos = {2048.0f, 2048.0f, 0.0f, 0.0f};

static RgDrawView *s_pCurView_00A51220 = 0;

const char x1_paint2dUnknownOffsetModeFormat[24] = "unknown offset mode %x";

const char x1_paint2dUnknownGeomModeFormat[40] = "unknown XrgPaint2DGeom mode (%x)";

const char x1_paint2dAssertRequestCountBelowMax[32] = "pPaint->m_uReqNum < REQ_MAX - 1";

const char x1_paint2dAssertViewNotNil[16] = "pView != NIL";
