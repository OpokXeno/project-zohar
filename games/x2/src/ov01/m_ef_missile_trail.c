#include "common.h"

#include "main/nml_model_set.h"

#include "quadword.h"

#include "ov01/m_gs.h"

#include "shared.h"
#include "main/m_math.h"
#include "ov01/m_ef.h"
#include "ov01/m_ef_missile_trail.h"

#include "vu0_macro.h"

#include "main/m_se_obj.h"
#include "ov01/m_ef_draw.h"

typedef int s32;

typedef long long s64;

/* Five trails (blocks), seven edge points each. */
#define MEF_TRAIL_BLOCKS 5
#define MEF_TRAIL_POINTS 7

/* Values of this file's own GS constants; the shared names are in ov01/m_gs.h. */
#define MEF_GS_STRIP3_REGS 0x551 /* RGBAQ, XYZ2, XYZ2 */

/* Missile trail timing and motion (the stencil B data). */
#define MEF_STENCIL_B_FADE_TICK 61
#define MEF_STENCIL_B_LIFETIME 0x44
#define MEF_STENCIL_B_DRIFT_HEIGHT 0.02
#define MEF_TRAIL_ALPHA_PERCENT 65

/* Missile trail data (stencil B): edge offsets and the drift of the arms, the model name table, the alpha value. */
const Vector4 x2_mefStencilEdgeOffsets[2] = {
    {-0.018f, 0.0f, 0.0f, 1.0f},
    {0.018f, 0.0f, 0.0f, 1.0f},
};

const char x2_mefStencilModelNameB[32] = "missile.pxy\0\0\0\0\0\x30\0\0\0\x50\0\0\0\x60\0\0\0\xa0\0\0\0";

const Vector4 x2_mefStencilDrift = {0.0f, 0.0f, 0.8f, 1.0f};

/* The block of the effect object (MSeObj, main/m_se_obj.h) from its entry on: the request MSeFire copied in (its
 * owner is the actor, ownerPart the coordinate, offset the translation), then the stencil trail state (packet, base
 * and block matrices, roll rates, edge points and transparency). Only the fields this file reads or writes are
 * modelled. */

typedef struct MEfMissileTrailSub {
    MSeFireEntry entry;   /* 0x00: owner, ownerPart and offset are read by MEfCreateMissileTrail */
    MGsPacket packet;     /* 0x40 */
    unsigned short ticks; /* 0x54 */
    Matrix4 baseMatrix;                 /* 0x60: the actor matrix the blocks are built from */
    Matrix4 matrices[MEF_TRAIL_BLOCKS]; /* 0xA0: one per block, the stencil copy source */
    f32 rollRates[MEF_TRAIL_BLOCKS];    /* 0x1E0: roll rate per frame of each block */
    Vector4 leftEdge[MEF_TRAIL_BLOCKS * MEF_TRAIL_POINTS];  /* 0x200: 7 trail points per block */
    Vector4 rightEdge[MEF_TRAIL_BLOCKS * MEF_TRAIL_POINTS]; /* 0x430 */
    f32 transparency_b;                                     /* 0x660 */
} MEfMissileTrailSub;

/* The effect object as this file reads it: the head of MSeObj with the four mode callbacks typed for this object,
 * then the block. */
typedef struct MEfMissileTrailObject {
    unsigned short flags; /* 0x00: MSeObj.flags */
    unsigned char unmodeled_02[2];
    s32 slot;                                               /* 0x04: MSeObj.imageMapper, passed to svGetPrmFromName */
    void (*stepFunc)(struct MEfMissileTrailObject *);       /* 0x08: MSeObj.modeProc[0] */
    void (*drawFunc)(struct MEfMissileTrailObject *);       /* 0x0C */
    void (*drawStripsFunc)(struct MEfMissileTrailObject *); /* 0x10 */
    void (*advanceFunc)(struct MEfMissileTrailObject *);    /* 0x14 */
    unsigned char unmodeled_18[8];
    MEfMissileTrailSub sub; /* 0x20: MSeObj.entry */
} MEfMissileTrailObject;

_Static_assert(offsetof(MEfMissileTrailObject, slot) == offsetof(MSeObj, imageMapper), "slot is MSeObj.imageMapper");
_Static_assert(offsetof(MEfMissileTrailObject, stepFunc) == offsetof(MSeObj, modeProc), "callbacks are modeProc");
_Static_assert(offsetof(MEfMissileTrailObject, sub) == offsetof(MSeObj, entry), "the block starts at MSeObj.entry");
_Static_assert(sizeof(MEfMissileTrailObject) <= sizeof(MSeObj), "the effect object fits in an MSeObj");

extern s64 x2_mefStencilAlphaB;
extern const char x2_mefStencilModelNameB[];
extern const Vector4 x2_mefStencilEdgeOffsets[];

void x2_MEfUpdateMissileTrail(MEfMissileTrailObject *obj);
void x2_MEfDrawTrailMissiles(MEfMissileTrailObject *obj);
void x2_MEfDrawTrailStrips(MEfMissileTrailObject *obj);
void x2_MEfAdvanceMissileTrail(MEfMissileTrailObject *object);

/* PORT: the values that move between two logic frames: the missiles, the edge points of the trails and the fade of
 * the models. */
static const MSeShownValues mefMissileTrailShownValues[] = {
    {offsetof(MEfMissileTrailObject, sub.matrices), MEF_TRAIL_BLOCKS, MSE_SHOWN_MATRICES},
    {offsetof(MEfMissileTrailObject, sub.leftEdge), MEF_TRAIL_BLOCKS * MEF_TRAIL_POINTS, MSE_SHOWN_POINTS},
    {offsetof(MEfMissileTrailObject, sub.rightEdge), MEF_TRAIL_BLOCKS * MEF_TRAIL_POINTS, MSE_SHOWN_POINTS},
    {offsetof(MEfMissileTrailObject, sub.transparency_b), 1, MSE_SHOWN_FLOATS},
};
static const MSeShownForm mefMissileTrailShownForm = {mefMissileTrailShownValues, 4,
                                                       offsetof(MEfMissileTrailObject, sub.ticks)};

int x2_MEfCreateMissileTrail(MEfMissileTrailObject *obj) {
    MEfMissileTrailSub *sub;
    Matrix4 actorMatrix;
    Matrix4 scratch;
    Matrix4 *blockMatrix;
    f32 *blockRollRate;
    int firstPoint;
    int block;
    int point;

    sub = &obj->sub;
    sub->ticks = 0;
    x2_MSeGetActorMatrix(&actorMatrix, sub->entry.owner, sub->entry.ownerPart);
    x2_MMathTranslateMatrix(&actorMatrix, &actorMatrix, &sub->entry.offset);
    QuadwordCopyMatrixT0(sub->baseMatrix, &actorMatrix);
    block = 0;
    for (; block < MEF_TRAIL_BLOCKS; block++) {
        /* Each block swings: yaw up to 5 degrees, pitch up to 3 degrees (radians below). */
        blockMatrix = &sub->matrices[block];
        x2_MMathRotateMatrixY(&scratch, &actorMatrix, x2_MMathMakeRandomSigned() * 0.0872664600610733f);
        x2_MMathRotateMatrixX(&scratch, &scratch, x2_MMathMakeRandomSigned() * 0.05235987901687622f);
        QuadwordCopyMatrixT0(blockMatrix, &scratch);
        /* Spin of the block about Z (radians, up to 12 degrees either way), applied by the advance step. */
        blockRollRate = &sub->rollRates[block];
        *blockRollRate = x2_MMathMakeRandomSigned() * 0.20943951606750488f;
        firstPoint = block * MEF_TRAIL_POINTS;
        /* Every edge point starts at the block's translation (row 3 of the block matrix) with w = 1. */
        for (point = 0; point < MEF_TRAIL_POINTS; point++) {
            sub->leftEdge[firstPoint + point] = (Vector4){scratch[3][0], scratch[3][1], scratch[3][2], 1.0f};
            sub->rightEdge[firstPoint + point] = (Vector4){scratch[3][0], scratch[3][1], scratch[3][2], 1.0f};
        }
    }
    sub->transparency_b = 1.0f;
    x2_MGsGPInit(&sub->packet, 0, 0);
    obj->stepFunc = x2_MEfUpdateMissileTrail;
    obj->drawFunc = x2_MEfDrawTrailMissiles;
    obj->drawStripsFunc = x2_MEfDrawTrailStrips;
    obj->advanceFunc = x2_MEfAdvanceMissileTrail;
    x2_MSeObjShowForm(obj, &mefMissileTrailShownForm);
    return 1;
}

/*
 * Step (while ov01EffectPauseGet() is 0): each trail moves one point along, its
 * newest left and right edge points come from the block matrix, and the
 * transparency fades by 20% per step once the effect is older than
 * MEF_STENCIL_B_FADE_TICK.
 */
void x2_MEfUpdateMissileTrail(MEfMissileTrailObject *obj) {
    MEfMissileTrailSub *sub;
    int firstPoint;
    int block;
    int shift;

    sub = &obj->sub;
    if (x2_ov01EffectPauseGet() == 0) {
        block = 0;
        firstPoint = 0;
        for (; block < MEF_TRAIL_BLOCKS; block++) {
            /* From the block's last point down, each point takes the one before it. */
            for (shift = MEF_TRAIL_POINTS - 1; shift > 0; shift--) {
                sub->leftEdge[firstPoint + shift] = sub->leftEdge[firstPoint + shift - 1];
                sub->rightEdge[firstPoint + shift] = sub->rightEdge[firstPoint + shift - 1];
            }
            x2_MMathApplyMatrix(&sub->leftEdge[firstPoint], &sub->matrices[block], &x2_mefStencilEdgeOffsets[0]);
            x2_MMathApplyMatrix(&sub->rightEdge[firstPoint], &sub->matrices[block], &x2_mefStencilEdgeOffsets[1]);
            firstPoint += MEF_TRAIL_POINTS;
        }
        if ((short)sub->ticks >= MEF_STENCIL_B_FADE_TICK) {
            sub->transparency_b *= 0.8f;
        }
    }
}

/* Same stencil draw as MEfDrawSwayMissiles, with the second table, value and
 * transparency. One pass per block: remaining runs 3 down to -1, five passes
 * over the block matrices sub->matrices. */
void x2_MEfDrawTrailMissiles(MEfMissileTrailObject *obj) {
    MEfMissileTrailSub *sub;
    SvTexParam params;
    Matrix4 *cursor;
    s32 remaining;

    sub = &obj->sub;
    x2_svGetPrmFromName(x2_mefStencilModelNameB, obj->slot, &params);
    cursor = sub->matrices;
    remaining = 4;
    do {
        remaining -= 1;
        x2_nmlModelSetStencil(1);
        x2_nmlModelSetStencilAlpha(x2_mefStencilAlphaB);
        x2_nmlModelSetTransparency(sub->transparency_b);
        x2_nmlModelSetTexture(params.companionData);
        x2_nmlModelSetDrawMatrix(*cursor);
        cursor++;
        x2_pxySubmitModel(params.primaryData);
    } while (remaining >= 0);
}

/*
 * Drawing of the trails (m_ef_draw.h). The original wrote a packet of the graphics chip: the state, then one tag per
 * strip with a fixed count of steps. Each strip here is drawn once its last step is added.
 */
static MEfDraw mefMissileTrailDraw;
/* The steps the open strip still awaits (the NLOOP of its tag). */
static int mefMissileTrailStepsLeft;

/*
 * The state of the strips from the original's register values: test (alpha test greater than 0, depth test greater
 * or equal), zbuf (the depth write masked) and alpha ((Cs - 0) * As + Cd, additive by the source alpha).
 */
static void mefTrailEmitSetup(u64 test, u64 zbuf, u64 alpha) {
    mefDrawSetup(&mefMissileTrailDraw, test, zbuf, alpha);
    mefMissileTrailStepsLeft = 0;
}

/*
 * Opens one strip of loops steps with the primitive prim (MEF_GS_STRIP_PRIM 0x4C: triangle strip, Gouraud shading,
 * alpha blending). regCount and registers (RGBAQ, XYZ2, XYZ2) say that each step is one colour and two vertices.
 */
static void mefTrailEmitStripTag(int prim, int regCount, u64 registers, int loops) {
    (void)regCount;
    (void)registers;
    mefDrawOpen(&mefMissileTrailDraw, (prim & 7) == X2_DRAW_LINE_STRIP ? X2_DRAW_LINE_STRIP : X2_DRAW_TRIANGLE_STRIP,
                (prim & 0x40) != 0);
    mefMissileTrailStepsLeft = loops;
}

/*
 * Adds one step to the strip: top and bottom, the points MMathRotTransPersClip projected, both in the colour rgba
 * (one colour register for the two vertices); a vertex with MEF_GS_XYZ_ADC in word 3 closes no triangle. The last
 * step of the strip draws it.
 */
static void mefTrailEmitStripStep(const unsigned int rgba[4], const MEfGsVertex *top, const MEfGsVertex *bottom) {
    mefDrawAdd(&mefMissileTrailDraw, top, rgba);
    mefDrawAdd(&mefMissileTrailDraw, bottom, rgba);
    if (--mefMissileTrailStepsLeft == 0) {
        mefDrawClose(&mefMissileTrailDraw);
    }
}

/*
 * Draws the five trails as strips: each step projects the two edge points
 * MEfUpdateMissileTrail keeps (7 per trail), and scales the
 * colour alpha to 65% of its value per step. A clipped point suppresses the
 * drawing kick of the next two steps (the sibling of MEfDrawSwayStrands in m_ef_sway.c).
 */
void x2_MEfDrawTrailStrips(MEfMissileTrailObject *obj) {
    AlignedVector4 leftPoint;
    AlignedVector4 rightPoint;
    MEfGsVertex topVertex;
    MEfGsVertex bottomVertex;
    MEfGsColor stripColor;
    Matrix4 strandMatrix;
    MEfMissileTrailSub *sub;
    MGsPacket *packet;
    struct XglCamera *camera;
    Matrix4 *viewMatrix;
    int strand;
    int step;
    int clipSkip;

    sub = &obj->sub;
    packet = &obj->sub.packet;
    camera = x2_MEfCamParams.camera;
    viewMatrix = &x2_MEfCamParams.viewMatrix;
    x2_MGsGPInit(packet, 0, 0);
    mefTrailEmitSetup(MEF_GS_TEST_1_ATE_ATST_GREATER_ZGEQUAL, MEF_GS_ZBUF_1_NO_DEPTH_WRITE, MEF_GS_ALPHA_1_ADDITIVE);
    for (strand = 0; strand < MEF_TRAIL_BLOCKS; strand++) {
        /* RGBAQ words 0x30, 0x50, 0x60 and 0xA0 (alpha is the last). */
        stripColor.rgba[0] = 0x30;
        stripColor.rgba[1] = 0x50;
        stripColor.rgba[2] = 0x60;
        stripColor.rgba[3] = 0xA0;
        clipSkip = 0;
        QuadwordCopyMatrixT0(strandMatrix, sub->matrices[strand]);
        mefTrailEmitStripTag(MEF_GS_STRIP_PRIM, 3, MEF_GS_STRIP3_REGS, MEF_TRAIL_POINTS);
        for (step = 0; step < MEF_TRAIL_POINTS; step++) {
            leftPoint = sub->leftEdge[strand * MEF_TRAIL_POINTS + step];
            rightPoint = sub->rightEdge[strand * MEF_TRAIL_POINTS + step];
            if (x2_MMathRotTransPersClip(&topVertex.vector, camera, viewMatrix, &leftPoint) != 0) {
                clipSkip = 2;
            } else if (clipSkip != 0) {
                clipSkip--;
                topVertex.words[3] = MEF_GS_XYZ_ADC;
            }
            if (x2_MMathRotTransPersClip(&bottomVertex.vector, camera, viewMatrix, &rightPoint) != 0) {
                clipSkip = 2;
            } else if (clipSkip != 0) {
                clipSkip--;
                bottomVertex.words[3] = MEF_GS_XYZ_ADC;
            }
            mefTrailEmitStripStep(stripColor.rgba, &topVertex, &bottomVertex);
            stripColor.rgba[3] = stripColor.rgba[3] * MEF_TRAIL_ALPHA_PERCENT / 100;
        }
    }
    x2_MGsGPTerm(packet);
}

/*
 * Advance (while ov01EffectPauseGet() is 0): a block whose y translation (matrix
 * row 3, element 1) is above MEF_STENCIL_B_DRIFT_HEIGHT drifts by mefStencilDrift and
 * spins about Z by its scale. The effect frees itself after
 * MEF_STENCIL_B_LIFETIME steps.
 */
void x2_MEfAdvanceMissileTrail(MEfMissileTrailObject *object) {
    MEfMissileTrailSub *sub;
    int index;
    int nextStep;

    sub = &object->sub;
    if (x2_ov01EffectPauseGet() != 0) {
        return;
    }
    for (index = 0; index < MEF_TRAIL_BLOCKS; index++) {
        /* The original compares in double precision (its soft-float helpers fptodp and dpcmp). */
        if ((double)sub->matrices[index][3][1] > MEF_STENCIL_B_DRIFT_HEIGHT) {
            x2_MMathTranslateMatrix(&sub->matrices[index], &sub->matrices[index], &x2_mefStencilDrift);
            x2_MMathRotateMatrixZ(&sub->matrices[index], &sub->matrices[index], sub->rollRates[index]);
        }
    }
    nextStep = sub->ticks + 1;
    sub->ticks = nextStep;
    if ((short)nextStep >= MEF_STENCIL_B_LIFETIME) {
        x2_MSeObjRequestFree(object);
    }
}

s64 x2_mefStencilAlphaB = 0x44;
