/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_XGL_RENDER_H
#define INCLUDE_MAIN_XGL_RENDER_H

/* Types owned by main/tu034 and shared with other TUs (unified 2026-11-20 from the TU-local copies; offsets measured
 * with the compiler). */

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

/* The X3 render state at 0x004C8390 (0x88 bytes with the fade gain and level). XglRenderState above is
 * X2's layout and belongs to sRender only. */
typedef struct XglRenderStateBlock {
    short depth_psm;                 /* +0x00 */
    short psm;                       /* +0x02 */
    short frame_width;               /* +0x04 */
    short frame_height;              /* +0x06 */
    unsigned short zbuf_base;        /* +0x08: the Z-buffer page xglRenderDrawEnvMove copies into both zbuf fields */
    unsigned short dispfb_base;      /* +0x0A */
    unsigned short prev_dispfb_base; /* +0x0C */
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
    unsigned char frame_delta;                /* +0x75 */
    unsigned char path_busy_flag;             /* +0x76: cleared by the render reset (X2 xglRenderPathBusyFlag) */
    unsigned char unmodeled_77;               /* +0x77 */
    unsigned short frame_count;               /* +0x78: advanced by frame_delta on every base swap */
    unsigned short vsync_tick_count; /* +0x7A: VSyncs since the last render move (X2 xglRenderVSyncTickCount) */
    /* +0x7C: half the ticks minus one, at least 0 (X2 xglRenderSkippedFrameCount) */
    short skipped_frame_count;
    unsigned char unmodeled_7e[2]; /* +0x7E..+0x7F */
    /* +0x80 / +0x81: the video mode xglRenderScanLineInit resets the GS with (PAL, else 480p when
     * progressiveMode is set, else NTSC interlaced); xglRenderStart sets progressiveMode. */
    unsigned char palMode;         /* +0x80 */
    unsigned char progressiveMode; /* +0x81 */
    /* +0x82: the scaled 640-pixel display mode is on: the base swap sends the stretch pass instead of swapping pages */
    unsigned char scaledDisplayMode;
    unsigned char stretchFullColor; /* +0x83: the stretch pass output is PSMCT32 without dithering, used during FMV
                                       playback (else PSMCT16) */
    unsigned char syncBacklogFull;  /* +0x84 */
    unsigned char unmodeled_85;     /* +0x85 */
    unsigned char fade_gain;        /* +0x86 */
    unsigned char fade_level;       /* +0x87 */
} XglRenderStateBlock;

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
 * GS display-environment block (0x004A9000, size 0x50). xglRenderDispOff/On
 * only touch the 8-byte flag word at +0x00 (bit 0x2 gates display output).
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

/* SCE libgraph: fills a display environment. */
void sceGsSetDefDispEnv(GsDispEnv *env, short psm, short width, short height, int dx, int dy);

/* Sprites of the clear packet: 64-pixel strips over the 512-pixel frame. */
#define RENDER_CLEAR_SPRITES 8

/* The clear packet at gEnvFlags (0x004C8240, 0x150 = 0x15 quadwords, sent whole by the base swap in the scaled
 * mode): the VIF words (a DIRECT code for the rest), then the GIF packet that xglRenderMove sends by DMA
 * from +0x10 (the ClearEnv label): A+D writes of TEST (the value xglRenderClearDepth / xglRenderClearFrame
 * select), PRIM (a sprite), RGBAQ (the clear colour) and the two corners of each clear sprite. */
typedef struct XglClearPacket {
    u64 vifCodes[2];  /* +0x00: two VIF NOPs, then DIRECTHL with the packet's quadword count */
    u64 gifTag[2];    /* +0x10: the GIF tag, start of the packet xglRenderMove sends */
    u64 test;         /* +0x20: GS TEST_1 value of the clear */
    u64 testRegister; /* +0x28 */
    u64 prim;         /* +0x30 */
    u64 primRegister; /* +0x38 */
    struct {
        unsigned char red;   /* +0x40 */
        unsigned char green; /* +0x41 */
        unsigned char blue;  /* +0x42 */
        unsigned char alpha; /* +0x43 */
    } color;
    unsigned char unmodeled_44[4];             /* +0x44: the Q word of RGBAQ */
    u64 colorRegister;                         /* +0x48 */
    GsAdPair corners[RENDER_CLEAR_SPRITES][2]; /* +0x50: top left and bottom right of each sprite */
} XglClearPacket;

extern XglClearPacket x3_gEnvFlags;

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
