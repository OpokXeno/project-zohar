/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_XGL_RENDER_H
#define INCLUDE_MAIN_XGL_RENDER_H

/* The render step of the game and its state (src/main/xgl_render.c). */

#include "shared.h"
#include "main/Packet.h"

/* One GS A+D pair of a packet built in the scratchpad: the register data, then the register address. */
typedef struct GsAdPair {
    u64 data;
    u64 reg;
} GsAdPair;

/* One row of asDispReso: the display geometry sceGsSetDefDispEnv and the draw environment take. */
typedef struct XglRenderReso {
    short depth_psm;    /* +0x00 */
    short frame_psm;    /* +0x02: sRenderPsm */
    short frame_width;  /* +0x04 */
    short frame_height; /* +0x06 */
} XglRenderReso;

typedef void (*XglRenderFadeCallback)(XglPacket *packet);

/* One row of asVramBase: the GS frame-buffer pages of a resolution. Offset comments are relative to sRender. */
typedef struct XglRenderVram {
    unsigned short depth_base; /* sRender+0x08 */
    unsigned short unmodeled_0a[3];
    u16 width;                /* sRender+0x10: the display page */
    u16 height;               /* sRender+0x12: the draw page */
    unsigned short flip_base; /* sRender+0x14: sRenderFrameBase */
    unsigned short draw_base; /* sRender+0x16: saveScreen.c builds the jpeg bitblt word from it (page << 5) */
    unsigned short unmodeled_18;
    unsigned short second_base; /* sRender+0x1A: the second page the movie player uploads movie strips to; the talk and
                                   text frames read it as the font texture base (in 32-word units) */
    unsigned short unmodeled_1c[2];
} XglRenderVram;

/* sRender (0x00645820): the render state of xgl_render.c, which fills it from asDispReso and asVramBase. The map names
 * sRenderPsm (+0x02), sRenderFrameBase (+0x14), sRenderDisplayBase (+0x20). The width and height at +0x04 and +0x06 are
 * the main frame size. Other files still read it through local views of their own (game_movie.c, game_defocus.c, ...).
 */
typedef struct XglRenderState {
    XglRenderReso reso;      /* +0x00 */
    XglRenderVram vram;      /* +0x08 */
    u16 display_buffer_base; /* +0x20: sRenderDisplayBase */
    u16 draw_buffer_base;    /* +0x22 */
    /* +0x24: the per-frame callbacks xgl_render.c's final packet pass calls with the frame packet; recordRenderAll
     * takes slot 6. */
    XglRenderFadeCallback final_packet_callback[8];
    /* +0x44: battleSceneInit sets it to ov01DrawAll and ov01SceneEnd clears it. */
    XglRenderFadeCallback fade_callback;
    u32 render_status; /* +0x48 */
    u32 frame_delta;   /* +0x4c */
    u32 frame_count;   /* +0x50 */
} XglRenderState;

/* Callbacks xglRenderFinalPacket runs on the frame packet. */
#define RENDER_FINAL_CALLBACK_COUNT 21
/* The final packet callback slots the pxy module installs (nmlModelConstruct): its entry group 5 draw and
 * its frame copy packet. */
#define RENDER_CALLBACK_PXY_ENTRY_GROUP 13
#define RENDER_CALLBACK_PXY_FRAME_COPY 14
/* The final packet callback slot ov02's battle shutdown clears. */
#define RENDER_FINAL_CALLBACK_BATTLE 9

/* The render state of Episode III (x3_gRenderStateBlock): the picture's size and format, the identities of the
 * picture buffers, the final packet callbacks, the counters of the frame and the two display modes.
 *
 * Port: the buffer identities are the page numbers of the console's picture memory. The port has no such pages:
 * the numbers stay as the names that game code compares and builds its copies from (the effects read the page that
 * holds the previous picture by these numbers, x3_frame.h maps each to a capture slot). The comments give the
 * original offsets of the members, which the pointers of the callbacks no longer keep. */
typedef struct XglRenderStateBlock {
    short depth_psm;                 /* +0x00 */
    short psm;                       /* +0x02 */
    short frame_width;               /* +0x04: 512, the width of a wider picture in the port (xgl_render.c) */
    short frame_height;              /* +0x06 */
    unsigned short zbuf_base;        /* +0x08: the depth buffer page */
    unsigned short dispfb_base;      /* +0x0A: the page on show */
    unsigned short prev_dispfb_base; /* +0x0C: the page drawn into */
    /* +0x0E: the third full-screen page (X2 work_buffer_base; tu163.c reads it as gRenderWorkBufferBase) */
    unsigned short work_buffer_base;
    unsigned short aux_page;     /* +0x10: a VRAM page xglRenderSetReso sets; no reader in this build */
    unsigned short texture_base; /* +0x12: the texture buffer page (Packet.c's texture transfer) */
    unsigned short aux_page2;    /* +0x14: a VRAM page xglRenderSetReso sets; no reader in this build */
    /* +0x16: the page the packet being built draws into (0xE0 in the scaled mode); swapped with flip_base every frame;
     * read by the drop-shadow packets of actorGroundShadow.c */
    unsigned short display_buffer_base;
    unsigned short
        flip_base; /* +0x18: the page that holds the previous picture (0xE0 in the scaled mode) (X2 sRenderFlipBase) */
    unsigned char unmodeled_1a[2];                                           /* +0x1A..+0x1B */
    XglRenderFadeCallback finalPacketCallbacks[RENDER_FINAL_CALLBACK_COUNT]; /* +0x1C: run by xglRenderFinalPacket */
    XglRenderFadeCallback globalFadeCallback; /* +0x70: run with the packet before the global fade */
    unsigned char render_status;              /* +0x74: cleared by the base swap (X2 xglRenderStatus) */
    unsigned char frame_delta;                /* +0x75: 1 when the frame before lasted more fields than its own */
    unsigned char path_busy_flag;             /* +0x76: cleared by the render reset (X2 xglRenderPathBusyFlag) */
    unsigned char unmodeled_77;               /* +0x77 */
    unsigned short frame_count;               /* +0x78: advanced by frame_delta on every base swap */
    unsigned short vsync_tick_count; /* +0x7A: display fields since the last render step (X2 xglRenderVSyncTickCount) */
    /* +0x7C: half the fields minus one, at least 0 (X2 xglRenderSkippedFrameCount) */
    short skipped_frame_count;
    unsigned char unmodeled_7e[2]; /* +0x7E..+0x7F */
    /* +0x80 / +0x81: the video mode of the console's display: never set in the release (NTSC interlaced). */
    unsigned char palMode;         /* +0x80 */
    unsigned char progressiveMode; /* +0x81 */
    /* +0x82: the scaled display mode is on (the normal mode): the picture of 512 x 448 is stretched to the display */
    unsigned char scaledDisplayMode;
    unsigned char stretchFullColor; /* +0x83: the stretch keeps 32-bit colour without dithering (movie playback) */
    /* +0x84: the frame before lasted three display fields or more (XenoActorEvent.c reads it) */
    unsigned char syncBacklogFull;
    unsigned char unmodeled_85; /* +0x85 */
    unsigned char fade_gain;    /* +0x86 */
    unsigned char fade_level;   /* +0x87: the brightness of the screen adjust menu, 0x80 for the normal brightness */
} XglRenderStateBlock;

/* The render state block (0x004C8390). */
extern XglRenderStateBlock x3_gRenderStateBlock;

/* Half the frame size of the render state block (gRenderStateBlock; each user declares the block itself). */
#define RENDER_HALF_WIDTH (x3_gRenderStateBlock.frame_width / 2)
#define RENDER_HALF_HEIGHT (x3_gRenderStateBlock.frame_height / 2)

/* GS PMODE register: display circuit enables and the alpha blend value. */
typedef struct GsPmode {
    unsigned int firstCircuitEnable : 1;
    unsigned int secondCircuitEnable : 1;
    unsigned int crtmd : 3;
    unsigned int mmod : 1;
    unsigned int amod : 1;
    unsigned int slbg : 1;
    unsigned int alp : 8;
    unsigned int unmodeled_16 : 16;
    unsigned int unmodeled_32 : 32;
} GsPmode;

typedef struct GsDispfb {
    unsigned int fbp : 9;
    unsigned int fbw : 6;
    unsigned int psm : 5;
    unsigned int unmodeled_20 : 12;
    unsigned int dbx : 11;
    unsigned int dby : 11;
    unsigned int unmodeled_54 : 10;
} GsDispfb;

typedef struct GsDisplay {
    unsigned int dx : 12;
    unsigned int dy : 11;
    unsigned int magh : 4;
    unsigned int magv : 2;
    unsigned int unmodeled_29 : 3;
    unsigned int dw : 12;
    unsigned int dh : 11;
    unsigned int unmodeled_55 : 9;
} GsDisplay;

typedef union GsDispfbRegister {
    u64 packed;
    GsDispfb dispfbFields;
} GsDispfbRegister;

typedef union GsDisplayRegister {
    u64 packed;
    GsDisplay displayFields;
} GsDisplayRegister;

/* GS EXTDATA register: the sampling window of the external video input (EXTBUF is a plain 64-bit word). */
typedef struct GsExtdata {
    unsigned int sx : 12;
    unsigned int sy : 11;
    unsigned int smph : 4;
    unsigned int smpv : 2;
    unsigned int unmodeled_29 : 3;
    unsigned int ww : 12;
    unsigned int wh : 11;
    unsigned int unmodeled_55 : 9;
} GsExtdata;

typedef union GsExtdataRegister {
    u64 packed;
    GsExtdata extdataFields;
} GsExtdataRegister;

/*
 * The display settings (0x004A9000, size 0x50): the images of the console's display registers, which the game
 * keeps and changes as its record of where and how the picture is shown. The port reads from them the mix of the
 * two circuits (the line blend of the presenter) and the switch of the second circuit. Nothing is sent anywhere.
 */
typedef struct GsDispEnv {
    union {
        u64 pmodeWord;
        GsPmode pmode;
    };
    unsigned char unmodeled_08[8];
    GsDispfbRegister firstDispfb;   /* +0x10 */
    GsDisplayRegister firstDisplay; /* +0x18 */
    unsigned char unmodeled_20[8];
    GsDispfbRegister secondDispfb;   /* +0x28 */
    GsDisplayRegister secondDisplay; /* +0x30 */
    u64 extbuf;                      /* +0x38 */
    GsExtdataRegister extdata;       /* +0x40 */
    u64 extwrite;                    /* +0x48 */
    /* +0x50: the first circuit's DISPLAY as set up, the base the display offset works from
     * (X2 keeps it in dispEnvTailWork[0], right after the block). */
    GsDisplayRegister baseDisplay;
} GsDispEnv;

/* The display environment block (0x004c81c0). */
extern GsDispEnv x3_xglRenderDispEnvBlock;

/* Fills a display environment as the console's library did for the picture psm, width x height on an NTSC screen
 * (the port's stand-in for that call): the place and the magnification of the first circuit, its buffer, and the
 * second circuit off. dx and dy move the picture. */
void x3_xglRenderSetDefDispEnv(GsDispEnv *env, short psm, short width, short height, int dx, int dy);

/* The settings of the clear at the start of a frame (gEnvFlags at 0x004C8240). The original kept them inside the
 * clear packet it sent to the hardware: the test value that chooses what the clear writes and the clear colour. */
typedef struct XglClearPacket {
    u64 test; /* RENDER_CLEAR_TEST_FRAME (colour and depth) or RENDER_CLEAR_TEST_DEPTH (depth only) */
    struct {
        unsigned char red;
        unsigned char green;
        unsigned char blue;
        unsigned char alpha;
    } color;
} XglClearPacket;

#define RENDER_CLEAR_TEST_DEPTH 0x00032001
#define RENDER_CLEAR_TEST_FRAME 0x00030003

extern XglClearPacket x3_gEnvFlags;

/* ---- The render step (src/main/xgl_render.c) ---- */

/* Display fields per logic frame: 2 in the field and the battle, 1 in the menus and the movies. */
extern signed char x3_gVsyncsPerFrame;
extern int x3_xglRenderMoveCount;
extern int x3_LoopCount;
/* The scan line mode: 1, the two display circuits mixed one line apart (the only mode the release uses). */
extern int x3_ScanLineInterpolate;
/* 1: the frame being ended drew nothing new, and the picture before is shown again (xgl_thread.c). */
extern int x3_xglRenderRepeat;
/* PORT: set by a draw run whose loop queued its text again: the render step draws that text in place of the
 * logic frame's kept text. */
extern int x3_xglRenderFontAgain;

/* The kinds of the frames the render step hands over, for the run report: a frame of a loop that advances by
 * pieces, or of a loop of whole logic frames. A frame lasts its share of the loop's logic frame at the frame rate.
 * x3_xglRenderPaceOf gives the kind of the frame being ended, the fields it lasts in millionths of a field and
 * whether it counts a logic frame. */
enum { X3_RENDER_PACE_PIECES, X3_RENDER_PACE_WHOLE, X3_RENDER_PACE_KINDS };
typedef struct X3RenderPace {
    unsigned long long pictures;
    unsigned long long logicFrames;
    unsigned long long fieldMillionths;
} X3RenderPace;
extern X3RenderPace x3_xglRenderPaces[X3_RENDER_PACE_KINDS];
int x3_xglRenderPaceOf(unsigned long long *fieldMillionths, int *logic);

/* One frame step of the frame boundary: the render step, the sound settings and the pad read. */
void x3_xglRenderFrame(void);
/* The render reset: the fixed picture size, the counters, no final packet callbacks, no fade. */
void x3_xglRenderInit(void);
/* Enters the scaled display mode at boot and starts the movie player. */
void x3_xglRenderScaledBegin(void);
void x3_xglRenderSetReso(int resolution);
int x3_xglRenderScaledModeIsOn(void);
void x3_xglRenderScaledModeSet(int active);
void x3_xglRenderClearDepth(void);
void x3_xglRenderClearFrame(void);
void x3_xglRenderClearColor(u32 color);
void x3_xglRenderLockSet(void);
void x3_xglRenderLockClear(void);
void x3_xglRenderHoldSet(void);
void x3_xglRenderHoldClear(void);
void x3_xglRenderDispEnvFlagSet(void);
void x3_xglRenderDispEnvFlagClear(void);
void x3_xglRenderSwapBase(void);
/* The last finished picture into the third picture buffer (the capture slot X3_FRAME_CAPTURE_FLIP). */
void x3_xglRenderCopyDisplayToWork(void);
/* The brightness of the screen adjust menu as the factor of the picture (0x80 is 1.0, at most 0xFF). */
int x3_xglRenderFadeAlpha(void);
void x3_xglRenderGlobalFadeReset(void);
void x3_xglRenderGlobalFadeCut(void);
int x3_xglRenderGlobalFadeValueGet(void);
void x3_xglRenderGlobalFadeValueSet(int fadeValue);
void x3_xglRenderGlobalFadeSet(float red, float green, float blue, float alpha);
void x3_xglRenderIoBegin(void);
void x3_xglRenderIoEnd(void);
unsigned char x3_stateExchangeOff(void);
unsigned char x3_stateExchangeOn(void);
void x3_stateExchangeOverrideClear(void);
void x3_stateExchangeOverrideSet(void);

/* Constants of ov04/minigame_main.c. */
#define FINAL_PACKET_CALLBACK_PLACED_RECORDS 10
#define MESSAGE_FLAG_CENTRED 4         /* messageShow centres the message horizontally */
#define MESSAGE_LOG_ROW_FRAMES 8       /* frames a log line takes to move to its row */
#define MESSAGE_LOG_SCALE_FRAMES 30    /* frames a log line takes to scale */
#define MESSAGE_LOG_TIMER_FRAMES 0x12C /* frames until the log moves off the screen */
#define SPAWN_RATE_LEVEL_COUNT 32      /* gSpawnRateLevels */
#define SPAWN_DELAY_TABLE_COUNT 12     /* gSpawnDelayMinimums and gSpawnDelayMaximums */
#define CHARACTER_MODEL_BUFFER_SIZE 0x82000
#define CHARACTER_MOTION_BUFFER_SIZE 0x10000
#define LOADING_VOICE_COUNT 4       /* the sound cues played while the stages load */
#define SE_BANK_ID_BASE 0x100       /* sound effect bank ids are the bank number plus this */
#define PLACED_RECORD_FADE_LAST 125 /* placed records 0..125 fade out */
#define LOAD_SECTION_RESOURCES 0    /* gResourcePaths, then the characters, then the stages */
#define LOAD_SECTION_CHARACTERS 1
#define LOAD_SECTION_STAGES 2
#define LOAD_SECTION_DONE 3
#define MINIGAME_POOL_BASE 0xE00000
#define MINIGAME_POOL_SIZE 0x01200000
#define TEXT_ALIGNMENTS_OFFSET 0x400
#define TEXT_DEFAULT_X_OFFSET 0x600
#define TEXT_DEFAULT_Y_OFFSET 0x800
#define TEXT_DATA_OFFSET 0xA00

#endif
