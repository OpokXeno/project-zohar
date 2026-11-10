#include "common.h"
#include "get_ladder.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "main/get_ladder.h"
#include "main/act_1.h"
#include "main/act_2.h"
#include "main/xgl_font.h"
#include "main/xgl_sound.h"

#define FLY_TO_LADDER_SPEED (0.033333335071802139f)
#define FLY_TO_LADDER_RISE_STEP (0.69999998807907104f)
#define GET_OFF_LADDER_SPEED (0.033333335071802139f)

#define ARRIVAL_COUNT 4 /* ladder arrival attribute ids */
#define LADDER_DIRECTION_COUNT 4

/* LadderStep[]: ground height of each rung around the current one. */
#define LADDER_STEP_COUNT 127
#define LADDER_STEP_MIDDLE 63 /* rung the actor starts on */

#define LADDER_ID_SEARCH_MAX 1024 /* map probes along a ladder */
#define ARRIVAL_SEARCH_MAX 256
#define LADDER_FLY_FRAMES 13  /* frames to fly on or off the ladder */
#define LADDER_STEP_FRAMES 15 /* frames of one rung step */
#define LADDER_STEP_FRAMES_F 15.0f
#define LADDER_STICK_DEADZONE 32.0f
#define LADDER_STEP_WAIT_FRAMES 20
#define LADDER_CLIMB_SE 0x20011 /* sound while climbing */

/* LadderWork.state */
enum LadderState {
    LADDER_STATE_IDLE = 0,
    LADDER_STATE_APPROACH = 1, /* waiting before turning to the ladder */
    LADDER_STATE_FLY_ON = 3,   /* flying onto the ladder */
    LADDER_STATE_HANG = 4,     /* on the ladder, not moving */
    LADDER_STATE_STEP_UP = 5,
    LADDER_STATE_STEP_DOWN = 6,
    LADDER_STATE_GET_OFF = 7,
    LADDER_STATE_AT_EXIT = 8
};

struct LadderAttributeTable {
    int attributes[LADDER_COUNT];
};

struct ArrivalAttributeTable {
    int attributes[ARRIVAL_COUNT];
};

typedef struct LadderWork {
    unsigned char unmodeled_0000[0x3800];
    AlignedVector4 from;
    AlignedVector4 to;
    short fly_frame;
    short fly_frames;
    unsigned char unmodeled_3824[0x3830 - 0x3824];
    short state;
    float limit_low;
    float limit_high;
    float step_from;
    float step_to;
    float ceiling_height;
    short step_frame;
    short step_wait;
    signed char ladder_id;
    signed char from_top;
    unsigned char unmodeled_384e[2];
    float facing_angle;
    unsigned char unmodeled_3854[0x386c - 0x3854];
    float *lookat_point;
    unsigned char unmodeled_3870[0x3890 - 0x3870];
    Vector4 lookat_target;
    unsigned char unmodeled_38a0[0x10];
} LadderWork;

typedef struct LadderPlayer {
    unsigned char unmodeled_00[0x4d0];
    unsigned short flags;
} LadderPlayer;

typedef struct LadderGameState {
    unsigned char unmodeled_00[4];
    LadderPlayer *player;
    unsigned char unmodeled_08[8];
    unsigned int ladder_flags;
    unsigned char unmodeled_14[0xc1 - 0x14];
    unsigned char map_flags;
    unsigned char unmodeled_c2[0x29fa0 - 0xc2];
    signed char ladder_direction[LADDER_COUNT];
    unsigned char ladder_bottom_exit[LADDER_COUNT];
    float ladder_height[LADDER_COUNT];
    unsigned char unmodeled_2a000[0x30];
} LadderGameState;

typedef struct LadderPad {
    unsigned char unmodeled_00[0x28];
    unsigned short buttons;
    unsigned char unmodeled_2a[0x3a];
    signed char axis[4];
} LadderPad;

extern short x1_NowLadderStep;
extern LadderWork x1_enepc[16];
extern LadderGameState x1_GameLoopState;
extern LadderPad x1_PadData[2];
extern const char x1_hashigoBottomName[16];
extern int x1_Get_Attr_NU(const float *position, int mapIndex, int attrMask);

extern void x1_Get_LadderID_Limit(const float *position, float *result, float x_limit, float z_limit);

extern int x1_Get_Attr(const Vector4 *position, int map_index, int attr_mask);

extern void x1_Get_MiddlePoint(const float *x1_start, const float *following, short point_index, short point_count,
                            float *result);

extern void x1_Get_MiddlePoint_Parabora(const Vector4 *x1_start, const Vector4 *following, int point_index, int point_count,
                                     float height, Vector4 *result);

extern float x1_Get_Height(const Vector4 *point, int mode, int flags);
extern float x1_Get_Multi_Max_Under(float first, float second, float third);
extern float x1_Get_Cursol_by_Reduce_Speed_Angle_Loop(float current, float target, float speed);

extern float *x1_MotTransXYZ(float *xyz);
extern void x1_CallMethod_I(const char *method_name, int argument1);
extern void *memset(void *destination, int value, unsigned int count);

extern void x1_On_Ladder(Actor *x1_actor);

const struct LadderAttributeTable x1_ladderAttributeTable = {
    {0x00100000, 0x00110000, 0x00120000, 0x00130000, 0x00140000, 0x00150000, 0x00160000, 0x00170000, 0x00180000,
     0x00190000, 0x001A0000, 0x001B0000, 0x001C0000, 0x001D0000, 0x001E0000, 0x001F0000}};

const struct ArrivalAttributeTable x1_arrivalAttributeTable = {{0x00200000, 0x00210000, 0x00220000, 0x00230000}};

float x1_AdjTable_X[LADDER_DIRECTION_COUNT] = {0.0f, 0.41f, 0.0f, -0.41f};

float x1_AdjTable_Z[LADDER_DIRECTION_COUNT] = {-0.41f, 0.0f, 0.41f, 0.0f};

float x1_LadderStep[LADDER_STEP_COUNT] = {0.0f};

/* Returns the ladder index whose attribute matches, or -1. */
short x1_Get_Ladder(int attribute) {
    struct LadderAttributeTable table = x1_ladderAttributeTable;
    short index = 0;

    do {
        if (attribute == table.attributes[index]) {
            return index;
        }

        index++;
    } while (index < LADDER_COUNT);

    return -1;
}

/* Returns the arrival index whose attribute matches, or -1. */
short x1_Get_Arrival(int attribute) {
    struct ArrivalAttributeTable table = x1_arrivalAttributeTable;
    short index = 0;

    do {
        if (attribute == table.attributes[index]) {
            return index;
        }

        index++;
    } while (index < ARRIVAL_COUNT);

    return -1;
}

/*
 * Walks from start by (xStep, zStep) while the attribute is a ladder and
 * writes the last ladder position's X and Z to position. If the walk never
 * leaves the ladder within LADDER_ID_SEARCH_MAX steps, start's X and Z are used.
 */
void x1_Get_LadderID_Limit(const float *x1_start, float *position, float xStep, float zStep) {
    short index = 0;
    int found = 0;
    int attribute;

    position[0] = x1_start[0];
    position[1] = x1_start[1];
    position[2] = x1_start[2];
    position[3] = x1_start[3];

    for (;;) {
        if (index >= LADDER_ID_SEARCH_MAX) {
            break;
        }
        attribute = x1_Get_Attr_NU(position, 0, 0);
        if (x1_Get_Ladder(attribute) != -1) {
            found = 1;
        }
        if (x1_Get_Ladder(attribute) == -1 && found == 1) {
            break;
        }
        index++;
        position[0] += xStep;
        position[2] += zStep;
    }

    if (index == LADDER_ID_SEARCH_MAX) {
        position[0] = x1_start[0];
        position[2] = x1_start[2];
    } else {
        position[0] -= xStep;
        position[2] -= zStep;
    }
}

/*
 * Walks from start by (xStep, zStep) until an arrival attribute is found and
 * leaves position there. Returns 1 if one was found within ARRIVAL_SEARCH_MAX
 * steps, 0 otherwise.
 */
int x1_Get_ArrivalID_First(const float *x1_start, float *position, float xStep, float zStep) {
    short index = 0;
    int attribute;

    position[0] = x1_start[0];
    position[1] = x1_start[1];
    position[2] = x1_start[2];
    position[3] = x1_start[3];

    for (;;) {
        if (index >= ARRIVAL_SEARCH_MAX) {
            break;
        }

        attribute = x1_Get_Attr_NU(position, 0, 0);

        if (x1_Get_Arrival(attribute) != -1) {
            break;
        }

        position[0] += xStep;
        position[2] += zStep;
        index++;
    }

    return index != ARRIVAL_SEARCH_MAX;
}

/*
 * Runs the approach and the flight onto the ladder. When the flight ends,
 * the actor is set on the ladder and LadderStep[] is filled around the middle rung.
 */
void x1_Fly_to_Ladder(Actor *x1_actor) {
    LadderWork *work = &x1_enepc[x1_actor->number];
    AlignedVector4 point;
    float height;
    short i;
    short state = work->state;

    if (state == LADDER_STATE_APPROACH) {
        work->fly_frame++;
        if (work->fly_frame < LADDER_FLY_FRAMES) {
            return;
        }

        work->fly_frame = 0;
        x1_actor->target_angle = work->facing_angle;

        if (work->from_top == 0) {
            int direction = x1_GameLoopState.ladder_direction[work->ladder_id];
            int motion = 21;

            if (direction == 0 && work->to.x < work->from.x) {
                motion = 19;
            } else if (direction == state && work->from.y < work->to.y) {
                motion = 19;
            } else if (direction == 3 && work->from.y < work->to.y) {
                motion = 19;
            }
            x1_ACT_setMotion2(x1_actor, motion, 8);
        } else {
            x1_ACT_setMotion2(x1_actor, 28, 8);
        }
        work->state = LADDER_STATE_FLY_ON;
    }

    x1_Get_MiddlePoint_Parabora(&work->from, &work->to, work->fly_frame, work->fly_frames, 0.0f, &x1_actor->position);

    if (work->fly_frame++ < work->fly_frames) {
        return;
    }

    work->fly_frame = -1;
    work->state = LADDER_STATE_HANG;
    work->step_wait = LADDER_STEP_WAIT_FRAMES;
    x1_ACT_setMotion2(x1_actor, 20, 8);
    x1_actor->animation.slot.speed = FLY_TO_LADDER_SPEED;

    point = x1_actor->position;
    point.x -= x1_AdjTable_X[x1_GameLoopState.ladder_direction[work->ladder_id]];
    point.z -= x1_AdjTable_Z[x1_GameLoopState.ladder_direction[work->ladder_id]];
    height = x1_Get_Height(&point, 0, 0);

    x1_NowLadderStep = LADDER_STEP_MIDDLE;
    if (x1_actor->position.y < height || work->from_top == 1) {
        x1_actor->position.y = height;
    }
    x1_LadderStep[LADDER_STEP_MIDDLE] = x1_actor->position.y;

    /* Fill the rungs above and below the middle one, rising by FLY_TO_LADDER_RISE_STEP per rung. */
    for (i = 1; i < LADDER_STEP_MIDDLE; i++) {
        float rise = i * FLY_TO_LADDER_RISE_STEP;
        float base = x1_actor->position.y;

        x1_LadderStep[LADDER_STEP_MIDDLE + i] = base + rise;
        x1_LadderStep[LADDER_STEP_MIDDLE - i] = base - rise;
    }
}

/*
 * Moves the actor from the ladder to its landing point. On arrival it returns
 * to idle and sets player flag 0x1000 and map flag 0x20.
 */
void x1_Get_Off_Ladder(Actor *x1_actor) {
    LadderWork *work = &x1_enepc[x1_actor->number];

    work->fly_frame++;
    x1_Get_MiddlePoint(&work->from.x, &work->to.x, work->fly_frame, work->fly_frames, &x1_actor->position.x);

    if (work->fly_frame >= work->fly_frames) {
        work->fly_frame = -1;
        work->state = LADDER_STATE_IDLE;
        x1_ACT_setMotion2(x1_actor, 0, 8);
        x1_GameLoopState.player->flags |= 0x1000;
        x1_GameLoopState.map_flags |= 0x20;
    }

    x1_actor->animation.slot.speed = GET_OFF_LADDER_SPEED;
}

/*
 * Starts a ladder approach when the actor stands on a ladder, or on an arrival
 * point with a ladder one step ahead. Returns 1 if the approach started, 0 otherwise.
 */
short x1_Ready_Ladder(Actor *x1_actor) {
    AlignedVector4 point;
    AlignedVector4 edge;
    float limit_x[4] = {0.0f, 0.001f, 0.0f, -0.001f};
    float limit_z[4] = {-0.001f, 0.0f, 0.001f, 0.0f};
    float probe_x[4] = {0.0f, 0.79999995f, 0.0f, -0.79999995f};
    float probe_z[4] = {-0.79999995f, 0.0f, 0.79999995f, 0.0f};
    float facing[4] = {3.14159274f, 1.57079637f, 0.0f, -1.57079637f};
    LadderWork *work = &x1_enepc[x1_actor->number];
    int attribute;
    short ladder;
    int direction = -1;
    float lift = 0.0f;
    float height;
    float ceiling;

    x1_Get_Height(&x1_actor->position, 0, 0);
    attribute = x1_Get_Attr(&x1_actor->position, 0, 0);
    ladder = x1_Get_Ladder(attribute);
    if (ladder == -1 && x1_Get_Arrival(attribute) == -1) {
        return 0;
    }

    work->from = x1_actor->position;
    /* Standing on a ladder, or on an arrival point with a ladder ahead of it. */
    if (ladder != -1) {
        direction = x1_GameLoopState.ladder_direction[ladder];
        work->to = x1_actor->position;
        work->from_top = 1;
        work->fly_frames = LADDER_FLY_FRAMES;
        lift = 0.0f;
    } else {
        x1_actor->target_angle = facing[x1_Get_Arrival(attribute)];
        point = x1_actor->position;
        point.x += probe_x[x1_Get_Arrival(attribute)];
        point.z += probe_z[x1_Get_Arrival(attribute)];
        ladder = x1_Get_Ladder(x1_Get_Attr(&point, 0, 0));
        if (ladder == -1) {
            return 0;
        }
        work->to = point;
        work->fly_frames = LADDER_FLY_FRAMES;
        work->from_top = 0;
        direction = x1_GameLoopState.ladder_direction[ladder];
    }

    work->facing_angle = facing[direction];
    x1_actor->target_angle = work->facing_angle;
    work->state = LADDER_STATE_APPROACH;
    x1_ACT_setMotion2(x1_actor, 0, 9);

    point = work->to;
    point.y += x1_Get_Height(&work->to, 0, 0);
    x1_Get_LadderID_Limit(&point.x, &edge.x, limit_x[direction], limit_z[direction]);
    height = x1_Get_Height(&edge, 0, 0);
    work->to = edge;
    ceiling = x1_Get_Multi_Max_Under(height, 0.7f, x1_actor->position.y + lift + 0.35f);
    work->to.y = ceiling;
    work->fly_frame = 0;
    work->ladder_id = ladder;
    work->ceiling_height = ceiling;
    point = edge;

    /* Find the ladder's limits along its axis and aim the target at their midpoint. */
    switch (direction) {
    case 0:
        x1_Get_LadderID_Limit(&point.x, &edge.x, -0.001f, 0.0f);
        work->limit_low = edge.x;
        x1_Get_LadderID_Limit(&point.x, &edge.x, 0.001f, 0.0f);
        work->limit_high = edge.x;
        work->to.x = work->limit_low + (work->limit_high - work->limit_low) * 0.5f;
        work->to.z -= 0.4f;
        break;
    case 1:
        x1_Get_LadderID_Limit(&point.x, &edge.x, 0.0f, -0.001f);
        work->limit_low = edge.z;
        x1_Get_LadderID_Limit(&point.x, &edge.x, 0.0f, 0.001f);
        work->limit_high = edge.z;
        work->to.x += 0.4f;
        work->to.z = work->limit_low + (work->limit_high - work->limit_low) * 0.5f;
        break;
    case 3:
        x1_Get_LadderID_Limit(&point.x, &edge.x, 0.0f, -0.001f);
        work->limit_low = edge.z;
        x1_Get_LadderID_Limit(&point.x, &edge.x, 0.0f, 0.001f);
        work->limit_high = edge.z;
        work->to.x -= 0.4f;
        work->to.z = work->limit_low + (work->limit_high - work->limit_low) * 0.5f;
        break;
    }

    x1_actor->animation.slot.speed = 1.0f / 30.0f;
    x1_Fly_to_Ladder(x1_actor);
    return 1;
}

/*
 * Moves the actor while it is on a ladder: applies stick or d-pad input, steps
 * between LadderStep[] rung heights, and starts the get-off move at either end.
 */
void x1_On_Ladder(register Actor *const x1_actor) {
    AlignedVector4 destination;
    AlignedVector4 probe;
    float up_step[4][4];
    float down_step[4][4];
    float left_step[4][4];
    float right_step[4][4];
    float move_x = 0.0f;
    float move_y = 0.0f;
    float move_z = 0.0f;
    float stick_x;
    float stick_y;
    float speed_x;
    float speed_y;
    float ground;
    float height;
    float top;
    signed char ladder_id;
    int direction;
    short step;
    int rung;
    int arrived;
    register LadderWork *work;

    work = &x1_enepc[x1_actor->number];
    memset(up_step, 0, sizeof(up_step));
    up_step[0][1] = 0.05f;
    up_step[1][2] = -0.05f;
    up_step[3][2] = -0.05f;
    memset(down_step, 0, sizeof(down_step));
    down_step[0][1] = -0.05f;
    down_step[1][2] = 0.05f;
    down_step[3][2] = 0.05f;
    memset(left_step, 0, sizeof(left_step));
    left_step[0][0] = -0.025f;
    left_step[1][1] = -0.025f;
    left_step[3][1] = 0.025f;
    memset(right_step, 0, sizeof(right_step));
    right_step[0][0] = 0.025f;
    right_step[1][1] = 0.025f;
    right_step[3][1] = -0.025f;

    ladder_id = work->ladder_id;
    direction = x1_GameLoopState.ladder_direction[ladder_id];
    probe = x1_actor->position;
    probe.x -= x1_AdjTable_X[direction];
    probe.z -= x1_AdjTable_Z[direction];
    height = x1_GameLoopState.ladder_height[ladder_id];
    ground = x1_Get_Height(&probe, 0, 0);
    x1_Get_Attr(&probe, 0, 0);
    x1_actor->translate_y = ground;

    if (!(x1_GameLoopState.ladder_flags & 0x8000)) {
        stick_x = x1_PadData[0].axis[2];
        stick_y = x1_PadData[0].axis[3];

        if (stick_x >= LADDER_STICK_DEADZONE || stick_x <= -LADDER_STICK_DEADZONE) {
            speed_x = stick_x * 0.0004f * 1.5f;
        } else {
            speed_x = 0.0f;
        }

        if (stick_y >= LADDER_STICK_DEADZONE || stick_y <= -LADDER_STICK_DEADZONE) {
            speed_y = stick_y * 0.0004f * 1.5f;
        } else {
            speed_y = 0.0f;
        }

        if (speed_x == 0.0f && speed_y == 0.0f) {
            if (x1_PadData[0].buttons & PAD_UP) {
                move_x = up_step[direction][0];
                move_y = up_step[direction][1];
                move_z = up_step[direction][2];
            }
            if (x1_PadData[0].buttons & PAD_DOWN) {
                move_x = down_step[direction][0];
                move_y = down_step[direction][1];
                move_z = down_step[direction][2];
            }
            if (x1_PadData[0].buttons & PAD_LEFT) {
                move_x = left_step[direction][0];
                move_y = left_step[direction][1];
                move_z = left_step[direction][2];
            }
            if (x1_PadData[0].buttons & PAD_RIGHT) {
                move_x = right_step[direction][0];
                move_y = right_step[direction][1];
                move_z = right_step[direction][2];
            }
        } else {
            switch (direction) {
            case 0:
                move_x = speed_x;
                move_z = 0.0f;
                move_y = -speed_y;
                break;
            case 1:
                move_y = speed_x;
                move_z = speed_y;
                move_x = 0.0f;
                break;
            case 2:
            case 3:
                move_y = -speed_x;
                move_z = speed_y;
                move_x = 0.0f;
                break;
            }
        }
    }

    /* Debug text: ladder id, direction, input speeds, heights and limits, then the rung heights. */
    x1_xglFontDebugPrintf(4, 2, "NUM = %3d,%3d,%8f", ladder_id, direction, height);
    x1_xglFontDebugPrintf(4, 10, "XYZ = %4f,%4f,%4f", move_x, move_y, move_z);
    top = ground + height;
    x1_xglFontDebugPrintf(4, 18, "HEI = %4f<%4f<%4f", ground, x1_actor->position.y, top);
    x1_xglFontDebugPrintf(4, 26, "LIM = %4f<%4f<%4f", work->limit_low, x1_actor->position.x, work->limit_high);

    for (step = 0; step < LADDER_STEP_COUNT; step++) {
        rung = LADDER_STEP_MIDDLE + step;
        if (x1_LadderStep[rung] != GROUND_HEIGHT_NONE) {
            x1_xglFontDebugPrintf(176, 120 - step * 8, "%3d:%8f", rung, x1_LadderStep[rung]);
        }
        if (x1_LadderStep[LADDER_STEP_MIDDLE - step] != GROUND_HEIGHT_NONE) {
            x1_xglFontDebugPrintf(176, 120 + step * 8, "%3d:%8f", LADDER_STEP_MIDDLE - step,
                               x1_LadderStep[LADDER_STEP_MIDDLE - step]);
        }
    }

    /* Climb state machine: a rung step runs for LADDER_STEP_FRAMES; HANG starts the next one from move_y. */
    switch (work->state) {
    case LADDER_STATE_STEP_UP:
        work->step_frame++;
        if (work->step_frame >= LADDER_STEP_FRAMES) {
            work->state = LADDER_STATE_HANG;
        }
        move_y = work->step_from + (work->step_to - work->step_from) * work->step_frame / LADDER_STEP_FRAMES_F -
                 x1_actor->position.y;
        work->lookat_point = &work->lookat_target.x;
        work->lookat_target.x = x1_actor->position.x - x1_AdjTable_X[direction];
        work->lookat_target.y = x1_actor->position.y + 2.0f;
        work->lookat_target.z = x1_actor->position.z - x1_AdjTable_Z[direction];
        break;
    case LADDER_STATE_STEP_DOWN:
        work->step_frame++;
        if (work->step_frame >= LADDER_STEP_FRAMES) {
            work->state = LADDER_STATE_HANG;
        }
        move_y = work->step_from + (work->step_to - work->step_from) * work->step_frame / LADDER_STEP_FRAMES_F -
                 x1_actor->position.y;
        work->lookat_point = &work->lookat_target.x;
        work->lookat_target.x = x1_actor->position.x - x1_AdjTable_X[direction];
        work->lookat_target.y = x1_actor->position.y - 2.0f;
        work->lookat_target.z = x1_actor->position.z - x1_AdjTable_Z[direction];
        break;
    case LADDER_STATE_HANG:
        work->step_frame = 0;
        work->lookat_point = 0;
        if (move_y == 0.0f) {
            x1_xglSoundEffectStopID(LADDER_CLIMB_SE, 0);
        }
        if (work->step_wait >= 18) {
            move_y = 0.0f;
        }
        if (move_y < 0.0f) {
            if (x1_actor->position.y - 0.7f <= ground && x1_GameLoopState.ladder_bottom_exit[ladder_id] == 0) {
                return;
            }
            x1_xglSoundEffectNormalID(LADDER_CLIMB_SE, 0);
            work->step_frame = 0;
            work->step_from = x1_actor->position.y;
            work->state = LADDER_STATE_STEP_DOWN;
            work->step_to = x1_LadderStep[x1_NowLadderStep-- - 1];
            x1_ACT_setMotion(x1_actor, 20);
            move_y = work->step_from + (work->step_to - work->step_from) * work->step_frame / LADDER_STEP_FRAMES_F -
                     x1_actor->position.y;
        }
        if (move_y > 0.0f) {
            if (top <= x1_actor->position.y + 0.7f) {
                x1_CallMethod_I("HashigoTop", work->ladder_id);
                if (x1_GameLoopState.ladder_flags & 0x20) {
                    work->state = LADDER_STATE_AT_EXIT;
                }
                return;
            }
            x1_xglSoundEffectNormalID(LADDER_CLIMB_SE, 0);
            work->step_frame = 0;
            work->step_from = x1_actor->position.y;
            work->state = LADDER_STATE_STEP_UP;
            work->step_to = x1_LadderStep[x1_NowLadderStep++ + 1];
            x1_ACT_setMotion(x1_actor, 16);
            move_y = work->step_from + (work->step_to - work->step_from) * work->step_frame / LADDER_STEP_FRAMES_F -
                     x1_actor->position.y;
        }
        break;
    }

    if (work->step_wait < 0 || --work->step_wait < 0) {
        work->step_wait = 0;
    }

    if (x1_actor->position.y + move_y > top) {
        x1_actor->position.y = top;
        return;
    }

    x1_actor->animation.slot.speed = 0.0f;
    x1_actor->animation.slot.frame = (x1_actor->animation.slot.forwardLimit - x1_actor->animation.slot.reverseLimit) *
                                  work->step_frame / LADDER_STEP_FRAMES_F;

    /* Bottom exit when below the ground, otherwise apply the move and check the sides for an arrival point. */
    if (x1_actor->position.y + move_y < ground && x1_GameLoopState.ladder_bottom_exit[ladder_id] == 1) {
        x1_CallMethod_I(x1_hashigoBottomName, work->ladder_id);
        if (x1_GameLoopState.ladder_flags & 0x20) {
            work->state = LADDER_STATE_AT_EXIT;
            return;
        }
        x1_actor->position.y = ground;
        arrived = 1;
        destination = x1_actor->position;
        switch (direction) {
        case 0: destination.z = x1_actor->position.z + 0.5f + 0.41f; break;
        case 1: destination.x = x1_actor->position.x - 0.5f - 0.41f; break;
        case 3: destination.x = x1_actor->position.x + 0.5f + 0.41f; break;
        }
        x1_ACT_setMotion2(x1_actor, 31, 8);
    } else {
        if (direction != 0) {
            x1_actor->position.x += move_x;
        }
        x1_actor->position.y += move_y;
        if (direction != 1 && direction != 3) {
            x1_actor->position.z += move_z;
        }
        arrived = 0;
        destination = x1_actor->position;

        if (work->step_wait == 0) {
            if (direction == 0) {
                if (move_x < 0.0f) {
                    probe = x1_actor->position;
                    probe.x = probe.x - x1_AdjTable_X[direction] - 0.79999995f;
                    probe.z -= x1_AdjTable_Z[direction];
                    if (x1_Get_Arrival(x1_Get_Attr(&probe, 0, 0)) != -1) {
                        ground = x1_Get_Height(&probe, 0, 0x800);
                        if (ground <= x1_actor->position.y && x1_actor->position.y < ground + 1.0f) {
                            destination = probe;
                            destination.x -= 0.15f;
                            x1_actor->target_angle = 3.1415927f;
                            work->lookat_point = 0;
                            arrived = 1;
                            x1_ACT_setMotion2(x1_actor, 18, 0);
                        }
                    }
                }
                if (move_x > 0.0f) {
                    probe = x1_actor->position;
                    probe.x = probe.x - x1_AdjTable_X[direction] + 0.79999995f;
                    probe.z -= x1_AdjTable_Z[direction];
                    if (x1_Get_Arrival(x1_Get_Attr(&probe, 0, 0)) != -1) {
                        ground = x1_Get_Height(&probe, 0, 0x800);
                        if (ground <= x1_actor->position.y && x1_actor->position.y < ground + 1.0f) {
                            destination = probe;
                            destination.x += 0.15f;
                            x1_actor->target_angle = 3.1415927f;
                            work->lookat_point = 0;
                            arrived = 1;
                            x1_ACT_setMotion2(x1_actor, 17, 0);
                        }
                    }
                }
            } else {
                if (move_z < 0.0f) {
                    probe = x1_actor->position;
                    probe.x -= x1_AdjTable_X[direction];
                    probe.z = probe.z - x1_AdjTable_Z[direction] - 0.79999995f;
                    if (x1_Get_Arrival(x1_Get_Attr(&probe, 0, 0)) != -1) {
                        ground = x1_Get_Height(&probe, 0, 0x800);
                        if (ground - 0.5f <= x1_actor->position.y && x1_actor->position.y < ground + 1.0f) {
                            arrived = 1;
                            destination = probe;
                            destination.z -= 0.15f;
                            work->lookat_point = 0;
                            if (direction == 1) {
                                x1_ACT_setMotion2(x1_actor, 18, 8);
                            } else {
                                x1_ACT_setMotion2(x1_actor, 17, 8);
                            }
                        }
                    }
                }
                if (move_z > 0.0f) {
                    probe = x1_actor->position;
                    probe.x -= x1_AdjTable_X[direction];
                    probe.z = probe.z - x1_AdjTable_Z[direction] + 0.79999995f;
                    if (x1_Get_Arrival(x1_Get_Attr(&probe, 0, 0)) != -1) {
                        ground = x1_Get_Height(&probe, 0, 0x800);
                        if (ground <= x1_actor->position.y && x1_actor->position.y < ground + 1.0f) {
                            arrived = 1;
                            destination = probe;
                            destination.z += 0.15f;
                            work->lookat_point = 0;
                            if (direction == 1) {
                                x1_ACT_setMotion2(x1_actor, 17, 8);
                            } else {
                                x1_ACT_setMotion2(x1_actor, 18, 8);
                            }
                        }
                    }
                }
            }
        }
    }

    if (arrived == 1) {
        work->from = x1_actor->position;
        work->to = destination;
        work->to.y = ground;
        work->fly_frames = LADDER_FLY_FRAMES;
        work->fly_frame = 0;
        work->state = LADDER_STATE_GET_OFF;
        x1_xglSoundEffectStopID(LADDER_CLIMB_SE, 0);
        x1_actor->animation.slot.speed = 0.033333335f;
    }
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
const char x1_hashigoBottomName[16] = "HashigoBottom";

/*
 * Per-frame update for a ladder actor: turns it toward its target angle, runs the
 * handler for its state and updates its motion. Returns 1 while active, or the
 * Ready_Ladder result when the actor is idle.
 */
int x1_Ladder_Main(Actor *x1_actor) {
    LadderWork *work = &x1_enepc[x1_actor->number];

    x1_actor->rotation.y = x1_Get_Cursol_by_Reduce_Speed_Angle_Loop(x1_actor->rotation.y, x1_actor->target_angle, 6.0f);

    switch (work->state) {
    case LADDER_STATE_APPROACH:
    case LADDER_STATE_FLY_ON: x1_Fly_to_Ladder(x1_actor); break;
    case LADDER_STATE_HANG:
    case LADDER_STATE_STEP_UP:
    case LADDER_STATE_STEP_DOWN: x1_On_Ladder(x1_actor); break;
    case LADDER_STATE_GET_OFF: x1_Get_Off_Ladder(x1_actor); break;
    default: return x1_Ready_Ladder(x1_actor);
    }

    x1_xglMatrixStackUnit();
    x1_MotTransXYZ(&x1_actor->position.x);
    x1_xglMatrixStackRotZ(x1_actor->rotation.z);
    x1_xglMatrixStackRotY(x1_actor->rotation.y);
    x1_xglMatrixStackRotX(x1_actor->rotation.x);
    x1_ACT_updateMotion(x1_actor);
    return 1;
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
short x1_NowLadderStep = 0;

short x1_SelNum = -1;

short x1_PhCunt = 0;
