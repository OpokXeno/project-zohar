#include "common.h"
#include "shared.h"
#include "main/m_math.h"
#include "ov01/m_ef_path.h"
#include "quadword.h"
#include "ov01/m_gs.h"
#include "vu0_macro.h"
#include "ov01/m_ef_draw.h"

/* The file name says debug, but the Hermite curve functions below are the production
 * curve code of the path families (Thunder25/31, spiral, Tepodon, actor path and
 * history, flag window); MEfDrawPathEndMarker is drawn by Thunder31. */
/* Extent of the axis lines drawn by MEfDrawFrameAxes, along each axis. */
#define MEF_AXIS_LINE_START -0.4f
#define MEF_AXIS_LINE_END 1.2f
/* Half length of the cross arms drawn by MEfDrawPointCross. */
#define MEF_CROSS_HALF_SIZE 0.25f
/* ov01TickCountGet ticks in one turn of the path-end marker (MEfDrawPathEndMarker, one second). */
#define MEF_MARKER_TICKS_PER_TURN 60


/* A point whose single axes are offset by index. */

/* A screen point: the Vector4 that MMathRotTransPersClip writes, read back as one quadword. */
typedef union MEfScreenPoint {
    AlignedVector4 vector;
    Quadword whole;
} MEfScreenPoint;

extern const Quadword x2_mefAxisColors[5];

/* One 2D corner of a flat marker shape. */
typedef struct MEfCorner {
    float x;
    float y;
} MEfCorner;

extern const MEfCorner x2_mefMarkerCorners[3];

/* Clears the 0xB0-byte curve, then stores count in its first word. */
void x2_MEfHermitePathInit(MEfPathCurve *curve, int count) {
    memset(curve, 0, 0xB0);
    curve->count = count;
}

/* Key choice of MMathCalcHermiteKeyPrm: picks the previous, start, end and next points of key index, then tail-calls
 * MMathCalcHermitePrm. */
void x2_MMathCalcHermiteKeyPrm(MEfPathCurve *path, int index) {
    AlignedVector4 *previous;
    AlignedVector4 *point_start;
    AlignedVector4 *point_end;
    AlignedVector4 *point_next;

    if (index == 0) {
        previous = &path->points[0];
    } else {
        previous = &path->points[index - 1];
    }
    point_start = &path->points[index];
    point_end = &path->points[index + 1];
    if (index < path->count - 2) {
        point_next = &path->points[index + 2];
    } else {
        point_next = point_end;
    }
    x2_MMathCalcHermitePrm(&path->tangentStart, &path->tangentEnd, previous, point_start, point_end, point_next);
}

/* Hermite sample at parameter on the segment from key point index to the next one. */
void x2_MMathCalcHermiteKey(Vector4 *destination, MEfPathCurve *path, int index, float parameter) {
    x2_MMathCalcHermite(&destination->x, &path->tangentStart, &path->tangentEnd, &path->points[index],
                     &path->points[index + 1], parameter);
}

/* A packed RGBAQ quadword (R, G, B, A in words 0 to 3; Q 0). */
#define MEF_RGBAQ(r, g, b, a) (((Quadword)(a) << 96) | ((Quadword)(b) << 64) | ((Quadword)(g) << 32) | (Quadword)(r))

/* Drawing of the debug shapes and the path-end marker (m_ef_draw.h). */
static MEfDraw mefPathDraw;

/* The alpha that the triangles' edge smoothing gave a covered pixel: the original's 1.0. */
#define MEF_PATH_COVERAGE_ALPHA 0x80

/*
 * The state of a shape from the original's register values: test (depth test greater or equal, no alpha test),
 * zbuf (MEF_GS_ZBUF_1_NO_DEPTH_WRITE masks the depth write, MEF_GS_ZBUF_1_DEPTH_WRITE keeps it) and alpha
 * ((Cs - 0) * As + Cd, additive by the source alpha; the FIX of MEF_GS_ALPHA_1_ADDITIVE_FIX is not selected).
 */
static void mefPathEmitSetup(u64 test, u64 zbuf, u64 alpha) {
    mefDrawSetup(&mefPathDraw, test, zbuf, alpha);
}

/* The four words of a packed quadword (a colour, or a point MMathRotTransPersClip wrote). */
static void mefPathWords(unsigned int words[4], const void *quadword) {
    memcpy(words, quadword, sizeof(unsigned int) * 4);
}

/*
 * One line from from to to in the colour colour, the points MMathRotTransPersClip projected. The original's lines
 * (PRIM 0x9, one tag for all lines of a call; index is the line's place in it) are Gouraud-shaded without alpha
 * blending: the line replaces the picture.
 */
static void mefPathEmitLine(int index, Quadword colour, const Vector4 *from, const Vector4 *to) {
    X2DrawVertex line[2];
    unsigned int rgba[4];
    unsigned int words[4];

    (void)index;
    mefPathWords(rgba, &colour);
    mefPathWords(words, from);
    mefDrawVertex(&mefPathDraw, &line[0], (const int *)words, rgba);
    mefPathWords(words, to);
    mefDrawVertex(&mefPathDraw, &line[1], (const int *)words, rgba);
    mefDrawList(&mefPathDraw, X2_DRAW_LINES, line, 2, 0, 0, 0);
}

/*
 * One triangle through a, b and c in the colour colour, the points MMathRotTransPersClip projected. The original
 * drew it with edge smoothing (PRIM 0x8B), which blends by the pixel's coverage in place of the source alpha: with
 * the additive blend of the setup the covered triangle adds its colour at full strength, as drawn here.
 */
static void mefPathEmitTriangle(Quadword colour, const Vector4 *a, const Vector4 *b, const Vector4 *c) {
    X2DrawVertex triangle[3];
    unsigned int rgba[4];
    unsigned int words[4];

    mefPathWords(rgba, &colour);
    rgba[3] = MEF_PATH_COVERAGE_ALPHA;
    mefPathWords(words, a);
    mefDrawVertex(&mefPathDraw, &triangle[0], (const int *)words, rgba);
    mefPathWords(words, b);
    mefDrawVertex(&mefPathDraw, &triangle[1], (const int *)words, rgba);
    mefPathWords(words, c);
    mefDrawVertex(&mefPathDraw, &triangle[2], (const int *)words, rgba);
    mefDrawList(&mefPathDraw, X2_DRAW_TRIANGLES, triangle, 3, 1, 0, 0);
}

/*
 * Draws the three axes of a frame: the camera view, multiplied by matrix
 * when one is given. Each axis is a line from -0.4 to 1.2 along it, in the
 * axis colour of mefAxisColors, drawn when it survives clipping.
 */
void x2_MEfDrawFrameAxes(MGsPacket *packet, Matrix4 *matrix) {
    Matrix4 view;
    AlignedVector4Elements start;
    AlignedVector4Elements end;
    MEfScreenPoint fromScreen;
    MEfScreenPoint toScreen;
    const Quadword *axisColors;
    struct XglCamera *camera;
    int axis;
    int lineCount;
    int clipFlags;

    (void)packet;
    camera = x2_MEfCamParams.camera;
    lineCount = 0;
    if (matrix == 0) {
        QuadwordCopyMatrixT0(&view, &x2_MEfCamParams.viewMatrix);
    } else {
        x2_MMathMulMatrix(&view, &x2_MEfCamParams.viewMatrix, matrix);
    }
    mefPathEmitSetup(MEF_GS_TEST_1_ZGEQUAL, MEF_GS_ZBUF_1_NO_DEPTH_WRITE, MEF_GS_ALPHA_1_ADDITIVE);
    axisColors = x2_mefAxisColors;
    for (axis = 0; axis < 3; axis++, axisColors++) {
        /* Both ends start as (0, 0, 0, 1), the original's store of the constant register vf0. */
        start.vector = (AlignedVector4){0.0f, 0.0f, 0.0f, 1.0f};
        end.vector = (AlignedVector4){0.0f, 0.0f, 0.0f, 1.0f};
        start.component[axis] = MEF_AXIS_LINE_START;
        end.component[axis] = MEF_AXIS_LINE_END;
        clipFlags = x2_MMathRotTransPersClip(&fromScreen.vector, camera, &view, &start.vector);
        clipFlags |= x2_MMathRotTransPersClip(&toScreen.vector, camera, &view, &end.vector);
        if (clipFlags == 0) {
            mefPathEmitLine(lineCount, *axisColors, &fromScreen.vector, &toScreen.vector);
            lineCount++;
        }
    }
}

/*
 * Draws a small cross at the point (the unit vector when none is given):
 * the setup for test, depth and alpha, then one green line for each axis
 * from -0.25 to +0.25 that survives clipping.
 */
void x2_MEfDrawPointCross(MGsPacket *packet, const Vector4 *point) {
    AlignedVector4Elements start;
    AlignedVector4Elements end;
    MEfScreenPoint fromScreen;
    MEfScreenPoint toScreen;
    Matrix4 *view;
    struct XglCamera *camera;
    int axis;
    int lineCount;
    int clipFlags;

    (void)packet;
    camera = x2_MEfCamParams.camera;
    view = &x2_MEfCamParams.viewMatrix;
    lineCount = 0;
    if (point == 0) {
        point = &x2_MMathUnitVector;
    }
    mefPathEmitSetup(MEF_GS_TEST_1_ZGEQUAL, MEF_GS_ZBUF_1_NO_DEPTH_WRITE, MEF_GS_ALPHA_1_ADDITIVE);
    for (axis = 0; axis < 3; axis++) {
        start.vector = *point;
        end.vector = *point;
        start.component[axis] -= MEF_CROSS_HALF_SIZE;
        end.component[axis] += MEF_CROSS_HALF_SIZE;
        clipFlags = x2_MMathRotTransPersClip(&fromScreen.vector, camera, view, &start.vector);
        clipFlags |= x2_MMathRotTransPersClip(&toScreen.vector, camera, view, &end.vector);
        if (clipFlags == 0) {
            mefPathEmitLine(lineCount, MEF_RGBAQ(0x00, 0xFF, 0x00, 0xFF), &fromScreen.vector, &toScreen.vector);
            lineCount++;
        }
    }
}

/*
 * Draws a marker of four triangles around point, turning once a second:
 * the corners of mefMarkerCorners are scaled and rotated in the camera-facing frame,
 * and each quarter turn that survives clipping is drawn as one triangle.
 */
void x2_MEfDrawPathEndMarker(MGsPacket *packet, const Vector4 *point, float scale) {
    Matrix4 frame;
    AlignedVector4 corner;
    MEfScreenPoint vertices[3];
    int quarterTurn;
    int vertex;
    int clipCount;
    float angle;
    Quadword triangleColor;
    MEfCameraParams *camera;

    (void)packet;
    camera = &x2_MEfCamParams;
    angle = (x2_ov01TickCountGet() % MEF_MARKER_TICKS_PER_TURN) * 0.104719758f;
    if (point == 0) {
        point = &x2_MMathUnitVector;
    }
    x2_MMathRotateMatrixZ(&frame, &camera->rotationMatrix, angle);
    x2_MMathScaleMatrixRotS(&frame, &frame, scale);
    Vu0MMathSetTranslation(frame, point);
    mefPathEmitSetup(MEF_GS_TEST_1_ZGEQUAL, MEF_GS_ZBUF_1_DEPTH_WRITE, MEF_GS_ALPHA_1_ADDITIVE_FIX);
    triangleColor = MEF_RGBAQ(0x00, 0x60, 0xC0, 0xFF);
    for (quarterTurn = 0; quarterTurn < 4; quarterTurn++) {
        clipCount = 0;
        for (vertex = 0; vertex < 3; vertex++) {
            /* (0, 0, 0, 1), the original's store of the constant register vf0, then the corner's x and y. */
            corner = (AlignedVector4){0.0f, 0.0f, 0.0f, 1.0f};
            corner.x = x2_mefMarkerCorners[vertex].x;
            corner.y = x2_mefMarkerCorners[vertex].y;
            x2_MMathApplyMatrix(&corner, &frame, &corner);
            if (x2_MMathRotTransPersClip(&vertices[vertex].vector, camera->camera, &camera->viewMatrix, &corner) != 0) {
                clipCount++;
            }
        }
        if (clipCount == 0) {
            mefPathEmitTriangle(triangleColor, &vertices[0].vector, &vertices[1].vector, &vertices[2].vector);
        }
        x2_MMathRotateMatrixZ(&frame, &frame, 1.57079637f);
    }
}

/* Colours of the axis lines (the loop in this file reads the first three) and of the marker: packed RGBAQ values. */
const Quadword x2_mefAxisColors[5] = {
    MEF_RGBAQ(0xff, 0xff, 0x00, 0xff), MEF_RGBAQ(0xff, 0x00, 0xff, 0xff), MEF_RGBAQ(0x00, 0xff, 0xff, 0xff),
    MEF_RGBAQ(0x00, 0xff, 0x00, 0xff), MEF_RGBAQ(0x00, 0x60, 0xc0, 0xff),
};

const MEfCorner x2_mefMarkerCorners[3] = {
    {0.0f, -0.8f},
    {0.4f, -1.666f},
    {-0.4f, -1.666f},
};
