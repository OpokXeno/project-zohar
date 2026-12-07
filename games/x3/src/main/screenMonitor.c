#include "common.h"
#include "shared.h"
#include "gs.h"
#include "main/xgl_pad.h"
#include "main/screenMonitor.h"
#include "main/mcSaveImage.h"
#include "main/sound_driver.h"
#include "main/xgl_render.h"
#include "main/control_entry.h"
#include "main/gameLoop.h"
#include "main/xgl_cd.h"
#include "main/systemMessageTable.h"

void testWindowSetColumnTable(int, void *);

extern unsigned char x3_heapOverviewMenuColumnTable[];

void testOverlayMenuOpen(int, int, int, int, int);

extern unsigned char x3_heapOverviewMenuColumnTable[160];

/* Attaches the heap overview column table (heapOverviewMenuColumnTable of heap_test, the Memory row) to windowIndex.
 * Nothing calls it. */
void x3_heapOverviewMenuAttach(int windowIndex) {
    testWindowSetColumnTable(windowIndex, x3_heapOverviewMenuColumnTable);
}

/* Opens overlay menu menuIndex through testOverlayMenuOpen with no extra arguments. */
void x3_testOverlayEntryCall(int menuIndex) {
    testOverlayMenuOpen(menuIndex, 0, 0, 0, 0);
}

typedef int s32;
void x3_xglPacketTextureTrans(void *);
void sceVif1PkAddDataN(s32, void *, s32);
void sceVif1PkCnt(s32, unsigned int);
void x3_xglFontPrint(int x, int y, unsigned int color, const char *text);
s32 x3_xglPacketGetCurrent();

typedef struct MonitorPacketData {
    unsigned char unk_00[0x0C];
    u16 quadwordCount;
} MonitorPacketData;

/* Draws the monitor setup screen: sends the packet data of the loaded mnu\monitor.bin
 * buffer, then prints the five labels of messageTextGet ids 0x140, 0x1E, 0x142, 0x143 and 0x144. */
void x3_monitorSetupDraw(MonitorMenuBuffer *menuBuffer) {
    s32 packet;
    MonitorPacketData *packetData;
    void *packetBase;
    const char *message140;
    const char *message30;
    const char *message142;
    const char *message143;
    const char *message144;

    packet = x3_xglPacketGetCurrent();
    packetBase = menuBuffer->packetBase;
    packetData = (MonitorPacketData *)(menuBuffer->packetBase + menuBuffer->packetDataOffset);
    if (packetBase != 0) {
        x3_xglPacketTextureTrans(packetBase);
    }
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, packetData, (packetData->quadwordCount * 4) + 4);
    x3_xglFontPrint(0, 0, -1, "$bg2;$zoom12;$col808080;");
    message140 = x3_messageTextGet(0x140);
    x3_xglFontPrint(0x56, 0x13D, -1, message140);
    message30 = x3_messageTextGet(0x1E);
    x3_xglFontPrint(0x56, 0x159, -1, message30);
    message142 = x3_messageTextGet(0x142);
    x3_xglFontPrint(0x56, 0x172, -1, message142);
    message143 = x3_messageTextGet(0x143);
    x3_xglFontPrint(0x56, 0x18B, -1, message143);
    message144 = x3_messageTextGet(0x144);
    x3_xglFontPrint(0x28, 0x60, -1, message144);
}

/* gRenderStateBlock + 0x84 (xgl_render.c): [3] is its fade level. */
extern signed char gRenderStateBlockTail[];

/* Writes the fade byte at gRenderStateBlock + 0x87 (gRenderStateBlockTail[3]): level * 2 - 0x80 for level >= 0, level -
 * 0x80 below zero. */
void x3_monitorBrightnessStore(s32 level) {
    if (level < 0) {
        gRenderStateBlockTail[3] = level - 0x80;
        return;
    }
    gRenderStateBlockTail[3] = (level * 2) - 0x80;
}

#define PAD_ANY_DIRECTION (PAD_UP | PAD_RIGHT | PAD_DOWN | PAD_LEFT | PAD_L1 | PAD_R1)

#define MONITOR_STEP_MAX 20
#define MONITOR_LEVEL_MIN (-64)
#define MONITOR_LEVEL_MAX 63

/* Values of the menuBuffer argument of monitorSetupRun that are not a buffer for mnu\monitor.bin. */
#define MONITOR_APPLY_SAVED 0
#define MONITOR_RESET ((MonitorMenuBuffer *)1)

/* seVoiceStartDefault voices of the monitor menu. */
#define MONITOR_SE_MOVE 1
#define MONITOR_SE_DECIDE 2
#define MONITOR_SE_CANCEL 8

/* The default display environment sceGsSetDefDispEnv writes: a 0x50-byte GsDispEnv, with 0x60 bytes reserved for the
 * original frame. */
typedef union DefaultDispEnv {
    GsDispEnv env;
    u64 frameWords[12];
} DefaultDispEnv;

/* sceGsSetDefDispEnv arguments of the default display environment. */
#define SCREEN_WIDTH 640
#define SCREEN_HEIGHT 448

/* GS DISPLAY register: DX in bits 0-11, DY in bits 12-22. */
#define DISPLAY_DX_MASK 0xFFF
#define DISPLAY_DY_MASK 0x7FF
#define DISPLAY_DY_SHIFT 12
#define DISPLAY_CLEAR_DY_MASK ((s32)0xFF800FFF)
/* DX units per X offset step (Y moves one unit per step). */
#define DISPLAY_DX_STEP 5
/* DY added to the default environment while gRenderStateBlock.progressiveMode is set. */
#define DISPLAY_START_DY_OFFSET 0x10

extern XglRenderStateBlock x3_gRenderStateBlock;

extern PadRecord x3_PadData[2];

/* Monitor (screen position) setup. menuBuffer == NULL re-applies the saved X/Y offset steps and level,
 * menuBuffer == 1 resets them; any other value is a buffer that receives mnu\monitor.bin and the adjust loop runs:
 * the directions move the screen, SQUARE resets to 0, CIRCLE leaves with the new values, CROSS restores the
 * saved values and leaves, and SELECT+L1+R1+START restores them, sets the abort request flag (gameAbortRequest)
 * and leaves. L1 and R1 only count in the test that plays the move sound; no code changes a value with them. */
void x3_monitorSetupRun(MonitorMenuBuffer *menuBuffer) {
    DefaultDispEnv defaultEnv;
    s32 savedX;
    s32 savedY;
    s32 savedLevel;
    s32 x;
    s32 y;
    s32 level;
    s32 dx;
    s32 dy;

    sceGsSetDefDispEnv(&defaultEnv.env, GS_PSMCT16, SCREEN_WIDTH, SCREEN_HEIGHT, 0, 0);
    if (x3_gRenderStateBlock.progressiveMode != 0) {
        defaultEnv.env.firstDisplay.packed =
            (defaultEnv.env.firstDisplay.packed & DISPLAY_CLEAR_DY_MASK) |
            ((((s32)(defaultEnv.env.firstDisplay.packed >> DISPLAY_DY_SHIFT) & DISPLAY_DY_MASK) +
              DISPLAY_START_DY_OFFSET) &
             DISPLAY_DY_MASK)
                << DISPLAY_DY_SHIFT;
    }

    savedX = x3_gSaveImage.screenOffsetX;
    savedY = x3_gSaveImage.screenOffsetY;
    savedLevel = x3_gSaveImage.screenLevel;
    if (menuBuffer == MONITOR_APPLY_SAVED) {
        dx = (((s32)defaultEnv.env.firstDisplay.packed & DISPLAY_DX_MASK) + savedX * DISPLAY_DX_STEP) & DISPLAY_DX_MASK;
        dy = (((s32)(defaultEnv.env.firstDisplay.packed >> DISPLAY_DY_SHIFT) & DISPLAY_DY_MASK) + savedY) &
             DISPLAY_DY_MASK;
        x3_xglRenderDispEnvBlock.firstDisplay.packed =
            ((x3_xglRenderDispEnvBlock.firstDisplay.packed & ~(u64)DISPLAY_DX_MASK) | dx) & DISPLAY_CLEAR_DY_MASK;
        x3_xglRenderDispEnvBlock.firstDisplay.packed |= (u64)dy << DISPLAY_DY_SHIFT;
        x3_monitorBrightnessStore(savedLevel);
        return;
    }
    if (menuBuffer == MONITOR_RESET) {
        dx = (s32)defaultEnv.env.firstDisplay.packed & DISPLAY_DX_MASK;
        dy = (s32)(defaultEnv.env.firstDisplay.packed >> DISPLAY_DY_SHIFT) & DISPLAY_DY_MASK;
        x3_xglRenderDispEnvBlock.firstDisplay.packed =
            ((x3_xglRenderDispEnvBlock.firstDisplay.packed & ~(u64)DISPLAY_DX_MASK) | dx) & DISPLAY_CLEAR_DY_MASK;
        x3_xglRenderDispEnvBlock.firstDisplay.packed |= (u64)dy << DISPLAY_DY_SHIFT;
        x3_monitorBrightnessStore(0);
        x3_gSaveImage.screenOffsetX = 0;
        x3_gSaveImage.screenOffsetY = 0;
        x3_gSaveImage.screenLevel = 0;
        return;
    }

    x3_xglCdReadFile("mnu\\monitor.bin", menuBuffer, 0, CD_NOTIFY_DUMMY);
    while (1) {
        if ((x3_PadData[0].heldAndPressed & PAD_SOFT_RESET) == PAD_SOFT_RESET) {
            x3_gSaveImage.screenOffsetX = savedX;
            x3_gSaveImage.screenOffsetY = savedY;
            x3_gSaveImage.screenLevel = savedLevel;
            dx = (((s32)defaultEnv.env.firstDisplay.packed & DISPLAY_DX_MASK) + savedX * DISPLAY_DX_STEP) &
                 DISPLAY_DX_MASK;
            dy = (((s32)(defaultEnv.env.firstDisplay.packed >> DISPLAY_DY_SHIFT) & DISPLAY_DY_MASK) + savedY) &
                 DISPLAY_DY_MASK;
            x3_xglRenderDispEnvBlock.firstDisplay.packed =
                ((x3_xglRenderDispEnvBlock.firstDisplay.packed & ~(u64)DISPLAY_DX_MASK) | dx) & DISPLAY_CLEAR_DY_MASK;
            x3_xglRenderDispEnvBlock.firstDisplay.packed |= (u64)dy << DISPLAY_DY_SHIFT;
            x3_monitorBrightnessStore(savedLevel);
            x3_gameAbortRequest();
            break;
        }

        x = x3_gSaveImage.screenOffsetX;
        y = x3_gSaveImage.screenOffsetY;
        level = x3_gSaveImage.screenLevel;
        if (x == 0) {
            /* From 0 a press moves to +1 (RIGHT) or -1 (LEFT). Writing the steps through the `right`/`flip`
               temporaries compiles to the original andi/sltu/sltiu/negu; a plain `-(x == 0)` becomes movn. */
            u32 right = x3_PadData[0].directionPressed & PAD_RIGHT;
            x = right != 0;
            if (x3_PadData[0].directionPressed & PAD_LEFT) {
                s32 flip = (x == 0);
                x = -flip;
            }
        } else {
            /* The (s16) casts on the x/y steps are needed: plain x++/x-- changes the generated code. */
            if (x3_PadData[0].directionRepeated & PAD_RIGHT) {
                x = (s16)(x + 1);
            }
            if (x3_PadData[0].directionRepeated & PAD_LEFT) {
                x = (s16)(x - 1);
            }
        }
        if (y == 0) {
            /* Same andi/sltu/sltiu/negu form as for x. */
            u32 down = x3_PadData[0].directionPressed & PAD_DOWN;
            y = down != 0;
            if (x3_PadData[0].directionPressed & PAD_UP) {
                s32 flip = (y == 0);
                y = -flip;
            }
        } else {
            if (x3_PadData[0].directionRepeated & PAD_DOWN) {
                y = (s16)(y + 1);
            }
            if (x3_PadData[0].directionRepeated & PAD_UP) {
                y = (s16)(y - 1);
            }
        }

        if (x3_PadData[0].pressed & PAD_SQUARE) {
            x = 0;
            y = 0;
            level = 0;
            x3_seVoiceStartDefault(MONITOR_SE_DECIDE);
        }
        if (x3_PadData[0].pressed & PAD_CROSS) {
            x = savedX;
            y = savedY;
            level = savedLevel;
        }

        if (x < -MONITOR_STEP_MAX) {
            x = -MONITOR_STEP_MAX;
        }
        if (x > MONITOR_STEP_MAX) {
            x = MONITOR_STEP_MAX;
        }
        if (y < -MONITOR_STEP_MAX) {
            y = -MONITOR_STEP_MAX;
        }
        if (y > MONITOR_STEP_MAX) {
            y = MONITOR_STEP_MAX;
        }
        if (level < MONITOR_LEVEL_MIN) {
            level = MONITOR_LEVEL_MIN;
        }
        if (level > MONITOR_LEVEL_MAX) {
            level = MONITOR_LEVEL_MAX;
        }

        if ((x3_gSaveImage.screenOffsetX != x || x3_gSaveImage.screenOffsetY != y || x3_gSaveImage.screenLevel != level) &&
            (x3_PadData[0].directionHeld & PAD_ANY_DIRECTION)) {
            x3_seVoiceStartDefault(MONITOR_SE_MOVE);
        }

        dx = (((s32)defaultEnv.env.firstDisplay.packed & DISPLAY_DX_MASK) + x * DISPLAY_DX_STEP) & DISPLAY_DX_MASK;
        dy = (((s32)(defaultEnv.env.firstDisplay.packed >> DISPLAY_DY_SHIFT) & DISPLAY_DY_MASK) + y) & DISPLAY_DY_MASK;
        x3_gSaveImage.screenOffsetX = x;
        x3_gSaveImage.screenOffsetY = y;
        x3_xglRenderDispEnvBlock.firstDisplay.packed =
            ((x3_xglRenderDispEnvBlock.firstDisplay.packed & ~(u64)DISPLAY_DX_MASK) | dx) & DISPLAY_CLEAR_DY_MASK;
        x3_xglRenderDispEnvBlock.firstDisplay.packed |= (u64)dy << DISPLAY_DY_SHIFT;
        x3_gSaveImage.screenLevel = level;
        x3_monitorBrightnessStore(level);

        if (x3_PadData[0].pressed & PAD_CIRCLE) {
            x3_seVoiceStartDefault(MONITOR_SE_DECIDE);
            break;
        }
        if (x3_PadData[0].pressed & PAD_CROSS) {
            x3_seVoiceStartDefault(MONITOR_SE_CANCEL);
            break;
        }
        x3_monitorSetupDraw(menuBuffer);
        x3_xglSleep();
    }
    x3_xglSleep();
}

/* Rebuilds the DISPLAY register of xglRenderDispEnvBlock from the default display environment sceGsSetDefDispEnv
 * writes for 640x448 PSMCT16 (a 0x50-byte GsDispEnv whose DISPLAY is word 3). The DX field is offset by 5 * dxStep,
 * the DY field by dyStep; the other bits of the block word are kept. */
void x3_monitorApplyOffset(s32 dxStep, s32 dyStep) {
    DefaultDispEnv defaultEnv;
    s32 dx;
    s32 dy;
    GsDispEnv *display;

    sceGsSetDefDispEnv(&defaultEnv.env, GS_PSMCT16, SCREEN_WIDTH, SCREEN_HEIGHT, 0, 0);
    display = &x3_xglRenderDispEnvBlock;
    dx = (((s32)defaultEnv.env.firstDisplay.packed & DISPLAY_DX_MASK) + dxStep * DISPLAY_DX_STEP) & DISPLAY_DX_MASK;
    dy = (((s32)(defaultEnv.env.firstDisplay.packed >> DISPLAY_DY_SHIFT) & DISPLAY_DY_MASK) + dyStep) & DISPLAY_DY_MASK;
    display->firstDisplay.packed = ((display->firstDisplay.packed & ~DISPLAY_DX_MASK) | dx) & DISPLAY_CLEAR_DY_MASK;
    display->firstDisplay.packed |= (u64)dy << DISPLAY_DY_SHIFT;
}
