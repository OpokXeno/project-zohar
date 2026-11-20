/*
 * OV01 original TU 25: 0x00a34e90..0x00a358a0 (7 functions)
 *
 * SMP01: a missile model that first spirals out of a point of the source actor, then dives
 * onto a point on a circle around the target, leaving a trail of smoke squares.
 */
#include "common.h"
#include "shared.h"
#include "m_ef_create.h"
#include "m_ef_create_smp_01.h"
#include "quadword.h"
#include "engine/zgs_vec.h"

/* Smoke is emitted for as many frames as the model is drawn. */
enum { SMP01_DRAW_FRAME_LIMIT = 15 };

/* The frame sefHitEffect fires on and the frame the object's lifetime expires on. */
#define SMP01_HIT_FRAME 15
#define SMP01_LIFETIME 25

const char x1_efSmp01DeCld01Text[16] = "de_cld01";

const char x1_efSmp01DeCld02Text[16] = "de_cld02";

/* The work area with the last smoke trail that the latest logic step shifted out, which the pictures
 * between two logic frames let fade away. */
typedef struct Smp01Shown {
    Smp01Work work;
    short goneActive;
    Vector4 gonePoints[SMP01_SMOKE_POINTS];
    float goneAngles[SMP01_SMOKE_POINTS];
} Smp01Shown;

_Static_assert(sizeof(Smp01Shown) <= MEF_OBJ_WORK_BYTES, "the SMP01 work fits an effect object");

static void fnSMP01_PR000(void *self, void *workArea);
static void fnSMP01_PR010(void *self, void *workArea);
static void fnSMP01_DM000(void *self, void *workArea);
static void fnSMP01_DP000(void *self, void *workArea);
static void fnSMP01_PO000(void *self, void *workArea);

/* Place the smoke at the actor, aim it at a point on a circle around the target and reset
 * the smoke trails. */
int x1_MEfCreate_SMP01(MEfObjRecord *self) {
    Smp01Work *work = (Smp01Work *)&self->work;
    Smp01Shown *shown = (Smp01Shown *)&self->work;
    SvImageParameter parameter;
    Vector4 targetPoint;
    Matrix4 actorMatrix;

    work->frame = 0;
    work->phase = 0;
    work->phaseCount = 0;
    x1_MEfGetActorMatrix(&actorMatrix, work->request.spawn_context2, work->request.command_flag);
    x1_MMathApplyMatrix(&work->spawnPoint, &actorMatrix, (const Vector4 *)work->request.position);
    x1_MEfGetActorCoord(&targetPoint, work->request.spawn_context1, MEF_POINT_ACTOR);
    x1_MEfCalcCircumXZ(&work->targetPosition, &targetPoint, 1.0f);
    QuadwordCopy(&work->position, &work->spawnPoint);
    QuadwordCopy(&work->previousPosition, &work->spawnPoint);
    x1_MEfCalcAngle(&work->angles, &work->targetPosition, &work->spawnPoint);
    work->phaseAngle = x1_MMathMakeRandom2PI();

    x1_svGetPrmFromName(x1_efSmp01DeCld01Text, &parameter);
    work->smokeTexture0First = parameter.image;
    x1_svGetPrmFromName(x1_efSmp01DeCld02Text, &parameter);
    work->smokeTexture0Second = parameter.image;
    memset(work->smokeActive, 0, sizeof(work->smokeActive));
    memset(work->smokePoints, 0, sizeof(work->smokePoints));
    memset(work->smokeAngles, 0, sizeof(work->smokeAngles));
    shown->goneActive = 0;

    self->head.exec1st[0] = fnSMP01_PR000;
    self->head.exec1st[1] = fnSMP01_DM000;
    self->head.exec2nd[0] = fnSMP01_DP000;
    self->head.exec2nd[1] = fnSMP01_PO000;
    return 1;
}

/* Age every smoke trail by one slot and, while the model is still drawn, emit a fresh
 * trail of jittered points along the last movement step. */
static void updateSmoke(Smp01Shown *shown) {
    Smp01Work *work = &shown->work;
    Matrix4 matrix;
    Vector4 offset;
    int trail;
    int point;

    /* The trail that the shift drops is kept for the pictures between this logic frame and the next. */
    shown->goneActive = work->smokeActive[SMP01_SMOKE_TRAILS - 1];
    for (point = 0; point < SMP01_SMOKE_POINTS; point++) {
        shown->gonePoints[point] = work->smokePoints[SMP01_SMOKE_TRAILS - 1][point];
        shown->goneAngles[point] = work->smokeAngles[SMP01_SMOKE_TRAILS - 1][point];
    }
    for (trail = SMP01_SMOKE_TRAILS - 2; trail >= 0; trail--) {
        work->smokeActive[trail + 1] = work->smokeActive[trail];
        for (point = 0; point < SMP01_SMOKE_POINTS; point++) {
            QuadwordCopy(&work->smokePoints[trail + 1][point], &work->smokePoints[trail][point]);
            work->smokeAngles[trail + 1][point] = work->smokeAngles[trail][point];
        }
    }

    work->smokeActive[0] = 0;
    for (point = 0; point < SMP01_SMOKE_POINTS; point++) {
        work->smokePoints[0][point] = zgs_vec_origin();
    }

    if (work->frame < SMP01_DRAW_FRAME_LIMIT) {
        work->smokeActive[0] = 1;
        for (point = 0; point < SMP01_SMOKE_POINTS; point++) {
            x1_MMathVectorInterpolation(&offset, &work->position, &work->previousPosition, (float)point / 3.0f);
            x1_MMathRotateMatrixYX(&matrix, 0, &work->angles);
            zgs_vec_set_row(matrix, 3, zgs_vec_with_w(offset, 1.0f));
            offset = zgs_vec_origin();
            offset.x = x1_MMathMakeRandom() * 0.06f - 0.03f;
            offset.y = x1_MMathMakeRandom() * 0.06f - 0.03f;
            x1_MMathApplyMatrix(&work->smokePoints[0][point], &matrix, &offset);
            work->smokeAngles[0][point] = x1_MMathMakeRandom2PI();
        }
    }
}

/*
 * Moves the effect along its first leg, a widening spiral away from the spawn point:
 * advances the phase and the position, updates the smoke from phase 4, and switches to
 * fnSMP01_PR010 at phase 5.
 */
static void fnSMP01_PR000(void *self, void *workArea) {
    MEfObjRecord *object = self;
    Smp01Work *work = workArea;
    Smp01Shown *shown = workArea;
    Vector4 offset;
    Matrix4 matrix;
    int phase;
    float sine;
    float cosine;

    phase = work->phase;
    work->phase = phase + 1;
    work->phaseCount = work->phaseCount - phase + 5;

    QuadwordCopy(&work->previousPosition, &work->position);
    offset = zgs_vec_origin();

    sine = zgs_vec_sin(work->phaseAngle);
    offset.x = (float)work->phase * 0.06f * sine;

    cosine = zgs_vec_cos(work->phaseAngle);
    offset.y = (float)work->phase * 0.06f * cosine;
    offset.z = (float)work->phaseCount * -0.02f;

    x1_MMathRotateMatrixYX(&matrix, 0, &work->angles);
    zgs_vec_set_row(matrix, 3, zgs_vec_with_w(work->spawnPoint, 1.0f));
    x1_MMathApplyMatrix(&work->position, &matrix, &offset);

    if (work->phase >= 4) {
        updateSmoke(shown);
    }

    if (work->phase >= 5) {
        work->phase = 0;
        QuadwordCopy(&work->phaseStart, &work->position);
        x1_MEfCalcAngle(&work->angles, &work->targetPosition, &work->phaseStart);
        object->head.exec1st[0] = fnSMP01_PR010;
    }
}

/*
 * Moves the effect toward the target position while the model is drawn, easing in along a
 * quarter sine, turns its angle z, and updates the smoke on every call.
 */
static void fnSMP01_PR010(void *self, void *workArea) {
    Smp01Work *work = workArea;
    Smp01Shown *shown = workArea;

    (void)self;
    if (work->frame < SMP01_DRAW_FRAME_LIMIT) {
        float phase;

        QuadwordCopy(&work->previousPosition, &work->position);
        phase = ((float)(work->phase + 1) / 10.0f) * 1.5707964f + 4.712389f;
        phase = zgs_vec_sin(phase);
        x1_MMathVectorInterpolation(&work->position, &work->phaseStart, &work->targetPosition, phase + 1.0f);
        work->angles.z += 0.5235988f;
    }
    updateSmoke(shown);
    work->phase++;
}

/*
 * Draws the model at its position and angles while the frame limit has not been reached. A
 * picture between two logic frames shows the missile and its spin the part of the step that it
 * reaches. The step that ended the spiral gave the dive its heading at once and spun nothing.
 */
static void fnSMP01_DM000(void *self, void *workArea) {
    static const Vector4 scale = {0.038f, 0.038f, 0.15f, 1.0f};
    Smp01Work *work = workArea;
    MEfObjRecord *object = self;
    Matrix4 matrix;
    Vector4 angles;
    Vector4 place;
    float reached = x1_MEfShownReached();
    int stepFrame = x1_MEfStepFrame(work->frame);
    int diving = object->head.exec1st[0] == fnSMP01_PR010;

    if (stepFrame < SMP01_DRAW_FRAME_LIMIT) {
        angles = work->angles;
        if (diving && work->phase >= 1) {
            angles.z = x1_MEfShownBlend(angles.z - 0.5235988f, angles.z, reached);
        }
        x1_MEfShownPoint(&place, &work->previousPosition, &work->position, reached);
        x1_MMathRotateMatrixYXZ(&matrix, 0, &angles);
        x1_MMathScaleMatrix(&matrix, &matrix, &scale);
        zgs_vec_set_row(matrix, 3, zgs_vec_with_w(place, 1.0f));
        x1_MEfDrawModel(&matrix, (NmlModel *)work->request.primary_image_data,
                        (const char *)work->request.secondary_image_data);
    }
}

/* The color of each smoke slot (red, green, blue, alpha) and the half size of its squares. */
static const unsigned int coltbl_1_00A514B0[10][4] = {
    {0x80, 0x80, 0x80, 0x20}, {0x80, 0x80, 0x80, 0x28}, {0x80, 0x80, 0x80, 0x28}, {0x80, 0x80, 0x80, 0x28},
    {0x80, 0x80, 0x80, 0x28}, {0x80, 0x80, 0x80, 0x24}, {0x80, 0x80, 0x80, 0x20}, {0x80, 0x80, 0x80, 0x18},
    {0x80, 0x80, 0x80, 0x10}, {0x80, 0x80, 0x80, 0x08}};

static const float sztbl_2_00A51550[10] = {
    0.10000000149011612f, 0.12999999523162842f, 0.15999999642372131f, 0.18000000715255737f, 0.20000000298023224f,
    0.2199999988079071f,  0.23999999463558197f, 0.25999999046325684f, 0.2800000011920929f,  0.25f};

/*
 * Draws the smoke: one textured square for each point of each active trail, additively
 * blended. The five newest trails use the first smoke picture, the older ones the second. A
 * square with a corner outside the view is not drawn. The trail that the last logic step dropped
 * fades out over the picture of the logic frame.
 */
static void fnSMP01_DP000(void *self, void *workArea) {
    Smp01Work *work = workArea;
    Smp01Shown *shown = workArea;
    MEfGsPacket drawPacket = {0};
    MEfGsPacket *pk = &drawPacket;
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
    for (i = 0; i < SMP01_SMOKE_TRAILS; i++) {
        if (work->smokeActive[i] != 0) {
            texture = i < 5 ? work->smokeTexture0First : work->smokeTexture0Second;
            x1_MEfShownTrailColor(color, coltbl_1_00A514B0, i, reached);
            for (j = 0; j < SMP01_SMOKE_POINTS; j++) {
                point = work->smokePoints[i][j];
                if (i == 0) {
                    x1_MEfShownSlide(&point, &work->smokePoints[0][j], &work->previousPosition, &work->position,
                                     reached);
                }
                x1_MEfMake4Vertex2(verts, &point, x1_MEfShownTrailSize(sztbl_2_00A51550, i, reached),
                                   work->smokeAngles[i][j]);
                x1_MGsPutTexturedQuad(pk, texture, color, verts);
            }
        }
    }
    if (reached < 1.0f && shown->goneActive != 0) {
        x1_MEfShownTailColor(color, coltbl_1_00A514B0, SMP01_SMOKE_TRAILS - 1, reached);
        for (j = 0; j < SMP01_SMOKE_POINTS; j++) {
            x1_MEfMake4Vertex2(verts, &shown->gonePoints[j], sztbl_2_00A51550[SMP01_SMOKE_TRAILS - 1],
                               shown->goneAngles[j]);
            x1_MGsPutTexturedQuad(pk, work->smokeTexture0Second, color, verts);
        }
    }
    x1_MGsGPTerm(pk);
}

/*
 * Advances the frame counter once per call. It fires sefHitEffect at SMP01_HIT_FRAME and
 * destroys the object from SMP01_LIFETIME on.
 */
static void fnSMP01_PO000(void *self, void *workArea) {
    Smp01Work *work = workArea;

    work->frame++;
    if (work->frame == SMP01_HIT_FRAME) {
        x1_sefHitEffect();
    }
    if (work->frame >= SMP01_LIFETIME) {
        x1_MEfObjDestroy(self);
    }
}
