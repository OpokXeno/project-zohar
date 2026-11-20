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
#include "engine/zgs_vec.h"

#define BP00_HIT_FRAME 0x21
#define BP00_LIFETIME 0x2D

/* The work area with the oldest point that the latest logic step shifted out of each strand, which the
 * pictures between two logic frames draw the tail end from. */
typedef struct BP00Shown {
    BP00Work work;
    short shifted[BP00_STRANDS];
    short goneVisible[BP00_STRANDS];
    Vector4 gone[BP00_STRANDS];
} BP00Shown;

_Static_assert(sizeof(BP00Shown) <= MEF_OBJ_WORK_BYTES, "the BP00 work fits an effect object");

static void fnBP00_PR000(void *self, void *workArea);
static void fnBP00_PR010(void *self, void *workArea);
static void fnBP00_DP000(void *self, void *workArea);
static void fnBP00_PO000(void *self, void *workArea);

/* destination.xyz = left.xyz + right.xyz, w is kept. */
static void bp00AddVectorXYZ(Vector4 *destination, const Vector4 *left, const Vector4 *right) {
    *destination = zgs_vec_add_xyz(*left, *right);
}

/* destination.xyz = left.xyz - right.xyz, w is left's. */
static void bp00SubVectorXYZ(Vector4 *destination, const Vector4 *left, const Vector4 *right) {
    *destination = zgs_vec_sub_xyz(*left, *right);
}

static float bp00Cos(float angle) {
    float cosine;

    cosine = zgs_vec_cos(angle);
    return cosine;
}

static float bp00Sin(float angle) {
    float sine;

    sine = zgs_vec_sin(angle);
    return sine;
}

/*
 * Initializes a BP00 effect: places it at the creation offset from the actor's matrix,
 * clears the trail and visibility flags, and sets the first strand's step back along
 * the actor's facing. Returns 1.
 */
int x1_MEfCreate_BP00(MEfObjRecord *self) {
    BP00Work *work = (BP00Work *)&self->work;
    BP00Shown *shown = (BP00Shown *)&self->work;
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
    memset(shown->shifted, 0, sizeof(shown->shifted));
    memset(shown->goneVisible, 0, sizeof(shown->goneVisible));
    memset(shown->gone, 0, sizeof(shown->gone));
    work->visibility[0].flag[0] = 1;
    /* The first trail point starts at the current position. */
    QuadwordCopy(work->trail[0].point, &work->position);
    x1_MMathCalcVectorMatrix(&direction, &actorMatrix);
    /* vectorOrigin[0].xyz = direction.xyz * -0.65, the first strand's per-frame step back
     * along the actor's facing. */
    zgs_vec_store(&work->vectorOrigin[0], zgs_vec_scale_xyz(direction, -0.65f));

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
    BP00Shown *shown = workArea;
    Vector4 origin;
    Vector4 target;
    Vector4 step;
    float angle;
    float spread;
    int i;

    /* The oldest point is dropped by the shift: it is kept for the pictures that follow. */
    shown->shifted[0] = 1;
    shown->goneVisible[0] = work->visibility[0].flag[BP00_POINTS - 1];
    shown->gone[0] = work->trail[0].point[BP00_POINTS - 1];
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

            if (i > 0) {
                shown->shifted[i] = 0;
            }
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
    BP00Shown *shown = workArea;
    int strand;
    int point;

    (void)self;
    for (strand = 0; strand < BP00_STRANDS; strand++) {
        shown->shifted[strand] = strand < work->counter;
        if (strand < work->counter) {
            shown->goneVisible[strand] = work->visibility[strand].flag[BP00_POINTS - 1];
            shown->gone[strand] = work->trail[strand].point[BP00_POINTS - 1];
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
 * point outside the view cuts the line there. A strand that grew in the last step draws its
 * head the part of that step that the picture reaches, from the point before it. The step
 * that restarted the strands placed their heads and slides nothing. A strand that shifted its
 * history in the last step draws its oldest point the same part of the way from the point that the
 * shift dropped. The points between are fixed in the world and those of the logic frame.
 */
static void fnBP00_DP000(void *self, void *workArea) {
    BP00Work *work = workArea;
    BP00Shown *shown = workArea;
    MEfGsPacket drawPacket = {0};
    MEfGsPacket *packet = &drawPacket;
    MGsVertex vertices[BP00_POINTS];
    unsigned int colour[4] = {0x00, 0x20, 0xFF, 0xFF};
    int drawn;
    int strand;
    int point;
    int fade;
    float reached = x1_MEfShownReached();
    int restarted = x1_MEfStepFrame(work->counter) == 0 && ((MEfObjRecord *)self)->head.exec1st[0] == fnBP00_PR010;

    x1_MGsGPInit(packet, 0, 0);
    x1_MGsSetAdditive(packet);
    for (strand = 0; strand < BP00_STRANDS; strand++) {
        drawn = 0;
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
            if (point == 0 && work->visibility[strand].flag[1] != 0 && !restarted) {
                Vector4 shown;

                x1_MEfShownPoint(&shown, &work->trail[strand].point[1], &work->trail[strand].point[0], reached);
                vertex->point = zgs_vec_load(&shown);
            } else {
                vertex->point = zgs_vec_load(&work->trail[strand].point[point]);
            }
            vertex->s = 0.0f;
            vertex->t = 0.0f;
            memcpy(vertex->rgba, colour, sizeof(vertex->rgba));
            drawn++;
        }
        if (drawn > 1 && reached < 1.0f && shown->shifted[strand] != 0 && shown->goneVisible[strand] != 0 &&
            work->visibility[strand].flag[BP00_POINTS - 1] != 0) {
            Vector4 tail;

            x1_MEfShownPoint(&tail, &shown->gone[strand], &work->trail[strand].point[BP00_POINTS - 1], reached);
            vertices[drawn - 1].point = zgs_vec_load(&tail);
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
