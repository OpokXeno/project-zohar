/*
 * OV01 original TU 35: 0x00a397c8..0x00a3a090 (7 functions)
 *
 * DORA: a red ribbon whose head runs along a widening spiral Hermite path of four control
 * points that starts at a weapon point of the source actor, drawn as additive strips across
 * two axes.
 */
#include "common.h"
#include "shared.h"
#include "m_ef_create.h"
#include "quadword.h"
#include "engine/zgs_vec.h"

/* Trail history length. */
#define DORA_TRAIL_SLOTS 34

/*
 * The work area of a DORA object. The request names the weapon point the path starts from:
 * an actor and one of its points (spawn_context2, command_flag) and an offset in that
 * point's space (position). It also names the target actor and its point (spawn_context1,
 * command_type).
 */
typedef struct DoraWork {
    MEfCreateParam request;
    short frame;
    Vector4 weapon_coord;
    Vector4 actor_coord;
    short trail_active[DORA_TRAIL_SLOTS];
    short trail_segment[DORA_TRAIL_SLOTS];
    Vector4 trail[DORA_TRAIL_SLOTS];
    short segment;
    short segment_frame;
    HermiteVector control_points[4];
    float path_progress[4];
    HermiteVector tangent_start;
    HermiteVector tangent_end;
} DoraWork;

/* The packet of the drawing pass. The original kept one in each object's work area, which
 * no longer fits the work area with the request's pointers. The pass fills and draws it at
 * once, so the objects share one. */
static MEfGsPacket doraPacket;

_Static_assert(sizeof(DoraWork) <= MEF_OBJ_WORK_BYTES, "the DORA work fits an effect object");

static void makePath(DoraWork *state);
static void makeHermiteParams(int segment, DoraWork *state);
static void fnDORA_PR000(void *self, void *workArea);
static void fnDORA_DP000(void *self, void *workArea);
static void fnDORA_PO000(void *self, void *workArea);

/* Initializes a DORA effect object: clears the trail, builds the control points and the
 * packet, and installs the callbacks. */
int x1_MEfCreate_DORA(MEfObjRecord *self) {
    DoraWork *state = (DoraWork *)&self->work;
    Matrix4 actor_matrix;

    state->frame = 0;
    /* The weapon coordinate of the request (MEfCalcWeaponCoord): the matrix of the actor's
     * point applied to the offset, with w = 1. */
    x1_MEfGetActorMatrix(&actor_matrix, state->request.spawn_context2, state->request.command_flag);
    x1_MMathApplyMatrix(&state->weapon_coord, &actor_matrix, (const Vector4 *)state->request.position);
    state->weapon_coord.w = 1.0f;
    x1_MEfGetActorCoord(&state->actor_coord, state->request.spawn_context1, state->request.command_type);
    memset(state->trail_active, 0, sizeof(state->trail_active));
    memset(state->trail_segment, 0, sizeof(state->trail_segment));
    memset(state->trail, 0, sizeof(state->trail));
    QuadwordCopy(&state->trail[0], &state->weapon_coord);
    state->segment = 0;
    state->segment_frame = 0;
    makePath(state);
    makeHermiteParams(0, state);
    x1_MGsGPInit(&doraPacket, 0, 0);
    self->head.exec1st[0] = fnDORA_PR000;
    self->head.exec2nd[0] = fnDORA_DP000;
    self->head.exec2nd[1] = fnDORA_PO000;
    return 1;
}

/* Forward distance and radius of each Hermite control point from the actor-relative origin. */
static const float disttbl_0_00A51820[4] = {0.0f, 3.0f, 9.0f, 20.0f};
static const float rtbl_1_00A51830[4] = {0.0f, 3.0f, 6.0f, 9.0f};

/* Lay out the four control points on a widening spiral in front of the source actor's
 * point, tilted up a little, turning either way at random. */
static void makePath(DoraWork *state) {
    Matrix4 matrix;
    Vector4 offset;
    float angle;
    float angle_step;
    float radius;
    float cosine;
    float sine;
    int point;

    angle_step = 0.13962634f;
    x1_MEfGetActorMatrix(&matrix, state->request.spawn_context2, state->request.command_flag);
    x1_MMathTranslateMatrix(&matrix, &matrix, (const Vector4 *)state->request.position);
    x1_MMathRotateMatrixX(&matrix, &matrix, 0.27925268f);
    angle = x1_MMathMakeRandom2PI();
    if ((x1_xglSRand() & 1) == 0) {
        angle_step = -0.13962634f;
    }
    radius = x1_MMathMakeRandom() + 0.05f;
    for (point = 0; point < 4; point++) {
        offset = zgs_vec_origin();
        cosine = zgs_vec_cos(angle);
        offset.x = cosine * rtbl_1_00A51830[point] * radius;
        sine = zgs_vec_sin(angle);
        offset.y = sine * rtbl_1_00A51830[point] * radius;
        offset.z = disttbl_0_00A51820[point];
        x1_MMathApplyMatrix((Vector4 *)&state->control_points[point], &matrix, &offset);
        state->path_progress[point] = angle;
        angle += angle_step;
        angle_step *= 1.2f;
    }
}

/* The trail grows for the first fifteen frames. Each Hermite segment spans five frames
 * (makeHermiteCoord scales the frame by 0.2). */
#define DORA_TRAIL_FRAMES 15
#define DORA_SEGMENT_FRAMES 5

/* Computes the tangents of the Hermite segment that starts at control point segment. */
static void makeHermiteParams(int segment, DoraWork *state) {
    HermiteVector *point_previous;
    HermiteVector *point_start;
    HermiteVector *point_end;
    HermiteVector *point_next;

    if (segment == 0) {
        point_previous = &state->control_points[0];
    } else {
        point_previous = &state->control_points[segment - 1];
    }
    point_start = &state->control_points[segment];
    point_end = &state->control_points[segment + 1];
    if (segment < 2) {
        point_next = &state->control_points[segment + 2];
    } else {
        point_next = point_end;
    }

    x1_MMathCalcHermitePrm(&state->tangent_start, &state->tangent_end, point_previous, point_start, point_end,
                           point_next);
}

/* Evaluates the current Hermite position, at the segment frame, into destination. */
static void makeHermiteCoord(float *destination, DoraWork *state) {
    short segment = state->segment;
    short frame = state->segment_frame;

    x1_MMathCalcHermite(destination, (float)frame * 0.200000003f, &state->tangent_start, &state->tangent_end,
                        &state->control_points[segment], &state->control_points[segment + 1]);
}

/* Shift the trail history back one slot, then while the effect is still emitting append
 * the current Hermite position and advance the segment. */
static void fnDORA_PR000(void *self, void *workArea) {
    DoraWork *state = workArea;
    int slot;

    (void)self;
    for (slot = DORA_TRAIL_SLOTS - 2; slot >= 0; slot--) {
        state->trail_active[slot + 1] = state->trail_active[slot];
        state->trail_segment[slot + 1] = state->trail_segment[slot];
        QuadwordCopy(&state->trail[slot + 1], &state->trail[slot]);
    }

    state->trail_active[0] = 0;
    state->trail[0] = zgs_vec_origin();

    if (state->frame < DORA_TRAIL_FRAMES) {
        state->trail_active[0] = 1;
        state->trail_segment[0] = state->segment;
        makeHermiteCoord(&state->trail[0].x, state);
        state->segment_frame++;
        if (state->segment_frame >= DORA_SEGMENT_FRAMES) {
            state->segment_frame = 0;
            state->segment++;
            makeHermiteParams(state->segment, state);
        }
    }
}

#define DORA_STRIP_SEGMENTS 33

/* The colors of the inner and outer vertices (red, green, blue, alpha). The last two
 * entries are not read. */
static const unsigned int coltbl_2_00A51840[4][4] = {
    {0x60, 0x18, 0x18, 0xff}, {0x0, 0x0, 0x0, 0xff}, {0x40, 0x40, 0x40, 0xff}, {0xff, 0xff, 0x60, 0xff}};

/*
 * Draws the trail as strips, two sides per axis. Each vertex is offset across the trail,
 * transformed by its segment's rotation, and clipped against the screen. The two vertices
 * after a point outside the view close no triangle. A picture between two logic frames draws
 * the head of the ribbon the part of its last step that it reaches, from the point before it,
 * and the tail end the same part of the way from the point that the step cut off. The points
 * between are fixed in the world and carry their own roll angle, so they are those of the logic frame.
 */
static void fnDORA_DP000(void *self, void *workArea) {
    DoraWork *state = workArea;
    MGsVertex vertices[DORA_STRIP_SEGMENTS * 2];
    unsigned int colour[2][4];
    Matrix4 matrix;
    Vector4 angle;
    Vector4 offset[2];
    Vector4 vertex[2];
    MEfGsPacket *packet;
    Vector4 trail[DORA_TRAIL_SLOTS];
    float reached = x1_MEfShownReached();
    float inner;
    float outer;
    int drawn;
    int axis;
    int side;
    int slot;

    (void)self;
    memcpy(trail, state->trail, sizeof(trail));
    if (state->trail_active[0] != 0 && state->trail_active[1] != 0) {
        x1_MEfShownPoint(&trail[0], &state->trail[1], &state->trail[0], reached);
    }
    /* The entry after the last drawn one still holds the point that was the tail end before the step. */
    if (state->trail_active[DORA_STRIP_SEGMENTS - 1] != 0 && state->trail_active[DORA_STRIP_SEGMENTS] != 0) {
        x1_MEfShownPoint(&trail[DORA_STRIP_SEGMENTS - 1], &state->trail[DORA_STRIP_SEGMENTS],
                         &state->trail[DORA_STRIP_SEGMENTS - 1], reached);
    }
    packet = &doraPacket;
    x1_MGsGPInit(packet, 0, 0);
    x1_MGsSetAdditive(packet);

    /* One strip per axis and side. The side sets the offset across the trail. */
    for (axis = 0; axis < 2; axis++) {
        offset[0] = zgs_vec_origin();
        offset[1] = zgs_vec_origin();
        for (side = -1; side < 2; side += 2) {
            inner = (float)side * -0.025f;
            outer = (float)side * 0.3f;
            drawn = 0;
            for (slot = 0; slot < DORA_STRIP_SEGMENTS; slot++) {
                if (state->trail_active[slot] == 0) {
                    continue;
                }
                memcpy(colour[0], coltbl_2_00A51840[0], sizeof(colour[0]));
                memcpy(colour[1], coltbl_2_00A51840[1], sizeof(colour[1]));
                if (slot == 0 || slot == DORA_STRIP_SEGMENTS - 1) {
                    colour[0][3] = colour[1][3] = 0;
                    (&offset[0].x)[axis] = (&offset[1].x)[axis] = 0.0f;
                } else {
                    (&offset[0].x)[axis] = inner;
                    (&offset[1].x)[axis] = outer;
                }
                x1_MEfCalcAngle(&angle, &trail[slot], &trail[slot + 1]);
                angle.z = state->path_progress[state->trail_segment[slot]];
                x1_MMathRotateMatrixYXZ(&matrix, 0, &angle);
                /* Use the trail point as the translation of the strip matrix. */
                zgs_vec_set_row(matrix, 3, zgs_vec_with_w(trail[slot], 1.0f));
                x1_MMathApplyMatrix(&angle, &matrix, &offset[0]);
                vertex[0] = zgs_vec_load(&angle);
                x1_MMathApplyMatrix(&angle, &matrix, &offset[1]);
                vertex[1] = zgs_vec_load(&angle);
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

/* The frame counter fires sefHitEffect on frame DORA_HIT_FRAME and the object expires
 * through MEfObjDestroy from frame DORA_LIFETIME on. */
#define DORA_HIT_FRAME 0xf
#define DORA_LIFETIME 0x30

static void fnDORA_PO000(void *self, void *workArea) {
    DoraWork *state = workArea;

    state->frame++;
    if (state->frame == DORA_HIT_FRAME) {
        x1_sefHitEffect();
    }
    if (state->frame >= DORA_LIFETIME) {
        x1_MEfObjDestroy(self);
    }
}
