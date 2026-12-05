/* The frame being built: the port's stand-in for the original's current packet list.
 *
 * Game threads draw into the frame that x1_frame_current returns. The render thread ends
 * it once per turn with x1_frame_flip, which hands it to the render services and begins
 * the next one. */
#ifndef X1_FRAME_H
#define X1_FRAME_H

#include "zohar/zgame.h"
#include "zohar/zr.h"

/* Capture slot that stands for the original's flip buffer, the third picture buffer that
 * kept a finished picture for cross-fades. */
#define X1_FRAME_CAPTURE_FLIP 0
/* Capture slot of the picture the Gnosis filter of nml_filter_set.c takes for itself. */
#define X1_FRAME_CAPTURE_FILTER 1
/* Capture slots of the field screens (x1_field_screens.h). The work slot holds a copy of the
 * picture for an effect that reads what it draws over. The last-frame slot holds the picture
 * as it was when the defocus finished the frame before. */
#define X1_FRAME_CAPTURE_SCREEN_WORK 2
#define X1_FRAME_CAPTURE_SCREEN_LAST 3
/* Two more last-frame slots: the defocus keeps the pictures of the starts of the last two logic
 * frames and captures each drawn frame into the third (game_defocus.c). */
#define X1_FRAME_CAPTURE_SCREEN_LAST_NEXT 5
#define X1_FRAME_CAPTURE_SCREEN_LAST_BEFORE 6
/* The picture between the two held ones that the frames between two logic frames read in place
 * of the frame before (game_defocus.c). */
#define X1_FRAME_CAPTURE_SCREEN_BETWEEN 7
/* Capture slot that stands for the back buffer of the 2D print module (end_print.c): the
 * picture endPrintDirectFrameCopy copies and the back sprites read. */
#define X1_FRAME_CAPTURE_END_BACK 4

/* The session the frame code draws for: the one given to x1_frame_session_set, or else the
 * running module's session. */
const ZGameRunArgs *x1_frame_session(void);
/* Makes args the session, for a program that drives the game code without the module's run
 * function. Null returns to the module's session. Call it while no frame is being built. */
void x1_frame_session_set(const ZGameRunArgs *args);

/* The frame that drawing code adds to. Begins one when none is open. */
ZrFrame *x1_frame_current(void);
/* What every new frame starts with: a clear of the color, of the depth, of both or of
 * neither. rgba has red in the low byte and alpha on the original scale. */
void x1_frame_set_clear(int color, int depth, uint32_t rgba);
/* Hands the frame being built to the render services and begins the next one. Asks the
 * threads to exit when the session's frame limit is reached. */
void x1_frame_flip(void);
/* Hands over a frame without draws in place of the frame being built, which stays open: the
 * picture of the frame before is shown again. For a turn in which the game drew nothing new.
 * Counts as a flip. */
void x1_frame_repeat(void);
/* Frames handed over so far. */
uint32_t x1_frame_flips(void);

/* Marks the draws added from now on as a layer of the picture (ZR_LAYER_, zr_frame_layer_begin)
 * until the matching end. Nothing without a session, as for a program that only runs game code. */
void x1_frame_layer_begin(int layer);
/* The picture's width in drawing units: 512 for the original picture, more for a wider one, in
 * which the original's 512 lie in the middle. And how far it runs beyond them on each side. */
int x1_frame_picture_width(void);
int x1_frame_picture_extend(void);
/* A copy of the picture drawn back one original line or pixel off its place and mixed in softens
 * the original picture, whose detail is no finer than that step. A picture of more pixels has finer
 * detail, and the same copy shows there as a second, sharp image beside the first. The effects
 * that draw such copies spread each one over its step instead: x1_frame_soft_copies pieces, piece
 * k of n moved the part k / n of the way, each mixed over the picture with the fixed alpha that
 * x1_frame_soft_copy_alpha gives. The picture then comes out mixed with the mean of the pieces by
 * the copy's alpha, as it came out mixed with the one copy.
 *
 * The number of pieces for the frame being built: 1 at the original size, else the rows of the
 * chosen size in one line of the original picture, rounded, and at most X1_FRAME_SOFT_COPIES_MAX
 * because each piece is a draw over the whole picture. 1 without a session to draw for. */
#define X1_FRAME_SOFT_COPIES_MAX 4
int x1_frame_soft_copies(void);
/* The fixed alpha (0x80 for 1.0) of piece (1 to copies) of a copy of the given alpha (0 to 0x80)
 * spread into copies pieces that are drawn one after the other and all read the picture as it was
 * before the first: each piece ends up with the share alpha / copies of the result. */
int x1_frame_soft_copy_alpha(int alpha, int copies, int piece);
/* Where the 2D draws that follow lie across a picture wider than the original's (ZR_ANCHOR_ of
 * zohar/zr.h): the code of an interface element sets its anchor before it draws or prints and
 * sets ZR_ANCHOR_CENTRE again after. Text and draws that are queued keep the anchor of the moment
 * they were queued. Without effect on the original picture. */
void x1_frame_anchor_set(int anchor);
int x1_frame_anchor(void);
/* For a queue that draws later: makes an anchor current for the draws of one queued record
 * without changing what x1_frame_anchor gives. */
void x1_frame_anchor_apply(int anchor);
/* The anchor that the draws take now, for code that applies another and gives this one back. */
int x1_frame_anchor_applied(void);
/* How far right of its place in the original picture a point of an element with the given
 * anchor lies in the coordinates of the wide picture (0 at its left edge): for code that places
 * something in those coordinates (a camera's window) inside an anchored element. 0 for the
 * original picture. */
int x1_frame_anchor_shift(int anchor);
/* How much wider than in the original picture an element drawn with ZR_ANCHOR_SPAN is: what
 * its right edge moves right and its left edge moves left together. 0 for the original picture. */
int x1_frame_span_widening(void);
void x1_frame_layer_end(void);

/* The game's count of camera cuts, which the scene views carry (ZrViewCamera.cut): the places
 * where what the cameras show does not follow on from the frame before call x1_frame_camera_cut. */
void x1_frame_camera_cut(void);
uint32_t x1_frame_camera_cuts(void);

/* 1 when the render services draw the scene's shadows themselves (zr_scene_shadows,
 * ZR_SHADOWS_DYNAMIC): the game then leaves out its own shadows. 0 without a session to draw for. */
int x1_frame_dynamic_shadows(void);

#endif
