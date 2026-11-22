#include "common.h"
#include "main/m_se_obj.h"
#include "shared.h"
#include "ov01/m_ef.h"
#include "main/m_math.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "main/nml_model_set.h"
#include "ov01/m_gs.h"
#include "ov01/m_ef_draw.h"

typedef int s32;

typedef long long s64;

#define MEF_SWAY_ALPHA_KEEP_PERCENT 65
/* Arms of one sway object and sample points per arm. */
#define MEF_SWAY_ARMS 5
#define MEF_SWAY_SAMPLES 7

/* Arm angles and steps of the sway. */
#define MEF_SWAY_START_ANGLE 0.69813168f /* 40 degrees, radians: random tilt at creation */
#define MEF_DEG_TO_RAD 0.0174532924f
#define MEF_SWAY_FLOOR_HEIGHT 0.02
#define MEF_SWAY_HISTORY_STEP 16    /* the sample history shifts from here on */
#define MEF_SWAY_REACH_STEP 15      /* the arms switch from spread to reach; placed here */
#define MEF_SWAY_TWIST_GROW_STEPS 6 /* the twist of the spread grows for these steps */
#define MEF_SWAY_FADE_STEP 76       /* the scale fades from here on */
#define MEF_SWAY_END_STEP 0x53      /* the object is freed here */

/*
 * The block of the sway object (MSeObj.entry on): the request MSeFire copied in (its owner is the actor, ownerPart
 * the coordinate, offset the translation), then the packet, step counter, matrix and position, five missile matrices
 * and points, a 5x7 sample array, arm and yaw-rate arrays and five vectors.
 */
typedef struct MEfSwayBlock {
    MSeFireEntry entry;
    MGsPacket packet;
    unsigned short step;
    Matrix4 matrix;
    Vector4 position;
    Matrix4 missileMatrices[MEF_SWAY_ARMS]; /* the missile matrices */
    Vector4 points[MEF_SWAY_ARMS];
    Vector4 samples[MEF_SWAY_ARMS][MEF_SWAY_SAMPLES];
    float modelOpacity; /* opacity of the model */
    union {
        float wave[10];
        union {
            struct {
                float push;                 /* z push of every arm until step 15 */
                float twist[MEF_SWAY_ARMS]; /* z turn of each arm per step */
            } spread;
            struct {
                float length[MEF_SWAY_ARMS]; /* arm length from step 15 */
                float speed[MEF_SWAY_ARMS];  /* its growth per step */
            } reach;
        } arms; /* the two phases share the floats */
    };
    union {
        Vector4 vecs[MEF_SWAY_ARMS];     /* the arms' x/y turns */
        float vecAxes[MEF_SWAY_ARMS][4]; /* the same turns by axis */
    };
    float yawRates[MEF_SWAY_ARMS]; /* yaw rate of each arm */
} MEfSwayBlock;

/* The sway object: the head of MSeObj (main/m_se_obj.h) with its four mode callbacks, then the block. */
typedef struct MEfSwayObject {
    unsigned short flags; /* MSeObj.flags */
    unsigned char unmodeled_02[2];
    s32 slot;                                     /* MSeObj.imageMapper: effect slot passed to svGetPrmFromName */
    void (*callbacks[4])(struct MEfSwayObject *); /* MSeObj.modeProc */
    unsigned char unmodeled_18[8];
    MEfSwayBlock block; /* MSeObj.entry */
} MEfSwayObject;

_Static_assert(offsetof(MEfSwayObject, slot) == offsetof(MSeObj, imageMapper), "slot is MSeObj.imageMapper");
_Static_assert(offsetof(MEfSwayObject, callbacks) == offsetof(MSeObj, modeProc), "callbacks are modeProc");
_Static_assert(offsetof(MEfSwayObject, block) == offsetof(MSeObj, entry), "the block starts at MSeObj.entry");
_Static_assert(sizeof(MEfSwayObject) <= sizeof(MSeObj), "the effect object fits in an MSeObj");

/* The two edge points of the sway, then four words (0x30, 0x50, 0x60, 0xa0): the R, G, B and A values the
 * strands start with. */
typedef struct MEfSwayEdgeTable {
    Vector4 points[2];
    unsigned int words[4];
} MEfSwayEdgeTable;

extern const MEfSwayEdgeTable x2_mefSwayEdgePoints;

void x2_MEfDrawSwayMissiles(MEfSwayObject *object);
void x2_MEfDrawSwayStrands(MEfSwayObject *object);
void x2_MEfAdvanceSway(MEfSwayObject *object);
void x2_MEfUpdateSway(MEfSwayObject *object);

/* PORT: the values that move between two logic frames: the missiles, the samples of the strands and the fade of the
 * models. */
static const MSeShownValues mefSwayShownValues[] = {
    {offsetof(MEfSwayObject, block.missileMatrices), MEF_SWAY_ARMS, MSE_SHOWN_MATRICES},
    {offsetof(MEfSwayObject, block.samples), MEF_SWAY_ARMS * MEF_SWAY_SAMPLES, MSE_SHOWN_POINTS},
    {offsetof(MEfSwayObject, block.modelOpacity), 1, MSE_SHOWN_FLOATS},
};
static const MSeShownForm mefSwayShownForm = {mefSwayShownValues, 3, offsetof(MEfSwayObject, block.step)};

int x2_MEfCreateSway(MEfSwayObject *object) {
    MEfSwayBlock *block;
    Matrix4 baseMatrix;
    Matrix4 armMatrix;
    int i;
    int j;
    float sign;

    block = &object->block;
    block->step = 0;
    x2_MSeGetActorMatrix(&baseMatrix, block->entry.owner, block->entry.ownerPart);
    x2_MMathTranslateMatrix(&baseMatrix, &baseMatrix, &block->entry.offset);
    QuadwordCopyMatrixT0(block->matrix, baseMatrix);
    Vu0MMathCopyPoint(&block->position, baseMatrix[3]);

    for (i = 0; i < MEF_SWAY_ARMS; i++) {
        x2_MMathRotateMatrixY(&armMatrix, &baseMatrix, x2_MMathMakeRandomSigned() * MEF_SWAY_START_ANGLE);
        x2_MMathRotateMatrixX(&armMatrix, &armMatrix, x2_MMathMakeRandomSigned() * MEF_SWAY_START_ANGLE);
        QuadwordCopyMatrixT0(block->missileMatrices[i], armMatrix);
        Vu0MMathCopyPoint(&block->points[i], armMatrix[3]);
        for (j = 0; j < MEF_SWAY_SAMPLES; j++) {
            Vu0MMathCopyPoint(&block->samples[i][j], armMatrix[3]);
        }
    }

    block->modelOpacity = 1.0f;
    block->wave[0] = 0.5f;
    for (i = 0; i < MEF_SWAY_ARMS; i++) {
        sign = -MEF_DEG_TO_RAD;
        if (!(x2_MMathRandomNext() & 1)) {
            sign = MEF_DEG_TO_RAD;
        }
        block->wave[1 + i] = sign;
    }

    x2_MGsGPInit(&block->packet, 0, 0);
    object->callbacks[0] = x2_MEfUpdateSway;
    object->callbacks[1] = x2_MEfDrawSwayMissiles;
    object->callbacks[2] = x2_MEfDrawSwayStrands;
    object->callbacks[3] = x2_MEfAdvanceSway;
    x2_MSeObjShowForm(object, &mefSwayShownForm);
    return 1;
}

void x2_MEfUpdateSway(MEfSwayObject *object) {
    MEfSwayBlock *block;
    Vector4 armTip;
    float jitterAngle;
    float *armSpeed;
    int i;
    int j;

    block = &object->block;
    if (x2_ov01EffectPauseGet() != 0) {
        return;
    }
    if ((short)block->step >= MEF_SWAY_HISTORY_STEP) {
        for (i = 0; i < MEF_SWAY_ARMS; i++) {
            for (j = MEF_SWAY_SAMPLES - 1; j > 0; j--) {
                QuadwordCopy(&block->samples[i][j], &block->samples[i][j - 1]);
            }
            Vu0MMathCopyPoint(&block->samples[i][0], block->missileMatrices[i][3]);
        }
    }
    if ((short)block->step == MEF_SWAY_REACH_STEP) {
        armSpeed = &block->wave[5];
        for (i = 0; i < MEF_SWAY_ARMS; i++) {
            Vu0MMathCopyPoint(&armTip, block->missileMatrices[i][3]);
            block->wave[i] = x2_MMathCalcDist(&block->position, &armTip);
            armSpeed[i] = 0.1f;
            x2_MMathCalcAngle(&block->vecs[i], &block->position, &armTip);
            jitterAngle = x2_MMathMakeRandomSigned() * 4.0f + 16.0f;
            block->yawRates[i] = (x2_MMathRandomNext() & 1) ? jitterAngle * -MEF_DEG_TO_RAD : jitterAngle * MEF_DEG_TO_RAD;
            Vu0MMathCopyPoint(&armTip, block->missileMatrices[i][3]);
            x2_MMathRotateMatrixYX(&block->missileMatrices[i], 0, &block->vecs[i]);
            Vu0MMathSetTranslation(block->missileMatrices[i], &armTip);
            for (j = 0; j < MEF_SWAY_SAMPLES; j++) {
                Vu0MMathCopyPoint(&block->samples[i][j], block->missileMatrices[i][3]);
            }
        }
    }
    if ((short)block->step >= MEF_SWAY_FADE_STEP) {
        block->modelOpacity *= 0.8f;
    }
}

extern s64 x2_mefStencilAlphaA;
extern const char x2_mefStencilModelNameA[];

extern const Vector4 x2_mefSwayArmAngles;

/* Stencil A and sway data of the rodata: the model name table, the sway edge table, the arm angles. */
const char x2_mefStencilModelNameA[16] = "missile.pxy";

const MEfSwayEdgeTable x2_mefSwayEdgePoints = {
    {{-0.018f, 0.0f, 0.0f, 1.0f}, {0.018f, 0.0f, 0.0f, 1.0f}},
    {0x30, 0x50, 0x60, 0xa0},
};

const Vector4 x2_mefSwayArmAngles = {1.5707964f, 1.5707964f, 1.5707964f, 1.0f};
/* Five passes of the stencil draw (the loop counter runs from 4 down to -1). The
 * parameter record (8 ints) is looked up by slot; params[4] and params[5] feed the
 * two calls after the model setup. */
void x2_MEfDrawSwayMissiles(MEfSwayObject *object) {
    MEfSwayBlock *block;
    SvTexParam params;
    Matrix4 *missileCursor;
    s32 remaining;

    block = &object->block;
    x2_svGetPrmFromName(x2_mefStencilModelNameA, object->slot, &params);
    missileCursor = block->missileMatrices;
    remaining = 4;
    do {
        remaining -= 1;
        x2_nmlModelSetStencil(1);
        x2_nmlModelSetStencilAlpha(x2_mefStencilAlphaA);
        x2_nmlModelSetTransparency(block->modelOpacity);
        x2_nmlModelSetTexture(params.companionData);
        x2_nmlModelSetDrawMatrix(*missileCursor);
        missileCursor++;
        x2_pxySubmitModel(params.primaryData);
    } while (remaining >= 0);
}

/* The drawing of the sway strands (m_ef_draw.h). */
static MEfDraw mefSwayDraw;

/*
 * The state of the strands: alpha test (a pixel of alpha 0 is not drawn), depth test greater or equal, no depth
 * write, additive blending by the source alpha ((Cs - 0) * As + Cd), the original's TEST_1 0x5000D, ZBUF_1
 * 0x131000000 and ALPHA_1 0x48.
 */
static void MEfSwayEmitSetup(void) {
    mefDrawSetup(&mefSwayDraw, MEF_GS_TEST_1_ATE_ATST_GREATER_ZGEQUAL, MEF_GS_ZBUF_1_NO_DEPTH_WRITE,
                 MEF_GS_ALPHA_1_ADDITIVE);
}

/* Opens the strip of one strand: a Gouraud-shaded, blended triangle strip without texture (the original's PRIM
 * 0x4C). */
static void MEfSwayEmitStripOpen(void) {
    mefDrawOpen(&mefSwayDraw, X2_DRAW_TRIANGLE_STRIP, 1);
}

/*
 * Adds one step to the strip: the projected edge points top and bottom, both in colour (one colour register for the
 * two vertices). A vertex with MEF_GS_XYZ_ADC in its last word closes no triangle.
 */
static void MEfSwayEmitStripStep(const MEfGsColor *colour, const MEfGsVertex *top, const MEfGsVertex *bottom) {
    mefDrawAdd(&mefSwayDraw, top, colour->rgba);
    mefDrawAdd(&mefSwayDraw, bottom, colour->rgba);
}

/* Draws the strip of stepCount steps. */
static void MEfSwayEmitStripClose(int stepCount) {
    (void)stepCount;
    mefDrawClose(&mefSwayDraw);
}

/*
 * Draws the five sway strands: each missile matrix is moved to every one of its
 * seven samples, the two edge points of mefSwayEdgePoints are projected, and the pair is
 * drawn as one strip step whose alpha keeps 65% of its value per sample. A clipped point
 * suppresses the drawing kick of the next two steps.
 */
void x2_MEfDrawSwayStrands(MEfSwayObject *object) {
    AlignedVector4 leftEdge;
    AlignedVector4 rightEdge;
    MEfGsVertex topVertex;
    MEfGsVertex bottomVertex;
    MEfGsColor stripColor;
    Matrix4 strandMatrix;
    MEfSwayBlock *block;
    MGsPacket *packet;
    Vector4 *sample;
    struct XglCamera *camera;
    Matrix4 *cameraView;
    int strand;
    int step;
    int skipSteps;

    block = &object->block;
    packet = &object->block.packet;
    camera = x2_MEfCamParams.camera;
    cameraView = &x2_MEfCamParams.viewMatrix;
    x2_MGsGPInit(packet, 0, 0);
    MEfSwayEmitSetup();
    for (strand = 0; strand < MEF_SWAY_ARMS; strand++) {
        stripColor.rgba[0] = 0x30;
        stripColor.rgba[1] = 0x50;
        stripColor.rgba[2] = 0x60;
        stripColor.rgba[3] = 0xA0;
        skipSteps = 0;
        QuadwordCopyMatrixT0(strandMatrix, block->missileMatrices[strand]);
        MEfSwayEmitStripOpen();
        for (step = 0; step < MEF_SWAY_SAMPLES; step++) {
            sample = &block->samples[strand][step];
            Vu0MMathSetTranslation(strandMatrix, sample);
            x2_MMathApplyMatrix(&leftEdge, &strandMatrix, &x2_mefSwayEdgePoints.points[0]);
            x2_MMathApplyMatrix(&rightEdge, &strandMatrix, &x2_mefSwayEdgePoints.points[1]);
            if (x2_MMathRotTransPersClip(&topVertex.vector, camera, cameraView, &leftEdge) != 0) {
                skipSteps = 2;
            } else if (skipSteps != 0) {
                skipSteps--;
                topVertex.words[3] = MEF_GS_XYZ_ADC;
            }
            if (x2_MMathRotTransPersClip(&bottomVertex.vector, camera, cameraView, &rightEdge) != 0) {
                skipSteps = 2;
            } else if (skipSteps != 0) {
                skipSteps--;
                bottomVertex.words[3] = MEF_GS_XYZ_ADC;
            }
            MEfSwayEmitStripStep(&stripColor, &topVertex, &bottomVertex);
            stripColor.rgba[3] = stripColor.rgba[3] * MEF_SWAY_ALPHA_KEEP_PERCENT / 100;
        }
        MEfSwayEmitStripClose(MEF_SWAY_SAMPLES);
    }
    x2_MGsGPTerm(&block->packet);
}

/*
 * Late update of the sway: refreshes the five arm points from the missile matrices.
 * Until step 15 the arms are pushed out along z and twisted, the push
 * fading and (for the first steps) the twist growing; from step 15 every arm
 * still above the floor is rebuilt from the sway position, its angles and its
 * growing length. The object is freed at step 0x53.
 */
void x2_MEfAdvanceSway(MEfSwayObject *object) {
    MEfSwayBlock *block;
    Vector4 translation;
    Matrix4 armMatrix;
    Matrix4 *armSpline;
    Matrix4 *armScratch;
    Vector4 *swayPosition;
    float *armSpeed;
    int i;

    block = &object->block;
    if (x2_ov01EffectPauseGet() != 0) {
        return;
    }
    for (i = 0; i < MEF_SWAY_ARMS; i++) {
        Vu0MMathCopyPoint(&object->block.points[i], object->block.missileMatrices[i][3]);
    }
    if ((short)block->step < MEF_SWAY_REACH_STEP) {
        Vu0SetOrigin(&translation);
        translation.z = block->arms.spread.push;
        for (i = 0; i < MEF_SWAY_ARMS; i++) {
            x2_MMathTranslateMatrix(&block->missileMatrices[i], &block->missileMatrices[i], &translation);
            x2_MMathRotateMatrixZ(&block->missileMatrices[i], &block->missileMatrices[i], block->arms.spread.twist[i]);
        }
        block->arms.spread.push *= 0.65f;
        if ((short)block->step < MEF_SWAY_TWIST_GROW_STEPS) {
            for (i = 0; i < MEF_SWAY_ARMS; i++) {
                block->arms.spread.twist[i] *= 1.85f;
            }
        }
    }
    if ((short)block->step >= MEF_SWAY_REACH_STEP) {
        for (i = 0, armSpline = block->missileMatrices, armScratch = &armMatrix, swayPosition = &block->position,
            armSpeed = block->arms.reach.speed;
             i < MEF_SWAY_ARMS; i++) {
            /* The original compares in double precision. */
            if ((double)block->missileMatrices[i][3][1] > MEF_SWAY_FLOOR_HEIGHT) {
                x2_MMathRotateMatrixYX(armScratch, 0, &block->vecs[i]);
                Vu0MMathSetTranslation(*armScratch, swayPosition);
                Vu0SetOrigin(&translation);
                translation.z = block->arms.reach.length[i];
                x2_MMathTranslateMatrix(armScratch, armScratch, &translation);
                x2_MMathRotateMatrixXY(armSpline, armScratch, &x2_mefSwayArmAngles);
                block->arms.reach.length[i] += armSpeed[i];
                armSpeed[i] *= 1.05f;
                block->vecAxes[i][1] += block->yawRates[i];
                block->yawRates[i] *= 0.992f;
            }
            armSpline++;
        }
    }
    block->step++;
    if ((short)block->step >= MEF_SWAY_END_STEP) {
        x2_MSeObjRequestFree(object);
    }
}

s64 x2_mefStencilAlphaA = 0x44;
