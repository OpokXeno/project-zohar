/*
 * OV01 original TU 23: 0x00a33f08..0x00a346c8 (5 functions)
 *
 * MSP00: a missile model that flies from a point of the source actor to a point on a circle
 * around the target in MSP00_FLIGHT_FRAMES frames, leaving a trail of small textured squares.
 */
#include "common.h"
#include "shared.h"
#include "m_ef_create.h"
#include "quadword.h"
#include "engine/zgs_vec.h"

#define MSP00_TRAIL_SLOTS 10
#define MSP00_TRAIL_POINTS 3
#define MSP00_FLIGHT_FRAMES 18
#define MSP00_HIT_FRAME 0x12
#define MSP00_LIFETIME 0x1C

/*
 * The work area of an MSP00 object. The request names the actor and point the missile
 * starts from (spawn_context2, command_flag), the offset from that point (position), the
 * target actor and its point (spawn_context1, command_type), the model and its texture set
 * (primary_image_data, secondary_image_data) and the two textures of the trail (image
 * pairs 0 and 1). The packet of the drawing pass is a local of that pass, which empties it first
 * and draws it last.
 */
typedef struct MSP00Work {
    MEfCreateParam request;
    int frame;
    Vector4 spawnPoint;
    Vector4 circumPoint;
    Vector4 position;
    Vector4 velocity;
    Vector4 previousPosition;
    Vector4 angles;
    short active[MSP00_TRAIL_SLOTS];
    Vector4 points[MSP00_TRAIL_SLOTS][MSP00_TRAIL_POINTS];
    float twist[MSP00_TRAIL_SLOTS][MSP00_TRAIL_POINTS];
} MSP00Work;

/* The work area with the last trail slot that the latest logic step shifted out, which the pictures
 * between two logic frames let fade away. */
typedef struct MSP00Shown {
    MSP00Work work;
    short goneActive;
    Vector4 gonePoints[MSP00_TRAIL_POINTS];
    float goneTwist[MSP00_TRAIL_POINTS];
} MSP00Shown;

_Static_assert(sizeof(MSP00Shown) <= MEF_OBJ_WORK_BYTES, "the MSP00 work fits an effect object");

static void fnMSP00_PR000(void *self, void *workArea);
static void fnMSP00_DM000(void *self, void *workArea);
static void fnMSP00_DP000(void *self, void *workArea);
static void fnMSP00_PO000(void *self, void *workArea);

/*
 * Initializes an MSP00 effect. The spawn point is the source actor's matrix applied to
 * the creation offset; the velocity points from it toward a point on a radius-1 circle
 * around the target actor, spread over MSP00_FLIGHT_FRAMES. Returns 1.
 */
int x1_MEfCreate_MSP00(MEfObjRecord *self) {
    MSP00Work *effect = (MSP00Work *)&self->work;
    MSP00Shown *shown = (MSP00Shown *)&self->work;
    Vector4 targetPoint;
    Matrix4 actorMatrix;

    effect->frame = 0;
    x1_MEfGetActorMatrix(&actorMatrix, effect->request.spawn_context2, effect->request.command_flag);
    x1_MMathApplyMatrix(&effect->spawnPoint, &actorMatrix, (const Vector4 *)effect->request.position);
    x1_MEfGetActorCoord(&targetPoint, effect->request.spawn_context1, effect->request.command_type);
    x1_MEfCalcCircumXZ(&effect->circumPoint, &targetPoint, 1.0f);
    QuadwordCopy(&effect->position, &effect->spawnPoint);
    QuadwordCopy(&effect->previousPosition, &effect->spawnPoint);
    x1_MMathSubVectorDivS(&effect->velocity, &effect->circumPoint, &effect->spawnPoint, (float)MSP00_FLIGHT_FRAMES);
    x1_MEfCalcAngle(&effect->angles, &effect->circumPoint, &effect->spawnPoint);
    memset(effect->active, 0, sizeof(effect->active));
    memset(effect->points, 0, sizeof(effect->points));
    memset(effect->twist, 0, sizeof(effect->twist));
    shown->goneActive = 0;

    self->head.exec1st[0] = fnMSP00_PR000;
    self->head.exec1st[1] = fnMSP00_DM000;
    self->head.exec2nd[0] = fnMSP00_DP000;
    self->head.exec2nd[1] = fnMSP00_PO000;
    return 1;
}

/*
 * Per-frame update. While the effect is in flight the head advances by its velocity and
 * spins about z; every frame the ten-slot trail history shifts down one slot, and while in
 * flight slot 0 is refilled with three points sprayed along the step just taken.
 */
static void fnMSP00_PR000(void *self, void *workArea) {
    MSP00Work *effect = workArea;
    MSP00Shown *shown = workArea;
    Vector4 spray;
    Matrix4 matrix;
    int slot;
    int point;

    (void)self;
    if (effect->frame < MSP00_FLIGHT_FRAMES) {
        QuadwordCopy(&effect->previousPosition, &effect->position);
        /* position.xyz += velocity.xyz, leaving position.w alone. */
        effect->position = zgs_vec_add_xyz(effect->position, effect->velocity);
        effect->angles.z += 0.5235988f;
    }

    /* The slot that the shift drops is kept for the pictures between this logic frame and the next. */
    shown->goneActive = effect->active[MSP00_TRAIL_SLOTS - 1];
    for (point = 0; point < MSP00_TRAIL_POINTS; point++) {
        shown->gonePoints[point] = effect->points[MSP00_TRAIL_SLOTS - 1][point];
        shown->goneTwist[point] = effect->twist[MSP00_TRAIL_SLOTS - 1][point];
    }

    /* Shift the trail history down one slot, copying each slot's points and twist. */
    for (slot = MSP00_TRAIL_SLOTS - 2; slot >= 0; slot--) {
        effect->active[slot + 1] = effect->active[slot];
        for (point = 0; point < MSP00_TRAIL_POINTS; point++) {
            QuadwordCopy(&effect->points[slot + 1][point], &effect->points[slot][point]);
            effect->twist[slot + 1][point] = effect->twist[slot][point];
        }
    }

    effect->active[0] = 0;
    for (point = 0; point < MSP00_TRAIL_POINTS; point++)
        effect->points[0][point] = zgs_vec_origin();

    if (effect->frame < MSP00_FLIGHT_FRAMES) {
        effect->active[0] = 1;
        for (point = 0; point < MSP00_TRAIL_POINTS; point++) {
            x1_MMathVectorInterpolation(&spray, &effect->position, &effect->previousPosition, (float)point / 3.0f);
            x1_MMathRotateMatrixYX(&matrix, 0, &effect->angles);
            /* matrix[3] = the interpolated point with w = 1. */
            zgs_vec_set_row(matrix, 3, zgs_vec_with_w(spray, 1.0f));

            /* A small random spray around the interpolated trail point. */
            spray = zgs_vec_origin();
            spray.x = x1_MMathMakeRandom() * 0.06f - 0.03f;
            spray.y = x1_MMathMakeRandom() * 0.06f - 0.03f;
            x1_MMathApplyMatrix(&effect->points[0][point], &matrix, &spray);
            effect->twist[0][point] = x1_MMathMakeRandom2PI();
        }
    }
}

/*
 * Draws the model while the effect is in flight: oriented by its angles, scaled by a
 * fixed vector and placed at its position. A picture between two logic frames shows the
 * head and its spin the part of the step that it reaches.
 */
static void fnMSP00_DM000(void *self, void *workArea) {
    static const Vector4 scale = {0.04f, 0.04f, 0.2f, 1.0f};
    MSP00Work *work = workArea;
    Matrix4 matrix;
    Vector4 angles;
    Vector4 place;
    float reached = x1_MEfShownReached();

    (void)self;
    if (x1_MEfStepFrame(work->frame) < MSP00_FLIGHT_FRAMES) {
        angles = work->angles;
        angles.z = x1_MEfShownBlend(angles.z - 0.5235988f, angles.z, reached);
        x1_MEfShownPoint(&place, &work->previousPosition, &work->position, reached);
        x1_MMathRotateMatrixYXZ(&matrix, 0, &angles);
        x1_MMathScaleMatrix(&matrix, &matrix, &scale);
        zgs_vec_set_row(matrix, 3, zgs_vec_with_w(place, 1.0f));
        x1_MEfDrawModel(&matrix, (NmlModel *)work->request.primary_image_data,
                        (const char *)work->request.secondary_image_data);
    }
}

/* The color of each trail slot (red, green, blue, alpha) and the half size of its squares. */
static const unsigned int coltbl_1_00A51390[10][4] = {
    {0x80, 0x80, 0x80, 0x20}, {0x80, 0x80, 0x80, 0x28}, {0x80, 0x80, 0x80, 0x28}, {0x80, 0x80, 0x80, 0x28},
    {0x80, 0x80, 0x80, 0x28}, {0x80, 0x80, 0x80, 0x24}, {0x80, 0x80, 0x80, 0x20}, {0x80, 0x80, 0x80, 0x18},
    {0x80, 0x80, 0x80, 0x10}, {0x80, 0x80, 0x80, 0x08}};

static const float sztbl_2_00A51430[10] = {
    0.10000000149011612f, 0.12999999523162842f, 0.15999999642372131f, 0.18000000715255737f, 0.20000000298023224f,
    0.2199999988079071f,  0.23999999463558197f, 0.25999999046325684f, 0.2800000011920929f,  0.25f};

/*
 * Draws the trail: one textured square per point of every active slot, additively blended.
 * The two textures alternate between neighbouring points and slots. A square with a corner
 * outside the view is not drawn. The slot that the last logic step dropped fades out over the
 * picture of the logic frame.
 */
static void fnMSP00_DP000(void *self, void *workArea) {
    MSP00Work *effect = workArea;
    MSP00Shown *shown = workArea;
    MEfGsPacket drawPacket = {0};
    MEfGsPacket *pk = &drawPacket;
    ZrImage *textures[2];
    Vector4 verts[4];
    Vector4 point;
    unsigned int color[4];
    float reached = x1_MEfShownReached();
    int i;
    int j;

    (void)self;
    textures[0] = x1_MEfCreateImage(&effect->request, 0);
    textures[1] = x1_MEfCreateImage(&effect->request, 1);
    x1_MGsGPInit(pk, 0, 0);
    x1_MGsSetAdditive(pk);
    for (i = 0; i < MSP00_TRAIL_SLOTS; i++) {
        if (effect->active[i] != 0) {
            x1_MEfShownTrailColor(color, coltbl_1_00A51390, i, reached);
            for (j = 0; j < MSP00_TRAIL_POINTS; j++) {
                point = effect->points[i][j];
                if (i == 0) {
                    x1_MEfShownSlide(&point, &effect->points[0][j], &effect->previousPosition, &effect->position,
                                     reached);
                }
                x1_MEfMake4Vertex2(verts, &point, x1_MEfShownTrailSize(sztbl_2_00A51430, i, reached),
                                   effect->twist[i][j]);
                x1_MGsPutTexturedQuad(pk, textures[(j ^ i) & 1], color, verts);
            }
        }
    }
    if (reached < 1.0f && shown->goneActive != 0) {
        x1_MEfShownTailColor(color, coltbl_1_00A51390, MSP00_TRAIL_SLOTS - 1, reached);
        for (j = 0; j < MSP00_TRAIL_POINTS; j++) {
            x1_MEfMake4Vertex2(verts, &shown->gonePoints[j], sztbl_2_00A51430[MSP00_TRAIL_SLOTS - 1],
                               shown->goneTwist[j]);
            x1_MGsPutTexturedQuad(pk, textures[(j ^ (MSP00_TRAIL_SLOTS - 1)) & 1], color, verts);
        }
    }
    x1_MGsGPTerm(pk);
}

/*
 * Advances the frame counter once per call, fires sefHitEffect at MSP00_HIT_FRAME and
 * expires through MEfObjDestroy at MSP00_LIFETIME.
 */
static void fnMSP00_PO000(void *self, void *workArea) {
    MSP00Work *effect = workArea;

    effect->frame++;
    if (effect->frame == MSP00_HIT_FRAME) {
        x1_sefHitEffect();
    }
    if (effect->frame >= MSP00_LIFETIME) {
        x1_MEfObjDestroy(self);
    }
}
