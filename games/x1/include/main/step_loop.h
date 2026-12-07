#ifndef INCLUDE_MAIN_STEP_LOOP_H
#define INCLUDE_MAIN_STEP_LOOP_H

#include "main/xgl_pad.h"
#include "main/xgl_thread.h"

/*
 * Loops of the control thread outside the field that advance by the pieces of a frame
 * (xgl_thread.h), with their buttons read on every rendered frame.
 *
 * Two forms:
 *
 *   Frames. A loop whose logic and draw are apart runs its logic on the frame that starts a
 *   logic frame, its button handling on every frame, and its draw on every frame. What moves
 *   on the picture is drawn between the values before and after the last logic frame, by the
 *   part of the logic frame that the picture has reached (X1StepFrame.reached, 1 at the
 *   original rate).
 *
 *       X1StepFrame frame = X1_STEP_FRAME_INIT;
 *       for (;;) {
 *           x1_StepFrameBegin(&frame);
 *           if (frame.tick) { logic of a logic frame, buttons included }
 *           else { the buttons alone }
 *           draw, with frame.reached
 *           x1_StepFrameEnd(&frame);
 *       }
 *
 *   Passes. A loop whose pass mixes logic and draw runs its pass whole, once per logic
 *   frame. A press runs the pass of the next logic frame at once, in the frame the press is
 *   made in, and that logic frame then runs no pass of its own: the passes keep the count of
 *   logic frames and the buttons take effect in their frame. A frame without a pass draws
 *   nothing and shows the picture of the last pass again (x1_xglRenderRepeat). During a pass
 *   the game's pad records hold the presses, releases and repeats of the frames since the
 *   pass before, and the step layer reads as in a whole logic frame.
 *
 *       X1StepPass pass = X1_STEP_PASS_INIT;
 *       while (...) {
 *           if (x1_StepPassBegin(&pass)) { the original pass, without its sleep }
 *           x1_StepPassEnd(&pass);
 *       }
 *       x1_StepPassLeave(&pass);
 *
 * At the original rate every frame is one logic frame: the logic runs on every frame, a pass
 * runs on every frame, the pads are the game's own records and every value drawn is the one
 * after the logic frame. The arithmetic and the order of the original are untouched.
 */

/* The pad record that a loop of either form reads: the frame pad of the port while frames can
 * be shorter than a logic frame, else the game's own record, which is then the same. */
XglPadRecord *x1_StepPad(int port);

/* The presses of a frame pad that a loop took on a frame that starts no logic frame: the game's
 * own records leave them out at the next logic frame (x1_xglPadFrameTaken). Nothing at the
 * original rate. */
void x1_StepPadTaken(int port, unsigned int pressed, unsigned int direction_pressed);

typedef struct X1StepFrame {
    int tick;      /* a logic frame starts in this frame */
    float reached; /* the part of the logic frame since the last start that the picture shows */
} X1StepFrame;

#define X1_STEP_FRAME_INIT {1, 1.0f}

/* Begins a rendered frame: takes its pieces, sets tick and reached, and leaves x1_Step on the
 * piece that starts the logic frame (or the frame's only piece). */
void x1_StepFrameBegin(X1StepFrame *frame);
/* Ends it: sleeps until the next frame. */
void x1_StepFrameEnd(X1StepFrame *frame);

/* A value drawn between from (before the last logic frame) and to (after it). to itself once
 * the picture has reached the end of the logic frame, which is always the case at the original
 * rate. */
int x1_StepBetween(int from, int to, float reached);
float x1_StepBetweenF(float from, float to, float reached);

typedef struct X1StepPass {
    int owed;         /* logic frames begun without a pass, -1 when a pass ran ahead */
    int ran;          /* the pass runs in the frame being run */
    int frame_tick;   /* the frame being run starts a logic frame */
    float frame_dt;   /* its length in logic frames */
    float piece_dt;   /* the length of its last piece */
    int drawable;     /* the page draws on the frames without a pass (x1_StepPassDrawable) */
    int drawn;        /* the frame runs a draw run */
    float reached;    /* the part of a logic frame since the last pass that the picture shows */
    unsigned long long frames; /* zstep_frames() when the frame began */
    /* The edges of the frame pads since the last pass. */
    unsigned short pressed[2], repeated[2], released[2];
    unsigned short direction_pressed[2], direction_repeated[2], direction_released[2];
} X1StepPass;

#define X1_STEP_PASS_INIT {0, 1, 1, 1.0f, 1.0f, 0, 0, 1.0f, 0, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}}

/* Begins a rendered frame of a loop of passes. Returns 1 when the pass runs in this frame. */
int x1_StepPassBegin(X1StepPass *pass);
/* Ends the frame: a frame without a pass shows the picture before again. Sleeps. */
void x1_StepPassEnd(X1StepPass *pass);
/* The loop is left: the render step draws again. */
void x1_StepPassLeave(X1StepPass *pass);

/*
 * Drawing between passes. After x1_StepPassBegin the loop says whether its page can draw
 * without its logic (drawable). For a drawable page the pass draws the steps it makes reached
 * of the way (x1_StepDrawReached), and a frame without a pass becomes a draw run: the loop
 * runs the page's code with x1_StepDrawRun set, in which the code changes no state and draws
 * what it drew, with the steps reached of the way. Returns drawable as taken: 0 at the
 * original rate, where every frame has its pass and everything is drawn whole. In a draw run
 * x1_StepPassEnd does not repeat the picture.
 *
 *       run = x1_StepPassBegin(&pass);
 *       x1_StepPassDrawable(&pass, the page can draw alone);
 *       if (run || x1_StepDrawRun) { the pass or its draw run }
 *       x1_StepPassEnd(&pass);
 */
int x1_StepPassDrawable(X1StepPass *pass, int drawable);
/* 1 while the code of a pass runs only to draw. */
extern int x1_StepDrawRun;
/* The part of the logic frame since the last pass that the picture shows: 1 outside the loops
 * that draw between passes, and always at the original rate. */
extern float x1_StepDrawReached;
/* The full length in logic frames of the rendered frame in a drawable pass loop (including the
 * first piece on a two-piece tick frame): 0 outside drawable pass loops and at the original rate. */
extern float x1_StepDrawDt;
/* A short that a pass moves from from to to: the field shows the value reached of the way and
 * gets to back before the next pass. Returns the value shown. */
short x1_StepShownMove(short *field, short from, short to);
/* In a draw run: writes again the value shown of a field that the last pass moved. Returns 0
 * for a field that the last pass did not move. */
int x1_StepShownAgain(short *field);
/* In a pass: a field that this pass already moved takes its own value back, for a second move
 * of the same field. Returns that value. */
short x1_StepShownLogical(short *field);

#endif /* INCLUDE_MAIN_STEP_LOOP_H */
