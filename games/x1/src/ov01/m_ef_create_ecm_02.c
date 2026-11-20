/*
 * OV01 original TU 31: 0x00a38190..0x00a387a8 (5 functions)
 *
 * ECM02: a spiral ribbon of a random color that grows around the request's target point,
 * eleven units up, drawn as two gouraud strips that fade over their older half.
 */
#include "common.h"
#include "shared.h"
#include "m_ef_create.h"
#include "quadword.h"
#include "engine/zgs_vec.h"

#define ECM02_HISTORY 21
#define ECM02_TRAIL_DRAWN 20
#define ECM02_FADE_START 10
/* Frame at which the trail stops extending. fnECM02_PO000 fires sefHitEffect here. */
#define ECM02_HIT_FRAME 0x23
/* Frame at which fnECM02_PO000 destroys the effect. */
#define ECM02_LIFETIME 0x37

/*
 * The work area of an ECM02 object. The request gives the point the spiral turns about
 * (target).
 */
typedef struct ECM02Work {
    MEfCreateParam request;
    short frame;
    Vector4 copied_vector;
    unsigned int color[4]; /* red, green, blue and alpha words */
    short visible[ECM02_HISTORY];
    float radius[ECM02_HISTORY];
    float angle[ECM02_HISTORY];
    MEfGsPacket packet;
} ECM02Work;

_Static_assert(sizeof(ECM02Work) <= MEF_OBJ_WORK_BYTES, "the ECM02 work fits an effect object");

static void fnECM02_PR000(void *self, void *workArea);
static void fnECM02_DP000(void *self, void *workArea);
static void fnECM02_PO000(void *self, void *workArea);

/*
 * Initializes an ECM02 effect: sets a random colour (three channels summing to at most
 * 128, alpha 255), a random starting angle for the head, and installs the callbacks.
 */
int x1_MEfCreate_ECM02(MEfObjRecord *self) {
    ECM02Work *state = (ECM02Work *)&self->work;
    u32 *color_cursor;
    u32 remaining_color;
    int color_index;

    state->frame = 0;
    /* The target point, raised to a height of 11. */
    QuadwordCopy(&state->copied_vector, state->request.target);
    state->copied_vector.y = 11.0f;
    memset(state->visible, 0, sizeof(state->visible));
    memset(state->radius, 0, sizeof(state->radius));
    memset(state->angle, 0, sizeof(state->angle));

    remaining_color = 128;
    color_cursor = state->color;
    for (color_index = 2; color_index >= 0; color_index--) {
        *color_cursor = x1_xglSRand() & 0x3F;
        if (*color_cursor > remaining_color) {
            *color_cursor = remaining_color;
        }
        remaining_color -= *color_cursor;
        color_cursor++;
    }

    state->color[3] = 255;
    state->visible[0] = 1;
    state->radius[0] = 0.0f;
    state->angle[0] = x1_MMathMakeRandom2PI();
    x1_MGsGPInit(&state->packet, 0, 0);

    self->head.exec1st[0] = fnECM02_PR000;
    self->head.exec2nd[0] = fnECM02_DP000;
    self->head.exec2nd[1] = fnECM02_PO000;
    return 1;
}

/*
 * Computes one trail point from radius and angle: the local offset is rotated about Y
 * by angle and added to the raised target point.
 */
static void makeCoord(Vector4 *destination, float radius, float angle, ECM02Work *effect) {
    Vector4 local;

    /* Only z (0.0) and w (1.0) of the origin survive: x and y are written below. */
    local = zgs_vec_origin();

    local.x = radius * 0.454545468f + 0.5f;
    local.y = -radius;

    x1_MMathAddRotateVectorY(destination, angle, &effect->copied_vector, &local);
}

/*
 * Process callback: shifts the trail history (visible flag, radius, angle) one entry
 * older, then, while the frame is below ECM02_HIT_FRAME, sets the head (entry 0) to
 * visible and advances its radius and angle. Entries 1..20 are the older history.
 * The original's loop ended by clearing the entry before visible[0], the upper half of the
 * alpha word of the colour, which always holds 0 there. That store is left out.
 */
static void fnECM02_PR000(void *self, void *workArea) {
    ECM02Work *state = workArea;
    int i;

    (void)self;
    for (i = 19; i >= 0; i--) {
        state->visible[i + 1] = state->visible[i];
        state->radius[i + 1] = state->radius[i];
        state->angle[i + 1] = state->angle[i];
    }

    if (state->frame < ECM02_HIT_FRAME) {
        state->visible[0] = 1;
        state->radius[0] += 0.35f;
        state->angle[0] += 0.31415924f;
    }
}

/*
 * Draw callback: one additive strip per side along the trail. Hidden entries are skipped
 * and the colour fades over the last ten entries. The outer vertex of each pair has alpha
 * 32. The two vertices after a point outside the view close no triangle. While the head
 * advances, a picture between two logic frames draws it the part of its last step that the
 * picture reaches, from the entry before it, and the tail end the same part of the way from the
 * entry that the step cut off. The fade over the older half is by entry, so each entry fades from the
 * value of the entry before it to its own. The entries between are fixed points of the spiral.
 */
static void fnECM02_DP000(void *self, void *workArea) {
    ECM02Work *state = workArea;
    MGsVertex vertices[ECM02_TRAIL_DRAWN * 2];
    unsigned int colour[2][4];
    Vector4 point[2];
    Vector4 vertex[2];
    MEfGsPacket *packet;
    float width;
    float radius;
    float angle;
    float reached = x1_MEfShownReached();
    int advanced = x1_MEfStepFrame(state->frame) < ECM02_HIT_FRAME;
    int drawn;
    int side;
    int segment;

    (void)self;
    packet = &state->packet;
    x1_MGsGPInit(packet, 0, 0);
    x1_MGsSetAdditive(packet);

    /* Two strips, one per side: the outer point is offset by the side's width. */
    for (side = -1; side < 2; side += 2) {
        drawn = 0;
        for (segment = 0; segment < ECM02_TRAIL_DRAWN; segment++) {
            if (state->visible[segment] == 0) {
                continue;
            }
            memcpy(colour[0], state->color, sizeof(colour[0]));
            memcpy(colour[1], state->color, sizeof(colour[1]));
            colour[1][3] = 32;
            if (segment >= ECM02_FADE_START) {
                if (reached < 1.0f && segment < ECM02_TRAIL_DRAWN - 1) {
                    /* The entry before this one, the one that it was a logic frame ago, faded by one
                     * tenth less, except where the fade had not begun. */
                    unsigned int before0 = segment > ECM02_FADE_START ? state->color[3] * (21 - segment) / 10
                                                                      : state->color[3];
                    unsigned int before1 = segment > ECM02_FADE_START ? 32 * (21 - segment) / 10 : 32;

                    colour[0][3] = (unsigned int)x1_MEfShownBlend((float)before0,
                                                                  (float)(colour[0][3] * (20 - segment) / 10), reached);
                    colour[1][3] = (unsigned int)x1_MEfShownBlend((float)before1,
                                                                  (float)(colour[1][3] * (20 - segment) / 10), reached);
                } else {
                    colour[0][3] = colour[0][3] * (20 - segment) / 10;
                    colour[1][3] = colour[1][3] * (20 - segment) / 10;
                }
            }
            if (segment != 0 && segment != ECM02_TRAIL_DRAWN - 1) {
                width = (float)side * 0.15f;
            } else {
                width = 0.0f;
            }
            radius = state->radius[segment];
            angle = state->angle[segment];
            if (segment == 0 && advanced) {
                radius = x1_MEfShownBlend(state->radius[1], radius, reached);
                angle = x1_MEfShownBlend(state->angle[1], angle, reached);
            }
            if (segment == ECM02_TRAIL_DRAWN - 1 && state->visible[ECM02_TRAIL_DRAWN] != 0) {
                /* The entry after the last drawn one holds the point that was the tail end before the step. */
                radius = x1_MEfShownBlend(state->radius[ECM02_TRAIL_DRAWN], radius, reached);
                angle = x1_MEfShownBlend(state->angle[ECM02_TRAIL_DRAWN], angle, reached);
            }
            makeCoord(&point[0], radius, angle, state);
            makeCoord(&point[1], radius + width, angle, state);

            vertex[0] = zgs_vec_load(&point[0]);
            vertex[1] = zgs_vec_load(&point[1]);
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
    x1_MGsGPTerm(packet);
}

/*
 * Post callback: advances the frame counter, fires sefHitEffect at ECM02_HIT_FRAME
 * and destroys the effect from ECM02_LIFETIME on.
 */
static void fnECM02_PO000(void *self, void *workArea) {
    ECM02Work *state = workArea;

    state->frame++;
    if (state->frame == ECM02_HIT_FRAME) {
        x1_sefHitEffect();
    }
    if (state->frame >= ECM02_LIFETIME) {
        x1_MEfObjDestroy(self);
    }
}
