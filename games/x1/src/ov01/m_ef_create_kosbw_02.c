/*
 * OV01 original TU 36: 0x00a3a090..0x00a3aac8 (5 functions)
 *
 * KOSBW02: a missile model that flies on a half circle from a point of the source actor to
 * the target in KOSBW02_FLIGHT_FRAMES frames, leaving a trail of smoke squares, with a glow
 * square at its head.
 */
#include "common.h"
#include "shared.h"
#include "m_ef_create.h"
#include "quadword.h"
#include "x1_vec.h"
#include "ov01/m_ef_create_kosbw_02.h"

#define KOSBW02_TRAIL_SLOTS 10
#define KOSBW02_TRAIL_POINTS 3
#define KOSBW02_FLIGHT_FRAMES 25
#define KOSBW02_HEAD_FRAMES 26
#define KOSBW02_HIT_FRAME 25
#define KOSBW02_LIFETIME 35

/*
 * The work area of a KOSBW02 object. The request names the actor and point the missile
 * starts from (spawn_context2, command_flag), the offset from that point (position), the
 * turn of the arc's plane in degrees (spawn_parameter), the target actor and its point
 * (spawn_context1, command_type), the model and its texture set (primary_image_data,
 * secondary_image_data) and the texture of the head square (image pair 0).
 */
typedef struct Kosbw02Work {
    MEfCreateParam request;
    int frame;
    Vector4 start_point;
    Vector4 target_point;
    Vector4 midpoint;
    float half_length;
    float angle;
    float angle_step;
    Matrix4 matrix; /* the plane of the arc, placed at the midpoint */
    Vector4 position;
    Vector4 previous_position;
    Vector4 rotation;
    ZrImage *smoke_texture[2]; /* de_cld01 for the newer trail slots, de_cld02 for the older */
    short active[KOSBW02_TRAIL_SLOTS];
    Vector4 points[KOSBW02_TRAIL_SLOTS][KOSBW02_TRAIL_POINTS];
    float twist[KOSBW02_TRAIL_SLOTS][KOSBW02_TRAIL_POINTS];
    float random_angle;
} Kosbw02Work;

_Static_assert(sizeof(Kosbw02Work) <= MEF_OBJ_WORK_BYTES, "the KOSBW02 work fits an effect object");

static void fnKOSBW02_PR000(void *self, void *workArea);
static void fnKOSBW02_DM000(void *self, void *workArea);
static void fnKOSBW02_DP000(void *self, void *workArea);
static void fnKOSBW02_PO000(void *self, void *workArea);

const char x1_efKosbw02DeCld01Text[16] = "de_cld01";
const char x1_efKosbw02DeCld02Text[16] = "de_cld02";

/* Sets up the effect: the start, midpoint and the plane of the arc from the source and target
 * actors, a cleared trail, the smoke textures and the four callbacks. */
int x1_MEfCreate_KOSBW02(MEfObjRecord *self) {
    Kosbw02Work *state = (Kosbw02Work *)&self->work;
    SvImageParameter parameter;
    Vector4 angle_vector;
    Matrix4 actor_matrix;

    state->frame = 0;
    x1_MEfGetActorMatrix(&actor_matrix, state->request.spawn_context2, state->request.command_flag);
    x1_MMathApplyMatrix(&state->start_point, &actor_matrix, (const Vector4 *)state->request.position);
    x1_MEfGetActorCoord(&state->target_point, state->request.spawn_context1, state->request.command_type);
    x1_MMathVectorInterpolation(&state->midpoint, &state->start_point, &state->target_point, 0.5f);
    state->half_length = x1_MMathCalcDist(&state->start_point, &state->target_point) * 0.5f;
    x1_MEfCalcAngle(&angle_vector, &state->target_point, &state->start_point);
    angle_vector.z = (float)(short)state->request.spawn_parameter * 0.017453292f;
    x1_MMathRotateMatrixYXZ(&state->matrix, 0, &angle_vector);
    x1_vec_set_row(state->matrix, 3, x1_vec_with_w(state->midpoint, 1.0f));
    state->angle = 0.0f;
    state->angle_step = 0.12566371f;
    QuadwordCopy(&state->position, &state->start_point);
    QuadwordCopy(&state->previous_position, &state->start_point);
    x1_MEfCalcAngle(&state->rotation, &state->target_point, &state->start_point);
    x1_svGetPrmFromName(x1_efKosbw02DeCld01Text, &parameter);
    state->smoke_texture[0] = parameter.image;
    x1_svGetPrmFromName(x1_efKosbw02DeCld02Text, &parameter);
    state->smoke_texture[1] = parameter.image;
    memset(state->active, 0, sizeof(state->active));
    memset(state->points, 0, sizeof(state->points));
    memset(state->twist, 0, sizeof(state->twist));
    state->random_angle = x1_MMathMakeRandom2PI();

    self->head.exec1st[0] = fnKOSBW02_PR000;
    self->head.exec1st[1] = fnKOSBW02_DM000;
    self->head.exec2nd[0] = fnKOSBW02_DP000;
    self->head.exec2nd[1] = fnKOSBW02_PO000;
    return 1;
}

/* Per-frame update. During the flight the head moves along its arc. The trail history shifts
 * by one slot, and during the flight its newest points are reseeded around the step just
 * taken. */
static void fnKOSBW02_PR000(void *self, void *workArea) {
    Kosbw02Work *work = workArea;
    Vector4 work_vector;
    Matrix4 matrix;
    float sine;
    float cosine;
    int trail;
    int point;

    (void)self;
    if (work->frame < KOSBW02_FLIGHT_FRAMES) {
        QuadwordCopy(&work->previous_position, &work->position);
        work_vector = x1_vec_origin();
        sine = x1_vec_sin(work->angle);
        work_vector.x = work->half_length * sine;
        cosine = x1_vec_cos(work->angle);
        work_vector.z = work->half_length * cosine;
        x1_MMathApplyMatrix(&work->position, &work->matrix, &work_vector);
        work->angle = work->angle + work->angle_step;
        x1_MEfCalcAngle(&work->rotation, &work->position, &work->previous_position);
    }

    for (trail = KOSBW02_TRAIL_SLOTS - 2; trail >= 0; trail--) {
        work->active[trail + 1] = work->active[trail];
        for (point = 0; point < KOSBW02_TRAIL_POINTS; point++) {
            QuadwordCopy(&work->points[trail + 1][point], &work->points[trail][point]);
            work->twist[trail + 1][point] = work->twist[trail][point];
        }
    }

    work->active[0] = 0;
    for (point = 0; point < KOSBW02_TRAIL_POINTS; point++)
        work->points[0][point] = x1_vec_origin();

    if (work->frame < KOSBW02_FLIGHT_FRAMES) {
        work->active[0] = 1;
        for (point = 0; point < KOSBW02_TRAIL_POINTS; point++) {
            x1_MMathVectorInterpolation(&work_vector, &work->position, &work->previous_position, (float)point / 3.0f);
            x1_MMathRotateMatrixYX(&matrix, 0, &work->rotation);
            x1_vec_set_row(matrix, 3, x1_vec_with_w(work_vector, 1.0f));
            work_vector = x1_vec_origin();
            work_vector.x = x1_MMathMakeRandom() * 0.06f - 0.03f;
            work_vector.y = x1_MMathMakeRandom() * 0.06f - 0.03f;
            x1_MMathApplyMatrix(&work->points[0][point], &matrix, &work_vector);
            work->twist[0][point] = x1_MMathMakeRandom2PI();
        }
    }
}

/* Draws the model at the head position during the flight. */
static void fnKOSBW02_DM000(void *self, void *workArea) {
    Kosbw02Work *work = workArea;
    Matrix4 matrix;
    Vector4 place;
    float reached = x1_MEfShownReached();

    (void)self;
    if (x1_MEfStepFrame(work->frame) < KOSBW02_FLIGHT_FRAMES) {
        /* The heading is that of the whole step, the place the part of it that the picture reaches. */
        x1_MMathRotateMatrixYXZ(&matrix, 0, &work->rotation);
        x1_MEfShownPoint(&place, &work->previous_position, &work->position, reached);
        x1_vec_set_row(matrix, 3, x1_vec_with_w(place, 1.0f));
        x1_MEfDrawModel(&matrix, (NmlModel *)work->request.primary_image_data,
                        (const char *)work->request.secondary_image_data);
    }
}

/* The color of each trail slot (red, green, blue, alpha) and the half size of its squares. */
static const unsigned int coltbl_0_00A518A0[10][4] = {
    {0x80, 0x80, 0x80, 0x20}, {0x80, 0x80, 0x80, 0x28}, {0x80, 0x80, 0x80, 0x28}, {0x80, 0x80, 0x80, 0x28},
    {0x80, 0x80, 0x80, 0x28}, {0x80, 0x80, 0x80, 0x24}, {0x80, 0x80, 0x80, 0x20}, {0x80, 0x80, 0x80, 0x18},
    {0x80, 0x80, 0x80, 0x10}, {0x80, 0x80, 0x80, 0x08}};

static const float sztbl_1[10] = {
    0.10000000149011612f, 0.12999999523162842f, 0.15999999642372131f, 0.18000000715255737f, 0.20000000298023224f,
    0.2199999988079071f,  0.23999999463558197f, 0.25999999046325684f, 0.2800000011920929f,  0.25f};

/* The color of the head square. */
static const unsigned int headColor[4] = {0x28, 0x28, 0x28, 0xFF};

/* The packet lives for one drawing pass only, so it is a local of the pass rather than a
 * member of the work area, which it would not fit beside the trail on the host.
 *
 * Draws the trail, one smoke square per point of each active slot (de_cld01 for the six
 * newest slots, de_cld02 for the others), then the head square while frame is below
 * KOSBW02_HEAD_FRAMES, all additively blended. */
static void fnKOSBW02_DP000(void *self, void *workArea) {
    Kosbw02Work *state = workArea;
    MEfGsPacket packet;
    MEfGsPacket *pk = &packet;
    Vector4 verts[4];
    ZrImage *texture;
    Vector4 point;
    unsigned int color[4];
    float reached = x1_MEfShownReached();
    int stepFrame = x1_MEfStepFrame(state->frame);
    int i;
    int j;

    (void)self;
    memset(&packet, 0, sizeof(packet));
    x1_MGsGPInit(pk, 0, 0);
    x1_MGsSetAdditive(pk);
    for (i = 0; i < KOSBW02_TRAIL_SLOTS; i++) {
        if (state->active[i] != 0) {
            texture = state->smoke_texture[i < 6 ? 0 : 1];
            x1_MEfShownTrailColor(color, coltbl_0_00A518A0, i, reached);
            for (j = 0; j < KOSBW02_TRAIL_POINTS; j++) {
                point = state->points[i][j];
                if (i == 0) {
                    x1_MEfShownSlide(&point, &state->points[0][j], &state->previous_position, &state->position,
                                     reached);
                }
                x1_MEfMake4Vertex2(verts, &point, x1_MEfShownTrailSize(sztbl_1, i, reached), state->twist[i][j]);
                x1_MGsPutTexturedQuad(pk, texture, color, verts);
            }
        }
    }
    if (stepFrame < KOSBW02_HEAD_FRAMES) {
        /* The head square follows the step while the head still travels. */
        point = state->position;
        if (stepFrame < KOSBW02_FLIGHT_FRAMES) {
            x1_MEfShownPoint(&point, &state->previous_position, &state->position, reached);
        }
        x1_MEfMake4Vertex(verts, &point, 0.5f);
        x1_MGsPutTexturedQuad(pk, x1_MEfCreateImage(&state->request, 0), headColor, verts);
    }
    x1_MGsGPTerm(pk);
}

/* Advances frame, fires sefHitEffect at KOSBW02_HIT_FRAME and destroys the object from
 * KOSBW02_LIFETIME on. */
static void fnKOSBW02_PO000(void *self, void *workArea) {
    Kosbw02Work *work = workArea;

    work->frame++;
    if (work->frame == KOSBW02_HIT_FRAME) {
        x1_sefHitEffect();
    }
    if (work->frame >= KOSBW02_LIFETIME) {
        x1_MEfObjDestroy(self);
    }
}
