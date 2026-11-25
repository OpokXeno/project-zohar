#include "common.h"
#include "main/game_loop_state.h"
#include "main/near_dir.h"
#include "near_dir.h"
#include "main/play.h"
#include "main/xgl_studio.h"
#include "main/Undulate.h"
#include "main/act_1.h"
#include "act_1.h"
#include "main/act_2.h"
#include "main/game_camera.h"
#include "main/nml_model_set.h"
#include "main/xgl_pad.h"
#include "main/xgl_2.h"
#include "quadword.h"
#include "engine/zgs_vec.h"
#include "main/field_step.h"

/* Actor.flags bits this file handles. */
#define ACTOR_FLAG_SEQUENCE_ACTIVE 0x2 /* the busy flag: cleared when no sequence channel runs */
#define ACTOR_FLAG_FOLLOW_GROUND 0x40  /* y follows the undulation height */
#define ACTOR_SHADOW_SIZE_DEFAULT 0x50

/* Walking and running speed of the debug-driven player (units per frame) and
 * the speed above which the run motion is used. */
#define ACTOR_WALK_SPEED 0.06666667f
#define ACTOR_RUN_SPEED 0.13333334f
#define ACTOR_RUN_MOTION_SPEED 0.083333336f
#define STICK_RUN_THRESHOLD 80.0f /* stick length from which the player runs */
#define STICK_MAX 128.0f

/* Direction bits indexing newsToDirection (north, east, west, south). */
#define NEWS_NORTH 0x1
#define NEWS_EAST 0x2
#define NEWS_WEST 0x4
#define NEWS_SOUTH 0x8

/* nmlModelSetFilter kinds. */
#define NML_FILTER_GUNO 1
#define NML_FILTER_STEALTH 2

#define ROTATION_FACE_X 0x1 /* RotationTrack.face_flags: turn towards the target */
#define ROTATION_FACE_Y 0x2
#define ROTATION_FACE_Z 0x4

/* ActorAnimSlot.flags bits this file handles. */
#define ANIM_FLAG_ROOT_MOVE 0x8   /* set while a sequence moves the actor without a motion of its own */
#define ANIM_FLAG_FINISHED 0x1000 /* the motion clock reached the end of a motion that does not loop */

/* The motion flag that makes ACT_setMotion2 restart a motion that is already playing. */
#define MOTION_FLAG_RESTART 0x20000000

/* The first controller is the one that drives the debug player. */
extern XglPadRecord x1_PadData[2];

extern float x1_newsToDirection[16];

extern float x1_invPi;
extern float x1_nearDirPi;
extern float x1_nearDirTwoPi;
extern float x1_piForDoubledWhole;

static StudioCamera *getCurrentCamera(void);

/*
 * Calls the four handlers of a sequence entry with the actor. The original
 * called a slot when its word looked like the address of program code. Here a
 * slot holds the address of a function or null.
 */
static void runSequenceHandlers(Actor *x1_actor, SequenceState *state) {
    int slot;

    for (slot = 0; slot < SEQ_HANDLER_COUNT; slot++) {
        ActSequenceHandler handler = (ActSequenceHandler)state->handler[slot];

        if (handler != 0)
            handler(x1_actor);
    }
}

ActSequenceEntry x1_actSequence[64] = {0};

/* Returns the signed shortest turn from `from` to `to`, in radians. */
float x1_nearDir(float from, float to) {
    float difference = to - from;
    float scaled = difference * x1_invPi;
    float magnitude = __builtin_fabsf(scaled);
    int doubled_whole = (int)scaled * 2;

    if (magnitude >= 2.0f) {
        int direction = scaled < 0.0f ? -1 : 1;
        int whole = (int)scaled;

        difference -= (float)whole * x1_nearDirPi;
        if (whole & 1)
            difference += (float)direction * x1_nearDirTwoPi;
    } else {
        difference -= (float)doubled_whole * x1_piForDoubledWhole;
    }

    return difference;
}

/* Sets the actor's scale from its scale spline, one frame per call. */
void x1_SEQ_scaleSPL(Actor *x1_actor) {
    /* Same walk as SEQ_rotateSPL below, over the scale track. */
    ActSequenceEntry *entry = &x1_actSequence[x1_actor->number];
    SequenceState *sequence = &entry->state;
    SplineTrack *track = &entry->scale_channel.spline;
    void *spline = track->spline;
    float sample[3];

    if ((sequence->flags & SEQ_CHANNEL_SCALE_ALL) == 0) {
        sequence->flags |= SEQ_CHANNEL_SCALE_ALL;
        track->frame = 0;
    }

    x1_SPL_getValueXYZ(sample, spline, (float)track->frame);

    x1_actor->scale.x = sample[0];
    x1_actor->scale.y = sample[1];
    x1_actor->scale.z = sample[2];

    track->frame++;
    if (track->last_frame < track->frame)
        sequence->state_flags &= ~SEQ_CHANNEL_SCALE_ALL;
}

/* Moves the actor's scale toward its goal on each axis, one step per call. */
void x1_SEQ_scale(Actor *x1_actor) {
    ActSequenceEntry *sequence = &x1_actSequence[x1_actor->number];
    ScaleTrack *track = &sequence->scale_channel.scale;
    float *x1_start = track->x1_start;
    float *goal = track->goal;
    float *step = track->step;
    Vector4 *scale = &x1_actor->scale;
    float distance[3];

    if ((sequence->state.flags & SEQ_CHANNEL_SCALE_X) == 0) {
        if (sequence->state.state_flags & SEQ_CHANNEL_SCALE_X) {
            x1_start[0] = scale->x;
            if (track->duration[0] > 0)
                step[0] = (goal[0] - x1_start[0]) * zgs_console_div(1.0f, track->duration[0]);
            sequence->state.flags |= SEQ_CHANNEL_SCALE_X;
            sequence->frame_counter = 0;
        } else {
            step[0] = 0.0f;
            sequence->state.flags |= SEQ_CHANNEL_SCALE_X;
        }
    }
    if ((sequence->state.flags & SEQ_CHANNEL_SCALE_Y) == 0) {
        if (sequence->state.state_flags & SEQ_CHANNEL_SCALE_Y) {
            x1_start[1] = scale->y;
            if (track->duration[1] > 0)
                step[1] = (goal[1] - x1_start[1]) * zgs_console_div(1.0f, track->duration[1]);
            sequence->state.flags |= SEQ_CHANNEL_SCALE_Y;
            sequence->frame_counter = 0;
        } else {
            step[1] = 0.0f;
            sequence->state.flags |= SEQ_CHANNEL_SCALE_Y;
        }
    }
    if ((sequence->state.flags & SEQ_CHANNEL_SCALE_Z) == 0) {
        if (sequence->state.state_flags & SEQ_CHANNEL_SCALE_Z) {
            x1_start[2] = scale->z;
            if (track->duration[2] > 0)
                step[2] = (goal[2] - x1_start[2]) * zgs_console_div(1.0f, track->duration[2]);
            sequence->state.flags |= SEQ_CHANNEL_SCALE_Z;
            sequence->frame_counter = 0;
        } else {
            step[2] = 0.0f;
            sequence->state.flags |= SEQ_CHANNEL_SCALE_Z;
        }
    }

    if (sequence->state.state_flags & SEQ_CHANNEL_SCALE_X) {
        distance[0] = __builtin_fabsf(goal[0] - scale->x);
        if (distance[0] <= __builtin_fabsf(step[0])) {
            scale->x = goal[0];
            sequence->state.state_flags &= ~SEQ_CHANNEL_SCALE_X;
        } else {
            scale->x += step[0];
        }
    }
    if (sequence->state.state_flags & SEQ_CHANNEL_SCALE_Y) {
        distance[1] = __builtin_fabsf(goal[1] - scale->y);
        if (distance[1] <= __builtin_fabsf(step[1])) {
            scale->y = goal[1];
            sequence->state.state_flags &= ~SEQ_CHANNEL_SCALE_Y;
        } else {
            scale->y += step[1];
        }
    }
    if (sequence->state.state_flags & SEQ_CHANNEL_SCALE_Z) {
        distance[2] = __builtin_fabsf(goal[2] - scale->z);
        if (distance[2] <= __builtin_fabsf(step[2])) {
            scale->z = goal[2];
            sequence->state.state_flags &= ~SEQ_CHANNEL_SCALE_Z;
        } else {
            scale->z += step[2];
        }
    }
}

/*
 * Turns the actor's rotation toward its goals, one step per axis per call.
 * Axes flagged in face_flags aim at the target actor instead of the stored goal.
 */
void x1_SEQ_rotate(Actor *x1_actor) {
    Vector4 *rotation = &x1_actor->rotation;
    Vector4 *position = &x1_actor->position;
    ActSequenceEntry *sequence = &x1_actSequence[x1_actor->number];
    RotationTrack *track = &sequence->rotation_channel.rotation;
    float *x1_start = track->x1_start;
    float *goal = track->goal;
    float *step = track->step;
    Actor *target = track->target;
    float distance[3];

    /* Set up each axis on its first frame of motion. */
    if ((sequence->state.flags & SEQ_CHANNEL_ROTATE_X) == 0) {
        if (sequence->state.state_flags & SEQ_CHANNEL_ROTATE_X) {
            x1_start[0] = rotation->x;
            if (track->face_flags & ROTATION_FACE_X)
                goal[1] = x1_xglAtan2(target->position.y - position->y, target->position.z - position->z);
            if (track->duration[0] > 0) {
                float inverse = zgs_console_div(1.0f, track->duration[0]);

                step[0] = x1_nearDir(x1_start[0], goal[0]) * inverse;
            }
            sequence->state.flags |= SEQ_CHANNEL_ROTATE_X;
            sequence->frame_counter = 0;
        } else {
            step[0] = 0.0f;
            sequence->state.flags |= SEQ_CHANNEL_ROTATE_X;
        }
    }
    if ((sequence->state.flags & SEQ_CHANNEL_ROTATE_Y) == 0) {
        if (sequence->state.state_flags & SEQ_CHANNEL_ROTATE_Y) {
            x1_start[1] = rotation->y;
            if (track->face_flags & ROTATION_FACE_Y)
                goal[1] = x1_xglAtan2(target->position.x - position->x, target->position.z - position->z);
            if (track->duration[1] > 0) {
                float inverse = zgs_console_div(1.0f, track->duration[1]);

                step[1] = x1_nearDir(x1_start[1], goal[1]) * inverse;
            }
            sequence->state.flags |= SEQ_CHANNEL_ROTATE_Y;
            sequence->frame_counter = 0;
        } else {
            step[1] = 0.0f;
            sequence->state.flags |= SEQ_CHANNEL_ROTATE_Y;
        }
    }
    if ((sequence->state.flags & SEQ_CHANNEL_ROTATE_Z) == 0) {
        if (sequence->state.state_flags & SEQ_CHANNEL_ROTATE_Z) {
            x1_start[2] = rotation->z;
            if (track->face_flags & ROTATION_FACE_Z)
                goal[1] = x1_xglAtan2(target->position.x - position->x, target->position.y - position->y);
            if (track->duration[2] > 0) {
                float inverse = zgs_console_div(1.0f, track->duration[2]);

                step[2] = x1_nearDir(x1_start[2], goal[2]) * inverse;
            }
            sequence->state.flags |= SEQ_CHANNEL_ROTATE_Z;
            sequence->frame_counter = 0;
        } else {
            step[2] = 0.0f;
            sequence->state.flags |= SEQ_CHANNEL_ROTATE_Z;
        }
    }

    /* Step each axis that is still moving toward its goal. */
    if (sequence->state.state_flags & SEQ_CHANNEL_ROTATE_X) {
        if (track->face_flags & ROTATION_FACE_X)
            goal[1] = x1_xglAtan2(target->position.y - position->y, target->position.z - position->z);
        distance[0] = __builtin_fabsf(x1_nearDir(goal[0], rotation->x));
        if (distance[0] <= __builtin_fabsf(step[0])) {
            sequence->state.state_flags &= ~SEQ_CHANNEL_ROTATE_X;
            rotation->x = goal[0];
            if ((sequence->state.state_flags & ~SEQ_CHANNEL_MOTION) == 0)
                sequence->state.state_flags = 0;
        } else {
            rotation->x += step[0];
        }
    }
    if (sequence->state.state_flags & SEQ_CHANNEL_ROTATE_Y) {
        if (track->face_flags & ROTATION_FACE_Y)
            goal[1] = x1_xglAtan2(target->position.x - position->x, target->position.z - position->z);
        distance[1] = __builtin_fabsf(x1_nearDir(goal[1], rotation->y));
        if (distance[1] <= __builtin_fabsf(step[1])) {
            sequence->state.state_flags &= ~SEQ_CHANNEL_ROTATE_Y;
            rotation->y = goal[1];
            if ((sequence->state.state_flags & ~SEQ_CHANNEL_MOTION) == 0)
                sequence->state.state_flags = 0;
        } else {
            rotation->y += step[1];
        }
    }
    if (sequence->state.state_flags & SEQ_CHANNEL_ROTATE_Z) {
        if (track->face_flags & ROTATION_FACE_Z)
            goal[1] = x1_xglAtan2(target->position.x - position->x, target->position.y - position->y);
        distance[2] = __builtin_fabsf(x1_nearDir(goal[2], rotation->z));
        if (distance[2] <= __builtin_fabsf(step[2])) {
            sequence->state.state_flags &= ~SEQ_CHANNEL_ROTATE_Z;
            rotation->z = goal[2];
            if ((sequence->state.state_flags & ~SEQ_CHANNEL_MOTION) == 0)
                sequence->state.state_flags = 0;
        } else {
            rotation->z += step[2];
        }
    }
}

/* Sets the actor's rotation from its rotation spline, converting degrees to radians. */
void x1_SEQ_rotateSPL(Actor *x1_actor) {
    /* The actor's slot number selects its actSequence entry. */
    ActSequenceEntry *entry = &x1_actSequence[x1_actor->number];
    SequenceState *sequence = &entry->state;
    /* The sequence entry carries several spline tracks: this is the rotation
     * track, as the movement track is the one SEQ_moveSPL below walks and
     * Java_xeno_Chr_move fills in. */
    SplineTrack *track = &entry->rotation_channel.spline;
    void *spline = track->spline;
    float sample[3];

    if ((sequence->flags & SEQ_CHANNEL_ROTATE_ALL) == 0) {
        sequence->flags |= SEQ_CHANNEL_ROTATE_ALL;
        track->frame = 0;
    }

    x1_SPL_getValueXYZ(sample, spline, (float)track->frame);

    x1_actor->rotation.x = sample[0] / 180.0f * 3.1415927f;
    x1_actor->rotation.y = sample[1] / 180.0f * 3.1415927f;
    x1_actor->rotation.z = sample[2] / 180.0f * 3.1415927f;

    track->frame++;
    if (track->last_frame < track->frame)
        sequence->state_flags &= ~SEQ_CHANNEL_ROTATE_ALL;
}

/* Sets the actor's position from its movement spline, one frame per call. */
void x1_SEQ_moveSPL(Actor *x1_actor) {
    /* The movement track of the entry is the one Java_xeno_Chr_move fills in
     * before it installs this routine. */
    ActSequenceEntry *entry = &x1_actSequence[x1_actor->number];
    SequenceState *sequence = &entry->state;
    SplineTrack *track = &entry->move_channel.spline;
    void *spline = track->spline;
    Vector4 sample;

    if ((sequence->flags & SEQ_CHANNEL_MOVE) == 0) {
        sequence->flags |= SEQ_CHANNEL_MOVE;
        track->frame = 0;
    }

    x1_SPL_getValueXYZ(&sample.x, spline, (float)track->frame);

    if ((sequence->state_flags & SEQ_CHANNEL_ROTATE_Y) == 0) {
        if (track->flags & 0x10u) {
            float dx = sample.x - x1_actor->position.x;
            float dz = sample.z - x1_actor->position.z;
            x1_actor->rotation.y = x1_xglAtan2(dx, dz);
        }
    }

    if ((sequence->state_flags & SEQ_CHANNEL_MOTION) == 0) {
        /* The flags of the motion clock, the word ACT_pauseUpdate sets and
         * clears bit 0x80000 in. */
        u32 *move_flags = &x1_actor->animation.slot.flags;
        Vector4 delta;
        float length;

        delta = zgs_vec_sub_xyz(sample, x1_actor->position);

        /* The original computes the distance and never reads it. */
        x1_xglVectorLength(&length, &delta);

        if ((*move_flags & ANIM_FLAG_ROOT_MOVE) == 0)
            *move_flags |= ANIM_FLAG_ROOT_MOVE;
    }

    x1_actor->position.x = sample.x;
    x1_actor->position.y = sample.y;
    x1_actor->position.z = sample.z;

    track->frame++;
    if (track->last_frame < track->frame)
        sequence->state_flags &= ~SEQ_CHANNEL_MOVE;
}

/* Walks the actor toward its move target, turning to face it, until it is within one step. */
void x1_SEQ_moveChr(Actor *x1_actor) {
    Vector4 *rotation = &x1_actor->rotation;
    Vector4 *position = &x1_actor->position;
    ActSequenceEntry *sequence = &x1_actSequence[x1_actor->number];
    MoveTrack *track = &sequence->move_channel.move;
    Vector4 *x1_start = &track->x1_start;
    float *step = &track->target.w;
    Vector4 *target = &track->target_actor->position;
    float yaw;
    Vector4 velocity;
    Vector4 delta;

    if ((sequence->state.flags & SEQ_CHANNEL_MOVE) == 0) {
        sequence->state.flags |= SEQ_CHANNEL_MOVE;
        x1_start->x = position->x;
        x1_start->y = position->y;
        x1_start->z = position->z;
        if (track->frames > 0) {
            float inverse = zgs_console_div(1.0f, track->frames);

            velocity.x = (target->x - x1_start->x) * inverse;
            velocity.z = (target->z - x1_start->z) * inverse;
            velocity.y = 0.0f;
            x1_xglVectorLength(step, &velocity);
        }
        x1_xglAtan2(target->x - position->x, target->z - position->z);
        sequence->frame_counter = 0;
    }

    yaw = x1_xglAtan2(target->x - position->x, target->z - position->z);
    if ((sequence->state.state_flags & SEQ_CHANNEL_ROTATE_Y) == 0)
        rotation->y = yaw;

    delta.x = target->x - position->x;
    delta.z = target->z - position->z;
    delta.w = delta.x * delta.x + delta.z * delta.z;
    delta.w = zgs_console_sqrt(delta.w);
    if (delta.w < __builtin_sqrtf((*step + 0.5f) * (*step + 0.5f))) {
        sequence->state.state_flags &= ~SEQ_CHANNEL_MOVE;
        if ((sequence->state.state_flags & ~SEQ_CHANNEL_MOTION) == 0)
            sequence->state.state_flags = 0;
    } else {
        position->x += x1_xglSin(yaw) * *step;
        position->z += x1_xglCos(yaw) * *step;
        if ((sequence->state.state_flags & SEQ_CHANNEL_MOTION) == 0) {
            u32 *move_flags = &x1_actor->animation.slot.flags;

            if ((*move_flags & ANIM_FLAG_ROOT_MOVE) == 0)
                *move_flags |= ANIM_FLAG_ROOT_MOVE;
            if (*step <= ACTOR_RUN_MOTION_SPEED)
                x1_ACT_setMotion(x1_actor, 1);
            else
                x1_ACT_setMotion(x1_actor, 3);
        }
        sequence->frame_counter++;
    }
}

/* Starts one of four idle motions, chosen at random, on the actor. */
void x1_SEQ_setMotion(Actor *x1_actor) {
    ActSequenceEntry *entry = &x1_actSequence[x1_actor->number];
    SequenceState *sequence = &entry->state;
    MotionTrack *track = &entry->motion;
    /* The four idle motion ids SEQ_setMotion picks from. */
    static u32 mtnIDLE[4] = {1, 6, 11, 9};
    unsigned int variant;

    sequence->state_flags |= SEQ_CHANNEL_MOTION;
    variant = x1_xglSRand() & 3;
    track->flags = 1;
    track->loop_start = -1;
    track->motion = mtnIDLE[variant];
    track->speed = 1.0f;
    track->loop_end = -1;
    track->blend = 8;
}

/* Sets a short random move target that keeps one axis at the actor's current position. */
void x1_SEQ_setPositionRAND(Actor *x1_actor) {
    ActSequenceEntry *sequence = &x1_actSequence[x1_actor->number];
    MoveTrack *track = &sequence->move_channel.move;
    Vector4 *target = &track->target;

    track->target.w = 1.0f / 24.0f;
    sequence->state.state_flags |= SEQ_CHANNEL_MOVE;
    track->frames = -1;
    target->x = (float)(x1_xglSRand() & 7) - 4.0f;
    target->z = (float)(x1_xglSRand() & 7) - 4.0f;
    if (__builtin_fabsf(target->x) < __builtin_fabsf(target->z)) {
        target->x += sequence->anchor.x;
        target->z = x1_actor->position.z;
    } else {
        target->x = x1_actor->position.x;
        target->z += sequence->anchor.z;
    }
}

void x1_SEQ_setRotY2Player(Actor *x1_actor) {
    ActSequenceEntry *entry = &x1_actSequence[x1_actor->number];
    SequenceState *sequence = &entry->state;
    RotationTrack *track = &entry->rotation_channel.rotation;

    sequence->handler[1] = x1_SEQ_rotate;
    sequence->state_flags |= SEQ_CHANNEL_ROTATE_Y;
    track->target = x1_GameLoopState.controlled_actor;
    track->duration[1] = 10;
    track->face_flags |= ROTATION_FACE_Y;
    x1_ACT_setMotion(x1_actor, 7);
}

/* Walks the NPC toward its target on the XZ plane, turning toward it, one step per call. */
void x1_SEQ_moveNPC_XZ(Actor *x1_actor) {
    Vector4 *rotation = &x1_actor->rotation;
    Vector4 *position = &x1_actor->position;
    ActSequenceEntry *sequence = &x1_actSequence[x1_actor->number];
    MoveTrack *track = &sequence->move_channel.move;
    Vector4 *x1_start = &track->x1_start;
    Vector4 *target = &track->target;
    float *step = &track->target.w;
    float yaw;
    Vector4 velocity;
    Vector4 delta;

    if ((sequence->state.flags & SEQ_CHANNEL_MOVE) == 0) {
        sequence->state.flags |= SEQ_CHANNEL_MOVE;
        x1_start->x = position->x;
        x1_start->y = position->y;
        x1_start->z = position->z;
        if (track->frames > 0) {
            float inverse = zgs_console_div(1.0f, track->frames);

            velocity.x = (target->x - x1_start->x) * inverse;
            velocity.y = 0.0f;
            velocity.z = (target->z - x1_start->z) * inverse;
            x1_xglVectorLength(step, &velocity);
            x1_xglAtan2(target->x - position->x, target->z - position->z);
        }
        sequence->frame_counter = 0;
    }

    yaw = x1_xglAtan2(target->x - position->x, target->z - position->z);
    if ((sequence->state.state_flags & SEQ_CHANNEL_ROTATE_Y) == 0)
        rotation->y += x1_nearDir(rotation->y, yaw) * 0.1f;
    if ((sequence->state.state_flags & SEQ_CHANNEL_MOTION) == 0) {
        u32 *move_flags = &x1_actor->animation.slot.flags;

        if ((*move_flags & ANIM_FLAG_ROOT_MOVE) == 0)
            *move_flags |= ANIM_FLAG_ROOT_MOVE;
        if (*step <= ACTOR_RUN_MOTION_SPEED)
            x1_ACT_setMotion(x1_actor, 2);
        else
            x1_ACT_setMotion(x1_actor, 4);
    }

    delta.x = target->x - position->x;
    delta.z = target->z - position->z;
    delta.w = delta.x * delta.x + delta.z * delta.z;
    delta.w = zgs_console_sqrt(delta.w);
    if (delta.w <= __builtin_sqrtf(*step * *step)) {
        sequence->state.state_flags &= ~SEQ_CHANNEL_MOVE;
        if ((sequence->state.state_flags & ~SEQ_CHANNEL_MOTION) == 0)
            sequence->state.state_flags = 0;
    }
    position->x += x1_xglSin(yaw) * *step;
    position->z += x1_xglCos(yaw) * *step;
    sequence->frame_counter++;
}

/* Walks the actor toward its target on the XZ plane, one step per call. */
void x1_SEQ_moveXZ(Actor *x1_actor) {
    Vector4 *rotation = &x1_actor->rotation;
    Vector4 *position = &x1_actor->position;
    ActSequenceEntry *sequence = &x1_actSequence[x1_actor->number];
    MoveTrack *track = &sequence->move_channel.move;
    Vector4 *x1_start = &track->x1_start;
    Vector4 *target = &track->target;
    float *step = &track->target.w;
    float yaw;
    Vector4 velocity;
    Vector4 delta;

    if ((sequence->state.flags & SEQ_CHANNEL_MOVE) == 0) {
        sequence->state.flags |= SEQ_CHANNEL_MOVE;
        x1_start->x = position->x;
        x1_start->y = position->y;
        x1_start->z = position->z;
        if (track->frames > 0) {
            float inverse = zgs_console_div(1.0f, track->frames);

            velocity.x = (target->x - x1_start->x) * inverse;
            velocity.y = 0.0f;
            velocity.z = (target->z - x1_start->z) * inverse;
            x1_xglVectorLength(step, &velocity);
            x1_xglAtan2(target->x - position->x, target->z - position->z);
        }
        sequence->frame_counter = 0;
    }

    yaw = x1_xglAtan2(target->x - position->x, target->z - position->z);
    if ((sequence->state.state_flags & SEQ_CHANNEL_ROTATE_Y) == 0)
        rotation->y += x1_nearDir(rotation->y, yaw) * 0.1f;
    if ((sequence->state.state_flags & SEQ_CHANNEL_MOTION) == 0) {
        u32 *move_flags = &x1_actor->animation.slot.flags;

        if ((*move_flags & ANIM_FLAG_ROOT_MOVE) == 0)
            *move_flags |= ANIM_FLAG_ROOT_MOVE;
    }

    delta.x = target->x - position->x;
    delta.z = target->z - position->z;
    delta.w = delta.x * delta.x + delta.z * delta.z;
    delta.w = zgs_console_sqrt(delta.w);
    if (delta.w <= __builtin_sqrtf(*step * *step)) {
        sequence->state.state_flags &= ~SEQ_CHANNEL_MOVE;
        if ((sequence->state.state_flags & ~SEQ_CHANNEL_MOTION) == 0)
            sequence->state.state_flags = 0;
    }
    position->x += x1_xglSin(yaw) * *step;
    position->z += x1_xglCos(yaw) * *step;
    sequence->frame_counter++;
}

/* Starts the actor's motion channel on first use, then advances its playback time. */
void x1_SEQ_motion(Actor *x1_actor) {
    ActSequenceEntry *sequence = &x1_actSequence[x1_actor->number];
    MotionTrack *track = &sequence->motion;
    ActorAnimationState *animation = &x1_actor->animation;
    float seconds_per_frame;
    float blend;
    float speed;

    if ((sequence->state.flags & SEQ_CHANNEL_MOTION) == 0) {
        seconds_per_frame = 0.033333335f;
        sequence->state.flags |= SEQ_CHANNEL_MOTION;
        animation->slot.flags |= 0x1;
        blend = track->blend * seconds_per_frame;
        animation->slot.flags &= ~0x1;
        track->flags |= MOTION_FLAG_RESTART;
        animation->blendDuration = blend;
        animation->slot.speed = track->speed * seconds_per_frame;
        x1_ACT_setMotion2(x1_actor, track->motion, track->flags);
        if (track->loop_start >= 0) {
            float loop_end = track->loop_end * seconds_per_frame;
            float loop_start = track->loop_start * seconds_per_frame;

            animation->slot.reverseLimit = loop_start;
            animation->slot.forwardLimit = loop_end;
            if (animation->slot.speed < 0.0f)
                animation->slot.frame = loop_end;
            else
                animation->slot.frame = loop_start;
        }
    }
    speed = animation->slot.speed;

    if ((sequence->state.state_flags & ~SEQ_CHANNEL_MOTION) == 0) {
        if (animation->slot.flags & ANIM_FLAG_FINISHED)
            sequence->state.state_flags = 0;
    }
    track->time += speed;
}

/*
 * Runs the actor's sequence handlers, clears the handlers of finished channels,
 * and follows the ground while ACTOR_FLAG_FOLLOW_GROUND is set.
 */
void x1_ACT_updateSequence(Actor *x1_actor) {
    ActSequenceEntry *sequence = &x1_actSequence[x1_actor->number];

    x1_ActStepBegin(x1_actor);
    runSequenceHandlers(x1_actor, &sequence->state);

    if (sequence->state.flags & SEQ_USE_CHANNEL_MASK) {
        unsigned int state = sequence->state.state_flags;

        if ((state & SEQ_CHANNEL_MOVE) == 0)
            sequence->state.handler[0] = 0;
        if ((state & SEQ_CHANNEL_ROTATE_ALL) == 0)
            sequence->state.handler[1] = 0;
        if ((state & SEQ_CHANNEL_MOTION) == 0)
            sequence->state.handler[2] = 0;
        if ((state & sequence->state.channel_mask) == 0)
            x1_actor->flags &= ~ACTOR_FLAG_SEQUENCE_ACTIVE;
    } else if (sequence->state.state_flags == 0) {
        sequence->state.handler[3] = 0;
        x1_actor->flags &= ~ACTOR_FLAG_SEQUENCE_ACTIVE;
        sequence->state.handler[0] = 0;
        sequence->state.handler[1] = 0;
        sequence->state.handler[2] = 0;
        sequence->state.flags = 0;
    }

    if (x1_actor->flags & ACTOR_FLAG_FOLLOW_GROUND) {
        float height = x1_UnduGet(x1_actor->position.x, x1_actor->position.z);

        if (height != GROUND_HEIGHT_NONE)
            x1_actor->position.y = height;
    }
    x1_ActStepMotion(x1_actor);
}

/*
 * Runs the NPC's sequence handlers, picks its next idle behavior once no channel
 * is active, and derives its velocity from the position change.
 */
void x1_ACT_updateNPC(Actor *x1_actor) {
    ActSequenceEntry *sequence = &x1_actSequence[x1_actor->number];
    Vector4 moved;
    float value;
    float expected;
    float x;
    float z;

    x1_ActStepBegin(x1_actor);
    moved.x = x1_actor->position.x;
    moved.y = x1_actor->position.y;
    moved.z = x1_actor->position.z;

    runSequenceHandlers(x1_actor, &sequence->state);

    if (sequence->state.state_flags == 0) {
        sequence->state.handler[0] = 0;
        sequence->state.handler[1] = 0;
        x1_actor->flags &= ~ACTOR_FLAG_SEQUENCE_ACTIVE;
        sequence->state.handler[2] = 0;
        sequence->state.flags = 0;
        sequence->state.handler[3] = 0;
        if (sequence->idle_roll == 0) {
            sequence->state.handler[2] = x1_SEQ_motion;
            x1_SEQ_setMotion(x1_actor);
        } else {
            x1_SEQ_setPositionRAND(x1_actor);
            sequence->state.handler[0] = x1_SEQ_moveNPC_XZ;
        }
        sequence->idle_roll = x1_xglSRand() & 0x3;
    }

    x1_actor->velocity.x = x1_actor->position.x - moved.x;
    x1_actor->velocity.y = 0.0f;
    x1_actor->velocity.z = x1_actor->position.z - moved.z;
    x = x1_actor->position.x;
    z = x1_actor->position.z;
    x1_actor->position.x = moved.x;
    x1_actor->position.z = moved.z;
    moved.x = x;
    moved.z = z;
    /* The ground query slides along walls. */
    x1_actor->ground_query.attrMask = (x1_actor->ground_query.attrMask & ~UNDU_QUERY_MODE_MASK) | UNDU_QUERY_MODE_SLIDE;
    value = x1_UnduCheck(&x1_actor->position.x, &x1_actor->velocity, &x1_actor->ground_query);
    if (value != GROUND_HEIGHT_NONE)
        x1_actor->position.y = value;
    x1_xglVectorLength(&value, &x1_actor->velocity);
    if (value > 0.0f) {
        x1_xglVectorLength(&expected, &moved);
        x1_xglVectorLength(&value, &x1_actor->position);
        if (expected - value != 0.0f) {
            if (sequence->state.state_flags & SEQ_CHANNEL_MOVE)
                sequence->state.state_flags &= ~SEQ_CHANNEL_MOVE;
        }
    }
    x1_ActStepMotion(x1_actor);
}

void x1_ACT_updateDefault(Actor *x1_actor) {
    x1_ActStepBegin(x1_actor);
    if (x1_actor->flags & ACTOR_FLAG_FOLLOW_GROUND)
        x1_actor->position.y = x1_UnduGet(x1_actor->position.x, x1_actor->position.z);
    x1_ActStepMotion(x1_actor);
}

void x1_ACT_updateRECTRand(Actor *x1_actor) {
    x1_ActStepBegin(x1_actor);
    x1_ActStepMotion(x1_actor);
}

/*
 * Moves the player actor from the pad stick or the d-pad, turns it toward the
 * movement direction, and places it on the undulated ground.
 */
void x1_ACT_updatePlayer(Actor *x1_actor) {
    XglPadRecord *pad = &x1_PadData[0];
    Vector4 *position = &x1_actor->position;
    int moved = 0;
    StudioCamera *camera = getCurrentCamera();
    Vector4 stick;
    Vector4 direction;
    Matrix4 matrix;
    float speed;

    x1_ActStepBegin(x1_actor);
    /* SELECT held: L2 returns the player to the origin, L1 toggles state84. */
    if (pad->buttons & PAD_SELECT) {
        if ((u16)(pad->pressed & PAD_L2)) {
            position->x = 0.0f;
            position->z = 0.0f;
        }
        if (pad->pressed & PAD_L1)
            x1_actor->state84 = (x1_actor->state84 + 1) & 0x1;
    }
    if (pad->pressed & PAD_R1)
        position->y += 0.5f;
    if (pad->pressed & PAD_R2)
        position->y -= 0.25f;

    /* The analog stick takes priority over the d-pad; its length picks walk or run. */
    if (pad->axis[2] != 0 || pad->axis[3] != 0) {
        stick.x = pad->position[2];
        stick.y = 0.0f;
        stick.z = pad->position[3];
        stick.w = 1.0f;
        moved = 1;
        x1_xglVectorLength(&speed, &stick);
        if (!(speed < STICK_RUN_THRESHOLD))
            speed = ACTOR_RUN_SPEED;
        else
            speed = ACTOR_WALK_SPEED;
    } else if (pad->buttons & (PAD_UP | PAD_RIGHT | PAD_DOWN | PAD_LEFT)) {
        int direction_bits = 0;
        float heading;

        if (pad->buttons & PAD_UP)
            direction_bits = NEWS_NORTH;
        if (pad->buttons & PAD_RIGHT)
            direction_bits |= NEWS_EAST;
        if (pad->buttons & PAD_LEFT)
            direction_bits |= NEWS_WEST;
        if (pad->buttons & PAD_DOWN)
            direction_bits |= NEWS_SOUTH;
        moved = 1;
        if (pad->buttons & PAD_CROSS)
            speed = ACTOR_RUN_SPEED;
        else
            speed = ACTOR_WALK_SPEED;
        heading = x1_newsToDirection[direction_bits];
        stick.x = x1_xglSin(heading) * STICK_MAX;
        stick.y = 0.0f;
        stick.z = x1_xglCos(heading) * STICK_MAX;
        stick.w = 1.0f;
    }

    /* Turn toward the movement direction, then advance along the turned heading. */
    if (moved) {
        float yaw;
        float difference;
        float turn;

        /* The camera's basis without its translation turns the stick into a world direction. */
        /* Without an active camera the stick is taken as a world direction. The
         * original read the matrix of a null camera. */
        if (camera != 0) {
            QuadwordCopyMatrix(&matrix, &camera->cameraToWorldMatrix);
            matrix[3][0] = 0.0f;
            matrix[3][1] = 0.0f;
            matrix[3][2] = 0.0f;
            x1_xglVectorMulMat(&direction, matrix, &stick);
        } else {
            direction = stick;
        }
        yaw = x1_xglAtan2(direction.x, direction.z);
        difference = x1_nearDir(x1_actor->rotation.y, yaw);
        if (0.87266469f < __builtin_fabsf(difference))
            turn = difference * 0.25f;
        else
            turn = difference * 0.125f;
        x1_actor->rotation.y += turn;
        if (__builtin_fabsf(difference) < 0.174532935f) {
            position->x += x1_xglSin(x1_actor->rotation.y) * speed;
            position->z += x1_xglCos(x1_actor->rotation.y) * speed;
        } else {
            position->x += x1_xglSin(yaw) * speed;
            position->z += x1_xglCos(yaw) * speed;
        }
        if (!(ACTOR_RUN_MOTION_SPEED < speed))
            x1_ACT_setMotion(x1_actor, 1);
        else
            x1_ACT_setMotion(x1_actor, 3);
    } else {
        x1_ACT_setMotion(x1_actor, 0);
    }

    if (__builtin_fabsf(x1_actor->rotation.y * 0.31830987f) >= 2.0f)
        x1_actor->rotation.y -= (int)(x1_actor->rotation.y * 0.31830987f) * 3.1415927f;
    if (x1_actor->state84 == 0)
        x1_actor->position.y = x1_UnduGet2(&x1_actor->ground_query, x1_actor->position.x, x1_actor->position.z);
    x1_ActStepMotion(x1_actor);
}

/* Clears the flags, the handlers and the cleared-on-init fields of one actor's sequence entry. */
void x1_ACT_initSequenceAt(Actor *x1_actor) {
    SequenceState *sequence = &x1_actSequence[x1_actor->number].state;

    sequence->flags = 0;
    sequence->state_flags = 0;
    sequence->cleared_on_init = 0;
    sequence->cleared_on_init_run[0] = 0;
    sequence->cleared_on_init_run[1] = 0;
    sequence->cleared_on_init_run[2] = 0;
    sequence->cleared_on_init_run[3] = 0;
    sequence->handler[0] = 0;
    sequence->handler[1] = 0;
    sequence->handler[2] = 0;
    sequence->handler[3] = 0;
}

/* Resets every sequence entry, then every actor record, to its initial state. */
void x1_ACT_initSequence(void) {
    ActSequenceEntry *sequence;
    Actor *entry;
    int i;

    entry = x1_actor;
    sequence = x1_actSequence;
    for (i = 0; i < ACTOR_COUNT; i++) {
        sequence->state.flags = 0;
        sequence->state.state_flags = 0;
        sequence->state.cleared_on_init = 0;
        sequence->state.cleared_on_init_run[0] = 0;
        sequence->state.cleared_on_init_run[1] = 0;
        sequence->state.cleared_on_init_run[2] = 0;
        sequence->state.cleared_on_init_run[3] = 0;
        sequence->state.handler[0] = 0;
        sequence->state.handler[1] = 0;
        sequence->state.handler[2] = 0;
        sequence->state.handler[3] = 0;
        sequence++;
    }

    for (i = 0; i < ACTOR_COUNT; i++) {
        entry->java_object = 0;
        entry->flags = ACTOR_FLAGS_INITIAL;
        entry->signal = 0;
        entry->frame_counter = 0;
        entry->update = x1_ACT_updateDefault;
        entry->draw = 0;
        entry->childCount = 0;
        entry->parent = 0;
        x1_UnduParamInit(&entry->ground_query);
        entry->shadow_kind = 1;
        entry->shadowSize = ACTOR_SHADOW_SIZE_DEFAULT;
        entry++;
    }
}

/*
 * Clears the java object of `entry`. With a null entry it is meant to reset the
 * flags, the shadow and the java object of every actor, but the loop never
 * advances: it resets the first record of the table 64 times, as the original does.
 */
void x1_ACT_initVMObject(Actor *entry) {
    int i;

    if (entry == 0) {
        entry = x1_actor;
        for (i = 0; i < ACTOR_COUNT; i++) {
            entry->flags = ACTOR_FLAGS_INITIAL;
            entry->shadow_kind = 1;
            entry->shadowSize = ACTOR_SHADOW_SIZE_DEFAULT;
            entry->java_object = 0;
        }
    } else {
        entry->java_object = 0;
    }
}

/* Creates an actor and initializes it as a sequence-driven character. */
Actor *x1_ACT_createChr(int type, int id) {
    Actor *x1_actor = x1_ACT_create(type, id);

    if (x1_actor != 0) {
        SequenceState *sequence = &x1_actSequence[x1_actor->number].state;

        x1_actor->shadow_kind = 1;
        x1_actor->signal = 0;
        x1_actor->java_object = 0;
        x1_actor->flags = ACTOR_FLAGS_INITIAL;
        x1_actor->update = x1_ACT_updateSequence;
        x1_actor->frame_counter = 0;
        x1_actor->scale.x = 1.0f;
        x1_actor->scale.y = 1.0f;
        x1_actor->scale.z = 1.0f;
        x1_actor->scale.w = 1.0f;
        x1_actor->shadowSize = ACTOR_SHADOW_SIZE_DEFAULT;
        sequence->flags = 0;
        sequence->state_flags = 0;
        sequence->cleared_on_init = 0;
        sequence->cleared_on_init_run[0] = 0;
        sequence->cleared_on_init_run[1] = 0;
        sequence->cleared_on_init_run[2] = 0;
        sequence->cleared_on_init_run[3] = 0;
        sequence->handler[0] = 0;
        sequence->handler[1] = 0;
        sequence->handler[2] = 0;
        sequence->handler[3] = 0;
    }
    return x1_actor;
}

/* Creates an actor and initializes it as an NPC that uses ACT_updateNPC. */
Actor *x1_ACT_createNPC(int type, int id) {
    Actor *x1_actor = x1_ACT_create(type, id);

    if (x1_actor != 0) {
        SequenceState *sequence;

        x1_UnduParamInit(&x1_actor->ground_query);
        x1_actor->update = x1_ACT_updateNPC;
        x1_actor->signal = 0;
        x1_actor->frame_counter = 0;
        x1_actor->java_object = 0;
        sequence = &x1_actSequence[x1_actor->number].state;
        sequence->flags = 0;
        sequence->state_flags = 0;
        sequence->cleared_on_init = 0;
        sequence->cleared_on_init_run[0] = 0;
        sequence->cleared_on_init_run[1] = 0;
        sequence->cleared_on_init_run[2] = 0;
        sequence->cleared_on_init_run[3] = 0;
        sequence->handler[0] = 0;
        sequence->handler[1] = 0;
        sequence->handler[2] = 0;
        sequence->handler[3] = 0;
    }
    return x1_actor;
}

void x1_ACT_info(void) {
    int i;

    for (i = 0; i < ACTOR_COUNT; i++) {
    }
}

/* Returns the first active studio camera, or null if none is active. */
static StudioCamera *getCurrentCamera(void) {
    StudioCamera *camera;
    int camera_index;

    for (camera_index = 0; camera_index < STUDIO_CAMERA_COUNT; camera_index++) {
        x1_xglStudioGetCamera(&camera, camera_index);
        if (camera->active)
            return camera;
    }

    return 0;
}

/*
 * Updates a motion-pack actor: its frame follows the play time, and its
 * ground query is asked again under its root joint.
 */
void x1_ACT_updateMPack(Actor *x1_actor) {
    Play *play = x1_PLAY_getCurrent();
    Matrix4 *root;

    x1_ActStepBegin(x1_actor);
    x1_xglMatrixStackUnit();
    x1_SEQ_motion(x1_actor);
    x1_ActStepMotion(x1_actor);

    /* The frame follows the time of the current time chart. */
    x1_actor->animation.slot.frame = play->currentTime;
    /* The ground query forgets its last triangle and is asked again under the
     * root joint: the translation row of the first joint matrix. */
    x1_actor->ground_query.queryFlags = 0;

    /* An actor without joint matrices has no root to ask under. The original
     * followed the null pointer. */
    root = x1_actor->jointMatrices;
    if (root != 0)
        x1_UnduGet2(&x1_actor->ground_query, root[0][3][0], root[0][3][2]);
}

/* Resets the state of every actor record for a new scene. */
void x1_ACT_initScene(void) {
    Actor *entry;
    int remaining;

    entry = x1_actor;
    remaining = ACTOR_COUNT - 1;
    do {
        remaining--;
        entry->flags = ACTOR_FLAGS_INITIAL;
        entry->shadow_kind = 1;
        entry->shadowSize = ACTOR_SHADOW_SIZE_DEFAULT;
        entry->state84 = 0;
        entry->inUseId = 0;
        entry->update = 0;
        entry->draw = 0;
        entry->position.w = 1.0f;
        entry->velocity.w = 0.0f;
        entry->acceleration.w = 0.0f;
        x1_UnduParamInit(&entry->ground_query);
        entry++;
    } while (remaining >= 0);
}

/*
 * Converts the hand code into the form ACT_setHumanHand takes. Does nothing when
 * any bit of 0xf000 is set in the actor's inUseId.
 */
void x1_ACT_setHand(Actor *x1_actor, int hand) {
    int category;
    int code;

    if (x1_actor->inUseId & 0xf000) {
        return;
    }

    category = hand & 0xf0;
    code = hand & 0xf;
    switch (category) {
    case 0x00: code |= code << 8; break;
    case 0x10: code |= 0x8000; break;
    case 0x20: code = (code << 8) | 0x80; break;
    }
    x1_ACT_setHumanHand(x1_actor, code);
}

void x1_ACT_filterGuno(Actor *x1_actor) {
    x1_nmlModelSetToumei(1);
    x1_nmlModelSetZwrite(1);
    x1_nmlModelSetStencil(1);
    x1_nmlModelSetFilter(NML_FILTER_GUNO, x1_actor->drawEnv.filter_param[2], x1_actor->drawEnv.filter_param[1]);
    x1_nmlModelSetTransparency(x1_actor->drawEnv.transparency);
    x1_nmlModelSetReflTransparency(x1_actor->drawEnv.filter_param[0]);
}

void x1_ACT_filterStealth(Actor *x1_actor) {
    x1_nmlModelSetToumei(1);
    x1_nmlModelSetZwrite(1);
    x1_nmlModelSetStencil(1);
    x1_nmlModelSetFilter(NML_FILTER_STEALTH, x1_actor->drawEnv.filter_param[2], x1_actor->drawEnv.filter_param[1]);
    x1_nmlModelSetTransparency(x1_actor->drawEnv.transparency);
    x1_nmlModelSetReflTransparency(x1_actor->drawEnv.filter_param[0]);
}

/* Defined here, not with the data above: moving it before the functions that use it changes the original code or data
 * order. */
float x1_invPi = 0.31830987334251404f;

float x1_nearDirPi = 3.1415927410125732f;

float x1_nearDirTwoPi = 6.2831854820251465f;

float x1_piForDoubledWhole = 3.1415927410125732f;
