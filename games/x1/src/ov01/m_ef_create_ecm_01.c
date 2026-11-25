/*
 * OV01 original TU 30: 0x00a37ab8..0x00a38190 (4 functions)
 *
 * ECM01: a ribbon that swings on an arc while it travels from a point of the source actor to
 * a point of the target in 30 steps, drawn as two gouraud strips that fade toward the oldest
 * history entries.
 */
#include "common.h"
#include "shared.h"
#include "m_ef_create.h"
#include "quadword.h"
#include "engine/zgs_vec.h"

#define ECM01_ACTIVE_FRAMES 60
#define ECM01_HISTORY_COUNT 31
#define ECM01_ENDPOINT_MARKER 2
#define ECM01_HIT_FRAME 0x3C
#define ECM01_LIFETIME 0x5A

/*
 * The work area of an ECM01 object. The request names the actor and point the ribbon starts
 * from (spawn_context2, command_flag), the offset from that point (position) and the target
 * actor and its point (spawn_context1, command_type).
 */
typedef struct ECM01Work {
    MEfCreateParam request;
    int frame;
    Vector4 position;
    Vector4 actor_coordinates;
    Vector4 position_delta;
    Vector4 angles;
    float size;
    float size_step;
    float initial_angle;
    float angle_step;
    unsigned int dimensions[4];    /* the color of the ribbon's middle: red, green, blue, alpha */
    unsigned int vector_origin[4]; /* the color of its edges: all zero */
    short visibility[ECM01_HISTORY_COUNT];
    short frame_age[ECM01_HISTORY_COUNT];
    MEfGsPacket packet;
} ECM01Work;

_Static_assert(sizeof(ECM01Work) <= MEF_OBJ_WORK_BYTES, "the ECM01 work fits an effect object");

static void fnECM01_PR000(void *self, void *workArea);
static void fnECM01_DP000(void *self, void *workArea);
static void fnECM01_PO000(void *self, void *workArea);

/*
 * Initializes an ECM01 effect: places it at the creation offset on the actor, sets its
 * per-step motion toward the coordinate actor, and randomizes its angle and dimensions.
 */
int x1_MEfCreate_ECM01(MEfObjRecord *self) {
    ECM01Work *work = (ECM01Work *)&self->work;
    Matrix4 actor_matrix;
    float angle_range;

    work->frame = 0;
    x1_MEfGetActorMatrix(&actor_matrix, work->request.spawn_context2, work->request.command_flag);
    x1_MMathApplyMatrix(&work->position, &actor_matrix, (const Vector4 *)work->request.position);
    x1_MEfGetActorCoord(&work->actor_coordinates, work->request.spawn_context1, work->request.command_type);
    x1_MMathSubVectorDivS(&work->position_delta, &work->actor_coordinates, &work->position, 30.0f);
    x1_MEfCalcAngle(&work->angles, &work->position, &work->actor_coordinates);

    work->size = 0.1f;
    work->size_step = 0.06f;
    work->initial_angle = (float)(x1_xglSRand() & 1) * 3.1415927f;
    angle_range = x1_MMathMakeRandom2PI() + 6.283185f;
    /* The color words, from red to alpha: 24, 48, 24, 255. */
    memset(work->vector_origin, 0, sizeof(work->vector_origin));
    work->dimensions[0] = 24;
    work->dimensions[1] = 48;
    work->dimensions[2] = 24;
    work->dimensions[3] = 255;
    work->angle_step = angle_range / 30.0f;
    work->dimensions[0] = (x1_xglSRand() & 0xF) + 16;
    work->dimensions[2] = (x1_xglSRand() & 0xF) + 16;

    memset(work->visibility, 0, sizeof(work->visibility));
    memset(work->frame_age, 0, sizeof(work->frame_age));
    x1_MGsGPInit(&work->packet, 0, 0);

    self->head.exec1st[0] = fnECM01_PR000;
    self->head.exec2nd[0] = fnECM01_DP000;
    self->head.exec2nd[1] = fnECM01_PO000;
    return 1;
}

/*
 * Process callback: shifts the 31-entry history by one, then records this frame's
 * point, marking the first and last active frames as endpoints.
 */
static void fnECM01_PR000(void *self, void *workArea) {
    ECM01Work *state = workArea;
    int i;

    (void)self;
    for (i = ECM01_HISTORY_COUNT - 1; i > 0; i--) {
        state->visibility[i] = state->visibility[i - 1];
        state->frame_age[i] = state->frame_age[i - 1];
    }

    state->visibility[0] = 0;
    state->frame_age[0] = 0;
    if (state->frame < ECM01_ACTIVE_FRAMES) {
        if (state->frame == 0 || state->frame == ECM01_ACTIVE_FRAMES - 1) {
            state->visibility[0] = ECM01_ENDPOINT_MARKER;
        } else {
            state->visibility[0] = 1;
        }
        state->frame_age[0] = (short)state->frame;
    }
}

/*
 * Draw callback: draws the trail twice, one strip per side. Each visible segment holds two
 * vertices placed on the swinging arc, the middle one with the ribbon's color and the edge
 * one transparent. currentPosition walks position_delta per segment. The two vertices after
 * a point outside the view close no triangle.
 *
 * The ribbon is a function of the frame count and of the segment's age. A picture between two
 * logic frames draws it `back` of a logic frame earlier: every segment is that much younger and
 * the frame count that much lower, so the ribbon slides on along its path. The newest segment
 * keeps the start of the ribbon.
 */
static void fnECM01_DP000(void *self, void *workArea) {
    ECM01Work *work = workArea;
    MGsVertex vertices[ECM01_HISTORY_COUNT * 2];
    unsigned int colour[2][4];
    Vector4 currentPosition;
    Vector4 shownPosition;
    float shownRadius;
    Matrix4 matrix;
    Vector4 point;
    Vector4 vertex[2];
    MEfGsPacket *packet;
    float radius;
    float width;
    float angle;
    float initialAngle;
    float back = 1.0f - x1_MEfShownReached();
    int stepFrame = x1_MEfStepFrame(work->frame);
    int drawn;
    int side;
    int segment;

    (void)self;
    packet = &work->packet;
    x1_MGsGPInit(packet, 0, 0);
    x1_MGsSetAdditive(packet);

    /* One pass per side of the trail, each starting from the work position. */
    for (side = -1; side < 2; side += 2) {
        drawn = 0;
        memcpy(colour[0], work->dimensions, sizeof(colour[0]));
        memcpy(colour[1], work->vector_origin, sizeof(colour[1]));
        radius = work->size;
        QuadwordCopyT0(&currentPosition, &work->position);
        initialAngle = work->angle_step * (float)stepFrame;
        /* Hidden history entries emit nothing, but the position and radius still advance. */
        for (segment = 0; segment < ECM01_HISTORY_COUNT;) {
            if (work->visibility[segment] != 0) {
                width = (float)side * 0.3f;
                if (work->visibility[segment] == ECM01_ENDPOINT_MARKER) {
                    width = 0.0f;
                }
                colour[0][3] = 255 - segment * 8;
                if (segment != 0 && back > 0.0f) {
                    colour[0][3] += (unsigned int)zgs_console_to_uint(back * 8.0f);
                }
                if (work->frame_age[segment] >= 40) {
                    colour[0][3] = colour[0][3] * (60 - work->frame_age[segment]) / 20;
                }
                /* Build the segment's rotation, then place its two vertices on the arc. */
                x1_MMathRotateMatrixYX(&matrix, 0, &work->angles);
                shownPosition = currentPosition;
                shownRadius = radius;
                if (segment != 0 && back > 0.0f) {
                    shownPosition.x -= work->position_delta.x * back;
                    shownPosition.y -= work->position_delta.y * back;
                    shownPosition.z -= work->position_delta.z * back;
                    shownRadius -= work->size_step * back;
                }
                zgs_vec_set_row(matrix, 3, zgs_vec_with_w(shownPosition, 1.0f));
                angle = initialAngle + work->angle_step * ((float)(stepFrame - segment) - back);
                point = zgs_vec_origin();
                angle = zgs_vec_sin(angle);
                point.y = shownRadius * angle;
                x1_MMathApplyMatrix(&point, &matrix, &point);
                zgs_vec_set_row(matrix, 3, zgs_vec_with_w(point, 1.0f));
                point = zgs_vec_with_w(zgs_vec_row(matrix, 3), 1.0f);
                vertex[0] = zgs_vec_load(&point);
                point = zgs_vec_origin();
                point.y = width;
                x1_MMathApplyMatrix(&point, &matrix, &point);
                vertex[1] = zgs_vec_load(&point);
                memcpy(vertices[drawn * 2].rgba, colour[0], sizeof(colour[0]));
                vertices[drawn * 2].point = vertex[0];
                memcpy(vertices[drawn * 2 + 1].rgba, colour[1], sizeof(colour[1]));
                vertices[drawn * 2 + 1].point = vertex[1];
                drawn++;
            }
            segment++;
            currentPosition = zgs_vec_add_xyz(currentPosition, work->position_delta);
            radius += work->size_step;
        }
        if (drawn > 0) {
            x1_MGsPutStrip(packet, SGS_PRIM_STRIP | SGS_PRIM_SHADED | SGS_PRIM_BLENDED, vertices, drawn * 2);
        }
    }
    x1_MGsGPTerm(packet);
}

/* The post callback advances the frame counter, fires sefHitEffect at ECM01_HIT_FRAME and
 * expires through MEfObjDestroy once it reaches ECM01_LIFETIME. */
static void fnECM01_PO000(void *self, void *workArea) {
    ECM01Work *state = workArea;

    state->frame++;
    if (state->frame == ECM01_HIT_FRAME) {
        x1_sefHitEffect();
    }
    if (state->frame >= ECM01_LIFETIME) {
        x1_MEfObjDestroy(self);
    }
}
