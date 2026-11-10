#ifndef SRC_MAIN_XGL_RENDER_H
#define SRC_MAIN_XGL_RENDER_H

#include "main/xgl_2.h"
#include "main/xgl_render.h"
#include "shared.h"

/* What the clear at the start of a frame covers, the value of GsClearEnv.target. */
#define RENDER_CLEAR_TARGET_FRAME 1 /* color and depth */
#define RENDER_CLEAR_TARGET_DEPTH 2 /* depth only, the picture of the frame before stays */

/*
 * The clear settings, 0x60 bytes. The original kept here the list of hardware commands of
 * its clear sprite. Other files read and write the color through their own view of this
 * block, so the color stays at +0x20 as one byte value per word. target at +0x10 selects
 * what the clear covers. The other bytes have no meaning left.
 */
typedef struct GsClearEnv {
    unsigned char unmodeled_00[0x10];
    u64 target;
    unsigned char unmodeled_18[0x08];
    u32 color_r;
    u32 color_g;
    u32 color_b;
    u32 color_a;
    unsigned char unmodeled_30[0x30];
} GsClearEnv;

typedef union GsClearPacket {
    GsClearEnv value;
    XglQuadword quadwords[6];
} GsClearPacket;

/* Which output circuits show the picture, and how strongly circuit 1 lies over circuit 2. */
typedef struct GsDispSwitch {
    unsigned int en1 : 1;
    unsigned int en2 : 1; /* xglRenderDispOn and xglRenderDispOff switch this one */
    unsigned int unmodeled_02 : 6;
    unsigned int alp : 8;
    unsigned int unmodeled_16 : 16;
    unsigned int unmodeled_32 : 32;
} GsDispSwitch;

/* The buffer a circuit reads. */
typedef struct GsDispBuffer {
    unsigned int fbp : 9;
    unsigned int unmodeled_09 : 23;
    unsigned int unmodeled_32 : 32;
} GsDispBuffer;

/* Where a circuit puts the picture on the television screen, in the units of the original
 * video output: position, horizontal and vertical magnification less one, size less one. */
typedef struct GsDispWindow {
    unsigned int dx : 12;
    unsigned int dy : 11;
    unsigned int magh : 4;
    unsigned int magv : 2;
    unsigned int unmodeled_29 : 3;
    unsigned int dw : 12;
    unsigned int dh : 11;
    unsigned int unmodeled_55 : 9;
} GsDispWindow;

/*
 * The display settings, 0x50 bytes. Other files read and write parts of this block through
 * their own view of it, so the members keep their places. The port's output does not
 * depend on any of them except the display switch.
 */
typedef struct GsDispEnv {
    union {
        u64 flags;
        GsDispSwitch pmode;
    };
    unsigned char unmodeled_08[8];
    union {
        u64 value;
        GsDispBuffer field;
    } dispfb1; /* +0x10 */
    union {
        u64 value;
        GsDispWindow field;
    } display1; /* +0x18 */
    unsigned char unmodeled_20[8];
    union {
        u64 value;
        GsDispBuffer field;
    } dispfb2; /* +0x28 */
    union {
        u64 value;
        GsDispWindow field;
    } display2;   /* +0x30 */
    u64 extbuf;   /* +0x38 */
    u64 extdata;  /* +0x40 */
    u64 extwrite; /* +0x48 */
} GsDispEnv;

/* The drawing settings, 0x100 bytes. The original kept here the hardware commands that
 * selected the draw buffer, the depth buffer, the drawing offset and the default tests.
 * Nothing of it has a meaning in the port. The block stays because another file has a
 * view of it. */
typedef union GsDrawPacket {
    unsigned char unmodeled_00[0x100];
    XglQuadword quadwords[16];
} GsDrawPacket;

extern GsDrawPacket x1_DrawEnv;
extern GsClearPacket x1_ClearEnv;
extern GsDispEnv x1_DispEnv;

#endif
