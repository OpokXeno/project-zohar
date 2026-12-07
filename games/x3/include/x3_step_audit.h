/* The developer's checks of the step layer (zstep.h): aids for runs at a frame rate above the
 * game's logic rate. */
#ifndef X3_STEP_AUDIT_H
#define X3_STEP_AUDIT_H

/* X3_STEP_DELAY_MS: sleeps this long in every drawn frame, to stand in for a display or a
 * machine that shows fewer pictures than the frame rate asks for: the frames come late and the
 * game takes the time they lost in its next steps. */
void x3_step_test_delay(void);

/* X3_STEP_FREEZE=1: no time goes by on the pieces that start no logic frame, and the piece that
 * starts one takes the whole logic frame. A frame without a logic frame must then show the
 * picture of the frame before it: a picture that differs points at code that advances once per
 * drawn frame instead of by the time gone by, or at a draw run that draws something else than
 * the logic frame did. */
int x3_step_freeze(void);

/* X3_STEP_POSE=1: the pose check of the systems that advance between two logic frames. At the
 * start of each logic frame a system's form shown at the part of the logic frame that the pieces
 * reached must be the value that the logic frame before gave it. A form that differs is reported
 * with the part reached and how far apart the two are (place and turn); the count of the checks
 * is reported every 4096 checks. */
int x3_step_pose(void);
/* The systems of the pose check. */
enum {
    X3_STEP_POSE_CAMERA,
    X3_STEP_POSE_ACTOR,
    X3_STEP_POSE_PLAYER,
    X3_STEP_POSE_MAP_OBJECT,
    X3_STEP_POSE_EFFECT,
    X3_STEP_POSE_EVENT,
    X3_STEP_POSE_INTERFACE,
    X3_STEP_POSE_MENU,
    X3_STEP_POSE_EFFECT_OBJECT
};
void x3_step_pose_mismatch(int system, int index, unsigned long long logic, float reached, float place, float turn);
void x3_step_pose_count(int system, unsigned int checks);

#endif
