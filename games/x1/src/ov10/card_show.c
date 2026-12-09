/*
 * The picture of the card game between its passes. See ov10/card_show.h.
 *
 * A pass is recorded: every model entered (the model, the model state set for it and its place)
 * in order, every 2D print and the last global fade. The model calls of a pass are held back
 * until its end and then drawn from the record, so that a pass and a frame without a pass draw
 * with the same code. Each draw is matched with the draw it was in the pass before, and what
 * moved by a step since then is drawn the part of the way that the picture has reached.
 */
#define X1_CARD_SHOW_NATIVE
#include "common.h"
#include "shared.h"
#include "ov10/card_show.h"
#include "ov10/card_play_sound1.h"
#include "main/nml_model_set.h"
#include "main/xgl_font.h"
#include "main/xgl_render.h"
#include "main/step_loop.h"
#include "zohar/zstep.h"
#include "x1_frame.h"

#include <math.h>
#include <string.h>

extern void x1_xglRenderGlobalFadeSet(float red, float green, float blue, float alpha);

/* The model library enters at most this many models in a frame. */
#define SHOW_DRAWS 512
#define SHOW_PRINTS 1024
/* The print queue of the font module is smaller than this. */
#define SHOW_TEXT_BYTES 0x4000
/* How far ahead in the pass before a draw looks for the draw it was. */
#define SHOW_MATCH_WINDOW 4

/*
 * What counts as a step of the game's own motion between two passes, and so is drawn between
 * them. A larger move is a jump and is shown at once.
 *
 * Place: no limit. The banner of a phase crosses the whole screen in a few logic frames and what
 * turns with the stage goes a long way round its centre, so a long move is the game's own motion
 * here. A model set somewhere else at once then glides there over one logic frame.
 * Turn: a drawn card spins fast as it comes up. A turn of up to 60 degrees a logic frame is a
 * step (the end of a unit axis then moves by the chord of 60 degrees, its own length). A card
 * turned over at once, half a turn, is a jump.
 * Light: the highlight pulse moves by at most half the sine's amplitude times the chord of its
 * step of 11.25 degrees.
 * Fade: the level of a fade changes by CARD_FADE_STEP of its 128 steps.
 */
#define SHOW_TURN_STEP 1.0f
#define SHOW_LIGHT_STEP 0.098f
#define SHOW_FADE_LEVELS 128.0f
#define SHOW_MARGIN 1.05f

enum {
    SHOW_PLACE = 1,
    SHOW_TEXTURE = 2,
    SHOW_LIGHT = 4,
    SHOW_ALPHA = 8,
    SHOW_TRANSPARENCY = 16,
    SHOW_TOUMEI = 32
};

/* Which parts of a draw move from the draw before. */
enum { SHOW_MIX_PLACE = 1, SHOW_MIX_LIGHT = 2, SHOW_MIX_TRANSPARENCY = 4 };

typedef struct ShowDraw {
    void *model;
    int card; /* entered with nmlModelEntryCard */
    int anchor; /* the anchor current when it was entered (x1_frame_anchor) */
    unsigned int flags;
    int level;
    const char *texture;
    u64 alpha;
    float transparency;
    Matrix4 place;
    Matrix4 light[2]; /* the colour matrix and the normal matrix */
    int before;       /* the draw it was in the pass before, -1 for none */
    unsigned int mix;
} ShowDraw;

typedef struct ShowPrint {
    int x;
    int y;
    int color;
    int anchor; /* the anchor current when it was printed (x1_frame_anchor) */
    int offset; /* of its text in ShowPass.text */
} ShowPrint;

typedef struct ShowPass {
    ShowDraw draws[SHOW_DRAWS];
    int draw_count;
    ShowPrint prints[SHOW_PRINTS];
    int print_count;
    char text[SHOW_TEXT_BYTES];
    int text_used;
    int fade_set;
    float fade[4];
    int fade_before; /* the pass before set a fade too */
    float fade_from[4];
    void *ambient_light; /* the studio light whose ambient the pass set, 0 for none */
    float ambient[4];
    int ambient_before;
    float ambient_from[4];
    int valid;    /* the pass ended */
    int complete; /* nothing of it was left out of the record */
} ShowPass;

static ShowPass showPasses[2];
static int showNow; /* the pass being recorded, or the last one recorded */
static int showRecording;
/* The model state set since the last model was entered. */
static ShowDraw showPending;

static float showLength(const float *vector) {
    return sqrtf(vector[0] * vector[0] + vector[1] * vector[1] + vector[2] * vector[2]);
}

static float showDistance(const float *a, const float *b) {
    float d[3];

    d[0] = a[0] - b[0];
    d[1] = a[1] - b[1];
    d[2] = a[2] - b[2];
    return showLength(d);
}

/* Whether the place moved by a step of the game's motion: its position within the slide of a
 * card and each axis within a turn of the fastest spin. */
static int showPlaceSteps(Matrix4 from, Matrix4 to) {
    int row;

    for (row = 0; row < 3; row++) {
        /* The turn alone: the axes at unit length, so that a model that grows or shrinks, as the
         * banner of a phase does, still moves by steps. */
        float a = showLength(from[row]);
        float b = showLength(to[row]);
        float unitFrom[3];
        float unitTo[3];
        int i;

        if (a <= 0.0f || b <= 0.0f)
            return 0;
        for (i = 0; i < 3; i++) {
            unitFrom[i] = from[row][i] / a;
            unitTo[i] = to[row][i] / b;
        }
        if (showDistance(unitFrom, unitTo) > SHOW_TURN_STEP * SHOW_MARGIN)
            return 0;
    }
    return 1;
}

/* The place between from and to: the position on a straight line, each axis by mixing the two
 * and giving it the mixed length. */
static void showPlaceMix(Matrix4 out, Matrix4 from, Matrix4 to, float part) {
    int row;
    int i;

    memcpy(out, to, sizeof(Matrix4));
    for (row = 0; row < 3; row++) {
        float mixed[3];
        float length_from = showLength(from[row]);
        float length_to = showLength(to[row]);
        float length_mixed;

        for (i = 0; i < 3; i++)
            mixed[i] = x1_StepBetweenF(from[row][i], to[row][i], part);
        length_mixed = showLength(mixed);
        if (length_mixed > 1.0e-6f && length_from > 1.0e-6f && length_to > 1.0e-6f) {
            float scale = x1_StepBetweenF(length_from, length_to, part) / length_mixed;

            for (i = 0; i < 3; i++)
                out[row][i] = mixed[i] * scale;
        }
    }
    for (i = 0; i < 3; i++)
        out[3][i] = x1_StepBetweenF(from[3][i], to[3][i], part);
}

/* Whether every element of the colour matrices moved by no more than the pulse of the highlight. */
static int showLightSteps(Matrix4 from, Matrix4 to) {
    int row;
    int i;

    for (row = 0; row < 4; row++) {
        for (i = 0; i < 4; i++) {
            if (fabsf(to[row][i] - from[row][i]) > SHOW_LIGHT_STEP * SHOW_MARGIN)
                return 0;
        }
    }
    return 1;
}

static float showFadeLimit(void) {
    return (float)CARD_FADE_STEP / SHOW_FADE_LEVELS * SHOW_MARGIN;
}

/* The same model with the same texture, entered the same way: the same thing on the screen.
 * Light and transparency overrides toggle on and off for highlights and fades (such as menu
 * option selection) without changing which object a draw represents. */
static int showSame(const ShowDraw *a, const ShowDraw *b) {
    return a->model == b->model && a->card == b->card && a->texture == b->texture &&
           a->anchor == b->anchor && ((a->flags ^ b->flags) & (SHOW_PLACE | SHOW_TEXTURE)) == 0;
}

/*
 * Matches each draw of the last pass with the draw it was in the pass before: the next draw
 * of the same thing within a short way ahead of the one matched before it. With the same draws
 * in the same order each draw meets its own. A draw that is new, or that moved further than a
 * step, has no part to mix and shows its value at once.
 */
static void showMatch(ShowPass *now, ShowPass *before) {
    int next = 0;
    int i;

    for (i = 0; i < now->draw_count; i++) {
        ShowDraw *draw = &now->draws[i];
        int k;

        draw->before = -1;
        draw->mix = 0;
        if (before == 0 || !before->valid || !before->complete)
            continue;
        for (k = next; k < before->draw_count && k < next + SHOW_MATCH_WINDOW; k++) {
            if (showSame(&before->draws[k], draw)) {
                draw->before = k;
                next = k + 1;
                break;
            }
        }
        if (draw->before >= 0) {
            const ShowDraw *old = &before->draws[draw->before];

            if ((old->flags & draw->flags & SHOW_PLACE) &&
                showPlaceSteps((float(*)[4])old->place, (float(*)[4])draw->place))
                draw->mix |= SHOW_MIX_PLACE;
            if ((old->flags & draw->flags & SHOW_LIGHT) &&
                showLightSteps((float(*)[4])old->light[0], (float(*)[4])draw->light[0]) &&
                memcmp(old->light[1], draw->light[1], sizeof(Matrix4)) == 0)
                draw->mix |= SHOW_MIX_LIGHT;
            if ((old->flags & draw->flags & SHOW_TRANSPARENCY) &&
                fabsf(draw->transparency - old->transparency) <= showFadeLimit())
                draw->mix |= SHOW_MIX_TRANSPARENCY;
        }
    }
    now->ambient_before = 0;
    if (now->ambient_light != 0 && before != 0 && before->valid && before->ambient_light == now->ambient_light) {
        int i3;

        now->ambient_before = 1;
        for (i3 = 0; i3 < 4; i3++) {
            now->ambient_from[i3] = before->ambient[i3];
            if (fabsf(now->ambient[i3] - before->ambient[i3]) > SHOW_LIGHT_STEP * SHOW_MARGIN)
                now->ambient_before = 0;
        }
    }
    now->fade_before = 0;
    if (now->fade_set && before != 0 && before->valid && before->fade_set) {
        int i2;

        now->fade_before = 1;
        for (i2 = 0; i2 < 4; i2++) {
            now->fade_from[i2] = before->fade[i2];
            if (fabsf(now->fade[i2] - before->fade[i2]) > showFadeLimit())
                now->fade_before = 0;
        }
    }
}

/* Draws one recorded model with its state, its place the part of the way that was asked from
 * the draw it was before. */
static void showDraw(const ShowDraw *draw, const ShowPass *before, float part) {
    const ShowDraw *old = draw->before >= 0 && before != 0 ? &before->draws[draw->before] : 0;

    if (draw->flags & SHOW_TEXTURE)
        x1_nmlModelSetTexture(draw->texture);
    if (draw->flags & SHOW_LIGHT) {
        Matrix4 color;

        memcpy(color, draw->light[0], sizeof(color));
        if (old != 0 && (draw->mix & SHOW_MIX_LIGHT) && part < 1.0f) {
            int row;
            int i;

            for (row = 0; row < 4; row++) {
                for (i = 0; i < 4; i++)
                    color[row][i] = x1_StepBetweenF(old->light[0][row][i], draw->light[0][row][i], part);
            }
        }
        x1_nmlModelSetLight(&color, (Matrix4 *)draw->light[1]);
    }
    if (draw->level != 0)
        x1_nmlModelSetRenderLevel(draw->level);
    if (draw->flags & SHOW_TOUMEI)
        x1_nmlModelSetToumei(1);
    if (draw->flags & SHOW_ALPHA)
        x1_nmlModelSetAlpha(draw->alpha);
    if (draw->flags & SHOW_TRANSPARENCY) {
        float transparency = draw->transparency;

        if (old != 0 && (draw->mix & SHOW_MIX_TRANSPARENCY) && part < 1.0f)
            transparency = x1_StepBetweenF(old->transparency, draw->transparency, part);
        x1_nmlModelSetTransparency(transparency);
    }
    if (draw->flags & SHOW_PLACE) {
        Matrix4 place;

        if (old != 0 && (draw->mix & SHOW_MIX_PLACE) && part < 1.0f)
            showPlaceMix(place, (float(*)[4])old->place, (float(*)[4])draw->place, part);
        else
            memcpy(place, draw->place, sizeof(place));
        x1_nmlModelSetPlace(&place);
    }
    {
        /* The model is entered with the anchor it had when the game entered it. */
        int anchor = x1_frame_anchor();

        x1_frame_anchor_set(draw->anchor);
        if (draw->card)
            x1_nmlModelEntryCard((NmlModel *)draw->model);
        else
            x1_nmlModelEntry((NmlModel *)draw->model);
        x1_frame_anchor_set(anchor);
    }
}

static void showFade(const ShowPass *pass, float part) {
    float level[4];
    int i;

    if (!pass->fade_set)
        return;
    for (i = 0; i < 4; i++) {
        level[i] = pass->fade[i];
        if (pass->fade_before && part < 1.0f)
            level[i] = x1_StepBetweenF(pass->fade_from[i], pass->fade[i], part);
    }
    x1_xglRenderGlobalFadeSet(level[0], level[1], level[2], level[3]);
}

/* The studio's ambient light at the part of the way given. The game sets it again on its next
 * pass, before anything reads it. */
static void showAmbient(const ShowPass *pass, float part) {
    float level[4];
    int i;

    if (pass->ambient_light == 0)
        return;
    for (i = 0; i < 4; i++) {
        level[i] = pass->ambient[i];
        if (pass->ambient_before && part < 1.0f)
            level[i] = x1_StepBetweenF(pass->ambient_from[i], pass->ambient[i], part);
    }
    memcpy(pass->ambient_light, level, sizeof(level));
}

/* Draws what a pass recorded: its models at the part of the way given, its fade, and its text
 * when the frame has no print of its own. */
static void showFlush(ShowPass *pass, float part, int text) {
    ShowPass *before = &showPasses[showNow ^ 1];
    int i;

    showAmbient(pass, part);
    for (i = 0; i < pass->draw_count; i++)
        showDraw(&pass->draws[i], before, part);
    if (text) {
        for (i = 0; i < pass->print_count; i++) {
            const ShowPrint *print = &pass->prints[i];
            int anchor = x1_frame_anchor();

            /* The text is queued with the anchor it had when the game printed it. */
            x1_frame_anchor_set(print->anchor);
            x1_xglFontPrint(print->x, print->y, print->color, &pass->text[print->offset]);
            x1_frame_anchor_set(anchor);
        }
    }
    showFade(pass, part);
}

void x1_cardShowPassBegin(void) {
    ShowPass *pass;

    showRecording = zstep_active();
    if (!showRecording) {
        /* A record from before the frame rate changed does not show the screen any more. */
        showPasses[0].valid = 0;
        showPasses[1].valid = 0;
        return;
    }
    showNow ^= 1;
    pass = &showPasses[showNow];
    memset(&showPending, 0, sizeof(showPending));
    pass->draw_count = 0;
    pass->print_count = 0;
    pass->text_used = 0;
    pass->fade_set = 0;
    pass->ambient_light = 0;
    pass->valid = 0;
    pass->complete = 1;
}

void x1_cardShowPassEnd(void) {
    ShowPass *pass;

    if (!showRecording)
        return;
    showRecording = 0;
    pass = &showPasses[showNow];
    showMatch(pass, &showPasses[showNow ^ 1]);
    pass->valid = 1;
    showFlush(pass, x1_StepDrawReached, 0);
}

int x1_cardShowReady(void) {
    return zstep_active() && showPasses[showNow].valid && showPasses[showNow].complete;
}

void x1_cardShowReplay(void) {
    if (!x1_cardShowReady())
        return;
    showFlush(&showPasses[showNow], x1_StepDrawReached, 1);
}

void x1_cardShowDiscard(void) {
    showPasses[0].valid = 0;
    showPasses[1].valid = 0;
    showRecording = 0;
    memset(&showPending, 0, sizeof(showPending));
}

void x1_cardShowPlace(Matrix4 *place) {
    if (!showRecording) {
        x1_nmlModelSetPlace(place);
        return;
    }
    memcpy(showPending.place, place, sizeof(Matrix4));
    showPending.flags |= SHOW_PLACE;
}

void x1_cardShowTexture(const char *texture) {
    if (!showRecording) {
        x1_nmlModelSetTexture(texture);
        return;
    }
    showPending.texture = texture;
    showPending.flags |= SHOW_TEXTURE;
}

void x1_cardShowLight(Matrix4 *colorMatrix, Matrix4 *normalMatrix) {
    if (!showRecording) {
        x1_nmlModelSetLight(colorMatrix, normalMatrix);
        return;
    }
    memcpy(showPending.light[0], colorMatrix, sizeof(Matrix4));
    memcpy(showPending.light[1], normalMatrix, sizeof(Matrix4));
    showPending.flags |= SHOW_LIGHT;
}

int x1_cardShowRenderLevel(int level) {
    if (!showRecording)
        return x1_nmlModelSetRenderLevel(level);
    showPending.level |= level;
    return showPending.level;
}

void x1_cardShowToumei(int enabled) {
    if (!showRecording) {
        x1_nmlModelSetToumei(enabled);
        return;
    }
    if (enabled)
        showPending.flags |= SHOW_TOUMEI;
}

void x1_cardShowAlpha(u64 alpha) {
    if (!showRecording) {
        x1_nmlModelSetAlpha(alpha);
        return;
    }
    showPending.alpha = alpha;
    showPending.flags |= SHOW_ALPHA;
}

void x1_cardShowTransparency(float transparency) {
    if (!showRecording) {
        x1_nmlModelSetTransparency(transparency);
        return;
    }
    showPending.transparency = transparency;
    showPending.flags |= SHOW_TRANSPARENCY;
}

static void showEntry(void *model, int card) {
    ShowPass *pass = &showPasses[showNow];

    if (model == 0)
        return;
    if (!showRecording) {
        if (card)
            x1_nmlModelEntryCard((NmlModel *)model);
        else
            x1_nmlModelEntry((NmlModel *)model);
        return;
    }
    showPending.model = model;
    showPending.card = card;
    showPending.anchor = x1_frame_anchor();
    showPending.before = -1;
    showPending.mix = 0;
    if (pass->draw_count < SHOW_DRAWS) {
        pass->draws[pass->draw_count++] = showPending;
    } else {
        /* More than the model library enters in a frame: this one is drawn now and the pass
         * cannot be drawn again whole. */
        pass->complete = 0;
        showDraw(&showPending, 0, 1.0f);
    }
    /* The model library clears the state set for a model once it is entered. */
    memset(&showPending, 0, sizeof(showPending));
}

void x1_cardShowEntry(void *model) {
    showEntry(model, 0);
}

void x1_cardShowEntryCard(void *model) {
    showEntry(model, 1);
}

/* The bytes of a print up to and with its end: a control code takes the operands that follow it,
 * which may hold zero bytes. */
static int showTextBytes(const char *text) {
    const char *p = text;

    while (*p != 0) {
        int code = (unsigned char)*p;

        if (code < 32)
            p += x1_xglFontGetSPcodeSize(code, (const unsigned char *)p);
        p++;
    }
    return (int)(p - text) + 1;
}

void x1_cardShowFontPrint(int x, int y, int color, const char *text) {
    x1_xglFontPrint(x, y, color, text);
    if (showRecording && text != 0) {
        ShowPass *pass = &showPasses[showNow];
        int bytes = showTextBytes(text);

        if (pass->print_count < SHOW_PRINTS && pass->text_used + bytes <= SHOW_TEXT_BYTES) {
            ShowPrint *print = &pass->prints[pass->print_count++];

            print->x = x;
            print->y = y;
            print->color = color;
            print->anchor = x1_frame_anchor();
            print->offset = pass->text_used;
            memcpy(&pass->text[pass->text_used], text, (size_t)bytes);
            pass->text_used += bytes;
        } else {
            pass->complete = 0;
        }
    }
}

void x1_cardShowAmbient(void *light, const void *intensity) {
    /* The light's first quadword is its ambient intensity (x1_xglLightIntensityAmbient). */
    memcpy(light, intensity, 4 * sizeof(float));
    if (showRecording) {
        ShowPass *pass = &showPasses[showNow];

        pass->ambient_light = light;
        memcpy(pass->ambient, intensity, sizeof(pass->ambient));
    }
}

void x1_cardShowFade(float red, float green, float blue, float alpha) {
    if (!showRecording) {
        x1_xglRenderGlobalFadeSet(red, green, blue, alpha);
        return;
    }
    {
        ShowPass *pass = &showPasses[showNow];

        pass->fade[0] = red;
        pass->fade[1] = green;
        pass->fade[2] = blue;
        pass->fade[3] = alpha;
        pass->fade_set = 1;
    }
}
