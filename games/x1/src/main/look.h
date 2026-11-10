/*
 * Declarations of src/main/look.c.
 */

#ifndef SRC_MAIN_LOOK_H
#define SRC_MAIN_LOOK_H

#include "shared.h"
#include "main/look.h"
#include "main/act_1.h"
#include "main/enemy_1.h"
#include "main/exm_2.h"
#include "main/matrix_print.h"
#include "main/jnt.h"
#include "main/xgl_2.h"

/* Head bounds, position adjustment and smoothing steps. */
#define LOOK_HEAD_MIN_WEIGHT 0.0001f

#define LOOK_HEAD_POSITION_Y_OFFSET 0.15f
#define LOOK_HEAD_Z_MAX_ANGLE 1.0471975803375244f
#define LOOK_HEAD_Z_MIN_ANGLE (-1.0471975803375244f)
#define LOOK_HEAD_Y_MAX_ANGLE 1.483529806137085f
#define LOOK_HEAD_Y_MIN_ANGLE (-1.483529806137085f)
#define LOOK_HEAD_Y_SCALE (-0.7f)
#define LOOK_HEAD_Z_SCALE 0.7f
#define LOOK_HEAD_Y_STEP 0.1745329350233078f
#define LOOK_HEAD_Z_STEP 0.0872664675116539f
#define LOOK_HEAD_Y_LIMIT 0.1745329350233078f
#define LOOK_HEAD_Z_LIMIT 0.0872664675116539f
#define LOOK_SEBO_MIN_WEIGHT 0.0001f
#define LOOK_SEBO_LIMIT 0.13962633907794952f
#define LOOK_SEBO_STEP 0.13962633907794952f
#define LOOK_SEBO_ROTATION_SCALE 0.2f

/* The coefficients of the arc sine approximation of xglAsin. */
#define xglAsin_cubic (-0.01872929931f)

#define xglAsin_quadratic 0.07426100224f

#define xglAsin_linear 0.2121143937f

#define xglAsin_pi_over_two_approx 1.570728779f

#define xglAsin_pi_over_two 1.570796371f

/* The sideways offsets of the two eyes. */
#define LOOK_EYE_L_OFFSET 0.03999999911f

#define LOOK_EYE_R_OFFSET (-0.03999999911f)

/* Eye scale, step and rotation constants. */
#define LOOK_EYE_IDLE_SCALE 0.4f

#define LOOK_EYE_TRACK_STEP 0.005235988f
#define LOOK_EYE_STEP 0.13962634f
#define LOOK_EYE_LIMIT 0.13962634f
#define LOOK_EYE_ROTATION_SCALE 0.3f
#define LOOK_EYE_YAW_ROTATION_SCALE 0.6f

/* The look-at consumers work on the work area of the skeleton code and on its joint
 * elements. */
typedef JntInterruptElement LookJointElement;
typedef struct JntWork LookJointWork;

typedef struct ActorEyeState LookEyeState;

/*
 * The start of a model file as the look-at code reads it. The layout is the
 * file's and has no pointers.
 */
typedef struct LookModelRecord {
    unsigned char unmodeled_00[0x11];
    char name[0x48 - 0x11];
    int detail;
} LookModelRecord;
_Static_assert(offsetof(LookModelRecord, detail) == 0x48, "model file layout");

/* Four-float vector with 8-byte alignment. */
typedef union LookAlignedVector4 {
    double alignment;
    Vector4 v;
} LookAlignedVector4;

void x1_xglMatrixMul(Matrix4 destination, Matrix4 left, Matrix4 right);
void x1_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, const Vector4 *source);
void x1_xglMatrixRotX(Matrix4 destination, Matrix4 source, float angle);
void x1_xglMatrixRotY(Matrix4 destination, Matrix4 source, float angle);
float x1_xglAsin(float value);
/* The look-at consumers (JntProductionConsumer). The argument is the actor. */
void *x1_LOOK_sebo_cont(JntWork *work, JntStaticChannel *channels, void *argument);
void *x1_LOOK_head_cont(JntWork *work, JntStaticChannel *channels, void *argument);
void *x1_LOOK_eyeL_cont(JntWork *work, JntStaticChannel *channels, void *argument);
void *x1_LOOK_eyeR_cont(JntWork *work, JntStaticChannel *channels, void *argument);
void x1_look_limit(float *angle, float limit);
void x1_look_limit_add(float *angle, float target, float step);
#endif /* SRC_MAIN_LOOK_H */
