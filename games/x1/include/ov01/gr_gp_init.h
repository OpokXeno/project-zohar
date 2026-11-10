#ifndef INCLUDE_OV01_GR_GP_INIT_H
#define INCLUDE_OV01_GR_GP_INIT_H

#include "shared.h"
#include "zohar/zr.h"

/*
 * The primitive helpers of the battle (src/ov01/gr_gp_init.c).
 *
 * The original wrote register records for the graphics chip into a work area and sent them
 * with grPacketSend. In the port the helpers draw into the frame being built at once, with
 * the 2D interface of the render services. A packet holds that frame, the drawing state of
 * the primitives that follow and the count of vertices put. The register writes the original
 * put into a packet to choose a texture, a blend or the depth test become a state given to
 * grSetState.
 *
 * Positions without a matrix are screen pixels. The vertex records below are those the
 * callers fill.
 */
typedef struct GrPacket {
    ZrFrame *frame;
    ZrState state;
    int stateSent; /* the frame's 2D state is this packet's state */
    int count;     /* vertices put since grGpInit */
    /* Where the state's image lies in the texture window it was cut from, and the size of
     * that window in texels. A texel (u, v) of the window is pixel (u - textureLeft,
     * v - textureTop) of the image. A width of 0 means the image is the whole window. */
    int textureLeft;
    int textureTop;
    int textureWidth;
    int textureHeight;
} GrPacket;

/* grPutF2's line: two end points and one shared RGBA color. */
typedef struct GrF2Vertices {
    Vector4 points[2];
    unsigned char color[4]; /* R, G, B, A, 128 is full */
} GrF2Vertices;

/* grPutF4's quad: four corners and one shared RGBA color. */
typedef struct GrF4Vertices {
    Vector4 points[4];
    unsigned char color[4];
} GrF4Vertices;

/* grPutFT4's and grPutFT4STQ's quad: four corners, one shared RGBA color and the texture
 * position of each corner, in texels for grPutFT4 and normalised for grPutFT4STQ. */
typedef struct GrFT4STQVertices {
    Vector4 points[4];
    unsigned char color[4];
    float s[4];
    float t[4];
} GrFT4STQVertices;

/* grPutSpr's rectangle: two corners, one color and the texels of the two corners. */
typedef struct GrSpr {
    Vector4 vertex[2];
    unsigned char col[4];
    short u[2];
    short v[2];
} GrSpr;

/*
 * grRotTransPers's output vertex: screen X and Y in sixteenths of a pixel offset by
 * GR_WINDOW_OFFSET_X and GR_WINDOW_OFFSET_Y (the original's drawing space), the projected
 * depth as a plain integer, and GR_VERTEX_OUT_OF_FRUSTUM when the point was clipped.
 */
typedef struct GrScreenVertex {
    int x;
    int y;
    int z;
    int flags;
} GrScreenVertex;

#define GR_WINDOW_OFFSET_X 0x7000
#define GR_WINDOW_OFFSET_Y 0x7200
#define GR_VERTEX_OUT_OF_FRUSTUM 0x8000

/*
 * The picture buffers, by the role the original's three frame buffers had while a frame was
 * built. grFBAdrGet gives a buffer's identity, grDBIdxGet the indices of the shown and the
 * drawn buffer and grBBIdxGet the index of the third one.
 *
 *   GR_BUFFER_SHOWN  the last finished picture, on screen while the frame is built
 *   GR_BUFFER_DRAWN  the picture the frame draws into (the game target)
 *   GR_BUFFER_BACK   the third buffer, which keeps a picture for later frames: the capture
 *                    slot X1_FRAME_CAPTURE_FLIP
 *
 * A texture state names a buffer with grBufferTexture.
 */
enum { GR_BUFFER_SHOWN = 0, GR_BUFFER_DRAWN = 1, GR_BUFFER_BACK = 2, GR_BUFFER_COUNT = 3 };

/* A rectangle copy between two buffers (grVramCopy): buffer indices, then the corner in the
 * source, the corner in the destination and the size, in pixels. */
typedef struct GrVramCopyParams {
    unsigned short source;
    unsigned short destination;
    unsigned short source_x;
    unsigned short source_y;
    unsigned short destination_x;
    unsigned short destination_y;
    unsigned short width;
    unsigned short height;
} GrVramCopyParams;

/* Functions and data used by other translation units. */
void x1_grGpInit(GrPacket *packet);
void x1_grSetState(GrPacket *packet, const ZrState *state);
/* Tells the packet that the image of its state is a part of a texture window: the place of
 * the image's top left texel in the window and the window's size in texels. The textured
 * primitives put afterwards take their texels as positions in the window. */
void x1_grSetTextureWindow(GrPacket *packet, int left, int top, int width, int height);
int x1_grBufferTexture(ZrState *state, int buffer);
int x1_grFBAdrGet(int index);
int x1_grBBIdxGet(void);
int x1_grDBIdxGet(int *drawing_index, int *current_index);
void x1_grVramCopyFBtoFB(int source, int destination);
void x1_grVramCopy(GrVramCopyParams *params);
void x1_grOpenF2(GrPacket *packet);
void x1_grCloseF2(void);
void x1_grOpenF4(GrPacket *packet);
void x1_grCloseF4(void);
void x1_grOpenFT4(GrPacket *packet);
void x1_grCloseFT4(void);
void x1_grOpenFT4STQ(GrPacket *packet);
void x1_grCloseFT4STQ(void);
void x1_grOpenSpr(GrPacket *packet);
void x1_grCloseSpr(void);
void x1_grPutF2(GrPacket *packet, GrF2Vertices *line, const Matrix4 matrix);
void x1_grPutF4(GrPacket *packet, GrF4Vertices *quad, const Matrix4 matrix);
void x1_grPutFT4(GrPacket *packet, GrFT4STQVertices *quad, const Matrix4 matrix);
void x1_grPutFT4STQ(GrPacket *packet, GrFT4STQVertices *quad, const Matrix4 matrix);
void x1_grPutSpr(GrPacket *packet, GrSpr *prim, int flag);
void x1_grPacketSend(GrPacket *packet);
Matrix4 *x1_grWorldMatGet(void);
float x1_grRotTransPers(GrScreenVertex *vertex, const Matrix4 matrix, const Vector4 *point, int *clipFlags);

#endif /* INCLUDE_OV01_GR_GP_INIT_H */
