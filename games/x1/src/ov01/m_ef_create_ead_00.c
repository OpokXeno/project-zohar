/*
 * OV01 original TU 33: 0x00a39088..0x00a397c0 (4 functions)
 *
 * EAD00: three spiralling beams that leave a point of the actor forward, each drawn as four
 * twisting ribbons, growing in over 8 frames and fading out over the last 8.
 */
#include "common.h"
#include "shared.h"
#include "m_ef_create.h"
#include "quadword.h"
#include "engine/zgs_vec.h"
#include "ov01/m_ef_create_ead_00.h"

/*
 * The work area of an EAD00 object. The request names the actor and the point the beams
 * leave from (spawn_context2, command_flag).
 */
typedef struct EAD00ProcessWork {
    MEfCreateParam request;
    int frame;
    Vector4 x1_start[3];
    Vector4 end[3];
    Vector4 displacement[3];
    Vector4 angle[3];
    Vector4 previous_start[3];
    Vector4 previous_end[3];
    MEfGsPacket packet;
} EAD00ProcessWork;

_Static_assert(sizeof(EAD00ProcessWork) <= MEF_OBJ_WORK_BYTES, "the EAD00 work fits an effect object");

static void fnEAD00_PR000(void *self, void *workArea);
static void fnEAD00_DP000(void *self, void *workArea);
static void fnEAD00_PO000(void *self, void *workArea);

/*
 * Initializes an EAD00 effect object: resets its frame, sets up its packet and installs the
 * process, draw and lifetime callbacks.
 */
int x1_MEfCreate_EAD00(MEfObjRecord *self) {
    EAD00ProcessWork *work = (EAD00ProcessWork *)&self->work;

    work->frame = 0;
    x1_MGsGPInit(&work->packet, 0, 0);
    self->head.exec1st[0] = fnEAD00_PR000;
    self->head.exec2nd[0] = fnEAD00_DP000;
    self->head.exec2nd[1] = fnEAD00_PO000;
    return 1;
}

/* From this frame on the beams fade out (both fnEAD00_PR000 and fnEAD00_DP000). */
#define EAD00_FADE_START 62

/*
 * Process callback: transforms the start and end points of the three beams by the actor
 * matrix, their spread scaled by the frame fade, and derives each one's displacement per
 * segment and angle.
 */
static void fnEAD00_PR000(void *self, void *workArea) {
    EAD00ProcessWork *state = workArea;
    Vector4 first_point;
    Vector4 second_point;
    Matrix4 actor_matrix;
    Vector4 transformed_point;
    float frame_scale;
    int remaining;
    unsigned int point_index;

    (void)self;
    /* Both local points start at the origin with w 1. */
    first_point = zgs_vec_origin();
    first_point.x = -0.1f;
    first_point.z = -0.2f;
    second_point = zgs_vec_origin();
    second_point.x = -9.0f;
    second_point.z = 28.0f;

    /* The places of the beams before this step, for the pictures between two logic frames. The
     * first step has none. */
    memcpy(state->previous_start, state->x1_start, sizeof(state->previous_start));
    memcpy(state->previous_end, state->end, sizeof(state->previous_end));
    x1_MEfGetActorMatrix(&actor_matrix, state->request.spawn_context2, state->request.command_flag);
    frame_scale = 1.0f;
    if (state->frame < 8) {
        frame_scale = (float)state->frame * 0.125f;
    }
    if (state->frame >= EAD00_FADE_START) {
        frame_scale = (float)(69 - state->frame) * 0.125f;
    }

    for (point_index = 0, remaining = 2; remaining >= 0;) {
        QuadwordCopy(&transformed_point, &first_point);
        transformed_point.x *= frame_scale;
        x1_MMathApplyMatrix(&state->x1_start[point_index], &actor_matrix, &transformed_point);
        first_point.x += 0.1f;

        QuadwordCopy(&transformed_point, &second_point);
        remaining--;
        transformed_point.x *= frame_scale;
        x1_MMathApplyMatrix(&state->end[point_index], &actor_matrix, &transformed_point);
        second_point.x += 9.0f;

        x1_MMathSubVectorDivS(&state->displacement[point_index], &state->end[point_index],
                              &state->x1_start[point_index], 50.0f);
        x1_MEfCalcAngle(&state->angle[point_index], &state->x1_start[point_index], &state->end[point_index]);
        point_index++;
    }
    if (state->frame == 0) {
        memcpy(state->previous_start, state->x1_start, sizeof(state->previous_start));
        memcpy(state->previous_end, state->end, sizeof(state->previous_end));
    }
}

/* The colors of the inner and outer edge of a ribbon (red, green, blue, alpha). The third
 * entry is not used. */
static const unsigned int coltbl_0_00A437B0[3][4] = {
    {0x80, 0x20, 0x20, 0xff}, {0x80, 0x10, 0x10, 0x50}, {0x40, 0xff, 0x40, 0xff}};

#define EAD00_RAYS 4
#define EAD00_SEGMENTS 51

/*
 * Draw callback: for each beam, EAD00_RAYS ribbons that turn around its axis, each a strip of
 * EAD00_SEGMENTS pairs of points, additively blended. The color fades along the length and,
 * in the final frames, out entirely. A point outside the view and the two after it close no
 * triangle. A picture between two logic frames turns the ribbons on by the part of the step that
 * it reaches and places the beams along their last step. The fade out steps down once per logic
 * frame and is shown between its value before the step and after it.
 */
static void fnEAD00_DP000(void *self, void *workArea) {
    EAD00ProcessWork *state = workArea;
    MGsVertex strip[EAD00_SEGMENTS * 2];
    Vector4 position;
    Vector4 angles;
    Vector4 point;
    Matrix4 rotation;
    MEfGsPacket *packet;
    unsigned int alpha[2];
    float phase;
    float ray_angle;
    float width;
    float reached = x1_MEfShownReached();
    float back = 1.0f - reached;
    int stepFrame = x1_MEfStepFrame(state->frame);
    int fan;
    int ray;
    int segment;
    int drawn;

    (void)self;
    packet = &state->packet;
    x1_MGsGPInit(packet, 0, 0);
    x1_MGsSetAdditive(packet);
    x1_MGsGPTerm(packet);

    phase = ((float)stepFrame - back) * -0.31415927f;
    for (fan = 0; fan < 3; fan++) {
        Vector4 *x1_start;
        Vector4 *displacement;
        Vector4 *angle;
        Vector4 shownStart;
        Vector4 shownEnd;
        Vector4 shownDisplacement;
        Vector4 shownAngle;

        x1_MGsGPInit(packet, 0, 0);
        for (ray = 0; ray < EAD00_RAYS; ray++) {
            x1_start = &state->x1_start[fan];
            displacement = &state->displacement[fan];
            angle = &state->angle[fan];
            if (reached < 1.0f) {
                x1_MEfShownPoint(&shownStart, &state->previous_start[fan], &state->x1_start[fan], reached);
                x1_MEfShownPoint(&shownEnd, &state->previous_end[fan], &state->end[fan], reached);
                x1_MMathSubVectorDivS(&shownDisplacement, &shownEnd, &shownStart, 50.0f);
                x1_MEfCalcAngle(&shownAngle, &shownStart, &shownEnd);
                x1_start = &shownStart;
                displacement = &shownDisplacement;
                angle = &shownAngle;
            }
            ray_angle = (float)ray * 1.5707963f + phase;
            QuadwordCopyT0(&position, x1_start);
            drawn = 0;
            for (segment = 0; segment < EAD00_SEGMENTS; segment++) {
                MGsVertex *vertex = &strip[drawn * 2];

                alpha[0] = 255;
                alpha[1] = 80;
                width = 0.05f;
                if (segment == 0 || segment == EAD00_SEGMENTS - 1) {
                    alpha[0] = 0;
                    alpha[1] = 0;
                    width = 0.0f;
                } else {
                    int fade = 255 - segment * 3;
                    int tail = 80 - segment;

                    alpha[0] = fade < 0 ? 0 : fade;
                    alpha[1] = tail < 0 ? 0 : tail;
                }
                if (stepFrame >= EAD00_FADE_START) {
                    if (back > 0.0f) {
                        /* The fade steps down by one eighth per logic frame, from full strength where
                         * it began: a picture shows the part of the step that it reaches. */
                        float level = (float)(70 - stepFrame) + back;

                        if (level > 8.0f) {
                            level = 8.0f;
                        }
                        alpha[0] = (unsigned int)zgs_console_to_uint((float)alpha[0] * level / 8.0f);
                        alpha[1] = (unsigned int)zgs_console_to_uint((float)alpha[1] * level / 8.0f);
                    } else {
                        alpha[0] = alpha[0] * (70 - stepFrame) / 8;
                        alpha[1] = alpha[1] * (70 - stepFrame) / 8;
                    }
                }
                QuadwordCopyT0(&angles, angle);
                angles.z = ray_angle + (float)segment * 0.5235988f;
                x1_MMathRotateMatrixYXZ(&rotation, 0, &angles);
                /* Store the position as the rotation's translation row, step the position by
                 * the displacement, then copy the translation to point. */
                zgs_vec_set_row(rotation, 3, zgs_vec_with_w(position, 1.0f));
                position = zgs_vec_add_xyz(position, zgs_vec_load(displacement));
                point = zgs_vec_with_w(zgs_vec_row(rotation, 3), 1.0f);

                vertex[0].point = zgs_vec_load(&point);
                point = zgs_vec_origin();
                point.x = width;
                x1_MMathApplyMatrix(&point, &rotation, &point);
                vertex[1].point = zgs_vec_load(&point);
                memcpy(vertex[0].rgba, coltbl_0_00A437B0[0], sizeof(vertex[0].rgba));
                memcpy(vertex[1].rgba, coltbl_0_00A437B0[1], sizeof(vertex[1].rgba));
                vertex[0].rgba[3] = alpha[0];
                vertex[1].rgba[3] = alpha[1];
                vertex[0].s = vertex[0].t = vertex[1].s = vertex[1].t = 0.0f;
                drawn++;
            }
            x1_MGsPutStrip(packet, SGS_PRIM_STRIP | SGS_PRIM_SHADED | SGS_PRIM_BLENDED, strip, drawn * 2);
        }
        x1_MGsGPTerm(packet);
    }
}

/* Frame at which the effect calls sefHitEffect and is destroyed, from then on. */
#define EAD00_LIFETIME 0x46

/* Lifetime callback: advances the frame and destroys the effect at EAD00_LIFETIME. */
static void fnEAD00_PO000(void *self, void *workArea) {
    EAD00ProcessWork *state = workArea;

    state->frame++;
    if (state->frame == EAD00_LIFETIME) {
        x1_sefHitEffect();
    }
    if (state->frame >= EAD00_LIFETIME) {
        x1_MEfObjDestroy(self);
    }
}
