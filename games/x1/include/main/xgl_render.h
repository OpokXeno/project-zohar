#ifndef INCLUDE_MAIN_XGL_RENDER_H
#define INCLUDE_MAIN_XGL_RENDER_H

#include "shared.h"
#include "main/xgl_2.h"

/* A late drawing hook of the render step. The packet argument is what the packet module
 * reports as the current packet. Ported hooks draw into x1_frame_current() and ignore it. */
typedef void (*XglRenderFadeCallback)(XglPacket *packet);

/* One row of the resolution table. */
typedef struct XglRenderReso {
    short depth_psm;    /* +0x00 */
    short frame_psm;    /* +0x02 */
    short frame_width;  /* +0x04 */
    short frame_height; /* +0x06 */
} XglRenderReso;

/*
 * The render module's state. Several files read it through their own partial view, so the
 * order and the sizes of the members up to the callback table stay as they were.
 *
 * The members from depth_base to draw_buffer_base named pages of the original's video
 * memory. Here they are only the identities of the picture buffers: which one counts as
 * displayed, which one as drawn into and which one as the flip buffer. width and height
 * hold buffer identities too, despite their names: width always equals
 * display_buffer_base and height always equals draw_buffer_base.
 */
typedef struct XglRenderState {
    XglRenderReso reso; /* +0x00 */
    u16 depth_base;     /* +0x08 */
    u16 unmodeled_0a[3];
    u16 width;     /* +0x10 */
    u16 height;    /* +0x12 */
    u16 flip_base; /* +0x14 */
    u16 unmodeled_16[2];
    u16 texture_buffer_base; /* +0x1a */
    u16 unmodeled_1c[2];
    u16 display_buffer_base;                        /* +0x20 */
    u16 draw_buffer_base;                           /* +0x22 */
    XglRenderFadeCallback final_packet_callback[8]; /* +0x24 */
    XglRenderFadeCallback fade_callback;            /* +0x44 */
    u32 render_status;                              /* +0x48 */
    u32 frame_delta;                                /* +0x4c */
    u32 frame_count;                                /* +0x50 */
    u32 frame_status;                               /* +0x54 */
    unsigned char scene_disabled;                   /* +0x58 */
    unsigned char unmodeled_59[3];
} XglRenderState;

extern XglRenderState x1_sRender;

/* Functions and data used by other translation units. */
extern int x1_ScanLineInterpolate;
/* 1 while the control thread's last turn drew nothing new: the render step of the next turn
 * draws nothing and shows the picture before again. Set by the loops that run whole passes
 * once per logic frame (main/step_loop.h). */
extern int x1_xglRenderRepeat;
void x1_xglRenderClearFrame(void);
extern void x1_xglRenderInit(void);
void x1_xglRenderCopyDisp2Draw(void);
extern void x1_xglRenderGlobalFadeInit(void);
extern void x1_xglRenderClearOff(void);
void x1_xglRenderClearColor(u32 color);
u32 x1_xglRenderClearColorGet(void);
void x1_xglRenderDrawFlipPk(XglPacket *packet);

#endif /* INCLUDE_MAIN_XGL_RENDER_H */
