#ifndef INCLUDE_MAIN_XGL_THREAD_H
#define INCLUDE_MAIN_XGL_THREAD_H

#include "zohar/zstep.h"

/* Functions of src/main/xgl_thread.c that other files call. */

/* Ends a whole logic frame of the calling loop: the program's turn, the render step, the file
 * service and the cameras. Every loop of the game that does not know the step service ends its
 * frames with this. */
void x2_xglSleep(void);
/* The same for a loop that advances by the pieces of x2_xglStepPieces: the frame it ends lasts
 * what those pieces add up to. */
void x2_xglSleepFrame(void);
/* Ends a logic frame that the code of a loop of pieces leaves for a loop of whole frames in the middle of
 * it (x2_xglSleep in place of the loop's end). When the frame drawn so far shows only a part of the
 * logic frame, it is handed over as that part and drawAgain draws the same things again, as a draw run
 * (x2_StepDrawRun), in the frames that show the rest of the logic frame, up to the picture of the whole
 * logic frame, which the loop of whole frames that follows starts from. Otherwise as x2_xglSleep. */
void x2_xglSleepFinish(void (*drawAgain)(void));
/* One frame of x2_xglSleepFinish after the one that ran the logic frame: takes its pieces and sets the part
 * reached and shown. Returns 1 for the last picture of the logic frame (the whole of it), 0 for one
 * before it and -1 for a frame that holds the next logic frame's start. */
int x2_xglStepFinishPiece(void);

/* The piece of the frame that the game is advancing: its length in logic frames and whether a
 * logic frame begins with it. {1, 1} in a loop of whole frames. Continuous code multiplies by
 * dt, and code that runs once per logic frame tests tick. */
extern ZstepPiece x2_Step;
/* 1 while the frame being drawn holds the start of a logic frame. */
extern int x2_StepDrawTick;
/* The moment that the piece being advanced begins at, in logic frames since the logic frame's
 * start: 0 on the piece that starts one. */
extern float x2_StepPhase;
/* The length in logic frames of the frame being drawn: the sum of its pieces. */
extern float x2_StepFrameDt;
/* The part of the logic frame that the picture of the frame being drawn shows: the lengths of the
 * logic frame's pieces advanced so far, the one that starts it included. 1 in a loop of whole
 * frames and at the original rate; the picture at 1 is the original's picture of the logic frame. */
extern float x2_StepReached;
/* The part of the logic frame at which the draws of this frame show the systems that move between
 * two logic frames: x2_StepReached in a frame of a loop that advances by pieces and takes this
 * part (the field), 1 everywhere else. The frame boundary sets it back to 1, so a loop that runs
 * after the field's frame and draws before its own boundary draws the logic frame's state. */
extern float x2_StepShown;
/* 1 while a loop that advances by pieces runs its draw code again on a frame that holds no start
 * of a logic frame (the draw run): the code draws what the state of the last logic frame holds and
 * changes no state of the game. The render step then draws again what the logic frame's hooks and
 * text drew. 0 everywhere else. */
extern int x2_StepDrawRun;
/* The pieces of the frame that begins, for a loop that advances by them. Returns their count. */
int x2_xglStepPieces(ZstepPiece pieces[2]);
/* The number of the logic frame that the piece being advanced belongs to. */
uint64_t x2_xglStepLogicFrame(void);
/* The number of the logic frame that the picture of the render step belongs to: the render step
 * runs after the program's turn has begun the next frame. */
uint64_t x2_xglStepPictureLogicFrame(void);
/* The frame boundary's mark of that logic frame, before the program's turn begins the next frame. */
void x2_xglStepPictureBegin(void);
/* 1: the frame being ended was a whole logic frame of a loop that does not know the step
 * service, and so is the next logic frame; the frames between them show its picture again
 * (x2_xglSleep). 0: the loop advances by pieces (x2_xglSleepFrame). */
void x2_xglStepLoopWhole(int whole);
/* Decides how long the frame of the next round lasts, at the program's turn. */
void x2_xglStepRound(void);
/* What the render step measured the last frame to last, in millionths of a logic frame, for a
 * rate that nothing fixes. */
void x2_xglStepElapsed(unsigned int millionths);
/* Time that a frame of a fixed rate lasted beyond its share, in millionths of a logic frame: the
 * next frames advance the game by it on top of their share. */
void x2_xglStepLate(unsigned int millionths);
/* The length of the frame that the render step hands over in this round, and whether its loop
 * draws whole logic frames (x2_xglSleep), the pictures between them showing the last one again. */
ZstepSpan x2_xglStepHandedSpan(void);
int x2_xglStepHandedWhole(void);
/* The display fields of a logic frame of the loop that runs: x2_xglRenderVSyncInterval, or one in
 * the 60 Hz mode. */
int x2_xglStepLoopFields(void);
/* 1 when the frame of this round holds the start of a logic frame: the pads are read and the
 * file service and the cameras do their per-frame work then. */
int x2_xglStepRoundTick(void);
/* PORT: after a loop of pieces ended the picture of a logic frame (x2_xglSleepFrame) and is left: the frames that
 * show the rest of that logic frame draw again (drawAgain, as draw runs), up to the picture of the whole logic frame,
 * which the loop of whole frames that follows starts from (as x2_xglSleepFinish does after its first picture). */
void x2_xglStepFinishRest(void (*drawAgain)(void));

#endif /* INCLUDE_MAIN_XGL_THREAD_H */
