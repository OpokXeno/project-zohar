/*
 * OV01 original TU 28: 0x00a360e0..0x00a36be8 (6 functions)
 *
 * MSP02: a missile model that swings randomly as it homes in on a point on a circle around
 * the target for MSP02_FLIGHT_FRAMES frames, leaving a trail of cloud squares.
 */
#include "common.h"
#include "shared.h"
#include "m_ef_create.h"
#include "quadword.h"
#include "engine/zgs_vec.h"

#include <math.h>

#define MSP02_TRAIL_SLOTS 10
#define MSP02_TRAIL_POINTS 2
#define MSP02_FLIGHT_FRAMES 20
#define MSP02_HIT_FRAME 0x14
#define MSP02_LIFETIME 0x1E

/*
 * The work area of an MSP02 object. The request names the actor and point the missile
 * starts from (spawn_context2, command_flag), the offset from that point (position), the
 * target actor and its point (spawn_context1, command_type) and the model and its texture
 * set (primary_image_data, secondary_image_data).
 *
 *   frame               cleared at creation, advanced by the post callback
 *   spawnPoint          the start point, the actor matrix applied to the offset
 *   circumPoint         the point the initial velocity is aimed at
 *   target              the missile's place, which homes in on the swinging emitter
 *   turn                the heading of target, turned a bounded step each frame
 *   previousTurn        turn before the last step, for the pictures between two logic frames
 *   spread, angle       the swing of the emitter, redrawn every seventh frame
 *   cloudTexture        the de_cld01 and de_cld02 cloud pictures
 *   active, points, twist
 *                       the trail: ten slots, each with two points and their roll angles.
 *                       Every frame the history moves one slot down and slot 0 is refilled.
 */
typedef struct MSP02Work {
    MEfCreateParam request;
    int frame;
    Vector4 spawnPoint;
    Vector4 circumPoint;
    Vector4 position;
    Vector4 previousPosition;
    Vector4 velocity;
    Vector4 rotation;
    Vector4 target;
    Vector4 previousTarget;
    Vector4 turn;
    Vector4 previousTurn;
    float spread;
    float angle;
    MEfGsPacket drawPacket;
    ZrImage *cloudTexture[2];
    unsigned short active[MSP02_TRAIL_SLOTS];
    Vector4 points[MSP02_TRAIL_SLOTS][MSP02_TRAIL_POINTS];
    float twist[MSP02_TRAIL_SLOTS][MSP02_TRAIL_POINTS];
} MSP02Work;

/* The work area with the last trail slot that the latest logic step shifted out, which the pictures
 * between two logic frames let fade away. */
typedef struct MSP02Shown {
    MSP02Work work;
    unsigned short goneActive;
    Vector4 gonePoints[MSP02_TRAIL_POINTS];
    float goneTwist[MSP02_TRAIL_POINTS];
} MSP02Shown;

_Static_assert(sizeof(MSP02Shown) <= MEF_OBJ_WORK_BYTES, "the MSP02 work fits an effect object");

const char x1_efMsp02DeCld01Text[16] = "de_cld01";

const char x1_efMsp02DeCld02Text[16] = "de_cld02";

static float adjAngle(float first, float second, float bound);
static void fnMSP02_PR000(void *self, void *workArea);
static void fnMSP02_DM000(void *self, void *workArea);
static void fnMSP02_DP000(void *self, void *workArea);
static void fnMSP02_PO000(void *self, void *workArea);

/*
 * Initializes an MSP02 effect: places it at its spawn point, aims its velocity at the
 * circum point, loads the two cloud textures and installs the four callbacks. Returns 1.
 */
int x1_MEfCreate_MSP02(MEfObjRecord *self) {
    MSP02Work *effect = (MSP02Work *)&self->work;
    MSP02Shown *shown = (MSP02Shown *)&self->work;
    SvImageParameter parameter;
    Vector4 targetPoint;
    Matrix4 actorMatrix;

    effect->frame = 0;
    x1_MEfGetActorMatrix(&actorMatrix, effect->request.spawn_context2, effect->request.command_flag);
    x1_MMathApplyMatrix(&effect->spawnPoint, &actorMatrix, (const Vector4 *)effect->request.position);
    x1_MEfGetActorCoord(&targetPoint, effect->request.spawn_context1, effect->request.command_type);
    x1_MEfCalcCircumXZ(&effect->circumPoint, &targetPoint, 1.0f);
    QuadwordCopy(&effect->position, &effect->spawnPoint);
    QuadwordCopy(&effect->previousPosition, &effect->spawnPoint);
    x1_MMathSubVectorDivS(&effect->velocity, &effect->circumPoint, &effect->spawnPoint, (float)MSP02_FLIGHT_FRAMES);
    x1_MMathCalcAngle(&effect->rotation, 0, &effect->velocity);
    QuadwordCopy(&effect->target, &effect->spawnPoint);
    QuadwordCopy(&effect->previousTarget, &effect->spawnPoint);
    x1_MMathCalcAngle(&effect->turn, 0, &effect->velocity);
    QuadwordCopy(&effect->previousTurn, &effect->turn);
    effect->spread = 0.2f;
    effect->angle = x1_MMathMakeRandom2PI();
    x1_MGsGPInit(&effect->drawPacket, 0, 0);
    x1_svGetPrmFromName(x1_efMsp02DeCld01Text, &parameter);
    effect->cloudTexture[0] = parameter.image;
    x1_svGetPrmFromName(x1_efMsp02DeCld02Text, &parameter);
    effect->cloudTexture[1] = parameter.image;
    memset(effect->active, 0, sizeof(effect->active));
    memset(effect->points, 0, sizeof(effect->points));
    memset(effect->twist, 0, sizeof(effect->twist));
    shown->goneActive = 0;

    self->head.exec1st[0] = fnMSP02_PR000;
    self->head.exec1st[1] = fnMSP02_DM000;
    self->head.exec2nd[0] = fnMSP02_DP000;
    self->head.exec2nd[1] = fnMSP02_PO000;
    return 1;
}

/*
 * Per-frame update: while the effect is younger than twenty frames it steers a randomly
 * swinging emitter toward its target, then it shifts the ten-slot trail history down by
 * one slot and refills slot 0.
 */
static void fnMSP02_PR000(void *self, void *workArea) {
    MSP02Work *effect = workArea;
    MSP02Shown *shown = workArea;
    Vector4 work;
    Matrix4 matrix;
    Vector4 tip;
    Vector4 aim;
    Vector4 lead;
    float turn;
    int trail;
    int point;

    (void)self;
    if (effect->frame < MSP02_FLIGHT_FRAMES) {
        QuadwordCopy(&effect->previousPosition, &effect->position);
        /* position.xyz += velocity.xyz, leaving position.w alone. */
        effect->position = zgs_vec_add_xyz(effect->position, effect->velocity);
        QuadwordCopy(&effect->previousTarget, &effect->target);
        QuadwordCopy(&effect->previousTurn, &effect->turn);

        /* Every seventh frame the emitter picks a new swing. */
        if (effect->frame % 7 == 0) {
            if (effect->frame >= 13) {
                effect->spread = 0.1f;
                effect->angle += 3.14159274f;
            } else {
                effect->spread = x1_MMathMakeRandom() * 0.3f + 0.6f;
                effect->angle += x1_MMathMakeRandom() * 1.3962634f + 2.4434609f;
            }
        }

        x1_MMathRotateMatrixYX(&matrix, 0, &effect->rotation);
        /* matrix[3] = position with w = 1. */
        zgs_vec_set_row(matrix, 3, zgs_vec_with_w(effect->position, 1.0f));

        /* The swing offset in the rotated frame: cosine into x and sine into y, both scaled
         * by the spread. */
        work = zgs_vec_origin();
        {
            float cosine;
            float sine;

            cosine = zgs_vec_cos(effect->angle);
            work.x = cosine * effect->spread;
            sine = zgs_vec_sin(effect->angle);
            work.y = sine * effect->spread;
        }

        /* The swung emitter tip, and the same point pushed one unit forward. */
        x1_MMathApplyMatrix(&tip, &matrix, &work);
        work.z = 1.0f;
        x1_MMathApplyMatrix(&work, &matrix, &work);

        /* Turn toward the target, bounded to six degrees of yaw and five of pitch per
         * frame. */
        x1_MMathCalcAngle(&aim, &effect->target, &work);
        work.x = adjAngle(effect->turn.x, aim.x, 0.10471976f);
        work.y = adjAngle(effect->turn.y, aim.y, 0.08726646f);
        effect->turn.x = work.x;
        effect->turn.y = work.y;

        /* lead = (0, 0, 0, 1), work = tip - target (xyz). */
        lead = zgs_vec_origin();
        work = zgs_vec_sub_xyz(tip, effect->target);

        /* How far the target has to travel sideways to reach the new heading: the distance
         * left to cover, times the tangent of the angle still to be turned through on that
         * axis. */
        turn = x1_MMathCalcRotNear(effect->rotation.x, effect->turn.x);
        lead.y = x1_MMathCalcLengthYZ(&work) * tanf(turn);
        turn = x1_MMathCalcRotNear(effect->rotation.y, effect->turn.y);
        lead.x = x1_MMathCalcLengthXZ(&work) * tanf(turn);

        /* work = target + velocity (xyz), which becomes the translation the lead offset is
         * rotated about. */
        work = zgs_vec_add_xyz(effect->target, effect->velocity);
        zgs_vec_set_row(matrix, 3, zgs_vec_with_w(work, 1.0f));
        x1_MMathApplyMatrix(&effect->target, &matrix, &lead);
    }

    /* The slot that the shift drops is kept for the pictures between this logic frame and the next. */
    shown->goneActive = effect->active[MSP02_TRAIL_SLOTS - 1];
    for (point = 0; point < MSP02_TRAIL_POINTS; point++) {
        shown->gonePoints[point] = effect->points[MSP02_TRAIL_SLOTS - 1][point];
        shown->goneTwist[point] = effect->twist[MSP02_TRAIL_SLOTS - 1][point];
    }

    /* Shift the trail history down one slot, from the second-to-last slot to slot 0. */
    for (trail = MSP02_TRAIL_SLOTS - 2; trail >= 0; trail--) {
        effect->active[trail + 1] = effect->active[trail];
        for (point = 0; point < MSP02_TRAIL_POINTS; point++) {
            QuadwordCopy(&effect->points[trail + 1][point], &effect->points[trail][point]);
            effect->twist[trail + 1][point] = effect->twist[trail][point];
        }
    }

    /* Clear the head slot. It is refilled below while the effect is young. */
    effect->active[0] = 0;
    for (point = 0; point < MSP02_TRAIL_POINTS; point++)
        effect->points[0][point] = zgs_vec_origin();

    if (effect->frame < MSP02_FLIGHT_FRAMES) {
        effect->active[0] = 1;
        for (point = 0; point < MSP02_TRAIL_POINTS; point++) {
            x1_MMathVectorInterpolation(&work, &effect->target, &effect->previousTarget, (float)point * 0.5f);
            x1_MMathRotateMatrixYX(&matrix, 0, &effect->rotation);
            zgs_vec_set_row(matrix, 3, zgs_vec_with_w(work, 1.0f));

            /* A small random spray around the interpolated trail point. */
            work = zgs_vec_origin();
            work.x = x1_MMathMakeRandom() * 0.06f - 0.03f;
            work.y = x1_MMathMakeRandom() * 0.06f - 0.03f;
            x1_MMathApplyMatrix(&effect->points[0][point], &matrix, &work);
            effect->twist[0][point] = x1_MMathMakeRandom2PI();
        }
    }
}

/* Draws the model with the trail turn as orientation, scaled, while the effect is young. A
 * picture between two logic frames shows the missile and its turn the part of the step that it
 * reaches. */
static void fnMSP02_DM000(void *self, void *workArea) {
    static const Vector4 scale = {0.05f, 0.05f, 0.22f, 1.0f};
    MSP02Work *effect = workArea;
    Vector4 angles;
    Vector4 place;
    Matrix4 matrix;
    float reached = x1_MEfShownReached();

    (void)self;
    if (x1_MEfStepFrame(effect->frame) < MSP02_FLIGHT_FRAMES) {
        /* The draw orientation is the trail turn with a half-turn on Y. */
        QuadwordCopy(&angles, &effect->turn);
        angles.x = x1_MEfShownBlend(effect->previousTurn.x, angles.x, reached);
        angles.y = x1_MEfShownBlend(effect->previousTurn.y, angles.y, reached);
        angles.y += 3.14159274f;
        x1_MEfShownPoint(&place, &effect->previousTarget, &effect->target, reached);

        x1_MMathRotateMatrixYX(&matrix, 0, &angles);
        x1_MMathScaleMatrix(&matrix, &matrix, &scale);
        zgs_vec_set_row(matrix, 3, zgs_vec_with_w(place, 1.0f));

        x1_MEfDrawModel(&matrix, (NmlModel *)effect->request.primary_image_data,
                        (const char *)effect->request.secondary_image_data);
    }
}

/* The color of each trail slot (red, green, blue, alpha) and the half size of its squares. */
static const unsigned int coltbl_1_00A516B0[10][4] = {
    {0x80, 0x80, 0x80, 0x28}, {0x80, 0x80, 0x80, 0x30}, {0x80, 0x80, 0x80, 0x30}, {0x80, 0x80, 0x80, 0x30},
    {0x80, 0x80, 0x80, 0x30}, {0x80, 0x80, 0x80, 0x28}, {0x80, 0x80, 0x80, 0x28}, {0x80, 0x80, 0x80, 0x20},
    {0x80, 0x80, 0x80, 0x18}, {0x80, 0x80, 0x80, 0x10}};

static const float sztbl_2_00A51750[10] = {
    0.11999999731779099f, 0.15000000596046448f, 0.18000000715255737f, 0.20000000298023224f, 0.2199999988079071f,
    0.23999999463558197f, 0.25999999046325684f, 0.2800000011920929f,  0.30000001192092896f, 0.27000001072883606f};

/*
 * Draws the trail: one cloud square per point of every active slot, additively blended.
 * The six newest slots use the first cloud picture, the older ones the second. A square
 * with a corner outside the view is not drawn. The slot that the last logic step dropped fades
 * out over the picture of the logic frame.
 */
static void fnMSP02_DP000(void *self, void *workArea) {
    MSP02Work *effect = workArea;
    MSP02Shown *shown = workArea;
    MEfGsPacket *pk = &effect->drawPacket;
    Vector4 verts[4];
    ZrImage *texture;
    Vector4 point;
    unsigned int color[4];
    float reached = x1_MEfShownReached();
    int i;
    int j;

    (void)self;
    x1_MGsGPInit(pk, 0, 0);
    x1_MGsSetAdditive(pk);
    for (i = 0; i < MSP02_TRAIL_SLOTS; i++) {
        if (effect->active[i] != 0) {
            texture = effect->cloudTexture[i < 6 ? 0 : 1];
            x1_MEfShownTrailColor(color, coltbl_1_00A516B0, i, reached);
            for (j = 0; j < MSP02_TRAIL_POINTS; j++) {
                point = effect->points[i][j];
                if (i == 0) {
                    x1_MEfShownSlide(&point, &effect->points[0][j], &effect->previousTarget, &effect->target, reached);
                }
                x1_MEfMake4Vertex2(verts, &point, x1_MEfShownTrailSize(sztbl_2_00A51750, i, reached),
                                   effect->twist[i][j]);
                x1_MGsPutTexturedQuad(pk, texture, color, verts);
            }
        }
    }
    if (reached < 1.0f && shown->goneActive != 0) {
        x1_MEfShownTailColor(color, coltbl_1_00A516B0, MSP02_TRAIL_SLOTS - 1, reached);
        for (j = 0; j < MSP02_TRAIL_POINTS; j++) {
            x1_MEfMake4Vertex2(verts, &shown->gonePoints[j], sztbl_2_00A51750[MSP02_TRAIL_SLOTS - 1],
                               shown->goneTwist[j]);
            x1_MGsPutTexturedQuad(pk, effect->cloudTexture[1], color, verts);
        }
    }
    x1_MGsGPTerm(pk);
}

/* Advances the frame counter, fires the hit effect at its frame and destroys the object at
 * its lifetime. */
static void fnMSP02_PO000(void *self, void *workArea) {
    MSP02Work *effect = workArea;

    effect->frame++;
    if (effect->frame == MSP02_HIT_FRAME) {
        x1_sefHitEffect();
    }
    if (effect->frame >= MSP02_LIFETIME) {
        x1_MEfObjDestroy(self);
    }
}

/* Returns first plus the step toward second, limited to plus or minus bound. */
static float adjAngle(float first, float second, float bound) {
    float value = x1_MMathCalcRotNear(first, second);
    float negative = -bound;

    if (value < negative)
        value = negative;
    if (bound < value)
        value = bound;
    return first + value;
}
