/*
 * OV01 original TU 24: 0x00a346c8..0x00a34e90 (5 functions)
 *
 * BP00: a strand of light that rises back from a point of the source actor, then splits
 * into five strands that fall on points scattered around the target actor. Each strand is
 * drawn as a shaded line through its last seven points.
 */
#include "common.h"
#include "shared.h"
#include "m_ef_create.h"
#include "m_ef_create_bp_00.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "x1_vecmath.h"

#define BP00_HIT_FRAME 0x21
#define BP00_LIFETIME 0x2D

static void fnBP00_PR000(void *self, void *workArea);
static void fnBP00_PR010(void *self, void *workArea);
static void fnBP00_DP000(void *self, void *workArea);
static void fnBP00_PO000(void *self, void *workArea);

/* destination.xyz = left.xyz + right.xyz, w is kept. */
static void bp00AddVectorXYZ(Vector4 *destination, const Vector4 *left, const Vector4 *right) {
    x1_vu0_lqc2(1, left);
    x1_vu0_lqc2(2, right);
    x1_vu0_vadd(X1_VU0_XYZ, 1, 1, 2);
    x1_vu0_sqc2(1, destination);
}

/* destination.xyz = left.xyz - right.xyz, w is left's. */
static void bp00SubVectorXYZ(Vector4 *destination, const Vector4 *left, const Vector4 *right) {
    x1_vu0_lqc2(1, left);
    x1_vu0_lqc2(2, right);
    x1_vu0_vsub(X1_VU0_XYZ, 1, 1, 2);
    x1_vu0_sqc2(1, destination);
}

static float bp00Cos(float angle) {
    float cosine;

    Vu0Cos(cosine, angle);
    return cosine;
}

static float bp00Sin(float angle) {
    float sine;

    Vu0Sin(sine, angle);
    return sine;
}

/*
 * Initializes a BP00 effect: places it at the creation offset from the actor's matrix,
 * clears the trail and visibility flags, and sets the first strand's step back along
 * the actor's facing. Returns 1.
 */
int x1_MEfCreate_BP00(MEfObjRecord *self) {
    BP00Work *work = (BP00Work *)&self->work;
    Vector4 direction;
    Matrix4 actorMatrix;

    work->frame = 0;
    work->counter = 0;
    x1_MEfGetActorMatrix(&actorMatrix, work->request.spawn_context2, work->request.command_flag);
    x1_MMathApplyMatrix(&work->position, &actorMatrix, (const Vector4 *)work->request.position);
    work->position.w = 1.0f;
    x1_MEfGetActorCoord(&work->actorCoordinates, work->request.spawn_context1, MEF_POINT_ACTOR);
    memset(work->visibility, 0, sizeof(work->visibility));
    memset(work->trail, 0, sizeof(work->trail));
    work->visibility[0].flag[0] = 1;
    /* The first trail point starts at the current position. */
    QuadwordCopy(work->trail[0].point, &work->position);
    x1_MMathCalcVectorMatrix(&direction, &actorMatrix);
    /* vectorOrigin[0].xyz = direction.xyz * -0.65, the first strand's per-frame step back
     * along the actor's facing. */
    x1_vu0_lqc2(1, &direction);
    x1_vu0_qmtc2_word(2, x1_float_bits(-0.65f));
    x1_vu0_vmul_bc(X1_VU0_XYZ, 1, 1, 2, X1_LANE_X);
    x1_vu0_sqc2(1, &work->vectorOrigin[0]);

    self->head.exec1st[0] = fnBP00_PR000;
    self->head.exec2nd[0] = fnBP00_DP000;
    self->head.exec2nd[1] = fnBP00_PO000;
    return 1;
}

/*
 * Per-frame update of the first strand: shifts its history, and extends it while the
 * counter is below 18. At counter 24 it restarts all five strands and switches the
 * object to fnBP00_PR010.
 */
static void fnBP00_PR000(void *self, void *workArea) {
    MEfObjRecord *object = self;
    BP00Work *work = workArea;
    Vector4 origin;
    Vector4 target;
    Vector4 step;
    float angle;
    float spread;
    int i;

    /* Shift the first strand's history one point back. */
    for (i = 5; i >= 0; i--) {
        work->visibility[0].flag[i + 1] = work->visibility[0].flag[i];
        work->trail[0].point[i + 1] = work->trail[0].point[i];
    }
    work->visibility[0].flag[0] = 0;
    if (work->counter < 18) {
        work->visibility[0].flag[0] = 1;
        bp00AddVectorXYZ(work->trail[0].point, work->trail[0].point, &work->vectorOrigin[0]);
    }
    if (work->counter >= 24) {
        work->counter = 0;
        QuadwordCopy(&origin, work->trail[0].point);
        for (i = 0; i < BP00_STRANDS; i++) {
            Vector4 *head;

            work->visibility[i].flag[0] = 1;
            head = work->trail[i].point;
            QuadwordCopy(head, &origin);
            angle = x1_MMathMakeRandom2PI();
            head->x += bp00Cos(angle);
            head->z += bp00Sin(angle);
            QuadwordCopy(&target, &work->actorCoordinates);
            spread = x1_MMathMakeRandom() * 5.0f + 1.0f;
            target.x += spread * bp00Cos(angle);
            target.z += spread * bp00Sin(angle);
            bp00SubVectorXYZ(&step, &target, head);
            x1_MMathDivVectorS(&work->vectorOrigin[i], &step, 9.0f);
        }
        object->head.exec1st[0] = fnBP00_PR010;
    }
}

/*
 * Per-frame update of the strands after the restart: each started strand shifts its
 * history, and the strands are extended while the counter is below 16.
 */
static void fnBP00_PR010(void *self, void *workArea) {
    BP00Work *work = workArea;
    int strand;
    int point;

    (void)self;
    for (strand = 0; strand < BP00_STRANDS; strand++) {
        if (strand < work->counter) {
            for (point = 5; point >= 0; point--) {
                work->visibility[strand].flag[point + 1] = work->visibility[strand].flag[point];
                work->trail[strand].point[point + 1] = work->trail[strand].point[point];
            }
            work->visibility[strand].flag[0] = 0;
        }
    }
    if (work->counter < 16) {
        for (strand = 0; strand < BP00_STRANDS; strand++) {
            if (strand < work->counter) {
                work->visibility[strand].flag[0] = 1;
                bp00AddVectorXYZ(work->trail[strand].point, work->trail[strand].point, &work->vectorOrigin[strand]);
            }
        }
    }
}

/*
 * Draws the strands: one line per strand through its visible points, the colour fading
 * from blue-white at the head along the trail and the head itself at half strength. A
 * point outside the view cuts the line there.
 */
static void fnBP00_DP000(void *self, void *workArea) {
    BP00Work *work = workArea;
    MEfGsPacket drawPacket = {0};
    MEfGsPacket *packet = &drawPacket;
    StudioCamera *screen;
    Matrix4 *view;
    MGsVertex vertices[BP00_POINTS];
    unsigned int colour[4] = {0x00, 0x20, 0xFF, 0xFF};
    int clip;
    int drawn;
    int strand;
    int point;
    int fade;

    (void)self;
    screen = x1_mefCamParams.screen;
    view = x1_mefCamParams.matrix;
    x1_MGsGPInit(packet, 0, 0);
    x1_MGsSetAdditive(packet);
    for (strand = 0; strand < BP00_STRANDS; strand++) {
        drawn = 0;
        clip = 0;
        for (point = 0; point < BP00_POINTS; point++) {
            MGsVertex *vertex = &vertices[drawn];

            if (work->visibility[strand].flag[point] == 0) {
                continue;
            }
            fade = 48 - point * 24;
            colour[0] = fade >= 0 ? fade : 0;
            fade = 96 - point * 20;
            colour[1] = fade >= 0 ? fade : 0;
            fade = 255 - 16 * point;
            colour[2] = fade >= 0 ? fade : 0;
            if (point == 0) {
                colour[0] >>= 1;
                colour[1] >>= 1;
                colour[2] >>= 1;
            }
            if (x1_MMathRotTransPersClip(&vertex->point, screen, view, &work->trail[strand].point[point])) {
                clip = 1;
            } else if (clip != 0) {
                clip--;
                x1_MGsMarkVertex(&vertex->point);
            }
            vertex->s = 0.0f;
            vertex->t = 0.0f;
            memcpy(vertex->rgba, colour, sizeof(vertex->rgba));
            drawn++;
        }
        if (drawn > 1) {
            x1_MGsPutLineStrip(packet, vertices, drawn);
        }
    }
    x1_MGsGPTerm(packet);
}

/*
 * Advances the frame and the counter once per call, fires sefHitEffect at BP00_HIT_FRAME
 * and expires through MEfObjDestroy at BP00_LIFETIME.
 */
static void fnBP00_PO000(void *self, void *workArea) {
    BP00Work *work = workArea;

    work->frame++;
    work->counter++;
    if (work->frame == BP00_HIT_FRAME) {
        x1_sefHitEffect();
    }
    if (work->frame >= BP00_LIFETIME) {
        x1_MEfObjDestroy(self);
    }
}
