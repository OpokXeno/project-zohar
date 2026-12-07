/* Loops of the control thread that advance by the pieces of a frame. See main/step_loop.h. */
#include "main/act_1.h"
#include "main/act_2.h"
#include "main/step_loop.h"
#include "main/xgl_render.h"
#include "zohar/zstep.h"

#include <string.h>

#define STEP_PAD_PORTS 2

/* The picture has reached the end of the logic frame once the part left is below this: the
 * sums of the pieces' lengths are floats. */
#define STEP_REACHED_END 0.9999f

extern XglPadRecord x1_PadData[STEP_PAD_PORTS];

XglPadRecord *x1_StepPad(int port) {
    return zstep_active() ? &x1_PadFrame[port] : &x1_PadData[port];
}

void x1_StepPadTaken(int port, unsigned int pressed, unsigned int direction_pressed) {
    if (zstep_active() && (pressed | direction_pressed) != 0) {
        x1_xglPadFrameTaken(port, pressed, direction_pressed);
    }
}

void x1_StepFrameBegin(X1StepFrame *frame) {
    ZstepPiece pieces[2];
    int count = x1_xglStepPieces(pieces);
    const ZstepPiece *last = &pieces[count - 1];

    frame->tick = last->tick;
    if (last->tick) {
        frame->reached = last->dt;
    } else {
        frame->reached += last->dt;
    }
    if (frame->reached > STEP_REACHED_END) {
        frame->reached = 1.0f;
    }
    x1_Step = *last;
    x1_StepPhase = frame->reached;
}

void x1_StepFrameEnd(X1StepFrame *frame) {
    (void)frame;
    if (zstep_active()) {
        x1_xglSleepFrame();
    } else {
        x1_xglSleep();
    }
}

int x1_StepBetween(int from, int to, float reached) {
    float value;

    if (reached >= 1.0f || from == to) {
        return to;
    }
    value = (float)from + (float)(to - from) * reached;
    return value < 0.0f ? -(int)(0.5f - value) : (int)(value + 0.5f);
}

float x1_StepBetweenF(float from, float to, float reached) {
    if (reached >= 1.0f) {
        return to;
    }
    return from + (to - from) * reached;
}

/* The edges of this frame's frame pads, added to those since the last pass. The frame pads
 * give every press once: the game's own records are told to leave them out. */
static void passGather(X1StepPass *pass) {
    int port;

    for (port = 0; port < STEP_PAD_PORTS; port++) {
        const XglPadRecord *frame = &x1_PadFrame[port];

        pass->pressed[port] |= frame->pressed;
        pass->repeated[port] |= frame->repeated;
        pass->released[port] |= frame->released;
        pass->direction_pressed[port] |= frame->direction_pressed;
        pass->direction_repeated[port] |= frame->direction_repeated;
        pass->direction_released[port] |= frame->direction_released;
        x1_xglPadFrameTaken(port, 0xffff, 0xffff);
    }
}

static int passPressed(const X1StepPass *pass) {
    int port;

    for (port = 0; port < STEP_PAD_PORTS; port++) {
        if ((pass->pressed[port] | pass->direction_pressed[port]) != 0) {
            return 1;
        }
    }
    return 0;
}

/* The game's records take the buttons as they are held now and the edges gathered since the
 * last pass, for the pass's code, whichever view of the record it reads. */
static void passPads(X1StepPass *pass) {
    int port;

    for (port = 0; port < STEP_PAD_PORTS; port++) {
        XglPadRecord *game = &x1_PadData[port];
        const XglPadRecord *frame = &x1_PadFrame[port];

        game->buttons = frame->buttons;
        game->directions = frame->directions;
        memcpy(game->position, frame->position, sizeof(game->position));
        game->horizontal_pressure = frame->horizontal_pressure;
        game->vertical_pressure = frame->vertical_pressure;
        memcpy(game->pressure, frame->pressure, sizeof(game->pressure));
        game->pressed = pass->pressed[port];
        game->repeated = pass->repeated[port];
        game->released = pass->released[port];
        game->direction_pressed = pass->direction_pressed[port];
        game->direction_repeated = pass->direction_repeated[port];
        game->direction_released = pass->direction_released[port];
    }
}

static void passClear(X1StepPass *pass) {
    memset(pass->pressed, 0, sizeof(pass->pressed));
    memset(pass->repeated, 0, sizeof(pass->repeated));
    memset(pass->released, 0, sizeof(pass->released));
    memset(pass->direction_pressed, 0, sizeof(pass->direction_pressed));
    memset(pass->direction_repeated, 0, sizeof(pass->direction_repeated));
    memset(pass->direction_released, 0, sizeof(pass->direction_released));
}

/*
 * Drawing between passes.
 *
 * A loop of passes whose page can draw without running its logic (x1_StepPassDrawable) draws
 * on every frame: the pass draws in the frame it runs, and a frame without a pass runs the
 * page's code once more with x1_StepDrawRun set, in which it changes no state and only draws.
 * What a pass moves by a step is drawn x1_StepDrawReached of the way from its value before the
 * pass to its value after: the shorts that the slides move go through x1_StepShownMove, which
 * writes the value shown into the field. The next pass gives every such field its own value
 * back before it runs.
 */
int x1_StepDrawRun = 0;
float x1_StepDrawReached = 1.0f;
float x1_StepDrawDt = 0.0f;

#define STEP_SHOWN_MAX 256

typedef struct StepShown {
    short *field;
    short from;
    short to;
    short shown;
} StepShown;

static StepShown stepShown[STEP_SHOWN_MAX];
static int stepShownCount;

/* Gives the fields that the last pass moved the values the pass left them, where a draw
 * changed them, and forgets them: the pass that comes records them again. */
static void stepShownRestore(void) {
    int i;

    for (i = 0; i < stepShownCount; i++) {
        if (*stepShown[i].field == stepShown[i].shown) {
            *stepShown[i].field = stepShown[i].to;
        }
    }
    stepShownCount = 0;
}

static StepShown *stepShownFind(const short *field) {
    int i;

    for (i = 0; i < stepShownCount; i++) {
        if (stepShown[i].field == field) {
            return &stepShown[i];
        }
    }
    return 0;
}

short x1_StepShownLogical(short *field) {
    StepShown *record;

    if (x1_StepDrawRun || x1_StepDrawReached >= 1.0f) {
        return *field;
    }
    record = stepShownFind(field);
    if (record != 0 && *field == record->shown) {
        *field = record->to;
    }
    return *field;
}

short x1_StepShownMove(short *field, short from, short to) {
    StepShown *record;

    if (x1_StepDrawReached >= 1.0f) {
        *field = to;
        return to;
    }
    record = stepShownFind(field);
    if (record == 0) {
        if (stepShownCount >= STEP_SHOWN_MAX) {
            *field = to;
            return to;
        }
        record = &stepShown[stepShownCount++];
        record->field = field;
        record->from = from;
    }
    record->to = to;
    record->shown = (short)x1_StepBetween(record->from, to, x1_StepDrawReached);
    *field = record->shown;
    return record->shown;
}

int x1_StepShownAgain(short *field) {
    StepShown *record = stepShownFind(field);

    if (record == 0 || (*field != record->shown && *field != record->to)) {
        return 0;
    }
    record->shown = (short)x1_StepBetween(record->from, record->to, x1_StepDrawReached);
    *field = record->shown;
    return 1;
}

int x1_StepPassBegin(X1StepPass *pass) {
    ZstepPiece pieces[2];
    int count = x1_xglStepPieces(pieces);
    int run;

    pass->frame_tick = pieces[count - 1].tick;
    pass->frame_dt = x1_StepFrameDt;
    pass->piece_dt = pieces[count - 1].dt;
    pass->drawn = 0;
    pass->frames = zstep_frames();
    if (!zstep_active()) {
        /* Every frame is a logic frame and the game's records are the pads. */
        pass->owed = 0;
        passClear(pass);
        run = 1;
    } else {
        passGather(pass);
        if (pass->frame_tick) {
            pass->owed++;
        }
        if (pass->owed >= 1) {
            pass->owed--;
            run = 1;
        } else if (pass->owed == 0 && passPressed(pass)) {
            /* The pass of the next logic frame, run now for the press. */
            pass->owed = -1;
            run = 1;
        } else {
            run = 0;
        }
        if (run) {
            passPads(pass);
            passClear(pass);
        }
    }
    if (run && zstep_active()) {
        /* A pass is a logic frame of the actors that it updates: their poses of the frames
         * after it are produced from this pass's motion. */
        x1_ACT_stepLogicFrame();
    }
    if (run) {
        /* What draws changed since the last pass takes its own value again. */
        stepShownRestore();
        /* The pass is one whole logic frame for the code it runs. */
        x1_xglRenderRepeat = 0;
        x1_Step.dt = 1.0f;
        x1_Step.tick = 1;
        x1_StepPhase = 0.0f;
        x1_StepSince = 1.0f;
        x1_StepFrameDt = 1.0f;
        x1_StepDrawTick = 1;
        x1_StepDrawDt = 0.0f;
    }
    pass->ran = run;
    return run;
}

void x1_StepPassEnd(X1StepPass *pass) {
    if (!zstep_active()) {
        x1_xglRenderRepeat = 0;
        x1_xglSleep();
        return;
    }
    if (zstep_frames() != pass->frames) {
        /* The pass slept whole logic frames of its own: the frame it ends is a whole one. */
        x1_StepDrawTick = 1;
        x1_StepFrameDt = 1.0f;
    } else {
        /* The render step counts the logic frames of the frame, not the pass. */
        x1_StepDrawTick = pass->frame_tick;
        x1_StepFrameDt = pass->frame_dt;
    }
    /* A frame without a pass and without a draw run drew nothing: the picture before is shown
     * again. */
    x1_xglRenderRepeat = !pass->ran && !pass->drawn;
    x1_StepDrawRun = 0;
    x1_StepDrawDt = 0.0f;
    x1_xglSleepFrame();
}

int x1_StepPassDrawable(X1StepPass *pass, int drawable) {
    if (!zstep_active() || !drawable) {
        pass->reached = 1.0f;
        pass->drawable = 0;
        x1_StepDrawDt = 0.0f;
    } else {
        if (pass->ran) {
            /* A pass at the start of a logic frame has the part of the frame after it behind
             * it, a pass run ahead for a press the whole frame. */
            pass->reached = pass->frame_tick ? pass->piece_dt : pass->frame_dt;
        } else {
            pass->reached += pass->frame_dt;
        }
        if (pass->reached > STEP_REACHED_END) {
            pass->reached = 1.0f;
        }
        pass->drawable = 1;
        x1_StepDrawDt = pass->frame_dt;
    }
    x1_StepDrawReached = pass->reached;
    if (!pass->ran && pass->drawable) {
        pass->drawn = 1;
        x1_StepDrawRun = 1;
    }
    return pass->drawable;
}

void x1_StepPassLeave(X1StepPass *pass) {
    (void)pass;
    x1_StepDrawReached = 1.0f;
    x1_StepDrawDt = 0.0f;
    stepShownRestore();
    x1_StepDrawRun = 0;
    x1_xglRenderRepeat = 0;
}
