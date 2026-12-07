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
#include "zohar/zlog.h"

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
void x3_xglFontPrint(int x, int y, unsigned int color, const char *text);

/* The second piece of mnu\monitor.bin: a transfer code whose low half word counts the quadwords of the list of
 * drawing registers that follows it (the picture of the page, drawn with the texture of the first piece). */
typedef struct MonitorPacketData {
    unsigned char unk_00[0x0C];
    u16 quadwordCount;
} MonitorPacketData;

/* Draws the monitor setup screen: the picture of the loaded mnu\monitor.bin buffer, then prints the five labels of
 * messageTextGet ids 0x140, 0x1E, 0x142, 0x143 and 0x144.
 *
 * PORT: the original sent the second piece of the file, a list of drawing registers, as it was. That list is data of
 * the file and has no reader yet (see the screenfx report): it is not drawn, and the page shows the labels alone. */
void x3_monitorSetupDraw(MonitorMenuBuffer *menuBuffer) {
    MonitorPacketData *packetData;
    void *packetBase;
    const char *message140;
    const char *message30;
    const char *message142;
    const char *message143;
    const char *message144;

    packetBase = menuBuffer->packetBase;
    packetData = (MonitorPacketData *)(menuBuffer->packetBase + menuBuffer->packetDataOffset);
    if (packetBase != 0) {
        x3_xglPacketTextureTrans(packetBase);
    }
    {
        static int reported;

        if (!reported) {
            reported = 1;
            zlog_write(zlog_channel("x3.draw"), ZLOG_WARN,
                       "the screen adjustment page's list of %d quadwords from mnu\\monitor.bin is not drawn",
                       (int)packetData->quadwordCount);
        }
    }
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

extern XglRenderStateBlock x3_gRenderStateBlock;

/* Writes the fade level of the render state block (+0x87): level * 2 - 0x80 for level >= 0, level - 0x80 below zero.
 * PORT: the original wrote it through a byte view of the block's tail, the member is named here. */
void x3_monitorBrightnessStore(s32 level) {
    if (level < 0) {
        x3_gRenderStateBlock.fade_level = (unsigned char)(level - 0x80);
        return;
    }
    x3_gRenderStateBlock.fade_level = (unsigned char)((level * 2) - 0x80);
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

/* PORT: the original moved the picture on the television by writing the offsets into the display register of the
 * display environment (DX 5 units a step from the default of a 640 x 448 display, DY 1 line a step, 16 lines lower
 * in the progressive mode). A computer's window has no such register: the offsets the player chose are kept here in
 * steps for whatever shows the picture (x3_monitorScreenOffsetGet), and the saved values stay those of the original.
 * The brightness level goes to the render state as in the original. */
static struct {
    s32 x;
    s32 y;
} monitorScreenOffset;

/* The screen offset of the screen adjustment, in the original's steps (x: 5 units of the display, y: 1 line). */
void x3_monitorScreenOffsetGet(s32 *x, s32 *y) {
    *x = monitorScreenOffset.x;
    *y = monitorScreenOffset.y;
}

static void monitorScreenOffsetSet(s32 x, s32 y) {
    monitorScreenOffset.x = x;
    monitorScreenOffset.y = y;
}

extern PadRecord x3_PadData[2];

/* Monitor (screen position) setup. menuBuffer == NULL re-applies the saved X/Y offset steps and level,
 * menuBuffer == 1 resets them. Any other value is a buffer that receives mnu\monitor.bin and the adjust loop runs:
 * the directions move the screen, SQUARE resets to 0, CIRCLE leaves with the new values, CROSS restores the
 * saved values and leaves, and SELECT+L1+R1+START restores them, sets the abort request flag (gameAbortRequest)
 * and leaves. L1 and R1 only count in the test that plays the move sound. No code changes a value with them. */
void x3_monitorSetupRun(MonitorMenuBuffer *menuBuffer) {
    s32 savedX;
    s32 savedY;
    s32 savedLevel;
    s32 x;
    s32 y;
    s32 level;

    savedX = x3_gSaveImage.screenOffsetX;
    savedY = x3_gSaveImage.screenOffsetY;
    savedLevel = x3_gSaveImage.screenLevel;
    if (menuBuffer == MONITOR_APPLY_SAVED) {
        monitorScreenOffsetSet(savedX, savedY);
        x3_monitorBrightnessStore(savedLevel);
        return;
    }
    if (menuBuffer == MONITOR_RESET) {
        monitorScreenOffsetSet(0, 0);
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
            monitorScreenOffsetSet(savedX, savedY);
            x3_monitorBrightnessStore(savedLevel);
            x3_gameAbortRequest();
            break;
        }

        x = x3_gSaveImage.screenOffsetX;
        y = x3_gSaveImage.screenOffsetY;
        level = x3_gSaveImage.screenLevel;
        if (x == 0) {
            /* From 0 a press moves to +1 (RIGHT) or -1 (LEFT). */
            u32 right = x3_PadData[0].directionPressed & PAD_RIGHT;
            x = right != 0;
            if (x3_PadData[0].directionPressed & PAD_LEFT) {
                s32 flip = (x == 0);
                x = -flip;
            }
        } else {
            /* The steps wrap as 16-bit values, as the original's did. */
            if (x3_PadData[0].directionRepeated & PAD_RIGHT) {
                x = (s16)(x + 1);
            }
            if (x3_PadData[0].directionRepeated & PAD_LEFT) {
                x = (s16)(x - 1);
            }
        }
        if (y == 0) {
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

        x3_gSaveImage.screenOffsetX = x;
        x3_gSaveImage.screenOffsetY = y;
        monitorScreenOffsetSet(x, y);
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

/* Moves the picture by dxStep and dyStep steps of the screen adjustment (see monitorScreenOffset). */
void x3_monitorApplyOffset(s32 dxStep, s32 dyStep) {
    monitorScreenOffsetSet(dxStep, dyStep);
}
