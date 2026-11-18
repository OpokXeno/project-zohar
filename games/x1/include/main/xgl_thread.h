#ifndef INCLUDE_MAIN_XGL_THREAD_H
#define INCLUDE_MAIN_XGL_THREAD_H

#include "zohar/zstep.h"

/* Ends a whole logic frame of the calling loop and lets the next system thread run. Every loop
 * of the game that does not know the step service sleeps with this. */
extern void x1_xglSleep(void);
/* The same for a loop that advances by the pieces of x1_xglStepPieces: the frame it ends lasts
 * what those pieces add up to. */
void x1_xglSleepFrame(void);
/* Lets the next system thread run, for the service threads: says nothing about the frame. */
void x1_xglYield(void);

/* The piece of the frame that the game is advancing: its length in logic frames and whether a
 * logic frame begins with it. {1, 1} in a loop of whole frames. Continuous code multiplies by
 * dt, and code that runs once per logic frame tests tick. */
extern ZstepPiece x1_Step;
/* 1 while the frame being drawn holds the start of a logic frame. */
extern int x1_StepDrawTick;
/* The length of the frame being drawn in logic frames: what all its pieces add up to, 1.0f in a
 * loop of whole frames. What the draw advances once per rendered frame advances by this. */
extern float x1_StepDrawDt;
/* The pieces of the frame that begins, for a loop that advances by them. Returns their count. */
int x1_xglStepPieces(ZstepPiece pieces[2]);
/* Decides how long the frame of the next round lasts, at the program's turn that ends a round. */
void x1_xglStepRound(void);
/* What the render thread measured the last frame to last, in millionths of a logic frame, for a
 * rate that nothing fixes. */
void x1_xglStepElapsed(unsigned int millionths);
/* The length of the frame that the render thread hands over in this round. */
ZstepSpan x1_xglStepHandedSpan(void);
/* 1 when the frame of this round holds the start of a logic frame: the service threads do their
 * per-frame work then. */
int x1_xglStepRoundTick(void);

/* Functions and data used by other translation units. */
void x1_xglThreadInitial(void);
void x1_xglThreadRotate(void);
int x1_xglThreadExitReason(void);

#endif /* INCLUDE_MAIN_XGL_THREAD_H */
