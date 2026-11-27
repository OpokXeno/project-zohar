#ifndef INCLUDE_MAIN_STEP_LOOP_H
#define INCLUDE_MAIN_STEP_LOOP_H

/*
 * Loops of whole screens that advance by the pieces of a frame (main/xgl_thread.h): the menu, the
 * save and load screens, the configuration screen and the other screens that run their own loop
 * outside the field and the battle.
 *
 * Such a loop runs its logic frame whole on the frame that holds its start and a draw run on every
 * other frame: its draw code once more, with x2_StepDrawRun set, in which it changes no state and
 * draws what the logic frame left. What the logic frame moves by a step is drawn on its way from its
 * value before the logic frame to its value after, at the part of the logic frame that the picture
 * shows (x2_StepShown): the shown values below. At the original rate every frame is a logic frame and
 * every value is drawn as the logic frame left it, so the screens draw as they always did.
 *
 * The draws of these screens change state as they draw (the eases of panels and cursors, the reveal
 * of a message, counters). As in Episode I, the logic frame's picture runs them for real, once, with
 * the values that the picture shows in (x2_StepLoopShownForPicture); code in them that decides the
 * game's state reads the logic frame's own values (x2_StepShownLogicalRead). The draw runs that follow
 * draw with them again and change nothing.
 *
 *     for (;;) {
 *         if (!x2_StepLoopFrameBegin()) {
 *             x2_StepLoopDrawRunBegin();
 *             the screen's draws: its draw callback queued, its actors drawn again
 *             x2_StepLoopDrawRunEnd();
 *             continue;
 *         }
 *         the logic frame
 *         x2_xglCallbackQueueAdd(the screen's draw callback);
 *         the actors' update and draw, the tick
 *         x2_StepLoopShownForPicture();
 *         x2_StepLoopFrameEnd();
 *     }
 *     x2_StepLoopLeave();
 */

/* Begins a frame of such a loop: takes its pieces and sets the part of the logic frame that its
 * picture shows (x2_StepReached, x2_StepShown). Returns 1 when the frame holds the start of a logic
 * frame: the loop runs it whole, the values that the logic frame before moved are forgotten and
 * those that this one moves are noted (x2_StepShownMoved). Returns 0 for a frame without a start. */
int x2_StepLoopFrameBegin(void);
/* Ends the frame of a logic frame: keeps the model library's settings of the frame for the draw runs
 * and ends the frame (x2_xglSleepFrame; x2_xglSleep at the original rate, as before). */
void x2_StepLoopFrameEnd(void);
/* The draw run of a frame without a start: x2_StepDrawRun set, the shown values put in and the
 * model library's settings of the logic frame given again. */
void x2_StepLoopDrawRunBegin(void);
/* Ends the frame of a draw run. */
void x2_StepLoopDrawRunEnd(void);
/* The whole draw run of a screen whose picture is its draw callback (queued for the render step) and its
 * actors (the backdrop's layers), drawn again from the copies that the logic frame's draw kept. */
void x2_StepLoopDrawRun(void (*draw)(void));
/* The loop is left: the shown values are given back and forgotten. */
void x2_StepLoopLeave(void);
/* The loop is left after the picture of a logic frame (x2_StepLoopFrameEnd): the frames that show the rest of that
 * logic frame are drawn by drawAgain as draw runs (x2_xglStepFinishRest), then the loop is left. */
void x2_StepLoopFinish(void (*drawAgain)(void));
/* A loop of whole logic frames runs inside the logic frame of such a loop (a page with a loop of its
 * own, x2_xglSleep): nothing is noted until the loop's next frame. */
void x2_StepLoopWhole(void);
/* After the logic frame, before its picture: puts in the values that the picture shows, for the draw
 * callback that the render step runs. Nothing at the original rate, where every value is the logic
 * frame's. */
void x2_StepLoopShownForPicture(void);

/*
 * Shown values. A value that a logic frame moves is noted with its value before the move
 * (x2_StepShownMoved); before the draws of a picture at the part r below 1 of the logic frame,
 * each value noted that still holds what the logic frame left takes the value r of the way from its
 * value before (x2_StepShownPut), and after the picture's render step it takes the logic frame's
 * value back (x2_StepShownTake), each only while it still holds the value put in. The game's logic
 * only sees the logic frame's values. A value that other code wrote after the move shows at once.
 * Nothing is noted outside a loop of pieces or at the original rate.
 */
enum {
    X2_STEP_SHOWN_TRACK,  /* a font track (main/xgl_tick.h): its current pair and its pair in 12.4 */
    X2_STEP_SHOWN_INT,
    X2_STEP_SHOWN_SHORT,
    X2_STEP_SHOWN_USHORT,
    X2_STEP_SHOWN_BYTE,
    X2_STEP_SHOWN_FLOAT,
    /* A byte of a state that the end of a move changes (a flag that a transition clears when it is
     * over): its value before shows until the picture of the logic frame's end. */
    X2_STEP_SHOWN_BYTE_HELD,
};

/* 1 while a loop of pieces notes the values it moves. */
int x2_StepShownNoting(void);
/* A value of the kind given that the logic frame moved; before points to a copy of its value
 * before the move. A value that the logic frame moves twice keeps its first value before. While
 * the shown values are in (a picture's draws move it), the value shown is written at once. */
void x2_StepShownMoved(void *field, int kind, const void *before);
/* In the draws of a picture, before the logic frame moves a value again: gives it its logic
 * frame's value, which the move starts from. */
void x2_StepShownLogical(void *field);
/* The logic frame's own value of a field (into out, of the same kind), whether or not a value shown is
 * in it: for the code of a pass that decides by it while the picture's values are in. */
void x2_StepShownLogicalRead(const void *field, int kind, void *out);
/* In a draw run: writes again the value shown of a value that the logic frame moved (the draw
 * code that moved it runs again and moves nothing). */
void x2_StepShownAgain(void *field);
/* 1 while the shown values are in. */
int x2_StepShownIn(void);
/* Puts in the values shown at the part r of the logic frame. */
void x2_StepShownPut(float r);
/* Gives back the logic frame's values (the frame boundary, after the render step). */
void x2_StepShownTake(void);
/* The value between from and to at the part r: to itself at r 1. Rounded to the nearer integer. */
int x2_StepShownBetween(int from, int to, float r);

#endif /* INCLUDE_MAIN_STEP_LOOP_H */
