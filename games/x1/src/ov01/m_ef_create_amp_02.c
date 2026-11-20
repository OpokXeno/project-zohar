/*
 * OV01 original TU 27: 0x00a358a8..0x00a360e0 (5 functions)
 *
 * AMP02: a missile model lobbed from a point of the source actor in an arc onto a point on
 * a circle around the target in AMP02_FLIGHT_FRAMES frames, leaving a trail of cloud
 * squares.
 */
#include "common.h"
#include "shared.h"
#include "m_ef_create.h"
#include "quadword.h"
#include "engine/zgs_vec.h"

#include <math.h>

#define AMP02_FLIGHT_FRAMES 30
#define AMP02_TRAIL_SLOTS 10
#define AMP02_TRAIL_POINTS 1
/* DM000 stops drawing at the hit frame of fnAMP02_PO000. */
#define AMP02_DRAW_FRAME 30
#define AMP02_HIT_FRAME 30
#define AMP02_LIFETIME 40

/*
 * The work area of an AMP02 object. The request names the actor and point the missile
 * starts from (spawn_context2, command_flag), the offset from that point (position), the
 * target actor and its point (spawn_context1, command_type) and the model and its texture
 * set (primary_image_data, secondary_image_data).
 *
 * facing.x is the pitch of the flight, which starts at 45 degrees up and falls by pitchStep
 * each frame, and facing.y its heading.
 */
typedef struct Amp02Work {
    MEfCreateParam request;
    int frame;
    Vector4 spawn_position;
    Vector4 circumference_position;
    Vector4 position;
    Vector4 velocity;
    Vector4 previous_position;
    Vector4 facing;
    float pitchStep;
    MEfGsPacket packet;
    ZrImage *cloudTexture[2];
    unsigned short active[AMP02_TRAIL_SLOTS];
    Vector4 points[AMP02_TRAIL_SLOTS][AMP02_TRAIL_POINTS];
    float twist[AMP02_TRAIL_SLOTS][AMP02_TRAIL_POINTS];
} Amp02Work;

/* The work area with the heading of the step before the last one, and the last trail slot that the
 * latest logic step shifted out. The pictures between two logic frames turn the model from the one
 * heading to the other and let the dropped slot fade away. */
typedef struct Amp02Shown {
    Amp02Work work;
    int hasPrevious;
    Vector4 previousAngles;
    unsigned short goneActive;
    Vector4 gonePoints[AMP02_TRAIL_POINTS];
    float goneTwist[AMP02_TRAIL_POINTS];
} Amp02Shown;

_Static_assert(sizeof(Amp02Shown) <= MEF_OBJ_WORK_BYTES, "the AMP02 work fits an effect object");

const char x1_efAmp02DeCld01Text[16] = "de_cld01";
const char x1_efAmp02DeCld02Text[16] = "de_cld02";

static void fnAMP02_PR000(void *self, void *workArea);
static void fnAMP02_DP000(void *self, void *workArea);
static void fnAMP02_DM000(void *self, void *workArea);
static void fnAMP02_PO000(void *self, void *workArea);

/* Starts the flight from the source actor's matrix, sets the facing and the trail, and
 * installs the callbacks. */
int x1_MEfCreate_AMP02(MEfObjRecord *self) {
    Amp02Work *work = (Amp02Work *)&self->work;
    Amp02Shown *shown = (Amp02Shown *)&self->work;
    SvImageParameter parameter;
    Vector4 actor_coordinate[1];
    Matrix4 actor_matrix;

    work->frame = 0;
    x1_MEfGetActorMatrix(&actor_matrix, work->request.spawn_context2, work->request.command_flag);
    x1_MMathApplyMatrix(&work->spawn_position, &actor_matrix, (const Vector4 *)work->request.position);
    x1_MEfGetActorCoord(actor_coordinate, work->request.spawn_context1, work->request.command_type);
    x1_MEfCalcCircumXZ(&work->circumference_position, actor_coordinate, 1.0f);
    QuadwordCopy(&work->position, &work->spawn_position);
    QuadwordCopy(&work->previous_position, &work->spawn_position);
    x1_MMathSubVectorDivS(&work->velocity, &work->circumference_position, &work->spawn_position,
                          (float)AMP02_FLIGHT_FRAMES);

    x1_MEfGetActorMatrix(&actor_matrix, work->request.spawn_context2, work->request.command_flag);
    x1_MEfCalcAngleMatrix(&work->facing, &actor_matrix);
    work->facing.x = 0.7853982f;
    work->facing.y = x1_MMathCalcDir(&work->spawn_position, &work->circumference_position);
    work->pitchStep = -work->facing.x * 0.06666667f;

    x1_MGsGPInit(&work->packet, 0, 0);
    x1_svGetPrmFromName(x1_efAmp02DeCld01Text, &parameter);
    work->cloudTexture[0] = parameter.image;
    x1_svGetPrmFromName(x1_efAmp02DeCld02Text, &parameter);
    work->cloudTexture[1] = parameter.image;
    memset(work->active, 0, sizeof(work->active));
    memset(work->points, 0, sizeof(work->points));
    memset(work->twist, 0, sizeof(work->twist));
    shown->hasPrevious = 0;
    shown->goneActive = 0;

    self->head.exec1st[0] = fnAMP02_PR000;
    self->head.exec1st[1] = fnAMP02_DM000;
    self->head.exec2nd[0] = fnAMP02_DP000;
    self->head.exec2nd[1] = fnAMP02_PO000;
    return 1;
}

/*
 * Advances the flight: moves the head position along the velocity and up by the tangent of
 * the pitch, lowers the pitch each frame, and shifts the ten-slot trail of points and their
 * twist values.
 */
static void fnAMP02_PR000(void *self, void *workArea) {
    Amp02Work *work = workArea;
    Amp02Shown *shown = workArea;
    Vector4 angles;
    Vector4 spray;
    Matrix4 matrix;
    int slot;
    int point;

    (void)self;
    if (work->frame < AMP02_FLIGHT_FRAMES) {
        /* The heading of the step that was the last one until now. The first step has none. */
        shown->hasPrevious = work->frame > 0;
        if (shown->hasPrevious) {
            x1_MEfCalcAngle(&shown->previousAngles, &work->position, &work->previous_position);
        }
        QuadwordCopyT0(&work->previous_position, &work->position);
        work->position = zgs_vec_add_xyz(work->position, work->velocity);
        work->position.y += x1_MMathCalcLengthXZ(&work->velocity) * tanf(work->facing.x);
        work->facing.x += work->pitchStep;
    }

    /* The slot that the shift drops is kept for the pictures between this logic frame and the next. */
    shown->goneActive = work->active[AMP02_TRAIL_SLOTS - 1];
    for (point = 0; point < AMP02_TRAIL_POINTS; point++) {
        shown->gonePoints[point] = work->points[AMP02_TRAIL_SLOTS - 1][point];
        shown->goneTwist[point] = work->twist[AMP02_TRAIL_SLOTS - 1][point];
    }
    for (slot = AMP02_TRAIL_SLOTS - 2; slot >= 0; slot--) {
        work->active[slot + 1] = work->active[slot];
        for (point = 0; point < AMP02_TRAIL_POINTS; point++) {
            QuadwordCopyT0(&work->points[slot + 1][point], &work->points[slot][point]);
            work->twist[slot + 1][point] = work->twist[slot][point];
        }
    }

    work->active[0] = 0;
    for (point = 0; point < AMP02_TRAIL_POINTS; point++)
        work->points[0][point] = zgs_vec_origin();

    if (work->frame < AMP02_FLIGHT_FRAMES) {
        x1_MEfCalcAngle(&angles, &work->previous_position, &work->position);
        work->active[0] = 1;
        for (point = 0; point < AMP02_TRAIL_POINTS; point++) {
            x1_MMathVectorInterpolation(&spray, &work->position, &work->previous_position, (float)point);
            x1_MMathRotateMatrixYX(&matrix, 0, &work->facing);
            zgs_vec_set_row(matrix, 3, zgs_vec_with_w(spray, 1.0f));
            spray = zgs_vec_origin();
            spray.x = x1_MMathMakeRandom() * 0.06f - 0.03f;
            spray.y = x1_MMathMakeRandom() * 0.06f - 0.03f;
            x1_MMathApplyMatrix(&work->points[0][point], &matrix, &spray);
            work->twist[0][point] = x1_MMathMakeRandom2PI();
        }
    }
}

/*
 * Draws the model while it is still before the hit frame: a matrix at the position aimed at
 * the previous position, scaled, then the model. The flight bends a little more each step, so a
 * picture between two logic frames turns the model from the heading of the step before to that of
 * the last one.
 */
static void fnAMP02_DM000(void *self, void *workArea) {
    static const Vector4 scale = {0.08f, 0.08f, 0.25f, 1.0f};
    Amp02Work *work = workArea;
    Amp02Shown *shown = workArea;
    Vector4 angles;
    Vector4 place;
    Matrix4 matrix;
    float reached = x1_MEfShownReached();

    (void)self;
    if (x1_MEfStepFrame(work->frame) < AMP02_DRAW_FRAME) {
        x1_MEfCalcAngle(&angles, &work->position, &work->previous_position);
        if (reached < 1.0f && shown->hasPrevious) {
            angles.x = shown->previousAngles.x +
                       x1_MMathCalcRotNear(shown->previousAngles.x, angles.x) * reached;
            angles.y = shown->previousAngles.y +
                       x1_MMathCalcRotNear(shown->previousAngles.y, angles.y) * reached;
        }
        x1_MMathRotateMatrixYX(&matrix, 0, &angles);
        x1_MMathScaleMatrix(&matrix, &matrix, &scale);
        /* The place is the part of the step that the picture reaches. */
        x1_MEfShownPoint(&place, &work->previous_position, &work->position, reached);
        zgs_vec_set_row(matrix, 3, zgs_vec_with_w(place, 1.0f));
        x1_MEfDrawModel(&matrix, (NmlModel *)work->request.primary_image_data,
                        (const char *)work->request.secondary_image_data);
    }
}

/* The color of each trail slot (red, green, blue, alpha) and the half size of its squares. */
static const unsigned int coltbl_1_00A515B0[10][4] = {
    {0x80, 0x80, 0x80, 0x28}, {0x80, 0x80, 0x80, 0x30}, {0x80, 0x80, 0x80, 0x30}, {0x80, 0x80, 0x80, 0x30},
    {0x80, 0x80, 0x80, 0x30}, {0x80, 0x80, 0x80, 0x28}, {0x80, 0x80, 0x80, 0x28}, {0x80, 0x80, 0x80, 0x20},
    {0x80, 0x80, 0x80, 0x18}, {0x80, 0x80, 0x80, 0x10}};

static const float sztbl_2_00A51650[10] = {
    0.15000000596046448f, 0.20000000298023224f, 0.23999999463558197f, 0.27000001072883606f, 0.30000001192092896f,
    0.31999999284744263f, 0.34000000357627869f, 0.36000001430511475f, 0.34999999403953552f, 0.31999999284744263f};

/*
 * Draws the trail: one cloud square for each active slot, additively blended. The six
 * newest slots use the first cloud picture, the older ones the second. A square with a
 * corner outside the view is not drawn. The slot that the last logic step dropped fades out over
 * the picture of the logic frame.
 */
static void fnAMP02_DP000(void *self, void *workArea) {
    Amp02Work *work = workArea;
    Amp02Shown *shown = workArea;
    MEfGsPacket *pk = &work->packet;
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
    for (i = 0; i < AMP02_TRAIL_SLOTS; i++) {
        if (work->active[i] != 0) {
            texture = work->cloudTexture[i < 6 ? 0 : 1];
            x1_MEfShownTrailColor(color, coltbl_1_00A515B0, i, reached);
            for (j = 0; j < AMP02_TRAIL_POINTS; j++) {
                point = work->points[i][j];
                if (i == 0) {
                    x1_MEfShownSlide(&point, &work->points[0][j], &work->previous_position, &work->position, reached);
                }
                x1_MEfMake4Vertex2(verts, &point, x1_MEfShownTrailSize(sztbl_2_00A51650, i, reached),
                                   work->twist[i][j]);
                x1_MGsPutTexturedQuad(pk, texture, color, verts);
            }
        }
    }
    if (reached < 1.0f && shown->goneActive != 0) {
        x1_MEfShownTailColor(color, coltbl_1_00A515B0, AMP02_TRAIL_SLOTS - 1, reached);
        for (j = 0; j < AMP02_TRAIL_POINTS; j++) {
            x1_MEfMake4Vertex2(verts, &shown->gonePoints[j], sztbl_2_00A51650[AMP02_TRAIL_SLOTS - 1],
                               shown->goneTwist[j]);
            x1_MGsPutTexturedQuad(pk, work->cloudTexture[1], color, verts);
        }
    }
    x1_MGsGPTerm(pk);
}

/* Advances the frame counter once per call. It fires sefHitEffect at AMP02_HIT_FRAME and
 * calls MEfObjDestroy at AMP02_LIFETIME. */
static void fnAMP02_PO000(void *self, void *workArea) {
    Amp02Work *work = workArea;

    work->frame++;
    if (work->frame == AMP02_HIT_FRAME) {
        x1_sefHitEffect();
    }
    if (work->frame >= AMP02_LIFETIME) {
        x1_MEfObjDestroy(self);
    }
}
