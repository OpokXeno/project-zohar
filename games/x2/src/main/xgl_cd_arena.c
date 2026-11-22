#include "common.h"
#include "shared.h"
#include "main/xgl_cd_arena.h"
#include "main/font_obj.h"
#include "main/menu_scene.h"
#include "main/pt_member.h"
#include "main/bg_layer.h"
#include "main/xgl_cd.h"
#include "main/res_get_path.h"
#include "main/xgl_font.h"
#include "main/pad.h"
#include "main/vibration.h"
#include "main/xgl_render.h"

extern unsigned char x2_xglFontMeasureBuffer[];

/* The CD arena and buffers are handed out in whole 2048-byte CD sectors. */
#define CD_SECTOR_SIZE 0x800
#define CD_SECTOR_MASK (CD_SECTOR_SIZE - 1)

/* address rounded up to the next CD sector boundary. */
static u8 *xglCdSectorRoundUp(uintptr_t address) {
    return (u8 *)((address + CD_SECTOR_MASK) & ~(uintptr_t)CD_SECTOR_MASK);
}

/* xglCdReadDoneCallback event and the packed tag kinds of xglCdReadFileAsync. */
enum CdEvent { CD_EVENT_DONE = 4 };

enum CdReadKind { CD_READ_FONT_SLOT = 1, CD_READ_BG_LAYER = 2, CD_READ_MENU_SKILL = 3, CD_READ_UMN_IMAGE = 4 };

/* xglFontGetTextWidth(text): copies the text into xglFontMeasureBuffer and returns the width xglFontGetStringWidth
   measures from the buffer start, two bytes before the text. */
int x2_xglFontGetTextWidth(const char *text) {
    strcpy(&x2_xglFontMeasureBuffer[2], text);
    return x2_xglFontGetStringWidth(x2_xglFontMeasureBuffer);
}

extern u8 *x2_xglCdArenaUsed;

/* xglCdSectorAlloc(size): bump allocator over xglCdArenaUsed; returns the old address and advances it by `size`
   rounded up to 2048-byte CD sectors. */
void *x2_xglCdSectorAlloc(int size) {
    u8 *allocAddress;

    allocAddress = x2_xglCdArenaUsed;
    x2_xglCdArenaUsed = xglCdSectorRoundUp((uintptr_t)allocAddress + size);
    return allocAddress;
}

/* xglCdArenaOpen(buffer, size): opens the arena over the caller's buffer of `size` bytes; a null buffer takes the
   memory from GameResourceWorkAlloc (the default size when `size` is 0) and sets the owned flag. Despite their
   names, xglCdArenaStart holds the arena start address and xglCdArenaBytes its size in bytes. */
extern u8 *x2_xglCdArenaStart;
extern unsigned char x2_xglCdArenaOwned;
extern long long x2_xglCdArenaBytes;

void x2_xglCdArenaOpen(void *buffer, long long size) {
    u8 *reserved;

    if (buffer != 0) {
        x2_xglCdArenaBytes = size;
        x2_xglCdArenaStart = buffer;
        x2_xglCdArenaOwned = 0;
        x2_xglCdArenaUsed = xglCdSectorRoundUp((uintptr_t)buffer);
    } else {
        if (size == 0) {
            size = 0x288000; /* default arena size, meaning not shown; kept as a literal */
        }
        reserved = x2_GameResourceWorkAlloc(size);
        x2_xglCdArenaUsed = xglCdSectorRoundUp((uintptr_t)reserved);
        x2_xglCdArenaOwned = 1;
        x2_xglCdArenaBytes = size;
        x2_xglCdArenaStart = reserved;
    }
}

/* xglCdArenaClose: when the arena is open, waits for the CD (xglCdWaitIdle), runs four cleanup calls, and clears
   the arena globals. */
void x2_xglCdArenaClose(void) {
    if (x2_xglCdArenaStart != 0) {
        x2_xglCdWaitIdle();
        x2_menuSkillModelReset();
        x2_fontObjClearRunLists();
        x2_bgLayerResetState();
        if (x2_xglCdArenaOwned != 0) {
            x2_GameResArenaRelease();
        }
    }
    x2_xglCdArenaUsed = 0;
    x2_xglCdArenaStart = 0;
    x2_xglCdArenaOwned = 0;
    x2_xglCdArenaBytes = 0;
}

/* xglCdArenaGetStart: returns xglCdArenaStart, the arena start address (0 while no arena is open). */
u8 *x2_xglCdArenaGetStart(void) {
    return x2_xglCdArenaStart;
}

/* xglCdBufferAlloc(size): reserves `size` bytes in the arena and points xglCdBufferBase and xglCdBufferCursor at
   them. */
extern u8 *x2_xglCdBufferBase;
extern u8 *x2_xglCdBufferCursor;

void x2_xglCdBufferAlloc(long long size) {
    u8 *base;

    base = x2_xglCdSectorAlloc((int)size);
    x2_xglCdBufferCursor = base;
    x2_xglCdBufferBase = base;
}

/* xglCdBufferReserve(size): reserves `size` bytes at the CD buffer cursor and returns the old cursor; the cursor
   advances to the next 0x800-byte sector boundary. */
void *x2_xglCdBufferReserve(long long size) {
    u8 *cursor = x2_xglCdBufferCursor;

    x2_xglCdBufferCursor = xglCdSectorRoundUp((uintptr_t)cursor + (int)size);
    return cursor;
}

/* xglCdBufferRewind: waits for the CD (xglCdWaitIdle), runs two calls, moves the cursor back to the base, and
   returns the base. */
void *x2_xglCdBufferRewind(void) {
    u8 *base;

    x2_xglCdWaitIdle();
    x2_fontObjResetBufferSlots();
    x2_menuSkillModelTailReset();
    base = x2_xglCdBufferBase;
    x2_xglCdBufferCursor = base;
    return base;
}

/* xglCdBufferClear: zeroes xglCdBufferCursor and xglCdBufferBase. */
void x2_xglCdBufferClear(void) {
    x2_xglCdBufferCursor = 0;
    x2_xglCdBufferBase = 0;
}

extern unsigned char x2_pxyTickScaleDoubleSaved;

/* mode 1 saves pxyTickScaleDouble in pxyTickScaleDoubleSaved and sets it to 1 (doubled tick scale); mode 0 restores it
   from pxyTickScaleDoubleSaved. Other modes do nothing. */
void x2_pxyTickScaleDoubleOverride(int mode) {
    unsigned char previousScale;

    if (mode != 0) {
        if (mode == 1) {
            previousScale = x2_pxyTickScaleDouble;
            x2_pxyTickScaleDouble = mode;
            x2_pxyTickScaleDoubleSaved = previousScale;
        }
    } else {
        x2_pxyTickScaleDouble = x2_pxyTickScaleDoubleSaved;
    }
}

extern int x2_xglCdPendingReads;

/* xglCdPendingReadsClear: zeroes xglCdPendingReads. */
void x2_xglCdPendingReadsClear(void) {
    x2_xglCdPendingReads = 0;
}

/* xglCdWaitIdle: loops while the CD reports busy (xglCdServiceIfPending) and while xglCdPendingReads is nonzero. */
void x2_xglCdWaitIdle(void) {
    do {
        while (x2_xglCdServiceIfPending() != 0) {
        }
    } while (x2_xglCdPendingReads != 0);
}

/* xglCdReadDoneCallback(event, value...): completion callback of xglCdReadFileAsync. On CD_EVENT_DONE (4) it
   dispatches the kind/sub byte pair of the packed tag (kind 1: fontObjMarkSlotLoaded, 2: bgLayerAdvance, 3:
   menuSkillModelReadDone, 4: menuUmnImageDecode) and then decrements xglCdPendingReads. */

void x2_xglCdReadDoneCallback(int event, int value, int tag) {
    int kind;
    unsigned int sub;
    unsigned int packed_tag = tag;

    if (event < -2) {
        return;
    }
    if (event >= CD_EVENT_DONE) {
        if (event != CD_EVENT_DONE) {
            return;
        }
        kind = (packed_tag >> 8) & 0xFF;
        sub = packed_tag & 0xFF;
        switch (kind) {
        case CD_READ_FONT_SLOT: x2_fontObjMarkSlotLoaded(sub); break;
        case CD_READ_BG_LAYER: x2_bgLayerAdvance(sub); break;
        case CD_READ_MENU_SKILL: x2_menuSkillModelReadDone(sub); break;
        case CD_READ_UMN_IMAGE: x2_menuUmnImageDecode(sub); break;
        }
        x2_xglCdPendingReads--;
    }
}

int x2_xglCdReadFileAsync(const char *name, void *buffer, unsigned char kind, unsigned char sub) {
    int result;

    result = 0;
    if (name == 0) {
        return result;
    }
    if (buffer == 0) {
        return result;
    }
    x2_xglCdSetReadTag((kind << 8) + sub);
    result = x2_xglCdReadFile(name, buffer, 1, x2_xglCdReadDoneCallback);
    if (result >= 0) {
        x2_xglCdPendingReads++;
    }
    return result;
}

/* Pad predicates on PadData: 1 when the bit 0x20 (CIRCLE) of directionPressed is set, or 0x40 (CROSS) for the
   second, and no bit of mask 0xF00F is set in directionHeld. */

x2_s64 x2_padCirclePressedAlone(void) {
    PadRecord *pad;

    pad = x2_PadData;
    if ((pad->directionHeld & 0xF00F) == 0) {
        if ((pad->directionPressed & PAD_CIRCLE) != 0) {
            return 1;
        }
    }
    return 0;
}

int x2_padCrossPressedAlone(void) {
    PadRecord *pad;

    pad = x2_PadData;
    if ((pad->directionHeld & 0xF00F) == 0) {
        if ((pad->directionPressed & PAD_CROSS) != 0) {
            return 1;
        }
    }
    return 0;
}

extern int x2_xglTickCounter;

/* xglTickAdvance: advances the 16-bit xglTickCounter, then calls VibrationEngine. */
void x2_xglTickAdvance(void) {
    x2_xglTickCounter = (x2_xglTickCounter + 1) & 0xFFFF;
    x2_VibrationEngine();
    do {
    } while (0);
}

/* PartyTimeDispChange: adds 24 hours per day after the first to playTime->hour and clamps the total at 99:59:59 (hour
 * 0x63). */
void x2_PartyTimeDispChange(XglClock *playTime) {
    unsigned int newHours;
    unsigned int stepHours;

    stepHours = playTime->day * 24 - 24;
    newHours = playTime->hour + stepHours;
    if (newHours >= 0x100U) {
        newHours = 0xFF;
    }
    playTime->hour = (unsigned char)newHours;
    if ((newHours & 0xFF) >= 100U) {
        playTime->hour = 99;
        playTime->minute = 59;
        playTime->second = 59;
    }
}

extern int x2_xglClockLastDayTime;

/* xglClockSampleDayTime: reads the clock and stores its day time in xglClockLastDayTime. */
void x2_xglClockSampleDayTime(void) {
    XglClock clock_time;

    x2_xglClockRead(&clock_time);
    x2_xglClockLastDayTime = x2_xglClockDayTime2UInt(&clock_time);
}

/* xglClockAccumulate: adds the day time elapsed since xglClockLastDayTime to the party play time. */
void x2_xglClockAccumulate(void) {
    XglClock clock_time;
    int newDayTime;
    int elapsed;

    x2_xglClockRead(&clock_time);
    elapsed = x2_xglClockDayTime2UInt(&clock_time) - x2_xglClockLastDayTime;
    newDayTime = x2_xglClockLastDayTime + elapsed;
    x2_ptState.progress->playTime += elapsed;
    x2_xglClockLastDayTime = newDayTime;
}

extern int x2_xglCallbackQueueCount;
extern void (*x2_xglCallbackQueue[4])(void);

/* xglCallbackQueueAdd(entry): appends a nonzero entry to xglCallbackQueue; zero empties the queue. */
void x2_xglCallbackQueueAdd(void (*entry)(void)) {
    if (entry != 0) {
        x2_xglCallbackQueue[x2_xglCallbackQueueCount] = entry;
        x2_xglCallbackQueueCount = x2_xglCallbackQueueCount + 1;
        return;
    }
    x2_xglCallbackQueueCount = 0;
    x2_xglCallbackQueue[0] = 0;
}

/* PORT: 1 when draws are queued for the frame's render step (a screen's draw run queues its draws again,
 * main/step_loop.h). */
int x2_xglCallbackQueuePending(void) {
    return x2_xglCallbackQueue[0] != 0;
}

/* xglCallbackQueueRun: calls each entry of xglCallbackQueue in order, up to the zero entry, then empties it. */
void x2_xglCallbackQueueRun(void) {
    int i;

    if (x2_xglCallbackQueue[0] != 0) {
        i = 0;
        do {
            x2_xglCallbackQueue[i]();
            i = i + 1;
        } while (x2_xglCallbackQueue[i] != 0);
    }
    x2_xglCallbackQueueAdd(0);
}

/* Two-byte prefix xglFontMeasureBuffer[0..1] followed by the 254-byte text buffer at +2. */
unsigned char x2_xglFontMeasureBuffer[256] = {0x19, 0x03};
void (*x2_xglCallbackQueue[4])(void) = {0, 0, 0, 0};

u8 *x2_xglCdArenaStart = 0;
u8 *x2_xglCdArenaUsed = 0;
unsigned char x2_xglCdArenaOwned = 0;
long long x2_xglCdArenaBytes = 0LL;
u8 *x2_xglCdBufferBase = 0;
u8 *x2_xglCdBufferCursor = 0;
int x2_xglTickCounter = 0;
unsigned char x2_pxyTickScaleDoubleSaved = 0;
int x2_xglCdPendingReads = 0;
int x2_xglClockLastDayTime = 0;
int x2_xglCallbackQueueCount = 0;
