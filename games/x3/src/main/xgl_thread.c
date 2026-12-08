/*
 * The frame boundary and the step layer.
 *
 * Port: the original's frame boundary xglSleep (control_entry.c) was three calls: the render step,
 * one tick of the disc service and the update of the cameras. The port gives the program its turn
 * before the render step, and cuts the frames of the chosen frame rate into pieces of a logic frame
 * (zohar/zstep.h): a loop that ends its logic frame with x3_xglSleep shows it whole and the frames
 * up to the next logic frame show its picture again, a loop that knows the pieces advances by them
 * (x3_xglSleepFrame, main/step_loop.h). The same layer as Episode II's
 * (docs/x2/start-up-and-code-overlays.md).
 */
#include "common.h"
#include "shared.h"
#include "main/xgl_thread.h"
#include "main/xgl_render.h"
#include "main/xgl_studio.h"
#include "main/xenoActor.h"
#include "main/elevator.h"
#include "main/rg_dispmodel.h"
#include "main/step_loop.h"
#include "x3_step_audit.h"
#include "zohar/zrt.h"

/* The disc service (xgl_cd.c). */
void x3_xglCdControlThread(void);

/* The display fields of a logic frame at the step service's logic rate (the module's
 * fields_per_frame). A loop whose frames last otherwise (the menus and the movies at one field, the
 * event viewer's four-field mode) tells the service the length of its logic frames (x3_xglStepRound). */
#define STEP_FIELDS_PER_LOGIC_FRAME 2

ZstepPiece x3_Step = {1.0f, 1};
int x3_StepDrawTick = 1;
float x3_StepPhase = 0.0f;
float x3_StepFrameDt = 1.0f;
float x3_StepReached = 1.0f;
float x3_StepShown = 1.0f;
int x3_StepDrawRun = 0;

/* The last frame boundary ended a whole logic frame: the loop draws its logic frames whole, and the
 * pictures between two of them show the last one again (x3_xglSleep). */
static int sWholeLoop = 1;
/* The loop of the frame decided last, and of the one the render step hands over, drew whole logic
 * frames (x3_xglStepHandedWhole). */
static int sRoundWhole = 1, sHandedWhole = 1;
/* The frame of this round, decided at the program's turn. */
static ZstepPiece sPieces[2] = {{1.0f, 1}, {0.0f, 0}};
static int sPieceCount = 1;
/* The frame decided last, and the one decided before it: the render step hands that one over
 * in the round of the last. */
static ZstepSpan sSpan = {1, 1, 1}, sHandedSpan = {1, 1, 1};
static unsigned int sElapsedMillionths = 0;
/* The time that late frames of a fixed rate lasted beyond their share, in millionths of a logic
 * frame, which the next frames take on top of theirs (x3_xglStepLate). */
static unsigned int sLateMillionths = 0;
/* The logic frame of the picture that the render step draws (x3_xglStepPictureLogicFrame). */
static uint64_t sPictureLogic = 0;

/*
 * The frame boundary. A loop of the game ends each pass with it: finish this frame and wait
 * for the next. The game has no threads of its own. The three jobs that were threads in the
 * engine's earlier form are three calls: the render step, which also reads the pads, one
 * tick of the file service and the update of the cameras.
 *
 * In the port the whole game runs on one cooperative thread. Before the render step the
 * program gets its turn (window events, the input of the frame, the debug panels, and the
 * length of the next frame, x3_xglStepRound), so the pads that the render step reads are those
 * of this moment. The pads, the file service and the cameras keep the pace of logic frames: a
 * frame that holds no start of a logic frame leaves them as they are.
 *
 * The values that systems show between two logic frames are given back to the logic frame after
 * the render step: those of the screens that advance by pieces here (step_loop.c). The systems of
 * the field, the event scenes and the cameras add theirs here when they advance by pieces.
 */
static void frameBoundary(void) {
    /* The program's turn begins the next frame, which may count the next logic frame: the picture
     * of this one belongs to the logic frame of the piece advanced last. */
    x3_xglStepPictureBegin();
    zrt_coop_yield();
    x3_xglRenderFrame();
    /* The logic frame's values of a screen that advances by pieces, after the picture's draws
     * (step_loop.c). */
    x3_StepShownTake();
    x3_StepShown = 1.0f;
    /* The game's code sees the logic frame's cameras and actors again (x3_xglStudioStepShow,
     * x3_XenoActorDrawMotion). */
    x3_xglStudioStepRestore();
    x3_XenoActorStepRestore();
    x3_elevatorStepRestore();
    x3_mapUnitPartsStepRestore();
    if (x3_xglStepRoundTick()) {
        x3_xglCdControlThread();
        x3_xglStudioUpdate();
    }
}

void x3_xglStepLoopWhole(int whole) {
    sWholeLoop = whole;
}

/* The step state of a boundary between two whole logic frames. */
static void stepWhole(void) {
    x3_Step.dt = 1.0f;
    x3_Step.tick = 1;
    x3_StepDrawTick = 1;
    x3_StepPhase = 0.0f;
    x3_StepFrameDt = 1.0f;
    x3_StepReached = 1.0f;
}

void x3_xglSleep(void) {
    x3_StepLoopWhole();
    x3_xglStepLoopWhole(1);
    stepWhole();
    frameBoundary();
    /* PORT: at a frame rate above the loop's, the frames up to the one that holds the next logic
     * frame's start show the picture of this logic frame again (x3_xglRenderRepeat): the loop's
     * logic and its pictures keep the original's pace, and the display gets the pictures of the
     * frame rate. */
    while (!x3_xglStepRoundTick()) {
        ZstepPiece pieces[2];

        x3_xglStepPieces(pieces);
        x3_xglRenderRepeat = 1;
        frameBoundary();
    }
    stepWhole();
}

void x3_xglSleepFrame(void) {
    x3_xglStepLoopWhole(0);
    frameBoundary();
    /* Until the loop takes its pieces, code runs as on a logic frame boundary. */
    x3_Step.dt = 1.0f;
    x3_Step.tick = 1;
    x3_StepDrawTick = 1;
}

int x3_xglStepFinishPiece(void) {
    ZstepPiece pieces[2];
    const int count = x3_xglStepPieces(pieces);

    if (pieces[count - 1].tick) {
        return -1;
    }
    x3_Step = pieces[count - 1];
    if (x3_step_freeze()) {
        x3_Step.dt = 0.0f;
        x3_StepFrameDt = 0.0f;
        x3_StepReached = 1.0f;
        x3_StepShown = 1.0f;
        return zstep_next_ticks();
    }
    x3_StepPhase += pieces[0].dt;
    x3_StepReached += x3_Step.dt;
    /* The picture before the one that holds the next logic frame's start shows all of it. */
    if (x3_StepReached >= 1.0f || zstep_next_ticks()) {
        x3_StepReached = 1.0f;
    }
    x3_StepShown = x3_StepReached;
    return x3_StepReached >= 1.0f;
}

void x3_xglSleepFinish(void (*drawAgain)(void)) {
    if (sWholeLoop || !zstep_active() || x3_StepDrawRun ||
        (x3_step_freeze() ? zstep_next_ticks() : x3_StepReached >= 1.0f) || drawAgain == 0) {
        x3_xglSleep();
        return;
    }
    /* The frame drawn so far is the picture at the part that its piece reaches. */
    x3_xglSleepFrame();
    x3_xglStepFinishRest(drawAgain);
}

void x3_xglStepFinishRest(void (*drawAgain)(void)) {
    if (sWholeLoop || !zstep_active() || x3_StepDrawRun ||
        (x3_step_freeze() ? x3_xglStepRoundTick() : x3_StepReached >= 1.0f) || drawAgain == 0) {
        return;
    }
    for (;;) {
        const int step = x3_xglStepFinishPiece();

        if (step < 0) {
            /* A frame that came late holds the start of the next logic frame: it ends the logic
             * frame whole, as at the original rate. */
            x3_xglSleep();
            return;
        }
        x3_StepDrawRun = 1;
        drawAgain();
        if (step > 0) {
            break;
        }
        x3_xglSleepFrame();
        x3_StepDrawRun = 0;
    }
    /* The last picture is handed over and the loop of whole logic frames begins with the next frame. */
    x3_xglStepLoopWhole(1);
    frameBoundary();
    x3_StepDrawRun = 0;
    x3_Step.dt = 1.0f;
    x3_Step.tick = 1;
    x3_StepDrawTick = 1;
    x3_StepPhase = 0.0f;
    x3_StepFrameDt = 1.0f;
    x3_StepReached = 1.0f;
}

void x3_xglStepElapsed(unsigned int millionths) {
    sElapsedMillionths = millionths;
}

void x3_xglStepLate(unsigned int millionths) {
    /* More than a logic frame behind, the game slows down rather than catch up all at once. */
    sLateMillionths = sLateMillionths + millionths > 1000000u ? 1000000u : sLateMillionths + millionths;
}

ZstepSpan x3_xglStepHandedSpan(void) {
    return sHandedSpan;
}

int x3_xglStepHandedWhole(void) {
    return sHandedWhole;
}

int x3_xglStepLoopFields(void) {
    return x3_gVsyncsPerFrame > 0 ? x3_gVsyncsPerFrame : 1;
}

void x3_xglStepRound(void) {
    const unsigned int elapsed_millionths = sElapsedMillionths;
    const int fields = x3_xglStepLoopFields();

    sHandedSpan = sSpan;
    sHandedWhole = sRoundWhole;
    sRoundWhole = sWholeLoop;
    /* A logic frame of the loop lasts its fields: one in the menus and in a movie, whose frames keep
     * the movie's own rate and, as every loop's, show the pictures of the frame rate (x3_xglSleep
     * shows each again up to the next one's start). */
    zstep_set_logic_length((unsigned int)fields, STEP_FIELDS_PER_LOGIC_FRAME);
    if (!zstep_active()) {
        zstep_frame_whole();
        sPieces[0].dt = 1.0f;
        sPieces[0].tick = 1;
        sPieceCount = 1;
        sElapsedMillionths = 0;
        sLateMillionths = 0;
    } else if (zstep_measured()) {
        /* A rate that nothing fixes: the frame lasts what the one before it took. */
        sPieceCount = zstep_frame_begin_measured(elapsed_millionths, sPieces);
        sElapsedMillionths = 0;
    } else if (sLateMillionths != 0) {
        /* Frames of a fixed rate that came late: the next frames take the time they lost on top of
         * their share, so that the game keeps pace with the clock and with the sound. */
        const unsigned int share = zstep_frame_millionths();
        const unsigned int length = share + sLateMillionths > 1000000u ? 1000000u : share + sLateMillionths;

        sLateMillionths -= length - share;
        sPieceCount = zstep_frame_begin_measured(length, sPieces);
    } else {
        sPieceCount = zstep_frame_begin(sPieces);
    }
    sSpan = zstep_frame_span();
}

int x3_xglStepRoundTick(void) {
    return sPieces[sPieceCount - 1].tick;
}

void x3_xglStepPictureBegin(void) {
    sPictureLogic = x3_xglStepLogicFrame();
}

uint64_t x3_xglStepPictureLogicFrame(void) {
    return sPictureLogic;
}

uint64_t x3_xglStepLogicFrame(void) {
    /* The logic frames are counted when a frame begins: a piece without a tick in a frame that
     * holds a tick comes before that tick, in the logic frame before it. */
    if (!x3_Step.tick && x3_StepDrawTick)
        return zstep_ticks() - 1;
    return zstep_ticks();
}

int x3_xglStepPieces(ZstepPiece pieces[2]) {
    int i;

    x3_StepFrameDt = 0.0f;
    for (i = 0; i < sPieceCount; i++) {
        pieces[i] = sPieces[i];
        x3_StepFrameDt += sPieces[i].dt;
    }
    if (sPieceCount == 1 && sPieces[0].dt == 1.0f)
        x3_StepFrameDt = 1.0f;
    x3_StepDrawTick = sPieces[sPieceCount - 1].tick;
    return sPieceCount;
}

int x3_xglStepFrameBegin(void) {
    ZstepPiece pieces[2];
    const int count = x3_xglStepPieces(pieces);

    if (!pieces[count - 1].tick) {
        x3_Step = pieces[count - 1];
        /* The developer's check X3_STEP_FREEZE: no time goes by on a frame without a logic frame. */
        if (x3_step_freeze()) {
            x3_Step.dt = 0.0f;
            x3_StepFrameDt = 0.0f;
            return 0;
        }
        x3_StepPhase += pieces[0].dt;
        x3_StepReached += x3_Step.dt;
        return 0;
    }
    x3_Step.dt = 1.0f;
    x3_Step.tick = 1;
    x3_StepPhase = 0.0f;
    /* The picture of this frame shows the part of the logic frame that its piece reaches. With the
     * developer's check X3_STEP_FREEZE the piece takes the whole logic frame. */
    x3_StepReached = x3_step_freeze() ? 1.0f : pieces[count - 1].dt;
    return 1;
}
