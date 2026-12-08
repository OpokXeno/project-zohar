#include "common.h"

#include "shared.h"
#include "main/Packet.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "main/step_loop.h"
#include "main/xgl_pad.h"
#include "main/filter.h"
#include "x3_draw.h"
#include "x3_page.h"
typedef int s32;

extern int x3_gGtestEffectFrames;

/* Final callback 17 of Gtest: while gGtestEffectFrames is positive it blends the previous picture over the current one
 * and counts the frames down by 3.
 *
 * PORT: the original queued one block of drawing registers. The draw is the same on the pages of x3_page.h: the
 * picture of the frame before (the flip page), read bilinearly with its texel alpha, inset by 7 texels on every side
 * and stretched over the whole frame, (Cs - Cd) * FIX + Cd with FIX the frame count, the vertex colour grey at the
 * frame count in every channel, depth tested "always" and not written, the mask set on the drawn pixels (the
 * original's forced top alpha bit). */
static int gifFadeKeptBefore;
static int gifFadeKeptAfter;
static uint64_t gifFadeKeptLogic = ~(uint64_t)0;

void x3_gifFadeFrameCallback(XglPacket *packet) {
    ZrState state;
    u32 grey;
    int shownFrames;

    (void)packet;
    if (!zstep_active()) {
        if (x3_gGtestEffectFrames > 0) {
            if (x3_pageDrawState(&state, X3_PAGE_FRAME, X3_PAGE_LAST, 1, 1)) {
                state.anchor = ZR_ANCHOR_COVER;
                x3_draw_blend(&state, 0, 1, 2, 1, x3_gGtestEffectFrames & 0xFF);
                x3_draw_test_word(&state, 0x30000);
                state.mask_write = ZR_MASK_SET;
                grey = (u32)x3_gGtestEffectFrames & 0xFF;
                grey = grey | (grey << 8) | (grey << 16) | (grey << 24);
                x3_pageSprite(&state, -8, -9, (512 << 4) - 8, (448 << 4) - 9, 0x70, 0x70, 0x1F90, 0x1B90, 0, grey, 512);
                x3_pageDone();
            }
            x3_gGtestEffectFrames -= 3;
        }
        return;
    }
    {
        const uint64_t logic = x3_xglStepPictureLogicFrame();

        if (!x3_StepDrawRun) {
            const int after = x3_gGtestEffectFrames > 0 ? x3_gGtestEffectFrames : 0;
            int before = after;

            if (gifFadeKeptLogic != ~(uint64_t)0 && gifFadeKeptLogic + 1 == logic && after <= gifFadeKeptAfter) {
                before = gifFadeKeptAfter;
            }
            gifFadeKeptBefore = before;
            gifFadeKeptAfter = after;
            gifFadeKeptLogic = logic;
            shownFrames = x3_StepShown < 1.0f ? x3_StepShownBetween(before, after, x3_StepShown) : after;
            if (x3_gGtestEffectFrames > 0) {
                x3_gGtestEffectFrames -= 3;
            }
        } else {
            if (gifFadeKeptLogic != logic) {
                return;
            }
            shownFrames = x3_StepShown < 1.0f ? x3_StepShownBetween(gifFadeKeptBefore, gifFadeKeptAfter, x3_StepShown)
                                              : gifFadeKeptAfter;
        }
    }
    if (shownFrames > 0) {
        if (x3_pageDrawState(&state, X3_PAGE_FRAME, X3_PAGE_LAST, 1, 1)) {
            state.anchor = ZR_ANCHOR_COVER;
            x3_draw_blend(&state, 0, 1, 2, 1, shownFrames & 0xFF);
            x3_draw_test_word(&state, 0x30000);
            state.mask_write = ZR_MASK_SET;
            grey = (u32)shownFrames & 0xFF;
            grey = grey | (grey << 8) | (grey << 16) | (grey << 24);
            x3_pageSprite(&state, -8, -9, (512 << 4) - 8, (448 << 4) - 9, 0x70, 0x70, 0x1F90, 0x1B90, 0, grey, 512);
            x3_pageDone();
        }
    }
}

void x3_xglRenderScaledModeSet(int active);

/* Calls xglRenderScaledModeSet(0) when bit 0x2 of gPad0HeldButtons[0] is set. */
void x3_renderScaledModeOffOnPad(void) {
    if (x3_padGetPortData(0)->held & 0x2) {
        /* kept: the do/while(0) keeps the call in its own block. */
        do {
            x3_xglRenderScaledModeSet(0);
        } while (0);
    }
}

/* Five corners (0-3 one quad, 4 the extra corner) and the enable word. */
typedef struct QuadVertexSlot {
    Vector4 corner[5];
    s32 unk_50;
    unsigned char unmodeled_54[4];
    s32 enabled;
} QuadVertexSlot;

/* Resets a QuadVertexSlot to the unit quad (x,y,z 0; w 1) and clears unk_50 and
 * sets enabled. The corner stores keep the order of the original. */
void x3_quadVertexSlotReset(QuadVertexSlot *slot) {
    f32 zeroFloat;
    f32 oneFloat;
    zeroFloat = 0.0f;
    oneFloat = 1.0f;
    slot->enabled = 1;
    slot->corner[3].z = zeroFloat;
    slot->corner[3].w = oneFloat;
    slot->corner[0].x = zeroFloat;
    slot->corner[4].x = zeroFloat;
    slot->corner[0].y = zeroFloat;
    slot->corner[4].y = zeroFloat;
    slot->corner[0].z = zeroFloat;
    slot->corner[4].z = zeroFloat;
    slot->corner[0].w = oneFloat;
    slot->corner[4].w = oneFloat;
    slot->corner[1].x = zeroFloat;
    slot->corner[2].x = zeroFloat;
    slot->corner[1].y = zeroFloat;
    slot->corner[2].y = zeroFloat;
    slot->corner[1].z = zeroFloat;
    slot->corner[2].z = zeroFloat;
    slot->corner[1].w = oneFloat;
    slot->corner[2].w = oneFloat;
    /* kept: the do/while(0) is needed by the match (removing it changes the code). */
    do {
        slot->corner[3].x = oneFloat;
        slot->corner[3].y = zeroFloat;
        slot->unk_50 = 0;
    } while (0);
}
