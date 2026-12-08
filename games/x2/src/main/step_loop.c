/* Loops of whole screens that advance by the pieces of a frame, and the values they show between two
 * logic frames. See main/step_loop.h. */
#include "common.h"
#include "shared.h"
#include "main/step_loop.h"
#include "main/game_data.h"
#include "main/nml_model_set.h"
#include "main/xgl_thread.h"
#include "main/xgl_tick.h"
#include "main/xgl_cd_arena.h"
#include "main/xgl_font.h"
#include "main/xenoActor.h"
#include "x2_frame.h"
#include "x2_step_audit.h"
#include "zohar/zstep.h"

#include <math.h>
#include <string.h>

/* The picture has reached the end of the logic frame once the part left is below this: the sums of
 * the pieces' lengths are floats. */
#define STEP_REACHED_END 0.9999f

#define STEP_SHOWN_MAX 512
#define STEP_SHOWN_LANES 4

typedef struct StepShownValue {
    void *field;
    unsigned char kind;
    unsigned char lanes;
    /* The value was put in by the picture's draws or by x2_StepShownPut. */
    unsigned char put;
    union {
        int i[STEP_SHOWN_LANES];
        float f[STEP_SHOWN_LANES];
    } from, to, shown;
} StepShownValue;

typedef union StepShownLanes {
    int i[STEP_SHOWN_LANES];
    float f[STEP_SHOWN_LANES];
} StepShownLanes;

static StepShownValue stepShown[STEP_SHOWN_MAX];
static int stepShownCount;
/* A loop of pieces runs (x2_StepLoopFrameBegin up to x2_StepLoopLeave). */
static int stepLoopOn;
/* The shown values are in, and the part of the logic frame they show. */
static int stepShownPutIn;
static float stepShownReached = 1.0f;
static unsigned int stepShownChecks;
/* The frame that the loop began last (zstep_frames), whether a frame has been begun since the last
 * whole-frame reset (survives StepLoopLeave for same-frame handoff), and whether it holds a logic
 * frame's start. */
static unsigned long long stepLoopFrame = ~0ull;
static int stepLoopHasFrame;
static int stepLoopTick;

static int stepShownLanes(int kind) {
    return kind == X2_STEP_SHOWN_TRACK ? 4 : 1;
}

static void stepShownRead(const void *field, int kind, StepShownLanes *out) {
    switch (kind) {
    case X2_STEP_SHOWN_TRACK: {
        const struct FontTrack *track = (const struct FontTrack *)field;

        out->i[0] = track->current_pair.x;
        out->i[1] = track->current_pair.y;
        out->i[2] = track->scaled_pair.x;
        out->i[3] = track->scaled_pair.y;
        break;
    }
    case X2_STEP_SHOWN_INT: out->i[0] = *(const int *)field; break;
    case X2_STEP_SHOWN_SHORT: out->i[0] = *(const short *)field; break;
    case X2_STEP_SHOWN_USHORT: out->i[0] = *(const unsigned short *)field; break;
    case X2_STEP_SHOWN_BYTE:
    case X2_STEP_SHOWN_BYTE_HELD: out->i[0] = *(const unsigned char *)field; break;
    case X2_STEP_SHOWN_FLOAT: out->f[0] = *(const float *)field; break;
    }
}

static void stepShownWrite(void *field, int kind, const StepShownLanes *in) {
    switch (kind) {
    case X2_STEP_SHOWN_TRACK: {
        struct FontTrack *track = (struct FontTrack *)field;

        track->current_pair.x = in->i[0];
        track->current_pair.y = in->i[1];
        track->scaled_pair.x = in->i[2];
        track->scaled_pair.y = in->i[3];
        break;
    }
    case X2_STEP_SHOWN_INT: *(int *)field = in->i[0]; break;
    case X2_STEP_SHOWN_SHORT: *(short *)field = (short)in->i[0]; break;
    case X2_STEP_SHOWN_USHORT: *(unsigned short *)field = (unsigned short)in->i[0]; break;
    case X2_STEP_SHOWN_BYTE:
    case X2_STEP_SHOWN_BYTE_HELD: *(unsigned char *)field = (unsigned char)in->i[0]; break;
    case X2_STEP_SHOWN_FLOAT: *(float *)field = in->f[0]; break;
    }
}

static int stepShownSame(const StepShownLanes *a, const StepShownLanes *b, int kind) {
    int lane;

    for (lane = 0; lane < stepShownLanes(kind); lane++) {
        if (kind == X2_STEP_SHOWN_FLOAT ? a->f[lane] != b->f[lane] : a->i[lane] != b->i[lane]) {
            return 0;
        }
    }
    return 1;
}

/* The field holds the lanes given. */
static int stepShownHolds(const StepShownValue *value, const StepShownLanes *lanes) {
    StepShownLanes now;

    stepShownRead(value->field, value->kind, &now);
    return stepShownSame(&now, lanes, value->kind);
}

int x2_StepShownBetween(int from, int to, float r) {
    float value;

    if (r >= 1.0f || from == to) {
        return to;
    }
    value = (float)from + (float)(to - from) * r;
    return value < 0.0f ? -(int)(0.5f - value) : (int)(value + 0.5f);
}

/* Sets the value shown at the part r and writes it into the field. */
static void stepShownShow(StepShownValue *value, float r) {
    int lane;

    for (lane = 0; lane < value->lanes; lane++) {
        if (value->kind == X2_STEP_SHOWN_FLOAT) {
            value->shown.f[lane] = r >= 1.0f ? value->to.f[lane] : value->from.f[lane] + (value->to.f[lane] - value->from.f[lane]) * r;
        } else if (value->kind == X2_STEP_SHOWN_BYTE_HELD) {
            value->shown.i[lane] = r >= 1.0f ? value->to.i[lane] : value->from.i[lane];
        } else {
            value->shown.i[lane] = x2_StepShownBetween(value->from.i[lane], value->to.i[lane], r);
        }
    }
    stepShownWrite(value->field, value->kind, (const StepShownLanes *)&value->shown);
    value->put = 1;
}

static StepShownValue *stepShownFind(const void *field) {
    int i;

    for (i = 0; i < stepShownCount; i++) {
        if (stepShown[i].field == field) {
            return &stepShown[i];
        }
    }
    return 0;
}

int x2_StepShownNoting(void) {
    return stepLoopOn && zstep_active();
}

int x2_StepShownIn(void) {
    return stepShownPutIn;
}

void x2_StepShownMoved(void *field, int kind, const void *before) {
    StepShownValue *value;
    StepShownLanes now, from;

    if (!x2_StepShownNoting() || x2_StepDrawRun) {
        return;
    }
    stepShownRead(field, kind, &now);
    stepShownRead(before, kind, &from);
    value = stepShownFind(field);
    if (value == 0) {
        if (stepShownSame(&now, &from, kind) || stepShownCount >= STEP_SHOWN_MAX) {
            return;
        }
        value = &stepShown[stepShownCount++];
        value->field = field;
        value->kind = (unsigned char)kind;
        value->lanes = (unsigned char)stepShownLanes(kind);
        value->put = 0;
        memcpy(&value->from, &from, sizeof(from));
    } else if (!stepShownSame(&from, (const StepShownLanes *)&value->to, kind)) {
        /* Other code wrote the value since the last move: it shows from there at once. */
        memcpy(&value->from, &from, sizeof(from));
    }
    memcpy(&value->to, &now, sizeof(now));
    value->put = 0;
    if (stepShownPutIn) {
        stepShownShow(value, stepShownReached);
    }
}

void x2_StepShownLogical(void *field) {
    StepShownValue *value;

    if (!stepShownPutIn || (value = stepShownFind(field)) == 0) {
        return;
    }
    if (value->put && stepShownHolds(value, (const StepShownLanes *)&value->shown)) {
        stepShownWrite(field, value->kind, (const StepShownLanes *)&value->to);
    }
    value->put = 0;
}

void x2_StepShownLogicalRead(const void *field, int kind, void *out) {
    const StepShownValue *value = stepShownPutIn ? stepShownFind(field) : 0;

    if (value != 0 && value->put && stepShownHolds(value, (const StepShownLanes *)&value->shown)) {
        stepShownWrite(out, kind, (const StepShownLanes *)&value->to);
        return;
    }
    {
        StepShownLanes now;

        stepShownRead(field, kind, &now);
        stepShownWrite(out, kind, &now);
    }
}

void x2_StepShownAgain(void *field) {
    StepShownValue *value;

    if (!stepShownPutIn || (value = stepShownFind(field)) == 0) {
        return;
    }
    if (stepShownHolds(value, (const StepShownLanes *)&value->shown) ||
        stepShownHolds(value, (const StepShownLanes *)&value->to)) {
        stepShownShow(value, stepShownReached);
    }
}

void x2_StepShownPut(float r) {
    int i;

    if (!x2_StepShownNoting() || r > STEP_REACHED_END) {
        return;
    }
    stepShownReached = r;
    stepShownPutIn = 1;
    for (i = 0; i < stepShownCount; i++) {
        StepShownValue *value = &stepShown[i];

        value->put = 0;
        if (stepShownHolds(value, (const StepShownLanes *)&value->to)) {
            stepShownShow(value, r);
        }
    }
}

void x2_StepShownTake(void) {
    int i;

    if (!stepShownPutIn) {
        return;
    }
    for (i = 0; i < stepShownCount; i++) {
        StepShownValue *value = &stepShown[i];

        if (value->put && stepShownHolds(value, (const StepShownLanes *)&value->shown)) {
            stepShownWrite(value->field, value->kind, (const StepShownLanes *)&value->to);
        }
        value->put = 0;
    }
    stepShownPutIn = 0;
    stepShownReached = 1.0f;
}

/* The pose check of the shown values (X2_STEP_POSE): at the start of a logic frame every value that the
 * logic frame before moved holds its logic frame's value again, and the last picture showed it there. */
static void stepShownAudit(unsigned long long logic, float reached) {
    int i;

    for (i = 0; i < stepShownCount; i++) {
        const StepShownValue *value = &stepShown[i];
        StepShownLanes now;
        float apart = 0.0f;
        int lane;

        stepShownRead(value->field, value->kind, &now);
        for (lane = 0; lane < value->lanes; lane++) {
            const float at = reached > STEP_REACHED_END ? 1.0f : reached;
            const float shown = value->kind == X2_STEP_SHOWN_FLOAT
                                    ? (at >= 1.0f ? value->to.f[lane]
                                                  : value->from.f[lane] + (value->to.f[lane] - value->from.f[lane]) * at)
                                : value->kind == X2_STEP_SHOWN_BYTE_HELD
                                    ? (float)(at >= 1.0f ? value->to.i[lane] : value->from.i[lane])
                                    : (float)x2_StepShownBetween(value->from.i[lane], value->to.i[lane], at);
            const float logical = value->kind == X2_STEP_SHOWN_FLOAT ? value->to.f[lane] : (float)value->to.i[lane];

            if (fabsf(shown - logical) > apart) {
                apart = fabsf(shown - logical);
            }
        }
        stepShownChecks++;
        x2_step_pose_count(X2_STEP_POSE_MENU, stepShownChecks);
        /* A value that still holds a value put in, which is not its logic frame's, is a value the logic
         * would read in its shown form. */
        if (apart > 0.0f || (value->put && stepShownSame(&now, (const StepShownLanes *)&value->shown, value->kind) &&
                             !stepShownSame(&now, (const StepShownLanes *)&value->to, value->kind))) {
            x2_step_pose_mismatch(X2_STEP_POSE_MENU, i, logic - 1, reached, apart, 0.0f);
        }
    }
}

int x2_StepLoopFrameBegin(void) {
    ZstepPiece pieces[2];
    int count, tick;
    float reached;

    if (!zstep_active()) {
        stepLoopOn = 0;
        stepLoopHasFrame = 0;
        stepShownCount = 0;
        x2_StepReached = 1.0f;
        x2_StepShown = 1.0f;
        return 1;
    }
    /* A loop that follows another in the same frame (the other left it in its logic frame via
     * StepLoopLeave) goes on with the frame as it was begun without double-stepping. */
    if (stepLoopHasFrame && stepLoopFrame == zstep_frames()) {
        stepLoopOn = 1;
        x2_StepShown = x2_StepReached > STEP_REACHED_END ? 1.0f : x2_StepReached;
        return stepLoopTick;
    }
    stepLoopOn = 1;
    stepLoopHasFrame = 1;
    stepLoopFrame = zstep_frames();
    /* The part of the logic frame before that its last picture reached: the frame's first piece
     * still belongs to it when the frame holds two. */
    count = x2_xglStepPieces(pieces);
    reached = x2_StepReached + (count == 2 ? pieces[0].dt : 0.0f);
    tick = x2_GameStepFrameBegin();
    if (tick) {
        if (!x2_step_freeze() && x2_step_pose()) {
            stepShownAudit(x2_xglStepLogicFrame(), reached > STEP_REACHED_END ? 1.0f : reached);
        }
        stepShownCount = 0;
    }
    x2_StepShown = x2_StepReached > STEP_REACHED_END ? 1.0f : x2_StepReached;
    stepLoopTick = tick;
    return tick;
}

void x2_StepLoopFrameEnd(void) {
    /* At the original rate too the loop's frames are of a loop of pieces (the pacing of the run
     * report): each is one whole logic frame, as x2_xglSleep's. */
    if (zstep_active()) {
        x2_pxyFrameSettingsKeep();
    }
    x2_xglSleepFrame();
}

void x2_StepLoopDrawRunBegin(void) {
    x2_StepDrawRun = 1;
    x2_StepShownPut(x2_StepShown);
    x2_pxyFrameSettingsAgain();
}

void x2_StepLoopDrawRunEnd(void) {
    x2_xglSleepFrame();
    x2_StepDrawRun = 0;
}

void x2_StepLoopDrawRun(void (*draw)(void)) {
    x2_StepLoopDrawRunBegin();
    if (draw != 0) {
        x2_xglCallbackQueueAdd(draw);
    }
    x2_XenoActorDrawAgainBegin();
    x2_XenoActorDisp();
    x2_StepLoopDrawRunEnd();
}

void x2_StepLoopShownForPicture(void) {
    if (!x2_StepShownNoting()) {
        return;
    }
    /* The values may be in already (a screen whose own draws ran before, the menu's rings): putting them in
     * twice would leave them unknown to the frame's end, which gives the logic frame's values back. */
    if (!x2_StepShownIn()) {
        x2_StepShownPut(x2_StepShown);
    }
}

void x2_StepLoopWhole(void) {
    stepLoopHasFrame = 0;
    if (stepLoopOn) {
        x2_StepLoopLeave();
    }
}

void x2_StepLoopFinish(void (*drawAgain)(void)) {
    x2_xglStepFinishRest(drawAgain);
    x2_StepLoopLeave();
}

void x2_StepLoopLeave(void) {
    x2_StepShownTake();
    stepShownCount = 0;
    stepLoopOn = 0;
    x2_StepShown = 1.0f;
}
