/*
 * OV01 original TU 32: 0x00a387a8..0x00a39088 (7 functions)
 *
 * GAMERA: a blue ribbon whose head runs along a spiral Hermite path of four control points,
 * laid out in front of a point of the source actor, drawn as additive strips across two axes.
 */
#include "common.h"
#include "shared.h"
#include "m_ef_create.h"
#include "quadword.h"
#include "engine/zgs_vec.h"

#define GAMERA_TRAIL_LENGTH 28
#define GAMERA_PATH_POINTS 4

/*
 * The work area of a GAMERA object. The request names the actor and point the path starts
 * from (spawn_context2, command_flag) and the target actor and its point (spawn_context1,
 * command_type).
 */
typedef struct GameraWork {
    MEfCreateParam request;
    short frame;
    Vector4 origin;
    Vector4 target;
    short trail_active[GAMERA_TRAIL_LENGTH];
    short trail_segment[GAMERA_TRAIL_LENGTH];
    Vector4 trail[GAMERA_TRAIL_LENGTH];
    short segment;
    short path_frame;
    HermiteVector control_points[GAMERA_PATH_POINTS];
    float path_angle[GAMERA_PATH_POINTS];
    HermiteVector tangent_start;
    HermiteVector tangent_end;
    MEfGsPacket packet;
} GameraWork;

_Static_assert(sizeof(GameraWork) <= MEF_OBJ_WORK_BYTES, "the GAMERA work fits an effect object");

static void makePath(GameraWork *state);
static void makeHermiteParams(int segment, GameraWork *state);
static void fnGAMERA_PR000(void *self, void *workArea);
static void fnGAMERA_DP000(void *self, void *workArea);
static void fnGAMERA_PO000(void *self, void *workArea);

/* Initializes a GAMERA effect object: records the origin and the target, clears the trail,
 * builds the path and the packet, and installs the callbacks. */
int x1_MEfCreate_GAMERA(MEfObjRecord *self) {
    GameraWork *state = (GameraWork *)&self->work;
    Vector4 *trail = state->trail;
    Vector4 *origin = &state->origin;

    state->frame = 0;
    x1_MEfGetActorCoord(origin, state->request.spawn_context2, state->request.command_flag);
    x1_MEfGetActorCoord(&state->target, state->request.spawn_context1, state->request.command_type);
    memset(state->trail_active, 0, sizeof(state->trail_active));
    memset(state->trail_segment, 0, sizeof(state->trail_segment));
    memset(trail, 0, sizeof(state->trail));
    QuadwordCopy(trail, origin);
    state->segment = 0;
    state->path_frame = 0;
    makePath(state);
    makeHermiteParams(0, state);
    x1_MGsGPInit(&state->packet, 0, 0);
    self->head.exec1st[0] = fnGAMERA_PR000;
    self->head.exec2nd[0] = fnGAMERA_DP000;
    self->head.exec2nd[1] = fnGAMERA_PO000;
    return 1;
}

/* Per-point forward distance and radius of the path. */
static const float disttbl_0_00A517D0[4] = {0.0f, 2.0f, 9.0f, 20.0f};
static const float rtbl_1_00A517E0[4] = {0.0f, 5.0f, 7.0f, 8.0f};

/* Start angles inside (210, 330) degrees are rejected. */
#define GAMERA_START_ANGLE_MIN 3.6651914f
#define GAMERA_START_ANGLE_MAX 5.7595863f
#define GAMERA_ANGLE_STEP 0.20943952f
#define GAMERA_ANGLE_STEP_GROWTH 1.3f
#define GAMERA_RADIUS_SCALE_MIN 0.05f

/*
 * Lays out the path control points on a spiral that starts at a random angle outside
 * 210 to 330 degrees and turns either way at random.
 */
static void makePath(GameraWork *state) {
    Matrix4 matrix;
    Vector4 point;
    float angle;
    float step;
    float scale;
    float cosine;
    float sine;
    int i;

    x1_MEfGetActorMatrix(&matrix, state->request.spawn_context2, state->request.command_flag);
    do {
        angle = x1_MMathMakeRandom2PI();
    } while (!(angle < GAMERA_START_ANGLE_MIN || angle > GAMERA_START_ANGLE_MAX));

    step = GAMERA_ANGLE_STEP;
    if ((x1_xglSRand() & 1) == 0) {
        step = -GAMERA_ANGLE_STEP;
    }
    scale = x1_MMathMakeRandom() + GAMERA_RADIUS_SCALE_MIN;

    for (i = 0; i < GAMERA_PATH_POINTS; i++) {
        point = zgs_vec_origin();
        cosine = zgs_vec_cos(angle);
        point.x = cosine * rtbl_1_00A517E0[i] * scale;
        sine = zgs_vec_sin(angle);
        point.y = sine * rtbl_1_00A517E0[i] * scale;
        point.z = disttbl_0_00A517D0[i];
        x1_MMathApplyMatrix((Vector4 *)&state->control_points[i], &matrix, &point);
        state->path_angle[i] = angle;
        angle += step;
        step *= GAMERA_ANGLE_STEP_GROWTH;
    }
}

/* Computes the tangents of the Hermite segment that starts at control point segment. */
static void makeHermiteParams(int segment, GameraWork *state) {
    const HermiteVector *point_prev;
    const HermiteVector *point_end;
    const HermiteVector *point_next;
    HermiteVector past_last;

    if (segment == 0) {
        point_prev = &state->control_points[0];
    } else {
        point_prev = &state->control_points[segment - 1];
    }

    /* The head's last travel frame asks for segment 3, which has no end point: the original
     * read the four path angles that follow the control points as that point. Those tangents
     * are never evaluated, the head stops travelling on that frame. */
    if (segment + 1 >= GAMERA_PATH_POINTS) {
        past_last.x = state->path_angle[0];
        past_last.y = state->path_angle[1];
        past_last.z = state->path_angle[2];
        past_last.w = state->path_angle[3];
        point_end = &past_last;
    } else {
        point_end = &state->control_points[segment + 1];
    }
    if (segment >= 2) {
        point_next = point_end;
    } else {
        point_next = &state->control_points[segment + 2];
    }

    x1_MMathCalcHermitePrm(&state->tangent_start, &state->tangent_end, point_prev, &state->control_points[segment],
                           point_end, point_next);
}

/* Evaluates the current Hermite position, at the path frame, into destination. */
static void makeHermiteCoord(float *destination, GameraWork *state) {
    short segment = state->segment;
    short frame = state->path_frame;

    x1_MMathCalcHermite(destination, (float)frame * 0.125f, &state->tangent_start, &state->tangent_end,
                        &state->control_points[segment], &state->control_points[segment + 1]);
}

/* Frames per path segment (makeHermiteCoord steps by 1/8) and the frames during which the
 * head travels the path and records the trail. */
#define GAMERA_SEGMENT_FRAMES 8
#define GAMERA_TRAVEL_FRAMES 0x18

/* Shifts the trail one entry older and, while the head travels, records its next point on
 * the path. */
static void fnGAMERA_PR000(void *self, void *workArea) {
    GameraWork *state = workArea;
    Vector4 *head;
    int i;

    (void)self;
    for (i = GAMERA_TRAIL_LENGTH - 2; i >= 0; i--) {
        state->trail_active[i + 1] = state->trail_active[i];
        state->trail_segment[i + 1] = state->trail_segment[i];
        QuadwordCopy(&state->trail[i + 1], &state->trail[i]);
    }
    state->trail_active[0] = 0;
    head = &state->trail[0];
    zgs_vec_store(head, zgs_vec_origin());

    if (state->frame < GAMERA_TRAVEL_FRAMES) {
        state->trail_active[0] = 1;
        state->trail_segment[0] = state->segment;
        makeHermiteCoord(&head->x, state);
        if (++state->path_frame >= GAMERA_SEGMENT_FRAMES) {
            state->path_frame = 0;
            makeHermiteParams(++state->segment, state);
        }
    }
}

#define GAMERA_DRAWN_SEGMENTS 27
#define GAMERA_TRAIL_WIDTH_Y -0.005f
#define GAMERA_TRAIL_WIDTH_X 0.05f

/* The colors of the inner and outer vertices (red, green, blue, alpha). The third entry is
 * not read. */
static const unsigned int coltbl_2_00A517F0[3][4] = {
    {0x10, 0x30, 0xa0, 0xff}, {0x0, 0x10, 0x80, 0xff}, {0x20, 0x20, 0x0, 0xff}};

/*
 * Draws the trail as strips with both sides per offset axis. Each vertex is offset across
 * the trail, transformed by its segment's angle, and clipped against the screen. The two
 * vertices after a point outside the view close no triangle. A picture between two logic frames
 * draws the head of the ribbon the part of its last step that it reaches, from the point before it,
 * and the tail end the same part of the way from the point that the step cut off. The points
 * between are fixed in the world and carry their own roll angle, so they are those of the logic frame.
 */
static void fnGAMERA_DP000(void *self, void *workArea) {
    GameraWork *state = workArea;
    MGsVertex vertices[GAMERA_DRAWN_SEGMENTS * 2];
    unsigned int colour[2][4];
    Matrix4 matrix;
    Vector4 angles;
    Vector4 offset[2];
    Vector4 vertex[2];
    MEfGsPacket *packet;
    Vector4 trail[GAMERA_TRAIL_LENGTH];
    float reached = x1_MEfShownReached();
    int drawn;
    int line;
    int side;
    int segment;
    float inner;
    float outer;

    (void)self;
    memcpy(trail, state->trail, sizeof(trail));
    if (state->trail_active[0] != 0 && state->trail_active[1] != 0) {
        x1_MEfShownPoint(&trail[0], &state->trail[1], &state->trail[0], reached);
    }
    /* The last drawn point is the one that the step moved into the drawn range from the entry
     * after it: that entry still holds the point which was the tail end before the step. */
    if (state->trail_active[GAMERA_DRAWN_SEGMENTS - 1] != 0 && state->trail_active[GAMERA_DRAWN_SEGMENTS] != 0) {
        x1_MEfShownPoint(&trail[GAMERA_DRAWN_SEGMENTS - 1], &state->trail[GAMERA_DRAWN_SEGMENTS],
                         &state->trail[GAMERA_DRAWN_SEGMENTS - 1], reached);
    }
    packet = &state->packet;
    x1_MGsGPInit(packet, 0, 0);
    x1_MGsSetAdditive(packet);

    /* Two passes, one per offset axis (x then y). Each pass draws both sides of the strip. */
    for (line = 0; line < 2; line++) {
        offset[0] = zgs_vec_origin();
        offset[1] = zgs_vec_origin();
        for (side = -1; side < 2; side += 2) {
            drawn = 0;
            inner = (float)side * GAMERA_TRAIL_WIDTH_Y;
            outer = (float)side * GAMERA_TRAIL_WIDTH_X;
            for (segment = 0; segment < GAMERA_DRAWN_SEGMENTS; segment++) {
                if (state->trail_active[segment] == 0) {
                    continue;
                }
                memcpy(colour[0], coltbl_2_00A517F0[0], sizeof(colour[0]));
                memcpy(colour[1], coltbl_2_00A517F0[1], sizeof(colour[1]));
                if (segment == 0 || segment == GAMERA_DRAWN_SEGMENTS - 1) {
                    colour[0][3] = colour[1][3] = 0;
                    (&offset[0].x)[line] = (&offset[1].x)[line] = 0.0f;
                } else {
                    (&offset[0].x)[line] = inner;
                    (&offset[1].x)[line] = outer;
                }
                x1_MEfCalcAngle(&angles, &trail[segment], &trail[segment + 1]);
                angles.z = state->path_angle[state->trail_segment[segment]];
                x1_MMathRotateMatrixYXZ(&matrix, 0, &angles);
                /* Use the trail point as the translation of the strip matrix. */
                zgs_vec_set_row(matrix, 3, zgs_vec_with_w(trail[segment], 1.0f));
                x1_MMathApplyMatrix(&angles, &matrix, &offset[0]);
                vertex[0] = zgs_vec_load(&angles);
                x1_MMathApplyMatrix(&angles, &matrix, &offset[1]);
                vertex[1] = zgs_vec_load(&angles);
                memcpy(vertices[drawn * 2].rgba, colour[0], sizeof(colour[0]));
                vertices[drawn * 2].point = vertex[0];
                memcpy(vertices[drawn * 2 + 1].rgba, colour[1], sizeof(colour[1]));
                vertices[drawn * 2 + 1].point = vertex[1];
                drawn++;
            }
            if (drawn > 0) {
                x1_MGsPutStrip(packet, SGS_PRIM_STRIP | SGS_PRIM_SHADED | SGS_PRIM_BLENDED, vertices, drawn * 2);
            }
        }
    }
    x1_MGsGPTerm(packet);
}

/* The frame counter fires sefHitEffect on frame GAMERA_HIT_FRAME and the object expires
 * through MEfObjDestroy from frame GAMERA_LIFETIME on. */
#define GAMERA_HIT_FRAME 0x18
#define GAMERA_LIFETIME 0x33

static void fnGAMERA_PO000(void *self, void *workArea) {
    GameraWork *state = workArea;

    state->frame++;
    if (state->frame == GAMERA_HIT_FRAME) {
        x1_sefHitEffect();
    }
    if (state->frame >= GAMERA_LIFETIME) {
        x1_MEfObjDestroy(self);
    }
}
