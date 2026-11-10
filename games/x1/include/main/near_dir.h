#ifndef INCLUDE_MAIN_NEAR_DIR_H
#define INCLUDE_MAIN_NEAR_DIR_H

#include "shared.h"
#include "main/xgl_studio.h"
#include "main/act_1.h"

/*
 * Channels of a sequence entry. SequenceState.flags marks the channels that
 * have been started and state_flags the channels still running; both use
 * these bits. Rotation and scale have one bit per axis.
 */
#define SEQ_CHANNEL_MOVE 0x1
#define SEQ_CHANNEL_ROTATE_X 0x2
#define SEQ_CHANNEL_ROTATE_Y 0x4
#define SEQ_CHANNEL_ROTATE_Z 0x8
#define SEQ_CHANNEL_ROTATE_ALL 0xe
#define SEQ_CHANNEL_MOTION 0x10
#define SEQ_CHANNEL_SCALE_X 0x20
#define SEQ_CHANNEL_SCALE_Y 0x40
#define SEQ_CHANNEL_SCALE_Z 0x80
#define SEQ_CHANNEL_SCALE_ALL 0xe0
/* SequenceState.flags: ACT_updateSequence trims handlers by channel_mask. */
#define SEQ_USE_CHANNEL_MASK 0x100
#define SEQ_HANDLER_COUNT 4

/*
 * The sequence table is a runtime structure: its entries hold real pointers and
 * no code may assume the offset of a member. The offsets in the comments below
 * are those of the original program, where a pointer had 4 bytes and an entry
 * 0x260, and are kept as a reference to it only.
 */

/* A sequence handler: called once a frame with the actor whose entry holds it. */
typedef void (*ActSequenceHandler)(struct Actor *x1_actor);

/* Spline channel of a sequence entry (the move, rotation and scale channels have this form
 * when a spline drives them). */
typedef struct {
    void *spline;
    short frame;
    short last_frame;
    u16 flags;
} SplineTrack;

/*
 * The head of an actSequence entry.
 *
 *   flags         the channels that have been started (SEQ_CHANNEL bits) and
 *                 SEQ_USE_CHANNEL_MASK.
 *   state_flags   the channels that are still running. A handler clears its bit
 *                 when it reaches its goal.
 *   channel_mask  the channels a waiting script thread waits for: with
 *                 SEQ_USE_CHANNEL_MASK, ACT_updateSequence clears the actor's
 *                 busy flag once none of these runs.
 *   cleared_on_init
 *                 the start mode Chr.start stores.
 *   cleared_on_init_run[4]
 *                 four words ACT_initSequenceAt clears. Chr.start keeps the
 *                 script method of the Chr's thread in the first.
 *   handler[4]    the four handler slots: movement, rotation, motion and scale.
 *                 A slot holds the address of an ActSequenceHandler or null.
 *                 The slots are data pointers because their users store
 *                 handlers declared with different parameter lists.
 */
typedef struct SequenceState {
    u32 flags;
    u32 state_flags;
    u32 channel_mask;
    u32 cleared_on_init;
    u32 unmodeled_10;
    void *cleared_on_init_run[4];
    void *handler[SEQ_HANDLER_COUNT];
} SequenceState;

typedef struct MoveTrack {
    struct Actor *target_actor;
    int frames;
    u8 unmodeled_08[0x10 - 0x08];
    Vector4 x1_start;
    Vector4 target;
} MoveTrack;

typedef struct MotionTrack {
    float time;
    u8 unmodeled_04[0x08 - 0x04];
    u32 motion;
    u8 unmodeled_0c[0x10 - 0x0c];
    short loop_start;
    short loop_end;
    u8 blend;
    u8 unmodeled_15[0x18 - 0x15];
    u32 flags;
    float speed;
} MotionTrack;

typedef struct RotationTrack {
    struct Actor *target;
    u8 unmodeled_04[0x10 - 0x04];
    int duration[3];
    u32 face_flags;
    float x1_start[3];
    u8 unmodeled_2c[0x30 - 0x2c];
    float goal[3];
    u8 unmodeled_3c[0x40 - 0x3c];
    float step[3];
} RotationTrack;

/* The scale track of a sequence entry: per-axis frame counts, then
 * the start, goal and per-frame step SEQ_scale walks the actor's scale
 * through. */
typedef struct ScaleTrack {
    u8 unmodeled_00[0x10];
    int duration[3];
    u8 unmodeled_1c[0x20 - 0x1c];
    float x1_start[3];
    u8 unmodeled_2c[0x30 - 0x2c];
    float goal[3];
    u8 unmodeled_3c[0x40 - 0x3c];
    float step[3];
} ScaleTrack;

typedef struct ActSequenceEntry {
    SequenceState state;
    u32 frame_counter;
    /* The movement channel (SEQ_move) or, in the spline form, the spline channel. */
    union {
        SplineTrack spline;
        MoveTrack move;
    } move_channel;
    u8 unmodeled_68[0xb8 - 0x68];
    /* The rotation channel (SEQ_rotate) or, in the spline form, the spline channel. */
    union {
        SplineTrack spline;
        RotationTrack rotation;
    } rotation_channel;
    u8 unmodeled_104[0x138 - 0x104];
    MotionTrack motion;
    u8 unmodeled_158[0x1b8 - 0x158];
    /* The scale channel (SEQ_scale) or, in the spline form, the spline channel. */
    union {
        SplineTrack spline;
        ScaleTrack scale;
    } scale_channel;
    u8 unmodeled_204[0x238 - 0x204];
    u32 idle_roll;
    u32 unmodeled_23c;
    Vector4 anchor;
    u8 unmodeled_250[0x260 - 0x250];
} ActSequenceEntry;

/* One entry per actor, selected by Actor.number. */
extern ActSequenceEntry x1_actSequence[ACTOR_COUNT];

/* Functions and data used by other translation units. */
extern float x1_nearDir(float from, float to);
void x1_ACT_initScene(void);

#endif /* INCLUDE_MAIN_NEAR_DIR_H */
