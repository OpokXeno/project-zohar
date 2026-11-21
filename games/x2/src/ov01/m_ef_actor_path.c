#include "common.h"

#include "shared.h"
#include "main/m_math.h"
#include "ov01/m_ef.h"
#include "quadword.h"
#include "ov01/m_gs.h"
#include "vu0_macro.h"
#include "main/m_se_obj.h"
#include "ov01/m_ef_draw.h"

/* Fire type 12: a swirl projectile that follows the actor path. */
/* Trail matrices are built while the step is below this count (the trail grows over 13 steps). */
#define MEF_PATH_GROW_STEPS 13
/* MEfAdvancePathStep ends the effect once the step count reaches this value. */
#define MEF_PATH_LIFETIME_STEPS 0x11
/* Trail matrices of the path: MEF_PATH_KEY_COUNT (m_ef.h) sampled keys, MEF_PATH_TRAIL_COUNT
 * matrices, and MEF_PATH_HEAD_SLOT is the first matrix of the head (the four slots from it). */
#define MEF_PATH_TRAIL_COUNT 17
#define MEF_PATH_HEAD_SLOT 13
/* Trail draw: strips of the growing trail, its cross-section, the head strips and slots. */
#define MEF_TRAIL_GROW_STRIPS 20
#define MEF_TRAIL_SECTIONS 4
#define MEF_TRAIL_HEAD_STRIPS 4
#define MEF_TRAIL_HEAD_SLOTS 4
#define MEF_TRAIL_SWEEP_ANGLE 0.5235988f
#define MEF_TRAIL_GROW_ANGLE_STEP 0.31415924f
#define MEF_TRAIL_HEAD_ANGLE_STEP 1.5707963f
#define MEF_TRAIL_GROW_FADE_PERCENT 85
#define MEF_TRAIL_HEAD_FADE_PERCENT 70

/* A colour or edge slot of the trail: the header's MEfGsQword with unsigned words, because the
 * fade multiplies words[3] (alpha) by a percent and divides it unsigned. */
typedef union TrailQword {
    Quadword whole;
    unsigned short nloop; /* low halfword of a GIF tag: NLOOP */
    struct {
        u64 tag;
        u64 registers;
    } gif;
    struct {
        u64 data;
        unsigned char address;
    } ad;
    u32 words[4];
} TrailQword;

/*
 * The block of the pooled effect object (MSeObj, main/m_se_obj.h) that the path callbacks of this TU receive,
 * from the entry on: the request MSeFire copied in (link and linkPart give the actor and its coordinate, offset the
 * translation, target and targetPart the end actor and its coordinate), then the work of the path. Its unsigned step
 * count selects one of the trail matrices (the draw reads that halfword as a signed trail index).
 */
typedef struct MEfPathWork MEfPathWork;

struct MEfPathWork {
    MSeFireEntry entry;                  /* +0x00 of the work */
    MGsPacket gsPacket;                  /* +0x40 of the work: GS packet cleared by MGsGPInit */
    unsigned short stepCount;            /* +0x54 of the work: stepped by MEfAdvancePathStep */
    Matrix4 actorMatrix;                 /* +0x60 of the work */
    AlignedVector4 actorTranslation;     /* +0xA0 of the work */
    AlignedVector4 actorCoord;           /* +0xB0 of the work */
    Matrix4 trail[MEF_PATH_TRAIL_COUNT]; /* +0xC0 of the work */
};

typedef struct MEfActorPathObject MEfActorPathObject;

/* The head of MSeObj with three of its mode callbacks typed for this object, then the block. */
struct MEfActorPathObject {
    unsigned short flags; /* +0x00: MSeObj.flags */
    unsigned char unmodeled_02[2];
    unsigned int imageMapper;                        /* +0x04 */
    void (*updateTrail)(MEfActorPathObject *object); /* +0x08: MSeObj.modeProc[0] */
    void (*unusedCallback)(MEfActorPathObject *object); /* +0x0C: MSeObj.modeProc[1], not set */
    void (*drawTrail)(MEfActorPathObject *object);   /* +0x10 */
    void (*advanceStep)(MEfActorPathObject *object); /* +0x14 */
    unsigned char unmodeled_18[8];
    MEfPathWork work; /* +0x20: MSeObj.entry */
};

_Static_assert(offsetof(MEfActorPathObject, updateTrail) == offsetof(MSeObj, modeProc), "callbacks are modeProc");
_Static_assert(offsetof(MEfActorPathObject, work) == offsetof(MSeObj, entry), "the work starts at MSeObj.entry");
_Static_assert(sizeof(MEfActorPathObject) <= sizeof(MSeObj), "the effect object fits in an MSeObj");

void x2_MEfBuildPathCurve(MEfPathWork *work);
void x2_MEfBuildPathKeyframes(MEfPathWork *work);
void x2_MEfUpdatePathTrail(MEfActorPathObject *object);
void x2_MEfAdvancePathStep(MEfActorPathObject *object);
void x2_MEfDrawPathTrail(MEfActorPathObject *object);

/*
 * Creates the path of an actor: the actor matrix is taken from the actor, the
 * curve's start and end are copied from it, the trail matrices are built, and
 * the callbacks of the object are set to the path's update, draw and advance.
 */
int x2_MEfCreateActorPath(MEfActorPathObject *object) {
    MEfPathWork *work;
    Matrix4 *matrix;
    int index;

    work = &object->work;
    matrix = &work->actorMatrix;
    work->stepCount = 0;
    x2_MSeGetActorMatrix(matrix, work->entry.link, work->entry.linkPart);
    x2_MMathTranslateMatrix(matrix, matrix, &work->entry.offset);
    /* The translation row of the actor matrix with w = 1. */
    work->actorTranslation = (AlignedVector4){(*matrix)[3][0], (*matrix)[3][1], (*matrix)[3][2], 1.0f};
    x2_MEfGetActorCoord(&work->actorCoord, work->entry.target, work->entry.targetPart);
    x2_MEfBuildPathCurve(work);
    x2_MEfBuildPathKeyframes(work);
    for (index = MEF_PATH_HEAD_SLOT; index < MEF_PATH_TRAIL_COUNT; index++) {
        QuadwordCopyMatrixT0(work->trail[index], work->trail[0]);
    }
    x2_MGsGPInit(&work->gsPacket, 0, 0);
    object->updateTrail = x2_MEfUpdatePathTrail;
    object->drawTrail = x2_MEfDrawPathTrail;
    object->advanceStep = x2_MEfAdvancePathStep;
    return 1;
}

/*
 * Fills the path curve from the actor: its start and end are the actor translation
 * and the actor coordinate, its middle is the actor matrix applied to an offset along z,
 * and its end offset is the rotated direction from middle to end.
 */
void x2_MEfBuildPathCurve(MEfPathWork *work) {
    MEfPathCurve *curve;
    Vector4 offset;
    Vector4 angles;
    Vector4 targetAngles;
    Matrix4 rotation;

    curve = &x2_mefPathCurve.curve;
    x2_MEfHermitePathInit(curve, 4);
    curve->points[0] = work->actorTranslation;
    curve->points[3] = work->actorCoord;
    offset = (Vector4){0.0f, 0.0f, 0.0f, 1.0f};
    offset.z = x2_MMathCalcDist(&work->actorTranslation, &work->actorCoord) * 0.33333298f;
    x2_MMathApplyMatrix(&curve->points[1], &work->actorMatrix, &offset);
    x2_MMathCalcAngle(&angles, &curve->points[0], &curve->points[1]);
    x2_MMathCalcAngle(&targetAngles, &curve->points[1], &curve->points[3]);
    x2_MMathVectorInterpolation(&angles, &angles, &targetAngles, 0.5f);
    x2_MMathRotateMatrixYX(&rotation, 0, &angles);
    /* Row 3 of the rotation: the middle point with w = 1. */
    rotation[3][0] = curve->points[1].x;
    rotation[3][1] = curve->points[1].y;
    rotation[3][2] = curve->points[1].z;
    rotation[3][3] = 1.0f;
    offset = (Vector4){0.0f, 0.0f, 0.0f, 1.0f};
    offset.z = x2_MMathCalcDist(&curve->points[1], &curve->points[3]) * 0.5f;
    x2_MMathApplyMatrix(&curve->points[2], &rotation, &offset);
}

/*
 * Samples the path curve into its 13 keys: each key is a Hermite point of the
 * curve's segment for key/4, at a fraction of key%4 quarters (the last key uses
 * segment 2 at fraction 1). Then trail matrices 0..11 are built from consecutive
 * key pairs, and trail matrix 12 is a copy of matrix 11 whose position row is
 * key 12.
 */
void x2_MEfBuildPathKeyframes(MEfPathWork *work) {
    MEfKeyedPathCurve *curve;
    int keyIndex;
    Matrix4 *matrix;

    curve = &x2_mefPathCurve.keyed;
    for (keyIndex = 0; keyIndex < MEF_PATH_KEY_COUNT; keyIndex++) {
        int segment;
        int fraction;

        segment = keyIndex / 4;
        fraction = keyIndex % 4;
        if (segment == 3) {
            segment = 2;
            fraction = 4;
        }
        x2_MMathCalcHermiteKeyPrm(&curve->head, segment);
        x2_MMathCalcHermiteKey(&curve->keyPosition[keyIndex], &curve->head, segment, fraction * 0.25f);
    }
    matrix = work->trail;
    for (keyIndex = 0; keyIndex < 12; keyIndex++) {
        x2_MMathCalcLookAtMatrix(matrix + keyIndex, &curve->keyPosition[keyIndex], &curve->keyPosition[keyIndex + 1],
                              &curve->keyPosition[keyIndex], 0.0f);
    }
    QuadwordCopyMatrixT0(work->trail[12], work->trail[11]);
    /* Row 3 of trail matrix 12: key 12 with w = 1. */
    work->trail[12][3][0] = curve->keyPosition[12].x;
    work->trail[12][3][1] = curve->keyPosition[12].y;
    work->trail[12][3][2] = curve->keyPosition[12].z;
    work->trail[12][3][3] = 1.0f;
}

/*
 * Moves the three oldest trail matrices one slot up, then copies the matrix the
 * step selects into slot 13, unless the last value is set or the step is 13
 * or above.
 */
void x2_MEfUpdatePathTrail(MEfActorPathObject *object) {
    MEfPathWork *work;
    int slotIndex;
    int count;
    int trailIndex;

    work = &object->work;
    if (x2_ov01EffectPauseGet() != 0) {
        return;
    }
    /* Trail matrices 16, 15 and 14 take the one before them. */
    slotIndex = MEF_PATH_TRAIL_COUNT - 1;
    for (count = 3; count > 0; count--) {
        QuadwordCopyMatrixT0(&work->trail[slotIndex], &work->trail[slotIndex - 1]);
        slotIndex--;
    }
    trailIndex = (short)work->stepCount;
    if (trailIndex < MEF_PATH_GROW_STEPS) {
        QuadwordCopyMatrixT0(work->trail[MEF_PATH_HEAD_SLOT], &work->trail[trailIndex]);
    }
}

/* A packed RGBAQ quadword (R, G, B, A in words 0 to 3; Q 0). */
#define MEF_RGBAQ(r, g, b, a) (((Quadword)(a) << 96) | ((Quadword)(b) << 64) | ((Quadword)(g) << 32) | (Quadword)(r))

/*
 * Drawing of the trail (m_ef_draw.h). The original wrote a packet of the graphics chip: the state, then one tag per
 * strip with a fixed count of vertex pairs. Each strip here is drawn once its last pair is added.
 */
static MEfDraw mefActorPathDraw;
/* The pairs the open strip still awaits (the NLOOP of its tag). */
static int mefActorPathPairsLeft;

/*
 * The state of the trail from the original's register values: test (alpha test greater than 0, depth test greater
 * or equal), zbuf (the depth write masked) and alpha ((Cs - 0) * As + Cd, additive by the source alpha).
 */
static void mefActorPathEmitSetup(u64 test, u64 zbuf, u64 alpha) {
    mefDrawSetup(&mefActorPathDraw, test, zbuf, alpha);
    mefActorPathPairsLeft = 0;
}

/*
 * Opens one strip of loops vertex pairs with the primitive prim (MEF_GS_STRIP_PRIM 0x4C: triangle strip, Gouraud
 * shading, alpha blending). regCount and registers (RGBAQ, XYZ2, RGBAQ, XYZ2) say that each loop is a coloured pair.
 */
static void mefActorPathEmitStripTag(int prim, int regCount, u64 registers, int loops) {
    (void)regCount;
    (void)registers;
    mefDrawOpen(&mefActorPathDraw, (prim & 7) == X2_DRAW_LINE_STRIP ? X2_DRAW_LINE_STRIP : X2_DRAW_TRIANGLE_STRIP,
                (prim & 0x40) != 0);
    mefActorPathPairsLeft = loops;
}

/*
 * Adds one vertex pair to the strip: the inner vertex in colour[0] and the outer one in colour[1], the points
 * MMathRotTransPersClip projected; a vertex with MEF_GS_XYZ_ADC in word 3 closes no triangle. The last pair of the
 * strip draws it.
 */
static void mefActorPathEmitStripPair(const TrailQword colour[2], const MEfGsVertex vertex[2]) {
    mefDrawAdd(&mefActorPathDraw, &vertex[0], colour[0].words);
    mefDrawAdd(&mefActorPathDraw, &vertex[1], colour[1].words);
    if (--mefActorPathPairsLeft == 0) {
        mefDrawClose(&mefActorPathDraw);
    }
}

/* RGBAQ of the two edges of the growing path. */
static const Quadword mefTrailGrowColors[2] = {
    MEF_RGBAQ(0x80, 0x20, 0x60, 0x80),
    MEF_RGBAQ(0x20, 0x00, 0x10, 0x80),
};

/* RGBAQ of the two edges of the path head. */
static const Quadword mefTrailHeadColors[2] = {
    MEF_RGBAQ(0x48, 0x10, 0x30, 0xFF),
    MEF_RGBAQ(0x10, 0x00, 0x00, 0xFF),
};

/* The cross-section of the trail: the offset of each of its four edges from the path. */
static const AlignedVector4 mefTrailSection[MEF_TRAIL_SECTIONS] = {
    {0.02f, 0.0f, 0.9f, 1.0f},
    {0.04f, 0.0f, 0.7f, 1.0f},
    {0.039f, 0.0f, 0.5f, 1.0f},
    {0.012f, 0.0f, -0.3f, 1.0f},
};

/*
 * Draw callback of the path trail. After the GS state, while the path is still
 * growing (step below 13), twenty strips of four vertex pairs sweep the trail
 * matrix of the step around its z axis and fade the first colour. Then four
 * strips join the last four trail matrices, fading both colours.
 */
void x2_MEfDrawPathTrail(MEfActorPathObject *object) {
    AlignedVector4 offset;
    Matrix4 rotation;
    Vector4 inner;
    Vector4 outer;
    MEfGsVertex edgeVertex[2];
    TrailQword edgeColour[2];
    MEfPathWork *work;
    MGsPacket *packet;
    struct XglCamera *camera;
    Matrix4 *view;
    short step;
    int adcCountdown;
    int i;
    int slotIndex;
    int sectionIndex;
    float angle;
    float sweep;

    work = &object->work;
    packet = &object->work.gsPacket;
    step = work->stepCount;
    camera = x2_MEfCamParams.camera;
    view = &x2_MEfCamParams.viewMatrix;
    x2_MGsGPInit(packet, 0, 0);
    mefActorPathEmitSetup(MEF_GS_TEST_1_ATE_ATST_GREATER_ZGEQUAL, MEF_GS_ZBUF_1_NO_DEPTH_WRITE, MEF_GS_ALPHA_1_ADDITIVE);

    if (step < MEF_PATH_GROW_STEPS) {
        angle = 0.0f;
        for (i = 0; i < MEF_TRAIL_GROW_STRIPS; i++) {
            mefActorPathEmitStripTag(MEF_GS_STRIP_PRIM, 4, MEF_GS_STRIP_REGS, 4);
            adcCountdown = 0;
            x2_MMathRotateMatrixZ(&rotation, &work->trail[step], angle);
            if (i & 1) {
                sweep = MEF_TRAIL_SWEEP_ANGLE;
            } else {
                sweep = -MEF_TRAIL_SWEEP_ANGLE;
            }
            edgeColour[0].whole = mefTrailGrowColors[0];
            edgeColour[1].whole = mefTrailGrowColors[1];
            for (sectionIndex = 0; sectionIndex < MEF_TRAIL_SECTIONS; sectionIndex++) {
                offset = mefTrailSection[sectionIndex];
                x2_MMathApplyMatrix(&outer, &rotation, &offset);
                offset.x = 0.0f;
                x2_MMathApplyMatrix(&inner, &rotation, &offset);
                x2_MMathRotateMatrixZ(&rotation, &rotation, sweep);
                if (x2_MMathRotTransPersClip(&edgeVertex[0].vector, camera, view, &inner) != 0) {
                    adcCountdown = 2;
                } else if (adcCountdown != 0) {
                    edgeVertex[0].words[3] = MEF_GS_XYZ_ADC;
                    adcCountdown--;
                }
                if (x2_MMathRotTransPersClip(&edgeVertex[1].vector, camera, view, &outer) != 0) {
                    adcCountdown = 2;
                } else if (adcCountdown != 0) {
                    edgeVertex[1].words[3] = MEF_GS_XYZ_ADC;
                    adcCountdown--;
                }
                mefActorPathEmitStripPair(edgeColour, edgeVertex);
                edgeColour[0].words[3] = edgeColour[0].words[3] * MEF_TRAIL_GROW_FADE_PERCENT / 100;
            }
            angle += MEF_TRAIL_GROW_ANGLE_STEP;
        }
    }

    angle = 0.0f;
    for (i = 0; i < MEF_TRAIL_HEAD_STRIPS; i++) {
        mefActorPathEmitStripTag(MEF_GS_STRIP_PRIM, 4, MEF_GS_STRIP_REGS, 4);
        adcCountdown = 0;
        edgeColour[0].whole = mefTrailHeadColors[0];
        edgeColour[1].whole = mefTrailHeadColors[1];
        for (slotIndex = 0; slotIndex < MEF_TRAIL_HEAD_SLOTS; slotIndex++) {
            x2_MMathRotateMatrixZ(&rotation, &work->trail[MEF_PATH_HEAD_SLOT + slotIndex], angle);
            Vu0SetOrigin(&offset);
            if (slotIndex < MEF_TRAIL_HEAD_SLOTS - 1) {
                offset.x = -0.003f;
            }
            x2_MMathApplyMatrix(&inner, &rotation, &offset);
            Vu0SetOrigin(&offset);
            if (slotIndex < MEF_TRAIL_HEAD_SLOTS - 1) {
                offset.x = 0.026f;
            }
            x2_MMathApplyMatrix(&outer, &rotation, &offset);
            if (x2_MMathRotTransPersClip(&edgeVertex[0].vector, camera, view, &inner) != 0) {
                adcCountdown = 2;
            } else if (adcCountdown != 0) {
                edgeVertex[0].words[3] = MEF_GS_XYZ_ADC;
                adcCountdown--;
            }
            if (x2_MMathRotTransPersClip(&edgeVertex[1].vector, camera, view, &outer) != 0) {
                adcCountdown = 2;
            } else if (adcCountdown != 0) {
                edgeVertex[1].words[3] = MEF_GS_XYZ_ADC;
                adcCountdown--;
            }
            mefActorPathEmitStripPair(edgeColour, edgeVertex);
            edgeColour[0].words[3] = edgeColour[0].words[3] * MEF_TRAIL_HEAD_FADE_PERCENT / 100;
            edgeColour[1].words[3] = edgeColour[1].words[3] * MEF_TRAIL_HEAD_FADE_PERCENT / 100;
        }
        angle += MEF_TRAIL_HEAD_ANGLE_STEP;
    }
    x2_MGsGPTerm(&work->gsPacket);
}

/*
 * Post-process callback. Runs only while ov01EffectPauseGet returns 0; counts one
 * step and ends the effect once the step reaches 17 (0x11).
 */
void x2_MEfAdvancePathStep(MEfActorPathObject *object) {
    MEfPathWork *work;
    int nextStepCount;

    work = &object->work;
    if (x2_ov01EffectPauseGet() != 0) {
        return;
    }
    nextStepCount = work->stepCount + 1;
    work->stepCount = nextStepCount;
    if ((short)nextStepCount >= MEF_PATH_LIFETIME_STEPS) {
        x2_MSeObjRequestFree(object);
    }
}
