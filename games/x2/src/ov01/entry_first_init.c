/* The screen fade task (fadeIn, fadeOut). */

#include "common.h"
#include "ov01/entry_first_init.h"
#include "ov01/gr_gp_init.h"
#include "ov01/ov01_task.h"
#include "x2_draw.h"

/* Fade alpha that leaves the picture unchanged (the sprite computes Cd x alpha, 0x80 is 1.0). */
#define SCREEN_FADE_NEUTRAL 0x80

/*
 * Screen fade task: the task record (ov01_task.c) that fadeIn and fadeOut claim, read as a fade. It starts with
 * the record's flags and its two callbacks; alpha (the factor of the picture, 0x80 leaves it unchanged), alphaStep,
 * frameDelay and finished take the record's payload.
 */
struct ScreenFade {
    int flags; /* the task record's claim and skip flags */
    void (*step)(struct ScreenFade *fade);
    void (*draw)(struct ScreenFade *fade);
    int alpha;
    int alphaStep;
    int frameDelay;
    int finished;
};

void x2_fadeInObj(struct ScreenFade *fade);
void x2_fadeObjDraw(struct ScreenFade *fade);

void x2_fadeOutObj(struct ScreenFade *fade);

/*
 * Starts a screen fade whose alpha rises from 0 (black) to 0x80 (picture unchanged): allocates a
 * task, stores alphaStep and frameDelay in it and makes it the running fade.
 */
void x2_fadeIn(int alphaStep, int frameDelay) {
    struct ScreenFade *fade;

    fade = x2_ov01TaskClaim();
    if (fade == 0) {
        return;
    }
    fade->step = x2_fadeInObj;
    fade->alphaStep = alphaStep;
    fade->frameDelay = frameDelay;
    fade->alpha = 0;
    fade->finished = 0;
    fade->draw = x2_fadeObjDraw;
    x2_screenFadeTask = fade;
}

/* Starts a screen fade whose alpha falls from 0x80 to 0. Same layout as the rising fade. */
void x2_fadeOut(int alphaStep, int frameDelay) {
    struct ScreenFade *fade;

    fade = x2_ov01TaskClaim();
    if (fade == 0) {
        return;
    }
    fade->alpha = SCREEN_FADE_NEUTRAL;
    fade->alphaStep = alphaStep;
    fade->frameDelay = frameDelay;
    fade->finished = 0;
    fade->step = x2_fadeOutObj;
    fade->draw = x2_fadeObjDraw;
    x2_screenFadeTask = fade;
}

/* Nonzero when no screen fade is running. */
int x2_fadeEndChk(void) {
    return x2_screenFadeTask == 0;
}

/* Rising fade step: waits out frameDelay, then adds alphaStep; finished once alpha passes 0x80. */
void x2_fadeInObj(struct ScreenFade *fade) {
    int nextAlpha;

    if (fade->frameDelay > 0) {
        fade->frameDelay = fade->frameDelay - 1;
        return;
    }
    nextAlpha = fade->alpha + fade->alphaStep;
    fade->alpha = nextAlpha;
    if (nextAlpha > SCREEN_FADE_NEUTRAL) {
        fade->finished = 1;
    }
}

/* Falling fade step: waits out frameDelay, then subtracts alphaStep; finished once alpha reaches 0. */
void x2_fadeOutObj(struct ScreenFade *fade) {
    int nextAlpha;

    if (fade->frameDelay > 0) {
        fade->frameDelay = fade->frameDelay - 1;
        return;
    }
    nextAlpha = fade->alpha - fade->alphaStep;
    fade->alpha = nextAlpha;
    if (nextAlpha <= 0) {
        fade->finished = 1;
    }
}

/* Depth of the fade sprite, near the front. */
#define SCREEN_FADE_DEPTH 0x00FFFFFC

/* Draws the fade as a full-screen sprite that multiplies the picture by the clamped alpha (Cd * alpha / 0x80, the
 * blend (Cd - 0) * FIX + 0), with the depth test greater or equal; a finished fade is removed and clears the
 * running-fade global. The sprite covers the whole width of a wider picture too. */
void x2_fadeObjDraw(struct ScreenFade *fade) {
    GrPacket packet;
    ZrState state;
    int alpha;

    alpha = fade->alpha;
    if (alpha < 0) {
        alpha = 0;
    }
    x2_grGpInit(&packet);
    state = packet.state;
    x2_draw_blend(&state, 1, 2, 2, 2, alpha);
    x2_draw_test(&state, 0, 0, 0, 0, 0, 0, 1, 2);
    state.anchor = ZR_ANCHOR_FILL;
    x2_draw_fill(&state, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, SCREEN_FADE_DEPTH, 0x80808080u);
    x2_grPacketSend(&packet);
    if (fade->finished == 1) {
        x2_ov01TaskRelease(fade);
        x2_screenFadeTask = 0;
    }
}

struct ScreenFade *x2_screenFadeTask;
