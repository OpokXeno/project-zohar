#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "map_create_unit_peer.h"
#include "main/map_1.h"
#include "main/map_2.h"
#include "main/play.h"
#include "main/align.h"
#include "main/nml_model_set.h"
#include "main/game_loop_state.h"
#include "main/game.h"
#include "main/xgl_thread.h"
#include "engine/zgs_vec.h"
#include "x1_script_mem.h"

#include <string.h>

/*
 * UnitSequenceEntry.flags (a track was started) and .state (a track is
 * still running) share one bit layout: one bit per animated channel.
 */
#define MAP_SEQ_MOVE 0x01
#define MAP_SEQ_ROTATE_X 0x02
#define MAP_SEQ_ROTATE_Y 0x04
#define MAP_SEQ_ROTATE_Z 0x08
#define MAP_SEQ_ROTATE (MAP_SEQ_ROTATE_X | MAP_SEQ_ROTATE_Y | MAP_SEQ_ROTATE_Z)
#define MAP_SEQ_MOTION 0x10
#define MAP_SEQ_SCALE_X 0x20
#define MAP_SEQ_SCALE_Y 0x40
#define MAP_SEQ_SCALE_Z 0x80
#define MAP_SEQ_SCALE (MAP_SEQ_SCALE_X | MAP_SEQ_SCALE_Y | MAP_SEQ_SCALE_Z)

/* UnitRotChannel.flags: the axis whose goal is the direction to the target unit. */
#define MAP_FACE_X 0x1
#define MAP_FACE_Y 0x2
#define MAP_FACE_Z 0x4

/* One component of `goal` carried through a bone matrix: the three
 * rotation/scale rows, then the translation row. */
#define MAP_BONE_TRANSFORM(bone, column)                                                                               \
    (goal.x * (bone)[0][column] + goal.y * (bone)[1][column] + goal.z * (bone)[2][column] + (bone)[3][column])

/* Build the matrix from the position, rotation and scale kept by both
 * sequenced units and motion-pack units. */
#define MAP_BUILD_UNIT_TRANSFORM(unit)                                                                                 \
    do {                                                                                                               \
        x1_xglMatrixStackUnit();                                                                                          \
        x1_xglMatrixStackTrans(&(unit)->position.x);                                                                      \
        x1_xglMatrixStackRotX((unit)->rotation.x);                                                                        \
        x1_xglMatrixStackRotY((unit)->rotation.y);                                                                        \
        x1_xglMatrixStackRotZ((unit)->rotation.z);                                                                        \
        x1_xglMatrixStackScale(&(unit)->scale.x);                                                                         \
        x1_xglMatrixStackSave((unit)->matrix);                                                                            \
    } while (0)

extern Play *x1_PLAY_getCurrent(void);
extern MapUnitRecord x1_MapUnit[MAP_UNIT_COUNT];

/* MapUnitRecord.flags: the unit's update is skipped (the unit list of map_2.c). */
#define MAP_PARTS_SUSPENDED 0x10

/* The part of the logic frame that the picture shows, 1 whenever the field is not between two
 * logic frames. Set by x1_MapPartsShow. */
float x1_MapPartsReached = 1.0f;

/* The joint matrices of an actor that a sequence follows, one 4 by 4 matrix per joint. */
static Matrix4 *actorJointMatrices(void *actor) {
    return ((Actor *)actor)->jointMatrices;
}

/*
 * The part matrices of the current map's scenery model, which the parts sequences write a
 * unit's matrix into, and their number. Null when no map with a model is loaded. The
 * matrices are values in the loaded model, as in the original.
 */
static Matrix4 *mapPartMatrices(int *count) {
    SubMapLoadState *map = x1_MapGetResource();
    NmlModel *model = map != 0 ? map->lex_file : 0;

    if (model == 0) {
        return 0;
    }
    *count = model->partCount;
    return (Matrix4 *)((unsigned char *)model + model->weightedMatrixOffset);
}

/*
 * Creates the unit for slot and serial, then resets its animation, scale and
 * sequence entry to defaults. Returns the unit, or 0 when none was created.
 */
MapUnitRecord *x1_MAP_createUnitPeer(int slot, int serial) {
    MapUnitRecord *unit = x1_MAP_createUnit(slot, serial);
    UnitSequenceEntry *sequence;

    if (unit != 0) {
        sequence = &x1_unitSequence[unit->slot];
        unit->motion_mask = 0x1ff;
        mapUnitAnim(unit)->speed = 0.033333335f;
        unit->signal = 0;
        unit->scale.w = 1.0f;
        unit->scale.z = 1.0f;
        unit->scale.y = 1.0f;
        unit->sequence = 0;
        unit->sequenceNo = 0;
        unit->scale.x = 1.0f;
        if (serial != 0x6025) {
            unit->update = 0;
        }
        *mapSequenceGroup(sequence) = -1;
        sequence->scaleSequence = 0;
        sequence->flags = 0;
        sequence->state = 0;
        sequence->pivot_x = 0;
        sequence->pivot_y = 0;
        sequence->pivot_z = 0;
        *mapSequencePivotW(sequence) = 1.0f;
        sequence->axis_x = 1.0f;
        sequence->axis_y = 0;
        sequence->axis_z = 0;
        sequence->mode = 0;
        /* The four words at +0x14: the script method of the sequence and the three behind it. */
        sequence->method = 0;
        memset(sequence->unmodeled_18, 0, sizeof(sequence->unmodeled_18));
        sequence->transSequence = 0;
        sequence->rotateSequence = 0;
        sequence->motionSequence = 0;
        sequence->axis_w = 1.0f;
    }
    return unit;
}

/*
 * Turns the unit's yaw toward the track goal point, transformed by the bone
 * matrix.
 */
void x1_SEQ_rotYCNSUnitChr(MapUnitRecord *unit) {
    Vector4 *position = &unit->position;
    Vector4 *rotation = &unit->rotation;
    UnitSequenceEntry *sequence = &x1_unitSequence[unit->slot];
    UnitRotChannel *track = &sequence->rotation;
    /* The joint index is the second word of the durations (Unit.rotYCNS stores it there). */
    Matrix4 *bone = &actorJointMatrices(track->track.source)[track->frames[1]];
    Vector4 goal;
    Vector4 world;

    goal.w = 1.0f;
    goal.x = track->target[0];
    goal.y = track->target[1];
    goal.z = track->target[2];
    sequence->state = 1;
    world.x = MAP_BONE_TRANSFORM(*bone, 0);
    world.y = MAP_BONE_TRANSFORM(*bone, 1);
    world.z = MAP_BONE_TRANSFORM(*bone, 2);
    rotation->y = x1_xglAtan2(world.x - position->x, world.z - position->z);
}

/* Moves the unit to the track offset point, transformed by the bone matrix. */
void x1_SEQ_transCNSUnitChr(MapUnitRecord *unit) {
    Vector4 *position = &unit->position;
    UnitSequenceEntry *sequence = &x1_unitSequence[unit->slot];
    UnitTransSequence *track = &sequence->trans;
    Matrix4 *bone = &actorJointMatrices(track->track.source)[track->param];
    Vector4 goal;
    Vector4 world;

    goal.w = 1.0f;
    goal.x = track->x;
    goal.y = track->y;
    goal.z = track->z;
    sequence->state = 1;
    world.x = MAP_BONE_TRANSFORM(*bone, 0);
    world.y = MAP_BONE_TRANSFORM(*bone, 1);
    world.z = MAP_BONE_TRANSFORM(*bone, 2);
    position->w = goal.w;
    position->x = world.x;
    position->y = world.y;
    position->z = world.z;
}

/* Steps each rotation axis toward its goal angle over its track duration. */
void x1_SEQ_rotateUnit(MapUnitRecord *unit) {
    Vector4 *position = &unit->position;
    Vector4 *rotation = &unit->rotation;
    UnitSequenceEntry *sequence = &x1_unitSequence[unit->slot];
    UnitRotChannel *track = &sequence->rotation;
    float *x1_start = mapRotationStart(track);
    float *goal = track->target;
    float *step = track->step;
    /* The actor that the unit turns to: read only while a face flag is set (Unit.rotX and rotY with a Chr). */
    Actor *target = track->track.source;
    float distance[3];

    /*
     * Start each axis whose track has just begun, or hold it still when it is
     * not running.
     */
    if ((sequence->flags & MAP_SEQ_ROTATE_X) == 0) {
        if (sequence->state & MAP_SEQ_ROTATE_X) {
            x1_start[0] = rotation->x;
            if (track->flags & 0x1)
                goal[1] = x1_xglAtan2(target->position.y - position->y, target->position.z - position->z);
            if (track->frames[0] > 0) {
                float inverse = zgs_console_div(1.0f, track->frames[0]);

                step[0] = x1_nearDir(x1_start[0], goal[0]) * inverse;
            }
            *mapSequenceFrameCounter(sequence) = 0;
            sequence->flags |= MAP_SEQ_ROTATE_X;
        } else {
            step[0] = 0.0f;
            sequence->flags |= MAP_SEQ_ROTATE_X;
        }
    }
    if ((sequence->flags & MAP_SEQ_ROTATE_Y) == 0) {
        if (sequence->state & MAP_SEQ_ROTATE_Y) {
            x1_start[1] = rotation->y;
            if (track->flags & 0x2)
                goal[1] = x1_xglAtan2(target->position.x - position->x, target->position.z - position->z);
            if (track->frames[1] > 0) {
                float inverse = zgs_console_div(1.0f, track->frames[1]);

                step[1] = x1_nearDir(x1_start[1], goal[1]) * inverse;
            }
            *mapSequenceFrameCounter(sequence) = 0;
            sequence->flags |= MAP_SEQ_ROTATE_Y;
        } else {
            step[1] = 0.0f;
            sequence->flags |= MAP_SEQ_ROTATE_Y;
        }
    }
    if ((sequence->flags & MAP_SEQ_ROTATE_Z) == 0) {
        if (sequence->state & MAP_SEQ_ROTATE_Z) {
            x1_start[2] = rotation->z;
            if (track->flags & 0x4)
                goal[1] = x1_xglAtan2(unit->position.x - position->x, unit->position.y - position->y);
            if (track->frames[2] > 0) {
                float inverse = zgs_console_div(1.0f, track->frames[2]);

                step[2] = x1_nearDir(x1_start[2], goal[2]) * inverse;
            }
            *mapSequenceFrameCounter(sequence) = 0;
            sequence->flags |= MAP_SEQ_ROTATE_Z;
        } else {
            step[2] = 0.0f;
            sequence->flags |= MAP_SEQ_ROTATE_Z;
        }
    }

    /* Advance each axis that is still turning toward its goal. */
    if (sequence->state & MAP_SEQ_ROTATE_X) {
        if (track->flags & 0x1)
            goal[1] = x1_xglAtan2(unit->position.y - position->y, unit->position.z - position->z);
        distance[0] = __builtin_fabsf(x1_nearDir(goal[0], rotation->x));
        if (distance[0] <= __builtin_fabsf(step[0])) {
            sequence->state &= ~MAP_SEQ_ROTATE_X;
            rotation->x = goal[0];
        } else {
            rotation->x += step[0];
        }
    }
    if (sequence->state & MAP_SEQ_ROTATE_Y) {
        if (track->flags & 0x2)
            goal[1] = x1_xglAtan2(unit->position.x - position->x, unit->position.z - position->z);
        distance[1] = __builtin_fabsf(x1_nearDir(goal[1], rotation->y));
        if (distance[1] <= __builtin_fabsf(step[1])) {
            sequence->state &= ~MAP_SEQ_ROTATE_Y;
            rotation->y = goal[1];
        } else {
            rotation->y += step[1];
        }
    }
    if (sequence->state & MAP_SEQ_ROTATE_Z) {
        if (track->flags & 0x4)
            goal[1] = x1_xglAtan2(unit->position.x - position->x, unit->position.y - position->y);
        distance[2] = __builtin_fabsf(x1_nearDir(goal[2], rotation->z));
        if (distance[2] <= __builtin_fabsf(step[2])) {
            rotation->z = goal[2];
            sequence->state &= ~MAP_SEQ_ROTATE_Z;
        } else {
            rotation->z += step[2];
        }
    }
}

/* Steps each scale axis toward its goal over its track duration. */
void x1_SEQ_scaleUnit(MapUnitRecord *unit) {
    UnitSequenceEntry *sequence = &x1_unitSequence[unit->slot];
    UnitScaleChannel *track = &sequence->scale;
    float *x1_start = mapScaleStart(track);
    float *goal = track->target;
    float *step = track->step;
    Vector4 *scale = &unit->scale;
    float distance[3];

    /*
     * Start each axis whose track has just begun, or hold it still when it is
     * not running.
     */
    if ((sequence->flags & 0x20) == 0) {
        if (sequence->state & 0x20) {
            x1_start[0] = scale->x;
            if (track->frames[0] > 0)
                step[0] = (goal[0] - x1_start[0]) * zgs_console_div(1.0f, track->frames[0]);
            sequence->flags |= 0x20;
            *mapSequenceFrameCounter(sequence) = 0;
        } else {
            step[0] = 0.0f;
            sequence->flags |= 0x20;
        }
    }
    if ((sequence->flags & 0x40) == 0) {
        if (sequence->state & 0x40) {
            x1_start[1] = scale->y;
            if (track->frames[1] > 0)
                step[1] = (goal[1] - x1_start[1]) * zgs_console_div(1.0f, track->frames[1]);
            sequence->flags |= 0x40;
            *mapSequenceFrameCounter(sequence) = 0;
        } else {
            step[1] = 0.0f;
            sequence->flags |= 0x40;
        }
    }
    if ((sequence->flags & 0x80) == 0) {
        if (sequence->state & 0x80) {
            x1_start[2] = scale->z;
            if (track->frames[2] > 0)
                step[2] = (goal[2] - x1_start[2]) * zgs_console_div(1.0f, track->frames[2]);
            sequence->flags |= 0x80;
            *mapSequenceFrameCounter(sequence) = 0;
        } else {
            step[2] = 0.0f;
            sequence->flags |= 0x80;
        }
    }

    /* Advance each axis that is still scaling toward its goal. */
    if (sequence->state & 0x20) {
        distance[0] = __builtin_fabsf(goal[0] - scale->x);
        if (distance[0] <= __builtin_fabsf(step[0])) {
            scale->x = goal[0];
            sequence->state &= ~0x20;
        } else {
            scale->x += step[0];
        }
    }
    if (sequence->state & 0x40) {
        distance[1] = __builtin_fabsf(goal[1] - scale->y);
        if (distance[1] <= __builtin_fabsf(step[1])) {
            scale->y = goal[1];
            sequence->state &= ~0x40;
        } else {
            scale->y += step[1];
        }
    }
    if (sequence->state & 0x80) {
        distance[2] = __builtin_fabsf(goal[2] - scale->z);
        if (distance[2] <= __builtin_fabsf(step[2])) {
            scale->z = goal[2];
            sequence->state &= ~0x80;
        } else {
            scale->z += step[2];
        }
    }
}

/*
 * Samples the rotation spline for the current frame and stores the angles in
 * radians.
 */
void x1_SEQ_rotateUnitSPL(MapUnitRecord *unit) {
    UnitSequenceEntry *sequence = &x1_unitSequence[unit->slot];
    UnitTrack *track = &sequence->rotation.track;
    void *spline = track->source;
    float sample[3];

    if ((sequence->flags & 0xe) == 0) {
        sequence->flags |= 0xe;
        track->frame = 0;
    }

    x1_SPL_getValueXYZ(sample, spline, (float)track->frame);

    unit->rotation.x = sample[0] / 180.0f * 3.1415927f;
    unit->rotation.y = sample[1] / 180.0f * 3.1415927f;
    unit->rotation.z = sample[2] / 180.0f * 3.1415927f;

    track->frame++;
    if ((short)track->last_frame < track->frame)
        sequence->state &= ~0xe;
}

/* Samples the scale spline for the current frame and stores the scale. */
void x1_SEQ_scaleUnitSPL(MapUnitRecord *unit) {
    UnitSequenceEntry *sequence = &x1_unitSequence[unit->slot];
    UnitTrack *track = &sequence->scale.track;
    void *spline = track->source;
    float sample[3];

    if ((sequence->flags & 0xe0) == 0) {
        sequence->flags |= 0xe0;
        track->frame = 0;
    }

    x1_SPL_getValueXYZ(sample, spline, (float)track->frame);

    unit->scale.x = sample[0];
    unit->scale.y = sample[1];
    unit->scale.z = sample[2];

    track->frame++;
    if ((short)track->last_frame < track->frame)
        sequence->state &= ~0xe0;
}

/*
 * Samples the move spline for the current frame and moves the unit to the
 * sample. Faces the unit along the path when the move track asks for it and no
 * Y rotation track is running.
 */
void x1_SEQ_moveUnitSPL(MapUnitRecord *unit) {
    UnitSequenceEntry *sequence = &x1_unitSequence[unit->slot];
    UnitTrack *track = &sequence->trans.track;
    void *spline = track->source;
    float sample[3];

    if ((sequence->flags & 0x1) == 0) {
        sequence->flags |= 0x1;
        track->frame = 0;
    }

    x1_SPL_getValueXYZ(sample, spline, (float)track->frame);

    if ((sequence->state & MAP_SEQ_ROTATE_Y) == 0) {
        if (track->flags & 0x10)
            unit->rotation.y = x1_xglAtan2(sample[0] - unit->position.x, sample[2] - unit->position.z);
    }

    track->frame++;
    unit->position.x = sample[0];
    unit->position.y = sample[1];
    unit->position.z = sample[2];
    if ((short)track->last_frame < track->frame)
        sequence->state &= ~0x1;
}

/*
 * Walks the unit toward its followed unit at the track step, turning to face
 * it, and ends the move when it gets close to that unit.
 */
void x1_SEQ_moveUnitChr(MapUnitRecord *unit) {
    Vector4 *position = &unit->position;
    Vector4 *rotation = &unit->rotation;
    UnitSequenceEntry *sequence = &x1_unitSequence[unit->slot];
    MapUnitWalkTrack *track = mapSequenceWalk(sequence);
    float *x1_start = track->start;
    float *step = &track->step;
    /* The followed record is the actor of a Chr. */
    Vector4 *target = (Vector4 *)&((Actor *)track->followed)->position;
    float yaw;
    Vector4 velocity;
    Vector4 delta;

    if ((sequence->flags & 0x1) == 0) {
        sequence->flags |= 0x1;
        x1_start[0] = position->x;
        x1_start[1] = position->y;
        x1_start[2] = position->z;
        if (track->frames > 0) {
            float inverse = zgs_console_div(1.0f, track->frames);

            velocity.x = (target->x - x1_start[0]) * inverse;
            velocity.z = (target->z - x1_start[2]) * inverse;
            velocity.y = 0.0f;
            x1_xglVectorLength(step, &velocity);
        }
        x1_xglAtan2(target->x - position->x, target->z - position->z);
        *mapSequenceFrameCounter(sequence) = 0;
    }

    yaw = x1_xglAtan2(target->x - position->x, target->z - position->z);
    if ((sequence->state & MAP_SEQ_ROTATE_Y) == 0)
        rotation->y = yaw;

    delta.x = target->x - position->x;
    delta.z = target->z - position->z;
    delta.w = delta.x * delta.x + delta.z * delta.z;
    delta.w = zgs_console_sqrt(delta.w);
    if (delta.w < __builtin_sqrtf((*step + 0.5f) * (*step + 0.5f))) {
        sequence->state &= ~0x1;
        if ((sequence->state & ~0x10) == 0)
            sequence->state = 0;
    } else {
        position->x += x1_xglSin(yaw) * *step;
        position->z += x1_xglCos(yaw) * *step;
        (*mapSequenceFrameCounter(sequence))++;
    }
}

/*
 * Walks the unit toward the track destination in the XZ plane at the track
 * step, and ends the move when it is within one step.
 */
void x1_SEQ_moveUnitXZ(MapUnitRecord *unit) {
    Vector4 *position = &unit->position;
    Vector4 *rotation = &unit->rotation;
    UnitSequenceEntry *sequence = &x1_unitSequence[unit->slot];
    MapUnitWalkTrack *track = mapSequenceWalk(sequence);
    float *x1_start = track->start;
    /* The destination: x, y and z. The step follows it as the fourth float. */
    Vector4 *target = (Vector4 *)&track->target_x;
    float *step = &track->step;
    float yaw;
    Vector4 velocity;
    Vector4 delta;

    if ((sequence->flags & 0x1) == 0) {
        sequence->flags |= 0x1;
        x1_start[0] = position->x;
        x1_start[1] = position->y;
        x1_start[2] = position->z;
        if (track->frames > 0) {
            float inverse = zgs_console_div(1.0f, track->frames);

            velocity.x = (target->x - x1_start[0]) * inverse;
            velocity.y = 0.0f;
            velocity.z = (target->z - x1_start[2]) * inverse;
            x1_xglVectorLength(step, &velocity);
            x1_xglAtan2(target->x - position->x, target->z - position->z);
        }
        *mapSequenceFrameCounter(sequence) = 0;
    }

    yaw = x1_xglAtan2(target->x - position->x, target->z - position->z);
    if ((sequence->state & MAP_SEQ_ROTATE_Y) == 0)
        rotation->y = yaw;

    delta.x = target->x - position->x;
    delta.z = target->z - position->z;
    delta.w = delta.x * delta.x + delta.z * delta.z;
    delta.w = zgs_console_sqrt(delta.w);
    if (delta.w <= __builtin_sqrtf(*step * *step)) {
        sequence->state &= ~0x1;
        if ((sequence->state & ~0x10) == 0)
            sequence->state = 0;
    }
    position->x += x1_xglSin(yaw) * *step;
    position->z += x1_xglCos(yaw) * *step;
    (*mapSequenceFrameCounter(sequence))++;
}

/*
 * Starts the motion track on the first call. Clears the sequence state when
 * only the motion bit remains and the animation has flag 0x1000.
 */
void x1_SEQ_motionUnit(MapUnitRecord *unit) {
    UnitSequenceEntry *sequence = &x1_unitSequence[unit->slot];
    UnitMotionChannel *track = &sequence->motion;
    AnmDefaultState *anim = mapUnitAnim(unit);

    if ((sequence->flags & 0x10) == 0) {
        sequence->flags |= 0x10;
        x1_MAP_setUnitMotion(unit, track->motion);
        anim->flags = track->blend;
        if (track->first_frame >= 0) {
            float loop_start = track->first_frame * 0.033333335f;
            float loop_end = track->last_frame * 0.033333335f;

            anim->reverse_limit = loop_start;
            anim->frame = loop_start;
            anim->forward_limit = loop_end;
        }
        anim->speed = track->speed * 0.033333335f;
    }

    if ((sequence->state & ~0x10) == 0) {
        if (anim->flags & 0x1000)
            sequence->state = 0;
    }
}

/*
 * Selects a motion of the unit's motion pack and resets the unit's motion clock on it.
 *
 * The unit keeps its motion pack as a script reference in the word behind its resources
 * (Toolkit.loadResource stores it there). The original kept the address.
 */
void x1_MAP_setUnitMotion(MapUnitRecord *unit, int motionId) {
    zref pack = (zref)unit->cleared_d8[1];

    mapUnitAnim(unit)->entry_index = (short)motionId;
    x1_ANM_resetDefault(mapUnitAnim(unit), pack != 0 ? x1_script_peer(pack) : 0);
}

void x1_MAP_updateUnitMotion(void) {}

/*
 * Calls callback with the flags of every unit whose sequence entry belongs to
 * group. Returns 0.
 */
int x1_MAP_callUnitGroup(int group, void (*callback)(int *)) {
    UnitSequenceEntry *sequence_entry;
    int index;

    if (callback != 0) {
        for (index = 0; index < 64; index++) {
            sequence_entry = &x1_unitSequence[index];
            if (*mapSequenceGroup(sequence_entry) == group) {
                callback((int *)&x1_MapUnit[index].flags);
            }
        }
    }
    return 0;
}

/*
 * Rebuilds the unit transform, advances its motion and copies the play time
 * into the animation.
 */
void x1_MAP_updateUnitMPack(MapUnitRecord *unit) {
    Play *play = x1_PLAY_getCurrent();

    MAP_BUILD_UNIT_TRANSFORM(unit);
    x1_SEQ_motionUnit(unit);

    mapUnitAnim(unit)->frame = play->currentTime;
}

/*
 * Calls the four sequence functions of the unit in the order of the original (movement,
 * rotation, motion, scale) and clears the sequence once no track is running.
 */
static void runUnitSequences(MapUnitRecord *unit, UnitSequenceEntry *sequence_entry) {
    if (sequence_entry->transSequence != 0) {
        sequence_entry->transSequence(unit);
    }
    if (sequence_entry->rotateSequence != 0) {
        sequence_entry->rotateSequence(unit);
    }
    if (sequence_entry->motionSequence != 0) {
        sequence_entry->motionSequence(unit);
    }
    if (sequence_entry->scaleSequence != 0) {
        sequence_entry->scaleSequence(unit);
    }

    if (sequence_entry->state == 0) {
        unit->flags &= ~2u;
        sequence_entry->flags = 0;
        sequence_entry->transSequence = 0;
        sequence_entry->rotateSequence = 0;
        sequence_entry->motionSequence = 0;
        sequence_entry->scaleSequence = 0;
    }
}

/*
 * Runs the unit's sequence callbacks, clears the sequence once no track is
 * running, snaps the unit to the ground when flagged, and rebuilds the
 * transform.
 */
void x1_MAP_updateUnitSequence(MapUnitRecord *unit) {
    UnitSequenceEntry *sequence_entry;

    sequence_entry = &x1_unitSequence[unit->slot];
    runUnitSequences(unit, sequence_entry);

    if (unit->flags & MAP_UNIT_FOLLOW_GROUND) {
        float ground_height = x1_UnduGet(unit->position.x, unit->position.z);

        if (ground_height != GROUND_HEIGHT_NONE) {
            unit->position.y = ground_height;
        }
    }

    MAP_BUILD_UNIT_TRANSFORM(unit);
}

/* Snaps the unit to the ground when flagged, then rebuilds its transform. */
void x1_MAP_updateUnitDefault(MapUnitRecord *unit) {
    if (unit->flags & MAP_UNIT_FOLLOW_GROUND) {
        float undulation = x1_UnduGet(unit->position.x, unit->position.z);

        if (undulation != GROUND_HEIGHT_NONE)
            unit->position.y = undulation;
    }

    x1_xglMatrixStackUnit();
    x1_xglMatrixStackTrans(&unit->position.x);
    x1_xglMatrixStackRotX(unit->rotation.x);
    x1_xglMatrixStackRotY(unit->rotation.y);
    x1_xglMatrixStackRotZ(unit->rotation.z);
    x1_xglMatrixStackScale(&unit->scale.x);
    x1_xglMatrixStackSave(unit->matrix);
}

/* Resets all 64 sequence entries and unit records to their defaults. */
void x1_MAP_initUnitSequance(void) {
    MapUnitRecord *unit = x1_MapUnit;
    UnitSequenceEntry *sequence = x1_unitSequence;
    int remaining = MAP_UNIT_COUNT - 1;

    do {
        remaining--;
        sequence->flags = 0;
        sequence->state = 0;
        sequence->mode = 0;
        /* The four words at +0x14: the script method of the sequence and the three behind it. */
        sequence->method = 0;
        memset(sequence->unmodeled_18, 0, sizeof(sequence->unmodeled_18));
        sequence->transSequence = 0;
        sequence->rotateSequence = 0;
        sequence->motionSequence = 0;
        sequence->scaleSequence = 0;
        sequence++;
    } while (remaining >= 0);

    remaining = MAP_UNIT_COUNT - 1;
    do {
        remaining--;
        unit->sequence = 0;
        unit->flags = 0;
        unit->signal = 0;
        unit->sequenceNo = 0;
        unit->update = x1_MAP_updateUnitDefault;
        unit++;
    } while (remaining >= 0);
}

/*
 * Saves the matrix of a unit of the first parts kind, built from its position, rotation and
 * scale, into its part slot. The logic frame and the picture both write it.
 */
static void partsSequenceMatrix(MapUnitRecord *unit, Matrix4 *matrices, int partCount) {
    x1_xglMatrixStackUnit();
    x1_xglMatrixStackTrans(&unit->position.x);
    x1_xglMatrixStackRotX(unit->rotation.x);
    x1_xglMatrixStackRotY(unit->rotation.y);
    x1_xglMatrixStackRotZ(unit->rotation.z);
    x1_xglMatrixStackScale(&unit->scale.x);
    /* The original did not check for a negative index. No unit with a free serial is updated. */
    if (partCount > unit->partIndex && unit->partIndex >= 0) {
        x1_xglMatrixStackSave(matrices[unit->partIndex]);
    }
}

/*
 * Runs the unit's sequence callbacks and snaps it to the ground when flagged.
 * Without a resource model, saves its matrix into its part slot of the map
 * model.
 */
void x1_MAP_updateUnitPartsSequence(MapUnitRecord *unit) {
    UnitSequenceEntry *sequence_entry;
    Matrix4 *matrices;
    int partCount = 0;

    sequence_entry = &x1_unitSequence[unit->slot];
    runUnitSequences(unit, sequence_entry);

    if (unit->flags & MAP_UNIT_FOLLOW_GROUND) {
        unit->position.y = x1_UnduGet(unit->position.x, unit->position.z);
    }

    if (unit->resourceModel == 0) {
        matrices = mapPartMatrices(&partCount);
        if (matrices != 0) {
            partsSequenceMatrix(unit, matrices, partCount);
        }
    }
}

/*
 * Builds the part matrix of a unit of the second parts kind about the sequence pivot in the axis
 * selected by axis_w, from the unit's position, rotation and scale and the matrix it was given,
 * and saves it into the unit's part slot. The logic frame and the picture both write it.
 */
static void partsSequence2Matrix(MapUnitRecord *unit, UnitSequenceEntry *sequence_entry, Matrix4 *matrices,
                                 int partCount) {
    Matrix4 local;
    Matrix4 aligned;
    Matrix4 inverse;
    Vector4 delta;
    Vector4 angles;
    Vector4 centre;
    Vector4 negated;
    float rot_x;
    float rot_y;
    float rz;

    memcpy(local, unit->matrix, sizeof(Matrix4));
    local[3][0] = 0.0f;
    local[3][3] = 1.0f;
    local[3][1] = 0.0f;
    local[3][2] = 0.0f;
    switch ((int)sequence_entry->axis_w) {
    case 1: x1_alignXAxis((const Vector4 *)&sequence_entry->axis_x, aligned); break;
    case 2: x1_alignYAxis((const Vector4 *)&sequence_entry->axis_x, aligned); break;
    case 3: x1_alignZAxis((const Vector4 *)&sequence_entry->axis_x, aligned); break;
    }
    x1_xglMatrixStackLoad(aligned);
    x1_xglMatrixStackReverse();
    x1_xglMatrixStackSave(inverse);
    x1_xglMatrixStackLoad(aligned);
    x1_xglMatrixStackMul(local);
    zgs_vec_store(&delta, zgs_vec_sub(zgs_vec_load(&sequence_entry->pivot_x), zgs_vec_load(unit->matrix[3])));
    rot_x = unit->rotation.x;
    rot_y = unit->rotation.y;
    rz = unit->rotation.z;
    angles.x = (rot_x * local[1][0] + rot_x * local[1][1] + rot_x * local[1][2]) * local[2][0] +
               (rot_x * local[1][0] + rot_x * local[1][1] + rot_x * local[1][2]) * local[2][1] +
               (rot_x * local[1][0] + rot_x * local[1][1] + rot_x * local[1][2]) * local[2][2];
    angles.y = (rot_y * local[0][0] + rot_y * local[0][1] + rot_y * local[0][2]) * local[2][0] +
               (rot_y * local[0][0] + rot_y * local[0][1] + rot_y * local[0][2]) * local[2][1] +
               (rot_y * local[0][0] + rot_y * local[0][1] + rot_y * local[0][2]) * local[2][2];
    angles.z = (rz * local[0][0] + rz * local[0][1] + rz * local[0][2]) * local[1][0] +
               (rz * local[0][0] + rz * local[0][1] + rz * local[0][2]) * local[1][1] +
               (rz * local[0][0] + rz * local[0][1] + rz * local[0][2]) * local[1][2];
    centre.x = local[0][0] * delta.x + local[0][1] * delta.y + local[0][2] * delta.z;
    negated.x = -centre.x;
    centre.y = local[1][0] * delta.x + local[1][1] * delta.y + local[1][2] * delta.z;
    negated.y = -centre.y;
    centre.z = local[2][0] * delta.x + local[2][1] * delta.y + local[2][2] * delta.z;
    negated.z = -centre.z;
    centre.w = 1.0f;
    delta.x = centre.x;
    delta.y = centre.y;
    delta.z = centre.z;
    negated.w = 1.0f;
    /*
     * Compose the part matrix about the pivot, then save it to local.
     */
    x1_xglMatrixStackUnit();
    x1_xglMatrixStackTrans(&centre.x);
    x1_xglMatrixStackMul(inverse);
    x1_xglMatrixStackRotX(angles.x);
    x1_xglMatrixStackRotY(angles.y);
    x1_xglMatrixStackRotZ(angles.z);
    x1_xglMatrixStackScale(&unit->scale.x);
    x1_xglMatrixStackMul(local);
    x1_xglMatrixStackMul(aligned);
    x1_xglMatrixStackTrans(&negated.x);
    x1_xglMatrixStackSave(local);
    /* Fold the rotated unit position into the translation row. */
    angles.x =
        unit->position.x * inverse[0][0] + unit->position.y * inverse[1][0] + unit->position.z * inverse[2][0];
    angles.y =
        unit->position.x * inverse[0][1] + unit->position.y * inverse[1][1] + unit->position.z * inverse[2][1];
    angles.z =
        unit->position.x * inverse[0][2] + unit->position.y * inverse[1][2] + unit->position.z * inverse[2][2];
    local[3][0] = local[3][0] + angles.x + unit->matrix[3][0];
    local[3][1] = local[3][1] + angles.y + unit->matrix[3][1];
    local[3][2] = local[3][2] + angles.z + unit->matrix[3][2];
    if (unit->partIndex < partCount && unit->partIndex >= 0) {
        memcpy(matrices[unit->partIndex], local, sizeof(Matrix4));
    }
}

/*
 * Like MAP_updateUnitPartsSequence, but builds the part matrix about the
 * sequence pivot in the axis selected by axis_w.
 */
void x1_MAP_updateUnitPartsSequence2(MapUnitRecord *unit) {
    UnitSequenceEntry *sequence_entry;
    Matrix4 *matrices;
    int partCount = 0;

    sequence_entry = &x1_unitSequence[unit->slot];
    runUnitSequences(unit, sequence_entry);

    if (unit->flags & MAP_UNIT_FOLLOW_GROUND) {
        unit->position.y = x1_UnduGet(unit->position.x, unit->position.z);
    }

    if (unit->resourceModel == 0) {
        matrices = mapPartMatrices(&partCount);
        if (matrices != 0) {
            partsSequence2Matrix(unit, sequence_entry, matrices, partCount);
        }
    }
}

/*
 * Shows the moving parts of the map at the part of the logic frame that the picture has reached.
 * Called by the field loop after the transforms of the units have been placed for the piece
 * (x1_FieldStepShow on the piece that starts a logic frame, x1_FieldStepPiece on the others).
 * The parts that a unit's position, rotation and scale make (the parts sequences, the doors and
 * the drill) are written again from the unit's transform as it is shown. The elevator takes the
 * part of the logic frame reached and the item box draws its lid from it. The logic writes every
 * one of these parts again from the logical values on its next logic frame. At the original rate
 * the pieces are whole logic frames, nothing is shown in between and nothing is written.
 * Returns whether the parts were written: the field loop then has the doors, the drill and the
 * elevator write theirs (x1_MapPartsReached holds the part reached).
 */
int x1_MapPartsShow(void) {
    static int shown;
    int stepping = x1_Step.dt < 1.0f &&
                   (x1_GameLoopState.kind == GAME_MODE_CF_MAIN || x1_GameLoopState.kind == GAME_MODE_CF_EVENT) &&
                   !(x1_GameLoopState.flags & GAME_FLAG_PAUSE);
    float reached = 1.0f;
    Matrix4 *matrices;
    int partCount = 0;
    int i;

    if (stepping) {
        reached = x1_StepPhase + x1_Step.dt;
        if (reached > 1.0f) {
            reached = 1.0f;
        }
    }
    x1_MapPartsReached = reached;
    /* The last call showed something between logic frames: it is written once more, whole. */
    if (!stepping && !shown) {
        return 0;
    }
    shown = stepping;

    x1_xglMatrixStackPush();
    matrices = mapPartMatrices(&partCount);
    for (i = 0; i < MAP_UNIT_COUNT; i++) {
        MapUnitRecord *unit = &x1_MapUnit[i];

        if (matrices == 0 || unit->serial < 0 || (unit->flags & MAP_PARTS_SUSPENDED) != 0 || unit->resourceModel != 0) {
            continue;
        }
        if (unit->update == x1_MAP_updateUnitPartsSequence) {
            partsSequenceMatrix(unit, matrices, partCount);
        } else if (unit->update == x1_MAP_updateUnitPartsSequence2) {
            partsSequence2Matrix(unit, &x1_unitSequence[unit->slot], matrices, partCount);
        }
    }
    x1_xglMatrixStackPop(1);
    return 1;
}

/*
 * Writes the part matrix of one unit of the first parts kind from the transform it has now, which
 * the picture shows between two logic frames. The unit's own update writes the logical part
 * again on its next logic frame. A unit that keeps the translation row of its part at its
 * position (the map objects of the uwamono units, whose basis is the part matrix itself) gets
 * the row from the shown position too. Nothing is written for a unit that has no part to show.
 */
void x1_MapPartsShowUnit(MapUnitRecord *unit) {
    Matrix4 *matrices;
    int partCount = 0;

    matrices = mapPartMatrices(&partCount);
    if (matrices == 0 || unit->serial < 0 || (unit->flags & MAP_PARTS_SUSPENDED) != 0 || unit->resourceModel != 0 ||
        unit->partIndex < 0 || unit->partIndex >= partCount) {
        return;
    }
    x1_xglMatrixStackPush();
    partsSequenceMatrix(unit, matrices, partCount);
    x1_xglMatrixStackPop(1);
    if (unit->basis == matrices[unit->partIndex]) {
        unit->basis[3][0] = unit->position.x;
        unit->basis[3][1] = unit->position.y;
        unit->basis[3][2] = unit->position.z;
    }
}
