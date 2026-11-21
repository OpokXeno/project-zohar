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
 * put into a packet to choose a texture, a blend or the tests become a state given to
 * grSetState (x2_draw.h builds one from the original's values); grSetBlend changes only the
 * blend of the packet's state.
 *
 * Positions without a matrix are screen pixels. The vertex records below are those the
 * callers fill.
 */
typedef struct GrPacket {
    ZrFrame *frame;
    ZrState state;
    int stateSent; /* the frame's 2D state is this packet's state */
    int count;     /* vertices put since grGpInit */
} GrPacket;

/* One RGBA colour of a sprite. */
typedef struct MenuRGBA {
    unsigned char r;
    unsigned char g;
    unsigned char b;
    unsigned char a;
} MenuRGBA;

/* The sprite colour: menuStatSpriteRGB copies a caller's MenuRGBA into it, menuStatSprite and
 * menuStatSprite2 the whole word of their colour. */
typedef union MenuColor {
    unsigned int word;
    MenuRGBA rgba;
} MenuColor;

/* grPutSpr's sprite: two corners, one RGBA colour and the texels of the two corners. */
typedef struct GrSpr {
    Vector4 vertex[2];
    MenuColor col;
    short u[2];
    short v[2];
} GrSpr;

/* grPutF2's line: two end points and one shared RGBA colour. */
typedef struct GrF2Vertices {
    Vector4 points[2];
    unsigned char color[4]; /* R, G, B, A, 128 is full */
} GrF2Vertices;

/* grPutF4's quad: four corners and one shared RGBA colour. */
typedef struct GrF4Vertices {
    Vector4 points[4];
    unsigned char color[4];
} GrF4Vertices;

/* grPutFT4's and grPutFT4STQ's quad: four corners, one shared RGBA colour and the texture
 * position of each corner, in texels for grPutFT4 and normalised for grPutFT4STQ. */
typedef struct GrFT4STQVertices {
    Vector4 points[4];
    unsigned char color[4];
    float s[4];
    float t[4];
} GrFT4STQVertices;

/*
 * grRotTransPers's output vertex (src/ov01/gr_matrix.c): screen X and Y in sixteenths of a
 * pixel with the original's drawing origin added, the projected depth as a plain integer, and
 * the out-of-view bit when the point was clipped.
 */
typedef union GrScreenVertex {
    struct {
        int x;
        int y;
        int z;
        int flags;
    };
    unsigned long long words[2];
} GrScreenVertex;

/*
 * The picture buffers, by the role the original's three frame buffers had while a frame was
 * built. grFBAdrGet gives a buffer's identity, grDBIdxGet the indices of the shown and the
 * drawn buffer and grBBIdxGet the index of the third one.
 *
 *   GR_BUFFER_SHOWN  the last finished picture, on screen while the frame is built
 *   GR_BUFFER_DRAWN  the picture the frame draws into (the game target)
 *   GR_BUFFER_BACK   the third buffer, which keeps a picture for later frames: the capture
 *                    slot X2_FRAME_CAPTURE_FLIP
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

/* Starts a packet on the frame being built. Its state is that of the battle's 2D pass: opaque,
 * no tests, no texture and no depth write (ov01DrawAll masked the depth writes before the
 * pass). */
void x2_grGpInit(GrPacket *packet);
/* The state of the primitives put from now on. Untextured primitives ignore its texture; a
 * textured primitive is not drawn while the state has none (a texture that no uploaded set
 * holds). */
void x2_grSetState(GrPacket *packet, const ZrState *state);
/* Changes the blend of the packet's state, from the original's four selectors and constant
 * (x2_draw_blend). */
void x2_grSetBlend(GrPacket *packet, int a, int b, int c, int d, int fix);
/* Makes state sample a buffer (GR_BUFFER_). Returns 0, or -1 for an unknown buffer. */
int x2_grBufferTexture(ZrState *state, int buffer);
int x2_grFBAdrGet(int index);
int x2_grBBIdxGet(void);
int x2_grDBIdxGet(int *drawing_index, int *current_index);
void x2_grVramCopyFBtoFB(int source, int destination);
void x2_grVramCopy(GrVramCopyParams *params);
void x2_grOpenF2(GrPacket *packet);
void x2_grCloseF2(void);
void x2_grOpenF4(GrPacket *packet);
void x2_grCloseF4(void);
void x2_grOpenFT4(GrPacket *packet);
void x2_grCloseFT4(void);
void x2_grOpenFT4STQ(GrPacket *packet);
void x2_grCloseFT4STQ(void);
void x2_grOpenSpr(GrPacket *packet);
void x2_grCloseSpr(void);
void x2_grPutF2(GrPacket *packet, GrF2Vertices *line, Matrix4 matrix);
void x2_grPutF4(GrPacket *packet, GrF4Vertices *quad, Matrix4 matrix);
void x2_grPutFT4(GrPacket *packet, GrFT4STQVertices *quad, Matrix4 matrix);
void x2_grPutFT4STQ(GrPacket *packet, GrFT4STQVertices *quad, Matrix4 matrix);
void x2_grPutSpr(GrPacket *packet, GrSpr *prim, int flag);
void x2_grPacketSend(GrPacket *packet);

#endif /* INCLUDE_OV01_GR_GP_INIT_H */
