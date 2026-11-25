/*
 * OV01 original TU 29: 0x00a36be8..0x00a37ab8 (7 functions)
 *
 * SOLB: a slash that sweeps from a point of the actor along a curve of four path points in
 * SOLB_TRAVEL_FRAMES frames. Its trail is drawn as a bright ribbon wrapped in thin fibres.
 */
#include "common.h"
#include "shared.h"
#include "m_ef_create.h"
#include "quadword.h"
#include "engine/zgs_vec.h"
#include "m_ef_create_solb.h"
#include "main/xgl_thread.h"

extern float x1_MMathMakeRandom2PI(void);

#define SOLB_TRAIL_LENGTH 31
#define SOLB_CONTROL_POINTS 4
#define SOLB_FIBER_COUNT 6
#define SOLB_TRAIL_DRAWN 30
/* The fibres at random angles: the passes after the wound ones. */
#define SOLB_RANDOM_FIBERS 2

/*
 * The work area of a SOLB object. The request names the actor whose yaw turns the path
 * (spawn_context0), the actor and the point the slash starts from (spawn_context2,
 * command_flag), the offset from that point (position) and the sweep of the path in degrees
 * (spawn_parameter).
 *
 * The trail keeps SOLB_TRAIL_LENGTH entries, newest first: whether the entry is drawn, the
 * age of the effect when it was made, and its point. The path is a Hermite curve through the
 * control points, walked segment by segment with the frame counts of timetbl.
 *
 * The random angles of the fibres are taken once per logic frame, by the draw of the picture that
 * holds its start, and kept for the pictures that follow it, to a 65536th of a turn.
 */
typedef struct SolbState {
    MEfCreateParam request;
    short age; /* frames since creation */
    short active[SOLB_TRAIL_LENGTH];
    short birth_age[SOLB_TRAIL_LENGTH];
    Vector4 trail[SOLB_TRAIL_LENGTH];
    short segment; /* current path segment */
    short frame;   /* frame inside that segment */
    HermiteVector control[SOLB_CONTROL_POINTS];
    HermiteVector tangent_at_segment_start;
    HermiteVector tangent_at_segment_end;
    unsigned short random_angle[SOLB_RANDOM_FIBERS][SOLB_TRAIL_DRAWN]; /* in 65536ths of a turn */
} SolbState;

_Static_assert(sizeof(SolbState) <= MEF_OBJ_WORK_BYTES, "the SOLB work fits an effect object");

static void makePath(SolbState *state);
static void makeHermiteParam(int mode, SolbState *state);
static void fnSOLB_PR000(void *self, void *workArea);
static void fnSOLB_DP000(void *self, void *workArea);
static void fnSOLB_PO000(void *self, void *workArea);

/*
 * Initializes a SOLB effect object: clears the trail, builds the path and the first
 * segment's tangents and installs the process, draw and post-process callbacks. Returns 1.
 */
int x1_MEfCreate_SOLB(MEfObjRecord *work) {
    SolbState *state = (SolbState *)&work->work;

    state->age = 0;
    memset(state->active, 0, sizeof(state->active));
    memset(state->birth_age, 0, sizeof(state->birth_age));
    memset(state->trail, 0, sizeof(state->trail));
    x1_MEfGetActorCoord(state->trail, state->request.spawn_context2, state->request.command_flag);
    state->segment = 0;
    state->frame = 0;
    makePath(state);
    makeHermiteParam(0, state);
    work->head.exec1st[0] = fnSOLB_PR000;
    work->head.exec2nd[0] = fnSOLB_DP000;
    work->head.exec2nd[1] = fnSOLB_PO000;
    return 1;
}

static const int timetbl[4] = {5, 6, 12, 23};

/* The yaw of the actor that turns the path. */
static float solbYaw(const SolbState *state) {
    const Actor *actor = state->request.spawn_context0;

    return actor->rotation.y;
}

/*
 * Fills state->control with the four path points. Each offset is rotated by the heading and
 * a fixed pitch, turned by the actor yaw plus a step of a third of the sweep per point, then
 * moved to the start point in the world.
 */
static void makePath(SolbState *state) {
    static const Vector4 offset[SOLB_CONTROL_POINTS] = {
        {0.0f, 0.0f, 0.0f, 1.0f}, {1.7f, 0.0f, 0.5f, 1.0f}, {2.0f, 0.0f, 3.6f, 1.0f}, {2.0f, 0.0f, 20.0f, 1.0f}};
    Vector4 direction;
    Matrix4 matrix;
    Vector4 worldOrigin;
    Matrix4 actorMatrix;
    Matrix4 pitchMatrix;
    Matrix4 yawMatrix;
    Matrix4 headingMatrix;
    float sweepStep;
    float heading;
    int i;

    x1_MEfGetActorMatrix(&actorMatrix, state->request.spawn_context2, state->request.command_flag);
    x1_MMathApplyMatrix(&worldOrigin, &actorMatrix, (const Vector4 *)state->request.position);
    zgs_vec_set_row(actorMatrix, 3, zgs_vec_with_w(worldOrigin, 1.0f));

    /* The rotation of the point's matrix alone: its translation row becomes the origin. */
    QuadwordCopyMatrix(&matrix, &actorMatrix);
    direction = zgs_vec_origin();
    zgs_vec_set_row(matrix, 3, direction);

    direction.x = 1.0f;
    x1_MMathApplyMatrix(&direction, &matrix, &direction);
    x1_MMathRotateMatrixY(&matrix, 0, -solbYaw(state));
    x1_MMathApplyMatrix(&direction, &matrix, &direction);

    heading = x1_srsAtan2(direction.y, direction.x);
    sweepStep = (float)(short)state->request.spawn_parameter * 0.017453292f;
    sweepStep /= 3.0f;
    x1_MMathRotateMatrixX(&pitchMatrix, 0, 0.13962634f);
    x1_MMathRotateMatrixY(&yawMatrix, 0, solbYaw(state));
    x1_MMathRotateMatrixZ(&headingMatrix, 0, heading);

    for (i = 0; i < SOLB_CONTROL_POINTS; i++) {
        x1_MMathApplyMatrix(&direction, &headingMatrix, &offset[i]);
        x1_MMathApplyMatrix(&direction, &pitchMatrix, &direction);
        x1_MMathApplyMatrix(&direction, &yawMatrix, &direction);
        zgs_vec_store(&state->control[i], zgs_vec_add_xyz(direction, worldOrigin));
        x1_MMathRotateMatrixY(&yawMatrix, &yawMatrix, sweepStep);
    }
}

/* Computes the start and end tangents of a path segment from its neighbouring control points. */
static void makeHermiteParam(int segment, SolbState *state) {
    HermiteVector *point_previous;
    HermiteVector *point_start;
    HermiteVector *point_end;
    HermiteVector *point_next;

    if (segment == 0) {
        point_previous = &state->control[0];
    } else {
        point_previous = &state->control[segment - 1];
    }
    point_start = &state->control[segment];
    point_end = &state->control[segment + 1];
    if (segment < 2) {
        point_next = &state->control[segment + 2];
    } else {
        point_next = point_end;
    }
    x1_MMathCalcHermitePrm(&state->tangent_at_segment_start, &state->tangent_at_segment_end, point_previous,
                           point_start, point_end, point_next);
}

/* Writes the curve point for the current frame of the current segment to destination. */
static void makeHermiteCoord(float *destination, SolbState *state) {
    short segment_index = state->segment;
    short frame_index = state->frame;

    x1_MMathCalcHermite(destination, zgs_console_div((float)frame_index, (float)timetbl[segment_index]),
                        &state->tangent_at_segment_start, &state->tangent_at_segment_end,
                        &state->control[segment_index], &state->control[segment_index + 1]);
}

/* New trail entries are only made while the effect is still travelling. */
#define SOLB_TRAVEL_FRAMES 0x17

/* Frame of the object's hit effect and the frame its lifetime expires on. */
#define SOLB_HIT_FRAME 0x17
#define SOLB_LIFETIME 0x35

/*
 * Process callback: shifts the trail back by one entry, then, while the effect is
 * travelling, writes a new head point and advances the frame and segment.
 */
static void fnSOLB_PR000(void *self, void *workArea) {
    SolbState *state = workArea;
    Vector4 *head;
    int i;

    (void)self;
    for (i = SOLB_TRAIL_LENGTH - 2; i >= 0; i--) {
        state->active[i + 1] = state->active[i];
        state->birth_age[i + 1] = state->birth_age[i];
        QuadwordCopy(&state->trail[i + 1], &state->trail[i]);
    }
    state->active[0] = 0;
    state->birth_age[0] = 0;
    head = &state->trail[0];
    zgs_vec_store(head, zgs_vec_origin());

    if (state->age < SOLB_TRAVEL_FRAMES) {
        state->active[0] = 1;
        state->birth_age[0] = state->age;
        makeHermiteCoord(&head->x, state);
        if (++state->frame >= timetbl[state->segment]) {
            state->frame = 0;
            makeHermiteParam(++state->segment, state);
        }
    }
}

/* The colors (red, green, blue, alpha) of the ribbon and of the fibres. The third entry is
 * not used. */
static const unsigned int coltbl_1_00A43780[3][4] = {
    {0xa0, 0xa0, 0xa0, 0xff}, {0x00, 0x20, 0xa0, 0xff}, {0xc0, 0x80, 0x20, 0xff}};

/* The orientation of the trail at entry i, placed at that entry: the turn towards the next. */
static void solbTrailMatrix(Matrix4 *matrix, Vector4 *trail, int i) {
    Vector4 aim;
    Vector4 *point = &trail[i];

    x1_MEfCalcAngle(&aim, point, &trail[i + 1]);
    x1_MMathRotateMatrixYXZ(matrix, 0, &aim);
    zgs_vec_set_row(*matrix, 3, zgs_vec_with_w(zgs_vec_load(point), 1.0f));
}

/* A point of the trail as a vertex. The render services project it: a ribbon's triangle and a
 * fibre's segment are drawn when their points are inside the view, which is the rule the
 * original kept by marking the points after one outside. */
static void solbPoint(MGsVertex *vertex, const Vector4 *point) {
    vertex->point = zgs_vec_load(point);
}

/*
 * Draw-packet callback: two ribbon passes (the ribbon spread across x, then across y), six
 * fibre passes wound around the trail and two fibre passes at random angles, all additively
 * blended. The entries fade with the age they were made at. A picture between two logic frames
 * draws the head of the ribbon the part of its last step that it reaches, the tail end the same part
 * of the way from the point that the step cut off, and winds the fibres as far on as the entries
 * have aged. The points between are fixed in the world and keep the age they were made at. The packet lives for one drawing
 * pass only, so it is a local of the pass rather than a member of the work area, which it
 * would not fit beside the trail on the host.
 */
static void fnSOLB_DP000(void *self, void *workArea) {
    SolbState *state = workArea;
    MEfGsPacket packetStore;
    MEfGsPacket *packet = &packetStore;
    MGsVertex vertices[SOLB_TRAIL_DRAWN * 2];
    unsigned int color[4];
    Matrix4 matrix;
    Vector4 aim;
    Vector4 lead;
    Vector4 trail[SOLB_TRAIL_LENGTH];
    float width;
    float reached = x1_MEfShownReached();
    float back = 1.0f - reached;
    int alpha;
    int drawn;
    int pass;
    int i;
    int j;

    (void)self;
    memcpy(trail, state->trail, sizeof(trail));
    if (state->active[0] != 0 && state->active[1] != 0) {
        x1_MEfShownPoint(&trail[0], &state->trail[1], &state->trail[0], reached);
    }
    /* The entry after the last drawn one still holds the point that was the tail end before the step. */
    if (state->active[SOLB_TRAIL_DRAWN - 1] != 0 && state->active[SOLB_TRAIL_DRAWN] != 0) {
        x1_MEfShownPoint(&trail[SOLB_TRAIL_DRAWN - 1], &state->trail[SOLB_TRAIL_DRAWN],
                         &state->trail[SOLB_TRAIL_DRAWN - 1], reached);
    }
    memset(&packetStore, 0, sizeof(packetStore));
    memset(vertices, 0, sizeof(vertices));
    x1_MGsGPInit(packet, 0, 0);
    x1_MGsSetAdditive(packet);

    /* Two ribbon passes: the pair of points is offset across x, then across y. */
    memcpy(color, coltbl_1_00A43780[0], sizeof(color));
    for (pass = 0; pass < 2; pass++) {
        float *lane = pass == 0 ? &lead.x : &lead.y;

        drawn = 0;
        lead = zgs_vec_origin();
        for (i = 0; i < SOLB_TRAIL_DRAWN; i++) {
            MGsVertex *vertex = &vertices[drawn * 2];

            if (state->active[i] == 0) {
                continue;
            }
            if (i == SOLB_TRAIL_DRAWN - 1) {
                color[3] = 0;
            } else {
                alpha = 256 - state->birth_age[i] * 11;
                if (alpha < 0) {
                    alpha = 0;
                }
                color[3] = alpha;
            }
            if (i != 0 && i != SOLB_TRAIL_DRAWN - 1) {
                width = 0.02f;
            } else {
                width = 0.0f;
            }
            solbTrailMatrix(&matrix, trail, i);
            *lane = width;
            x1_MMathApplyMatrix(&aim, &matrix, &lead);
            solbPoint(&vertex[0], &aim);
            *lane = -width;
            x1_MMathApplyMatrix(&aim, &matrix, &lead);
            solbPoint(&vertex[1], &aim);
            memcpy(vertex[0].rgba, color, sizeof(color));
            memcpy(vertex[1].rgba, color, sizeof(color));
            drawn++;
        }
        if (drawn > 0) {
            x1_MGsPutStrip(packet, SGS_PRIM_STRIP | SGS_PRIM_SHADED | SGS_PRIM_BLENDED, vertices, drawn * 2);
        }
    }

    /* Six fibre passes: each point is offset around a circle, with the angle set by the point
     * index and the pass. Then two passes with a random angle at each point. */
    memcpy(color, coltbl_1_00A43780[1], sizeof(color));
    for (pass = 0; pass < SOLB_FIBER_COUNT + 2; pass++) {
        drawn = 0;
        for (j = 0; j < SOLB_TRAIL_DRAWN; j++) {
            if (state->active[j] == 0) {
                continue;
            }
            if (j == SOLB_TRAIL_DRAWN - 1) {
                color[3] = 0;
            } else {
                alpha = 256 - state->birth_age[j] * 11;
                if (alpha < 48) {
                    alpha = 48;
                }
                color[3] = alpha;
            }
            solbTrailMatrix(&matrix, trail, j);
            aim = zgs_vec_origin();
            if (j != 0 && j < SOLB_TRAIL_DRAWN - 1) {
                if (pass < SOLB_FIBER_COUNT) {
                    width = ((float)j - back) * 0.2094395f;
                    width = width + (float)pass * 1.0471975f;
                    aim.x = zgs_vec_cos(width);
                    aim.x = aim.x * 0.1f;
                    aim.y = zgs_vec_sin(width);
                    aim.y = aim.y * 0.1f;
                } else {
                    unsigned short *kept = &state->random_angle[pass - SOLB_FIBER_COUNT][j];

                    if (x1_StepDrawTick) {
                        width = x1_MMathMakeRandom2PI();
                        *kept = (unsigned short)(unsigned int)zgs_console_to_uint(width * (65536.0f / 6.2831855f));
                    } else {
                        width = (float)*kept * (6.2831855f / 65536.0f);
                    }
                    aim.x = zgs_vec_cos(width);
                    aim.x = aim.x * 0.25f;
                    aim.y = zgs_vec_sin(width);
                    aim.y = aim.y * 0.25f;
                }
            }
            x1_MMathApplyMatrix(&aim, &matrix, &aim);
            solbPoint(&vertices[drawn], &aim);
            memcpy(vertices[drawn].rgba, color, sizeof(color));
            drawn++;
        }
        if (drawn > 1) {
            x1_MGsPutLineStrip(packet, vertices, drawn);
        }
    }
    x1_MGsGPTerm(packet);
}

static void fnSOLB_PO000(void *self, void *workArea) {
    SolbState *state = workArea;

    state->age++;
    if (state->age == SOLB_HIT_FRAME) {
        x1_sefHitEffect();
    }
    if (state->age >= SOLB_LIFETIME) {
        x1_MEfObjDestroy(self);
    }
}
