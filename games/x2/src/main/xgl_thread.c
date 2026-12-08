#include "common.h"
#include "shared.h"
#include "main/xgl_thread.h"
#include "main/xgl_render.h"
#include "main/xgl_studio.h"
#include "main/xgl_cd.h"
#include "main/cfePlugIn.h"
#include "main/m_se_obj.h"
#include "main/step_loop.h"
#include "x2_step_audit.h"
#include "zohar/zrt.h"
#include "x2_battle_pilot.h"

/* The display fields of a logic frame at the step service's logic rate (the module's
 * fields_per_frame). A loop whose frames last otherwise (a phase of the title at three fields, the
 * 60 Hz mode at one) tells the service the length of its logic frames (x2_xglStepRound). */
#define STEP_FIELDS_PER_LOGIC_FRAME 2

ZstepPiece x2_Step = {1.0f, 1};
int x2_StepDrawTick = 1;
float x2_StepPhase = 0.0f;
float x2_StepFrameDt = 1.0f;
float x2_StepReached = 1.0f;
float x2_StepShown = 1.0f;
int x2_StepDrawRun = 0;

/* The last frame boundary ended a whole logic frame: the loop draws its logic frames whole, and the
 * pictures between two of them show the last one again (x2_xglSleep). */
static int sWholeLoop = 1;
/* The loop of the frame decided last, and of the one the render step hands over, drew whole logic
 * frames (x2_xglStepHandedWhole). */
static int sRoundWhole = 1, sHandedWhole = 1;
/* The frame of this round, decided at the program's turn. */
static ZstepPiece sPieces[2] = {{1.0f, 1}, {0.0f, 0}};
static int sPieceCount = 1;
/* The frame decided last, and the one decided before it: the render step hands that one over
 * in the round of the last. */
static ZstepSpan sSpan = {1, 1, 1}, sHandedSpan = {1, 1, 1};
static unsigned int sElapsedMillionths = 0;
/* The time that late frames of a fixed rate lasted beyond their share, in millionths of a logic
 * frame, which the next frames take on top of theirs (x2_xglStepLate). */
static unsigned int sLateMillionths = 0;
/* The logic frame of the picture that the render step draws (x2_xglStepPictureLogicFrame). */
static uint64_t sPictureLogic = 0;

/*
 * The frame boundary. A loop of the game ends each pass with it: finish this frame and wait
 * for the next. The game has no threads of its own. The three jobs that were threads in the
 * engine's earlier form are three calls: the render step, which also reads the pads, one
 * tick of the file service and the update of the cameras.
 *
 * In the port the whole game runs on one cooperative thread. Before the render step the
 * program gets its turn (window events, the input of the frame, the debug panels, and the
 * length of the next frame, x2_xglStepRound), so the pads that the render step reads are those
 * of this moment. The pads, the file service and the cameras keep the pace of logic frames: a
 * frame that holds no start of a logic frame leaves them as they are.
 */
static void frameBoundary(void) {
    /* The program's turn begins the next frame, which may count the next logic frame: the picture
     * of this one belongs to the logic frame of the piece advanced last. */
    x2_xglStepPictureBegin();
    zrt_coop_yield();
    /* The event scene's values of the picture that the render step reads, and the logic frame's
     * values back after it (cfePlugIn.c). */
    x2_cfeStepShowRender();
    x2_xglRenderFrame();
    x2_cfeStepShowTake();
    x2_MSeObjShowTake();
    /* The logic frame's values of a screen that advances by pieces, after the picture's draws
     * (step_loop.c). */
    x2_StepShownTake();
    x2_StepShown = 1.0f;
    /* The game's code sees the logic frame's cameras again (x2_xglStudioStepShow). */
    x2_xglStudioStepRestore();
    if (x2_xglStepRoundTick()) {
        /* PORT: the battle pilot (pilot=1) writes its buttons after the pads were read. */
        x2_battle_pilot_pad();
        x2_xglCdControlThread();
        x2_xglStudioUpdate();
    }
}

void x2_xglStepLoopWhole(int whole) {
    sWholeLoop = whole;
}

/* The step state of a boundary between two whole logic frames. */
static void stepWhole(void) {
    x2_Step.dt = 1.0f;
    x2_Step.tick = 1;
    x2_StepDrawTick = 1;
    x2_StepPhase = 0.0f;
    x2_StepFrameDt = 1.0f;
    x2_StepReached = 1.0f;
}

void x2_xglSleep(void) {
    x2_StepLoopWhole();
    x2_xglStepLoopWhole(1);
    stepWhole();
    frameBoundary();
    /* PORT: at a frame rate above the loop's, the frames up to the one that holds the next logic
     * frame's start show the picture of this logic frame again (x2_xglRenderRepeat): the loop's
     * logic and its pictures keep the original's pace, and the display gets the pictures of the
     * frame rate. */
    while (!x2_xglStepRoundTick()) {
        ZstepPiece pieces[2];

        x2_xglStepPieces(pieces);
        x2_xglRenderRepeat = 1;
        frameBoundary();
    }
    stepWhole();
}

void x2_xglSleepFrame(void) {
    x2_xglStepLoopWhole(0);
    frameBoundary();
    /* Until the loop takes its pieces, code runs as on a logic frame boundary. */
    x2_Step.dt = 1.0f;
    x2_Step.tick = 1;
    x2_StepDrawTick = 1;
}

int x2_xglStepFinishPiece(void) {
    ZstepPiece pieces[2];
    const int count = x2_xglStepPieces(pieces);

    if (pieces[count - 1].tick) {
        return -1;
    }
    x2_Step = pieces[count - 1];
    if (x2_step_freeze()) {
        x2_Step.dt = 0.0f;
        x2_StepFrameDt = 0.0f;
        x2_StepReached = 1.0f;
        x2_StepShown = 1.0f;
        return zstep_next_ticks();
    }
    x2_StepPhase += pieces[0].dt;
    x2_StepReached += x2_Step.dt;
    /* The picture before the one that holds the next logic frame's start shows all of it. */
    if (x2_StepReached >= 1.0f || zstep_next_ticks()) {
        x2_StepReached = 1.0f;
    }
    x2_StepShown = x2_StepReached;
    return x2_StepReached >= 1.0f;
}

void x2_xglSleepFinish(void (*drawAgain)(void)) {
    const int done = x2_step_freeze() ? zstep_next_ticks() : x2_StepReached >= 1.0f;

    if (sWholeLoop || !zstep_active() || x2_StepDrawRun || done || drawAgain == 0) {
        x2_xglSleep();
        return;
    }
    /* The frame drawn so far is the picture at the part that its piece reaches. */
    x2_xglSleepFrame();
    x2_xglStepFinishRest(drawAgain);
}

void x2_xglStepFinishRest(void (*drawAgain)(void)) {
    const int done = x2_step_freeze() ? x2_xglStepRoundTick() : x2_StepReached >= 1.0f;

    if (sWholeLoop || !zstep_active() || x2_StepDrawRun || done || drawAgain == 0) {
        return;
    }
    for (;;) {
        const int step = x2_xglStepFinishPiece();

        if (step < 0) {
            /* A frame that came late holds the start of the next logic frame: it ends the logic
             * frame whole, as at the original rate. */
            x2_xglSleep();
            return;
        }
        x2_StepDrawRun = 1;
        drawAgain();
        if (step > 0) {
            break;
        }
        x2_xglSleepFrame();
        x2_StepDrawRun = 0;
    }
    /* The last picture is handed over and the loop of whole logic frames begins with the next frame. */
    x2_xglStepLoopWhole(1);
    frameBoundary();
    x2_StepDrawRun = 0;
    x2_Step.dt = 1.0f;
    x2_Step.tick = 1;
    x2_StepDrawTick = 1;
    x2_StepPhase = 0.0f;
    x2_StepFrameDt = 1.0f;
    x2_StepReached = 1.0f;
}

void x2_xglStepElapsed(unsigned int millionths) {
    sElapsedMillionths = millionths;
}

void x2_xglStepLate(unsigned int millionths) {
    /* More than a logic frame behind, the game slows down rather than catch up all at once. */
    sLateMillionths = sLateMillionths + millionths > 1000000u ? 1000000u : sLateMillionths + millionths;
}

ZstepSpan x2_xglStepHandedSpan(void) {
    return sHandedSpan;
}

int x2_xglStepHandedWhole(void) {
    return sHandedWhole;
}

int x2_xglStepLoopFields(void) {
    if (x2_pxyTickScaleDouble == 1)
        return 1;
    return x2_xglRenderVSyncInterval > 0 ? x2_xglRenderVSyncInterval : 1;
}

void x2_xglStepRound(void) {
    const unsigned int elapsed_millionths = sElapsedMillionths;
    const int fields = x2_xglStepLoopFields();

    sHandedSpan = sSpan;
    sHandedWhole = sRoundWhole;
    sRoundWhole = sWholeLoop;
    /* A logic frame of the loop lasts its fields: three in a phase of the title, one in the 60 Hz
     * mode and in a movie, whose frames keep the movie's own rate and, as every loop's, show the
     * pictures of the frame rate (x2_xglSleep shows each again up to the next one's start). */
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

int x2_xglStepRoundTick(void) {
    return sPieces[sPieceCount - 1].tick;
}

void x2_xglStepPictureBegin(void) {
    sPictureLogic = x2_xglStepLogicFrame();
}

uint64_t x2_xglStepPictureLogicFrame(void) {
    return sPictureLogic;
}

uint64_t x2_xglStepLogicFrame(void) {
    /* The logic frames are counted when a frame begins: a piece without a tick in a frame that
     * holds a tick comes before that tick, in the logic frame before it. */
    if (!x2_Step.tick && x2_StepDrawTick)
        return zstep_ticks() - 1;
    return zstep_ticks();
}

int x2_xglStepPieces(ZstepPiece pieces[2]) {
    int i;

    x2_StepFrameDt = 0.0f;
    for (i = 0; i < sPieceCount; i++) {
        pieces[i] = sPieces[i];
        x2_StepFrameDt += sPieces[i].dt;
    }
    if (sPieceCount == 1 && sPieces[0].dt == 1.0f)
        x2_StepFrameDt = 1.0f;
    x2_StepDrawTick = sPieces[sPieceCount - 1].tick;
    return sPieceCount;
}
