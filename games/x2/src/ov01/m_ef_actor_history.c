#include "common.h"
#include "shared.h"
#include "main/m_math.h"
#include "ov01/m_ef.h"
#include "vu0_macro.h"
#include "quadword.h"
#include "ov01/m_gs.h"
#include "main/m_se_obj.h"
#include "main/sm_initilize.h"
#include "ov01/m_ef_draw.h"

/* Samples of one history effect: one history entry, one path sample and one direction each. */
#define MEF_HISTORY_SAMPLES 19
/* Rings that the draw callback MEfDrawHistoryRings sweeps around the path. */
#define MEF_HISTORY_RINGS 8
/* Ring angle step (pi/4), sweep per status step (pi/60), angle between samples (pi/6) and the ribbon half width. */
#define MEF_HISTORY_RING_ANGLE_STEP 0.7853981f
#define MEF_HISTORY_SWEEP_STEP 0.05235988f
#define MEF_HISTORY_SAMPLE_ANGLE 0.5235988f
#define MEF_HISTORY_RIBBON_WIDTH 0.25f
/* MEfAdvanceHistoryStep ends the effect once the incremented step reaches this value. */
#define MEF_HISTORY_LIFETIME_STEPS 0x27
/* Status word of entry 0: active on the steps before MEF_HISTORY_STATUS_END_STEP, START on step 0,
 * FLAG added on step MEF_HISTORY_STATUS_FLAG_STEP. */
#define MEF_HISTORY_STATUS_ACTIVE 1
#define MEF_HISTORY_STATUS_START 0x11
#define MEF_HISTORY_STATUS_FLAG 0x20
#define MEF_HISTORY_STATUS_FLAG_STEP 0x13
#define MEF_HISTORY_STATUS_END_STEP 0x14

/*
 * Fire type 13: a ribbon spiral that follows the actor history.
 *
 * The work record is the block of the effect object (MSeObj.entry on): the request MSeFire copied in (its link is
 * the first actor and linkPart its coordinate, offset the translation applied by MMathTranslateMatrix, target the
 * end actor and targetPart its coordinate), then the history state. History entry 0 is the status word.
 */
typedef struct MEfHistoryWork MEfHistoryWork;

struct MEfHistoryWork {
    MSeFireEntry entry;
    MGsPacket gsPacket;       /* GS packet cleared by MGsGPInit */
    unsigned short stepCount; /* frames since creation */
    Vector4 actorPosition;    /* row 3 of the actor matrix (w = 1), copied by the creator */
    Vector4 actorCoord;       /* MEfGetActorCoord output */
    Matrix4 actorMatrix;      /* MSeGetActorMatrix output */
    short history[MEF_HISTORY_SAMPLES];          /* entry 0 is the status word */
    Vector4 pathSamples[MEF_HISTORY_SAMPLES];    /* the path samples (MEfBuildPathSamples) */
    Vector4 pathDirections[MEF_HISTORY_SAMPLES]; /* the 18 directions, then a copy of the last */
};

/* The effect object: the head of MSeObj (main/m_se_obj.h) with its mode callbacks, then the work record. */
typedef struct MEfHistoryObject MEfHistoryObject;

struct MEfHistoryObject {
    unsigned short flags; /* MSeObj.flags */
    unsigned char unmodeled_02[2];
    unsigned int imageMapper;                          /* MSeObj.imageMapper */
    void (*statusCallback)(MEfHistoryObject *object);  /* MSeObj.modeProc[0]: MEfUpdatePathStatus */
    void (*modeProc1)(MEfHistoryObject *object);       /* MSeObj.modeProc[1], not set by this effect */
    void (*frameCallback)(MEfHistoryObject *object);   /* MSeObj.modeProc[2]: MEfDrawHistoryRings, the draw */
    void (*advanceCallback)(MEfHistoryObject *object); /* MSeObj.modeProc[3]: MEfAdvanceHistoryStep */
    unsigned char unmodeled_18[8];
    MEfHistoryWork work; /* MSeObj.entry */
};

_Static_assert(offsetof(MEfHistoryObject, statusCallback) == offsetof(MSeObj, modeProc), "callbacks are modeProc");
_Static_assert(offsetof(MEfHistoryObject, work) == offsetof(MSeObj, entry), "the work starts at MSeObj.entry");
_Static_assert(sizeof(MEfHistoryObject) <= sizeof(MSeObj), "the effect object fits in an MSeObj");

void x2_MEfAdvanceHistoryStep(MEfHistoryObject *object);
void x2_MEfDrawHistoryRings(MEfHistoryObject *object);
void x2_MEfUpdatePathStatus(MEfHistoryObject *object);
void x2_MEfBuildHistoryCurve(MEfHistoryWork *work);
void x2_MEfBuildPathSamples(MEfHistoryWork *work);

/* The two ring vertex colours, defined at the end of this file. */
extern const MEfGsColor x2_mefRingColors[2];

/*
 * Effect creator: clears the work record, builds the actor matrix and its row 3
 * point, the coordinate and the path samples and directions, then installs the
 * three per-frame callbacks. Returns 1.
 */
int x2_MEfCreateActorHistory(MEfHistoryObject *object) {
    MEfHistoryWork *work;

    work = &object->work;
    work->stepCount = 0;
    x2_MSeGetActorMatrix(&work->actorMatrix, work->entry.link, work->entry.linkPart);
    x2_MMathTranslateMatrix(&work->actorMatrix, &work->actorMatrix, &work->entry.offset);
    Vu0MMathCopyPoint(&work->actorPosition, work->actorMatrix[3]);
    x2_MEfGetActorCoord(&work->actorCoord, work->entry.target, work->entry.targetPart);
    memset(work->history, 0, sizeof(work->history));
    memset(work->pathSamples, 0, sizeof(work->pathSamples));
    memset(work->pathDirections, 0, sizeof(work->pathDirections));
    x2_MEfBuildHistoryCurve(work);
    x2_MEfBuildPathSamples(work);
    x2_MGsGPInit(&work->gsPacket, 0, 0);
    object->statusCallback = x2_MEfUpdatePathStatus;
    object->frameCallback = x2_MEfDrawHistoryRings;
    object->advanceCallback = x2_MEfAdvanceHistoryStep;
    return 1;
}

/*
 * Fills the path curve of the history effect from the actor position and the actor
 * coordinate, the same way MEfBuildPathCurve does for the path effect: the middle is the
 * actor matrix applied to an offset along z, and the end offset is the rotated direction
 * from middle to end.
 */
void x2_MEfBuildHistoryCurve(MEfHistoryWork *work) {
    AlignedVector4 translation;
    AlignedVector4 angles;
    AlignedVector4 targetAngles;
    Matrix4 rotation;
    MEfPathCurve *curve;
    Vector4 *startPosition;
    Vector4 *midPosition;
    Vector4 *endPosition;
    float length;

    curve = &x2_mefPathCurve.curve;
    startPosition = &curve->points[0];
    x2_MEfHermitePathInit(curve, 4);
    QuadwordCopy(startPosition, &work->actorPosition);
    QuadwordCopy(&curve->points[3], &work->actorCoord);
    Vu0SetOrigin(&translation);
    midPosition = &curve->points[1];
    length = x2_MMathCalcDist(&work->actorPosition, &work->actorCoord);
    translation.z = length * 0.333333f;
    x2_MMathApplyMatrix(midPosition, &work->actorMatrix, &translation);
    x2_MMathCalcAngle(&angles, startPosition, midPosition);
    endPosition = &curve->points[3];
    x2_MMathCalcAngle(&targetAngles, midPosition, endPosition);
    x2_MMathVectorInterpolation(&angles, &angles, &targetAngles, 0.5f);
    x2_MMathRotateMatrixYX(&rotation, 0, &angles);
    Vu0MMathSetTranslation(rotation, midPosition);
    Vu0SetOrigin(&translation);
    length = x2_MMathCalcDist(midPosition, endPosition);
    translation.z = length * 0.5f;
    x2_MMathApplyMatrix(&curve->points[2], &rotation, &translation);
}

/*
 * Builds the 19 path samples along the curve (Hermite keys at 1/6 steps) and the
 * 18 directions between consecutive samples; the last direction repeats.
 */
void x2_MEfBuildPathSamples(MEfHistoryWork *work) {
    Matrix4 frame;
    MEfPathCurve *curve = &x2_mefPathCurve.curve;
    Vector4 *store;
    Vector4 *samples;
    int index;

    QuadwordCopyMatrixT0(frame, &work->actorMatrix);
    Vu0MMathSetTranslation(frame, &x2_MMathUnitVector);
    samples = work->pathSamples;
    for (index = 0; index < MEF_HISTORY_SAMPLES; index++) {
        int segment;
        int step;
        AlignedVector4 sample;

        segment = index / 6;
        step = index % 6;
        if (segment == 3) {
            segment = 2;
            step = 6;
        }
        x2_MMathCalcHermiteKeyPrm(curve, segment);
        x2_MMathCalcHermiteKey(&sample, curve, segment, (1.0f / 6.0f) * step);
        store = samples + index;
        QuadwordCopy(store, &sample);
    }
    for (index = 0; index < MEF_HISTORY_SAMPLES - 1; index++) {
        x2_MMathCalcAngle(&work->pathDirections[index], &work->pathSamples[index], &work->pathSamples[index + 1]);
    }
    QuadwordCopyT0(&work->pathDirections[MEF_HISTORY_SAMPLES - 1], &work->pathDirections[MEF_HISTORY_SAMPLES - 2]);
}

/*
 * Status callback. While the effect runs, the status word (history[0]) follows
 * the step count: 1 on steps 0 to 19, 0x11 on step 0 and bit 0x20 added on step
 * 19 (0x13).
 * Step 20 and later clear it.
 */
void x2_MEfUpdatePathStatus(MEfHistoryObject *object) {
    MEfHistoryWork *work;
    short stepCount;

    work = &object->work;
    if (x2_ov01EffectPauseGet() == 0) {
        stepCount = work->stepCount;
        work->history[0] = 0;
        if (stepCount < MEF_HISTORY_STATUS_END_STEP) {
            work->history[0] = MEF_HISTORY_STATUS_ACTIVE;
            if (stepCount == 0) {
                work->history[0] = MEF_HISTORY_STATUS_START;
            }
            if (stepCount == MEF_HISTORY_STATUS_FLAG_STEP) {
                work->history[0] |= MEF_HISTORY_STATUS_FLAG;
            }
        }
    }
}

/* The drawing of the history rings (m_ef_draw.h). */
static MEfDraw mefHistoryDraw;

/*
 * The state of the rings: no alpha test, depth test greater or equal, no depth write, additive blending by the
 * source alpha ((Cs - 0) * As + Cd), the original's TEST_1 0x5000C, ZBUF_1 0x131000000 and ALPHA_1 0x48.
 */
static void MEfHistoryEmitSetup(void) {
    mefDrawSetup(&mefHistoryDraw, MEF_GS_TEST_1_ZGEQUAL, MEF_GS_ZBUF_1_NO_DEPTH_WRITE, MEF_GS_ALPHA_1_ADDITIVE);
}

/* Opens the strip of one ring: a Gouraud-shaded, blended triangle strip without texture (the original's PRIM 0x4C). */
static void MEfHistoryEmitStripOpen(void) {
    mefDrawOpen(&mefHistoryDraw, X2_DRAW_TRIANGLE_STRIP, 1);
}

/*
 * Adds the two vertices of a sample to the ring's strip: first in colour0 (mefRingColors[0]) and second in colour1
 * (mefRingColors[1]), the points MMathRotTransPersClip projected. A vertex with MEF_GS_XYZ_ADC in its last word
 * closes no triangle.
 */
static void MEfHistoryEmitStripPair(const MEfGsColor *colour0, const MEfGsVertex *first, const MEfGsColor *colour1,
                                    const MEfGsVertex *second) {
    mefDrawAdd(&mefHistoryDraw, first, colour0->rgba);
    mefDrawAdd(&mefHistoryDraw, second, colour1->rgba);
}

/* Draws the ring's strip of pairCount pairs. The draw does not call it for a ring without pair: the next open
 * starts a new strip, as the original's next tag overwrote the open one. */
static void MEfHistoryEmitStripClose(int pairCount) {
    (void)pairCount;
    mefDrawClose(&mefHistoryDraw);
}

/*
 * Draw callback of the history effect. After the GS state (TEST, ZBUF and ALPHA) it
 * draws MEF_HISTORY_RINGS strips. Each strip runs over the path samples
 * whose history entry is set, two vertices per sample, and the ring angle grows per sample.
 * Clipped vertices get the ADC flag. MGsGPTerm ends the packet.
 */
void x2_MEfDrawHistoryRings(MEfHistoryObject *object) {
    Matrix4 sampleMatrix;
    Vector4 transformed;
    MEfGsVertex firstVertex;
    MEfGsVertex secondVertex;
    Vector4 edgeOffset;
    MEfHistoryWork *work;
    MGsPacket *setupPacket;
    struct XglCamera *camera;
    Matrix4 *view;
    float angle;
    Vector4 *direction;
    Vector4 *position;
    Vector4 *origin;
    Vector4 *edgePoint;
    float width;
    int adcCountdown;
    int quadCount;
    int ring;
    int sampleIndex;
    MGsPacket *stripPacket;

    camera = x2_MEfCamParams.camera;
    view = &x2_MEfCamParams.viewMatrix;
    setupPacket = &object->work.gsPacket;
    x2_MGsGPInit(setupPacket, 0, 0);
    work = &object->work;
    MEfHistoryEmitSetup();
    origin = &edgeOffset;
    Vu0SetOrigin(origin);
    edgeOffset.x = 0.1f;
    for (ring = 0; ring < MEF_HISTORY_RINGS; ring++) {
        quadCount = 0;
        adcCountdown = 0;
        stripPacket = &work->gsPacket;
        MEfHistoryEmitStripOpen();
        angle = ring * MEF_HISTORY_RING_ANGLE_STEP + (short)work->stepCount * MEF_HISTORY_SWEEP_STEP;
        for (sampleIndex = 0; sampleIndex < MEF_HISTORY_SAMPLES;) {
            if (work->history[sampleIndex] != 0) {
                direction = &work->pathDirections[sampleIndex];
                position = &work->pathSamples[sampleIndex];
                direction->z = angle;
                x2_MMathRotateMatrixYXZ(&sampleMatrix, 0, direction);
                Vu0MMathSetTranslation(sampleMatrix, position);
                if ((work->history[sampleIndex] & 0x30) != 0 || sampleIndex == 0 ||
                    sampleIndex == MEF_HISTORY_SAMPLES - 1) {
                    width = 0.0f;
                } else {
                    width = MEF_HISTORY_RIBBON_WIDTH;
                }
                edgeOffset.z = width;
                edgePoint = &transformed;
                x2_MMathApplyMatrix(edgePoint, &sampleMatrix, origin);
                if (x2_MMathRotTransPersClip(&firstVertex.vector, camera, view, edgePoint) != 0) {
                    adcCountdown = 2;
                } else if (adcCountdown != 0) {
                    adcCountdown--;
                    firstVertex.words[3] = MEF_GS_XYZ_ADC;
                }
                edgeOffset.z = -width;
                x2_MMathApplyMatrix(edgePoint, &sampleMatrix, origin);
                if (x2_MMathRotTransPersClip(&secondVertex.vector, camera, view, edgePoint) != 0) {
                    adcCountdown = 2;
                } else if (adcCountdown != 0) {
                    adcCountdown--;
                    secondVertex.words[3] = MEF_GS_XYZ_ADC;
                }
                quadCount++;
                MEfHistoryEmitStripPair(&x2_mefRingColors[0], &firstVertex, &x2_mefRingColors[1], &secondVertex);
            }
            sampleIndex++;
            angle += -MEF_HISTORY_SAMPLE_ANGLE;
        }
        if (quadCount > 0) {
            MEfHistoryEmitStripClose(quadCount);
        }
    }
    x2_MGsGPTerm(stripPacket);
}

/*
 * Returns unless ov01EffectPauseGet reports 0. Otherwise shifts history[0..17] up
 * by one entry, advances the step counter, and calls MSeObjRequestFree once the
 * incremented step reaches 0x27.
 */
void x2_MEfAdvanceHistoryStep(MEfHistoryObject *object) {
    MEfHistoryWork *work;
    short nextStep;
    int index;

    work = &object->work;
    if (x2_ov01EffectPauseGet() != 0) {
        return;
    }
    index = MEF_HISTORY_SAMPLES - 1;
    do {
        work->history[index] = work->history[index - 1];
        index -= 1;
    } while (index > 0);
    nextStep = (short)(work->stepCount + 1);
    work->stepCount = work->stepCount + 1;
    if (nextStep >= MEF_HISTORY_LIFETIME_STEPS) {
        x2_MSeObjRequestFree(object);
    }
}

/* RGBAQ colours of the outer and inner ring vertices: R, G, B, A. */
const MEfGsColor x2_mefRingColors[2] = {
    {.rgba = {0x80, 0x58, 0x20, 0x60}},
    {.rgba = {0x30, 0x10, 0x00, 0x20}},
};
