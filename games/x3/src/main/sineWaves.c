#include "common.h"
typedef signed char s8;
typedef unsigned char u8;
typedef int s32;
typedef float f32;
typedef unsigned int u32;
#include "main/njPlane.h"

#include "main/xglFontDraw.h"
#include "main/databaseContext.h"
#include "main/step_loop.h"
#include "main/xgl_thread.h"
#include "zohar/zstep.h"
static u8 gSineWavePhase;
static u8 gSineWaveFastValue;
static u8 gSineWaveMidValue;
static u8 gSineWaveSlowValue;
/* PORT: previous logic frame's sine wave outputs for smooth interpolation between logic frames. */
static u8 gSineWaveFastPrev;
static u8 gSineWaveMidPrev;
static u8 gSineWaveSlowPrev;
static uint64_t gSineWaveLogic = ~(uint64_t)0;

/* Clears the phase and the fast, mid and slow sine values. */
void x3_sineWavesReset(void) {
    gSineWavePhase = 0;
    gSineWaveFastValue = 0;
    gSineWaveMidValue = 0;
    gSineWaveSlowValue = 0;
    gSineWaveFastPrev = 0;
    gSineWaveMidPrev = 0;
    gSineWaveSlowPrev = 0;
    gSineWaveLogic = ~(uint64_t)0;
}

f32 x3_xglSin(f32);

/* Advances the phase by one and recomputes the fast (x16, period 32), mid (x32, period 64)
 * and slow (x64, period 128) sine values from it. */
void x3_sineWavesAdvance(void) {
    f32 angleStep;
    s32 advancedPhase;

    if (zstep_active()) {
        gSineWaveFastPrev = gSineWaveFastValue;
        gSineWaveMidPrev = gSineWaveMidValue;
        gSineWaveSlowPrev = gSineWaveSlowValue;
    }
    advancedPhase = gSineWavePhase + 1;
    angleStep = 3.14159274f;
    gSineWavePhase = advancedPhase;
    gSineWaveFastValue = (s32)(x3_xglSin((advancedPhase & 0x1F) * angleStep * 0.0625f) * 16.0f) + 0x10;
    gSineWaveMidValue = (s32)(x3_xglSin((gSineWavePhase & 0x3F) * angleStep * 0.03125f) * 32.0f) + 0x20;
    gSineWaveSlowValue = (s32)(x3_xglSin((gSineWavePhase & 0x7F) * angleStep * 0.015625f) * 64.0f) + 0x40;
    if (zstep_active()) {
        gSineWaveLogic = x3_xglStepLogicFrame();
    }
}

/* Returns the fast sine value (multiplier 16, period 32 phase steps). */
u8 x3_sineWaveFastGet(void) {
    if (zstep_active() && x3_StepShown < 1.0f && gSineWaveLogic == x3_xglStepPictureLogicFrame()) {
        return (u8)x3_StepShownBetween(gSineWaveFastPrev, gSineWaveFastValue, x3_StepShown);
    }
    return gSineWaveFastValue;
}

/* Returns the mid sine value (multiplier 32, period 64 phase steps). */
u8 x3_sineWaveMidGet(void) {
    if (zstep_active() && x3_StepShown < 1.0f && gSineWaveLogic == x3_xglStepPictureLogicFrame()) {
        return (u8)x3_StepShownBetween(gSineWaveMidPrev, gSineWaveMidValue, x3_StepShown);
    }
    return gSineWaveMidValue;
}

/* Returns the slow sine value (multiplier 64, period 128 phase steps). */
u8 x3_sineWaveSlowGet(void) {
    if (zstep_active() && x3_StepShown < 1.0f && gSineWaveLogic == x3_xglStepPictureLogicFrame()) {
        return (u8)x3_StepShownBetween(gSineWaveSlowPrev, gSineWaveSlowValue, x3_StepShown);
    }
    return gSineWaveSlowValue;
}

/* Sets the phase only; the sine values change at the next sineWavesAdvance. */
void x3_sineWavesSetPhase(s8 newPhase) {
    gSineWavePhase = newPhase;
    gSineWaveLogic = ~(uint64_t)0;
}

extern s32 x3_xglFontGetDepthIndex(void);
extern void x3_xglFontSetDepthIndex(s32 index);
extern void x3_xglFontBindAtlas(void);
extern void x3_njPlaneInit(NjPlane *plane);
extern void x3_njPlaneSetOffset(NjPlane *plane, f32 x, f32 y);
extern void x3_njPlaneSetMode(NjPlane *plane, s32 mode);
extern void x3_njPlaneSetLevel(NjPlane *plane, f32 level);
extern void x3_njPlaneDrawGlyph(NjPlane *plane, s32 arg1, s32 arg2);

/* Draws a plane at (x - 10, y) in mode 2, tinted 128 and faded by sineWaveSlowGet, through
 * njPlaneDrawGlyph with 0x8B. The colour index is restored afterwards. */
void x3_planeSineFadeDraw(s32 x, s32 y) {
    struct {
        NjPlane plane;
        u8 unmodeled_80[0x40];
    } block;
    s32 savedColorIndex;

    savedColorIndex = x3_xglFontGetDepthIndex();
    x3_xglFontSetDepthIndex(0xFFFFF1);
    x3_njPlaneInit(&block.plane);
    x3_njPlaneSetOffset(&block.plane, (f32)(x - 10), (f32)y);
    x3_njPlaneSetMode(&block.plane, 2);
    x3_njPlaneSetTint(&block.plane, 128.0f, 128.0f, 128.0f);
    x3_njPlaneSetLevel(&block.plane, (f32)((s32)(((u32)x3_sineWaveSlowGet() >> 1) & 0xFF) + 0x20));
    x3_xglFontBindAtlas();
    x3_njPlaneDrawGlyph(&block.plane, 0x8B, 0);
    x3_xglFontSetDepthIndex(savedColorIndex);
}

/* Scale record: tableIndex picks its flags in gDatabaseEntryFlags (bit 1 enables it, bits 2/4/8 pick
 * which bitNValue field and mode it uses), state 9 marks emphasis. */
typedef struct ScaleRecord {
    u8 unmodeled_00[0x4];
    s32 tableIndex;
    u8 unmodeled_08[0x34];
    s32 bit2Value;
    s32 bit4Value;
    s32 bit8Value;
    u8 unmodeled_48[0x78];
    s32 state;
} ScaleRecord;

extern u8 x3_gDatabaseEntryFlags[];
extern s32 x3_storyProgressOrClearGet(void);
extern s32 x3_xglFontGetAlphaScale(void);
extern void x3_xglFontSetAlphaScale(s32 scale);
extern void x3_fontQueueColorState(s32 state);

/* Draws one label of a scale record: the flag bit picks the mode and colour, bit2/4/8Value equal
 * to the master flag value (or 0x200) emphasise it, and state 9 always emphasises it. */
void x3_scaleRecordDrawLabel(s32 x, s32 y, s32 unused, ScaleRecord *rec) {
    s32 colorIndex;
    s32 alphaScale;
    s32 mode;
    s32 emphasis;
    s32 masterFlagValue;
    s32 bitValue;
    const char *handle;
    s32 scaleFlagBits;

    mode = 0;
    emphasis = 0;
    colorIndex = x3_xglFontGetDepthIndex();
    alphaScale = x3_xglFontGetAlphaScale();
    scaleFlagBits = x3_gDatabaseEntryFlags[rec->tableIndex];
    if ((scaleFlagBits & 1) == 0) {
        return;
    }
    if (scaleFlagBits & 8) {
        mode = 3;
        if (rec->bit8Value == 0x200 && rec->state != 9) {
            mode = 4;
        }
        masterFlagValue = x3_storyProgressOrClearGet();
        bitValue = rec->bit8Value;
        if (bitValue == masterFlagValue || bitValue == 0x200) {
            emphasis = 1;
        }
    } else if (scaleFlagBits & 4) {
        mode = 2;
        if (rec->bit4Value == 0x200 && rec->state != 9) {
            mode = 4;
        }
        masterFlagValue = x3_storyProgressOrClearGet();
        bitValue = rec->bit4Value;
        if (bitValue == masterFlagValue || bitValue == 0x200) {
            emphasis = 1;
        }
    } else if (scaleFlagBits & 2) {
        mode = 1;
        if (rec->bit2Value == 0x200 && rec->state != 9) {
            mode = 4;
        }
        masterFlagValue = x3_storyProgressOrClearGet();
        bitValue = rec->bit2Value;
        if (bitValue == masterFlagValue || bitValue == 0x200) {
            emphasis = 1;
        }
    }
    if (rec->state == 9) {
        emphasis = 1;
    }

    x3_xglFontSetDepthIndex(0xFFFFF1);
    x3_xglFontBindAtlas();
    switch (mode) {
    case 1:
        x3_xglFontSetAlphaScale((((u32)x3_sineWaveSlowGet() >> 1) + 0x20) & 0xFF);
        x3_fontQueueColorState(0x5A1E6A69);
        handle = x3_databaseTextGet(0x23);
        x3_xglFontDrawStringScaled(((x << 4) + 0x6EB8) & 0xFFF8, ((y << 4) + 0x7238) & 0xFFF8, (const s8 *)handle, 0xE);
        break;
    case 2:
    case 3:
        x3_xglFontSetAlphaScale((0x30 - ((u32)x3_sineWaveSlowGet() >> 2)) & 0xFF);
        x3_fontQueueColorState(0x5AFFFF00);
        handle = x3_databaseTextGet(0x24);
        x3_xglFontDrawStringScaled(((x << 4) + 0x6EB8) & 0xFFF8, ((y << 4) + 0x7238) & 0xFFF8, (const s8 *)handle, 0xE);
        break;
    case 4:
        if (emphasis != 0) {
            x3_xglFontSetAlphaScale((((u32)x3_sineWaveSlowGet() >> 1) + 0x20) & 0xFF);
        } else {
            x3_xglFontSetAlphaScale((((u32)x3_sineWaveSlowGet() >> 2) + 0x10) & 0xFF);
        }
        x3_fontQueueColorState(0x5A003680);
        handle = x3_databaseTextGet(0x34);
        x3_xglFontDrawStringScaled(((x << 4) + 0x6EB8) & 0xFFF8, ((y << 4) + 0x7238) & 0xFFF8, (const s8 *)handle, 0xE);
        break;
    }
    x3_xglFontSetDepthIndex(colorIndex);
    x3_xglFontSetAlphaScale(alphaScale);
}
