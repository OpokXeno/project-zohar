#ifndef INCLUDE_MAIN_XGL_RENDER_H
#define INCLUDE_MAIN_XGL_RENDER_H

#include "main/gs_display.h"
#include "main/xgl_camera.h"
#include "shared.h"

/*
 * GS clear-environment block (ClearEnv, 0x006457C0, size 0x60). xglRenderClearDepth
 * and xglRenderClearFrame each write only the 8-byte tag at +0x10 (a
 * GS-register-shaped value selecting what a queued clear targets);
 * xglRenderClearColor splits a packed 0xAABBGGRR colour into the four
 * one-byte-per-word fields at +0x20..+0x2c. Bytes no claimed function
 * touches stay unmodeled.
 */
typedef struct GsClearEnv {
    u32 gif_tag_low;
    u32 gif_tag_high;
    u32 gif_registers_low;
    u32 gif_registers_high;
    u64 target;
    u64 target_address;
    u32 color_r;
    u32 color_g;
    u32 color_b;
    u32 color_a;
    u32 left;
    u32 top;
    unsigned char unmodeled_38[0x08];
    u32 right;
    u32 bottom;
    unsigned char unmodeled_48[0x08];
    u64 restore_target;
    u64 restore_target_address;
} GsClearEnv;

typedef union GsClearPacket {
    GsClearEnv value;
    AlignedVector4 quadwords[6];
} GsClearPacket;

extern GsClearPacket x2_ClearEnv;

/*
 * GS display-environment block (0x004A9000, size 0x50). xglRenderDispOff/On
 * only touch the 8-byte flag word at +0x00 (bit 0x2 gates display output).
 */
typedef struct GsDispEnv {
    union {
        u64 flags;
        GsPmode pmode;
    };
    unsigned char unmodeled_08[8];
    GsDispfbRegister dispfb1;   /* +0x10 */
    GsDisplayRegister display1; /* +0x18 */
    unsigned char unmodeled_20[8];
    GsDispfbRegister dispfb2;   /* +0x28 */
    GsDisplayRegister display2; /* +0x30 */
    u64 extbuf;                 /* +0x38 */
    GsExtdataRegister extdata;  /* +0x40 */
    u64 extwrite;               /* +0x48 */
    /* +0x50: the display1 value xglRenderDispEnvInit sets, kept as the base that the display offset of the screen
     * position setting (tyaDisplaySetting) is added to. In the original this was the first doubleword just past
     * the block (dispEnvTailWork[0]). */
    GsDisplayRegister display1Base;
} GsDispEnv;

extern GsDispEnv x2_DispEnv;

/* Small-data scalars of xgl_render.c (.sdata): the pxy tick scale (1 doubles the tick), the VSync interval, the render
 * loop count and the scan line interpolation mode. */
extern signed char x2_pxyTickScaleDouble;
extern signed char x2_xglRenderVSyncInterval;

/* PORT: how the render step paces the frame it ends, by the kind of loop that ended it: a frame of
 * a loop of pieces, a frame of a loop of whole logic frames of x2_xglRenderVSyncInterval fields
 * (the logic frame's own picture, or at a higher frame rate that picture shown again), or a frame
 * of the 60 Hz mode (x2_pxyTickScaleDouble 1: one field, no logic frame). A frame lasts its share
 * of the loop's logic frame at the frame rate.
 * x2_xglRenderPaceOf gives the kind of the frame being ended, the fields it lasts in millionths of
 * a field and whether it counts a logic frame; x2_xglRenderPaces adds them up for the run report,
 * so that a loop whose logic goes faster than the game's rate shows. */
enum { X2_RENDER_PACE_PIECES, X2_RENDER_PACE_WHOLE, X2_RENDER_PACE_FIELD, X2_RENDER_PACE_KINDS };
typedef struct X2RenderPace {
    unsigned long long pictures;
    unsigned long long logicFrames;
    unsigned long long fieldMillionths;
} X2RenderPace;
extern X2RenderPace x2_xglRenderPaces[X2_RENDER_PACE_KINDS];
int x2_xglRenderPaceOf(unsigned long long *fieldMillionths, int *logic);
/* 1: the frame being ended drew nothing new, and the picture before is shown again. */
extern int x2_xglRenderRepeat;
/* PORT: set by a draw run whose loop queued its text again: the render step draws that text in place of the
 * logic frame's kept text. */
extern int x2_xglRenderFontAgain;
extern int x2_LoopCount;
extern int x2_ScanLineInterpolate;
/* Glyph digit strokes of the pxy debug draw (.data after the hooks). */
extern unsigned char x2_pxyDigitStrokeTable[252];

/* Hook words of the data that follows sRender in xgl_render.c (arrays of one: a scalar would move into .sdata): the pxy
 * hooks run per entry group and per frame copy, the message frame hooks per frame, the effect hook by the frame effect
 * and the pause hook while the pause screen draws. */
extern void (*x2_pxyEntryGroupHooks[])(int);
extern void (*x2_pxyFrameCopyHooks[])(XglPacket *);
extern void (*x2_msgFrameHooks[])(void);
extern void (*x2_gifStateEffectHook[])(XglPacket *);
extern void (*x2_pauseDrawHook[])(XglPacket *);

/* Functions of src/main/xgl_render.c that other files call. */

void x2_xglRenderInit(void);
void x2_xglRenderAndMovieInit(void);
void x2_xglRenderClearDepth(void);
void x2_xglRenderClearFrame(void);
void x2_xglRenderClearColor(u32 color);
void x2_xglRenderFrame(void);
void x2_xglRenderClearSkipOn(void);
void x2_xglRenderClearSkipOff(void);
void x2_xglRenderDispOn(void);
void x2_xglRenderCpUDispOn(void);
void x2_xglRenderCpUDispOff(void);
void x2_xglRenderCopyDisp2Draw(void);
void x2_xglRenderCopyDisp2Flip(void);
void x2_xglRenderDrawFlipPk(XglPacket *packet);
void x2_xglRenderGlobalFadeInit(void);
int x2_xglRenderGlobalFadeGet(void);
void x2_xglRenderGlobalFadeSet(float r, float g, float b, float a);
void x2_xglRenderGlobalFadeSetPacked(int value);

#endif /* INCLUDE_MAIN_XGL_RENDER_H */
