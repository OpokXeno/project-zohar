/* The frame being built: the port's stand-in for the original's current packet list.
 *
 * Game code draws into the frame that x2_frame_current returns. The render step ends it once
 * per frame with x2_frame_flip, which hands it to the render services and begins the next one. */
#ifndef X2_FRAME_H
#define X2_FRAME_H

#include "zohar/zgame.h"
#include "zohar/zr.h"

/* Capture slot that stands for the original's flip buffer, the third picture buffer that
 * kept a finished picture for cross-fades. */
#define X2_FRAME_CAPTURE_FLIP 0
/* Capture slot for a copy of the picture that an effect reads while it draws over it. */
#define X2_FRAME_CAPTURE_WORK 1

/* The session the frame code draws for: the one given to x2_frame_session_set, or else the
 * running module's session. */
const ZGameRunArgs *x2_frame_session(void);
/* Makes args the session, for a program that drives the game code without the module's run
 * function. Null returns to the module's session. Call it while no frame is being built. */
void x2_frame_session_set(const ZGameRunArgs *args);

/* The frame that drawing code adds to. Begins one when none is open. */
ZrFrame *x2_frame_current(void);
/* What every new frame starts with: a clear of the color, of the depth, of both or of
 * neither. rgba has red in the low byte and alpha on the original scale. */
void x2_frame_set_clear(int color, int depth, uint32_t rgba);
/* Hands the frame being built to the render services and begins the next one. Asks the
 * threads to exit when the session's frame limit is reached. */
void x2_frame_flip(void);
/* Hands over a frame without draws in place of the frame being built, which stays open: the
 * picture of the frame before is shown again. For a turn in which the game drew nothing new.
 * Counts as a flip. */
void x2_frame_repeat(void);
/* Frames handed over so far. */
uint32_t x2_frame_flips(void);

/* Marks the draws added from now on as a layer of the picture (ZR_LAYER_, zr_frame_layer_begin)
 * until the matching end. Nothing without a session, as for a program that only runs game code. */
void x2_frame_layer_begin(int layer);
/* The picture's width in drawing units: 512 for the original picture, more for a wider one, in
 * which the original's 512 lie in the middle. And how far it runs beyond them on each side. */
int x2_frame_picture_width(void);
int x2_frame_picture_extend(void);
/* Where the 2D draws that follow lie across a picture wider than the original's (ZR_ANCHOR_ of
 * zohar/zr.h): the code of an interface element sets its anchor before it draws or prints and
 * sets ZR_ANCHOR_CENTRE again after. Text and draws that are queued keep the anchor of the moment
 * they were queued. Without effect on the original picture. */
void x2_frame_anchor_set(int anchor);
int x2_frame_anchor(void);
/* For a queue that draws later: makes an anchor current for the draws of one queued record
 * without changing what x2_frame_anchor gives. */
void x2_frame_anchor_apply(int anchor);
/* How far right of its place in the original picture a point of an element with the given
 * anchor lies in the coordinates of the wide picture (0 at its left edge): for code that places
 * something in those coordinates (a camera's window) inside an anchored element. 0 for the
 * original picture. */
int x2_frame_anchor_shift(int anchor);
void x2_frame_layer_end(void);

/* The game's count of camera cuts, which the scene views carry (ZrViewCamera.cut): the places
 * where what the cameras show does not follow on from the frame before call x2_frame_camera_cut. */
void x2_frame_camera_cut(void);
uint32_t x2_frame_camera_cuts(void);

#endif
