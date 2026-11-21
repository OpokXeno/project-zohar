#include "common.h"

#include "quadword.h"

#include "ov01/m_gs.h"

#include "shared.h"
#include "ov01/m_ef.h"
#include "main/m_math.h"

#include "vu0_macro.h"

#include "main/m_se_obj.h"
#include "ov01/m_ef_draw.h"

/* The flag window: one status word and one position per history tick, sixteen strips around it. */
#define FLAG_WINDOW_POINTS 25
#define FLAG_WINDOW_STRIPS 16
/* Status bits of a history tick: a live tick, the tick 0 sample (START), the tick 29 sample (END). */
#define FLAG_WINDOW_VALID 0x01U
#define FLAG_WINDOW_START 0x10
#define FLAG_WINDOW_END 0x20
/* The tick a status word is set from is valid below ACTIVE_TICKS, END_TICK marks END, the effect frees at
 * LIFETIME_TICKS. */
#define FLAG_WINDOW_ACTIVE_TICKS 0x1E
#define FLAG_WINDOW_END_TICK 0x1D
#define FLAG_WINDOW_LIFETIME_TICKS 0x37

/*
 * The flag-window block (MSeObj.entry on): the request MSeFire copied in (its link and target are the first and
 * second actor, linkPart and targetPart their coordinates), from which the creator takes the start and target points
 * and builds the path; then the state the draw and advance callbacks read: the status words, positions and angles.
 * statusWords[0] holds the status word of the current tick and [1..24] its history.
 */
typedef struct FlagWindowBlock FlagWindowBlock;

struct FlagWindowBlock {
    MSeFireEntry entry;
    MGsPacket packet;
    s16 ticks;
    AlignedVector4 startPoint;  /* the start point of the tube */
    AlignedVector4 targetPoint; /* the target point of the tube */
    Matrix4 actorMatrix;        /* the first actor's matrix */
    u16 statusWords[FLAG_WINDOW_POINTS];
    AlignedVector4 positions[FLAG_WINDOW_POINTS];
    AlignedVector4 angles[FLAG_WINDOW_POINTS];
};

/* The effect object: the head of MSeObj (main/m_se_obj.h) with its mode callbacks, then the block. */
typedef struct FlagWindowHost FlagWindowHost;

struct FlagWindowHost {
    unsigned short flags; /* MSeObj.flags */
    unsigned char unmodeled_02[2];
    int resourceType;                      /* MSeObj.imageMapper */
    void (*step)(FlagWindowHost *host);    /* MSeObj.modeProc[0] */
    void (*modeProc1)(FlagWindowHost *host); /* MSeObj.modeProc[1], not set by this effect */
    void (*draw)(FlagWindowHost *host);    /* MSeObj.modeProc[2] */
    void (*advance)(FlagWindowHost *host); /* MSeObj.modeProc[3] */
    unsigned char unmodeled_18[8];
    FlagWindowBlock block; /* MSeObj.entry */
};

_Static_assert(offsetof(FlagWindowHost, resourceType) == offsetof(MSeObj, imageMapper), "MSeObj.imageMapper");
_Static_assert(offsetof(FlagWindowHost, step) == offsetof(MSeObj, modeProc), "callbacks are modeProc");
_Static_assert(offsetof(FlagWindowHost, block) == offsetof(MSeObj, entry), "the block starts at MSeObj.entry");
_Static_assert(sizeof(FlagWindowHost) <= sizeof(MSeObj), "the effect object fits in an MSeObj");

void x2_MEfSetFlagWindowPhaseFlags(FlagWindowHost *object);
void x2_MEfDrawFlagWindow(FlagWindowHost *object);
void x2_MEfAdvanceFlagWindow(FlagWindowHost *object);
void x2_MEfFillFlagWindowSamples(FlagWindowBlock *block);
void x2_MEfMakeFlagWindowPath(FlagWindowBlock *block);

int x2_MEfCreateFlagWindow(FlagWindowHost *object) {
    FlagWindowBlock *block;

    block = &object->block;
    block->ticks = 0;
    x2_MEfGetActorCoord(&block->startPoint, block->entry.link, block->entry.linkPart);
    x2_MEfGetActorCoord(&block->targetPoint, block->entry.target, block->entry.targetPart);
    x2_MSeGetActorMatrix(&block->actorMatrix, block->entry.link, block->entry.linkPart);
    memset(block->statusWords, 0, sizeof(block->statusWords));
    memset(block->positions, 0, sizeof(block->positions));
    memset(block->angles, 0, sizeof(block->angles));
    x2_MEfMakeFlagWindowPath(block);
    x2_MEfFillFlagWindowSamples(block);
    x2_MGsGPInit(&block->packet, 0, 0);
    object->step = x2_MEfSetFlagWindowPhaseFlags;
    object->draw = x2_MEfDrawFlagWindow;
    object->advance = x2_MEfAdvanceFlagWindow;
    return 1;
}

void x2_MEfMakeFlagWindowPath(FlagWindowBlock *block) {
    MEfPathCurve *curve;
    AlignedVector4 *key1;
    AlignedVector4 *key2;
    AlignedVector4 *key3;
    AlignedVector4 direction;
    AlignedVector4 previousAngle;
    AlignedVector4 nextAngle;
    Matrix4 frame;
    float segmentLength;
    float turnScale;

    curve = &x2_mefPathCurve.curve;
    key1 = &curve->points[0];
    segmentLength = x2_MMathCalcDist(&block->startPoint, &block->targetPoint) * 0.5f;
    x2_MEfHermitePathInit(curve, 4);
    QuadwordCopy(key1, &block->startPoint);
    key3 = &curve->points[2];
    QuadwordCopy(key3, &block->targetPoint);
    Vu0SetOrigin(&direction);
    direction.z = segmentLength;
    key2 = &curve->points[1];
    x2_MMathApplyMatrix(key2, &block->actorMatrix, &direction);
    x2_MMathCalcAngle(&previousAngle, key1, key2);
    x2_MMathCalcAngle(&nextAngle, key2, key3);
    Vu0SefSubVectorXYZ(&direction, &nextAngle, &previousAngle);
    turnScale = x2_MMathMakeRandom() + 1.0f;
    Vu0SefScaleVectorXYZNI(&direction, &direction, turnScale);
    Vu0SefAddVectorXYZ(&direction, &nextAngle, &direction);
    x2_MMathRotateMatrixYX(&frame, 0, &direction);
    Vu0MMathSetTranslation(frame, key3);
    Vu0SetOrigin(&direction);
    direction.z = segmentLength;
    x2_MMathApplyMatrix(&curve->points[3], &frame, &direction);
}

void x2_MEfFillFlagWindowSamples(FlagWindowBlock *block) {
    Matrix4 frame;
    AlignedVector4 sample;
    MEfPathCurve *curve;
    float parameter;
    int index;
    int segment;
    int step;

    curve = &x2_mefPathCurve.curve;
    QuadwordCopyMatrixT0(frame, &block->actorMatrix);
    Vu0MMathSetTranslation(frame, &x2_MMathUnitVector);
    index = 0;
    do {
        segment = index / 8;
        step = index - segment * 8;
        if (segment == 3) {
            segment = 2;
            step = 8;
        }
        x2_MMathCalcHermiteKeyPrm(curve, segment);
        parameter = step * 0.125f;
        x2_MMathCalcHermiteKey(&sample, curve, segment, parameter);
        QuadwordCopy(&block->positions[index], &sample);
        index++;
    } while (index < FLAG_WINDOW_POINTS);
    for (index = 0; index < 24; index++) {
        x2_MMathCalcAngle(&block->angles[index], &block->positions[index], &block->positions[index + 1]);
    }
    QuadwordCopyT0(&block->angles[24], &block->angles[23]);
}

void x2_MEfSetFlagWindowPhaseFlags(FlagWindowHost *object) {
    FlagWindowBlock *block;
    s16 ticks;

    block = &object->block;
    if (x2_ov01EffectPauseGet() == 0) {
        ticks = block->ticks;
        block->statusWords[0] = 0U;
        if (ticks < FLAG_WINDOW_ACTIVE_TICKS) {
            block->statusWords[0] = FLAG_WINDOW_VALID;
            if (ticks == 0) {
                block->statusWords[0] = 0x11U;
            }
            if (ticks == FLAG_WINDOW_END_TICK) {
                block->statusWords[0] |= FLAG_WINDOW_END;
            }
        }
    }
}

/* The drawing of the flag window (m_ef_draw.h). */
static MEfDraw mefFlagWindowDraw;

/*
 * The state of the flag window: no alpha test, depth test greater or equal, no depth write, additive blending by the
 * source alpha ((Cs - 0) * As + Cd), the original's TEST_1 0x5000C, ZBUF_1 0x131000000 and ALPHA_1 0x48.
 */
static void FlagWindowEmitSetup(void) {
    mefDrawSetup(&mefFlagWindowDraw, MEF_GS_TEST_1_ZGEQUAL, MEF_GS_ZBUF_1_NO_DEPTH_WRITE, MEF_GS_ALPHA_1_ADDITIVE);
}

/* Opens one strip: a Gouraud-shaded, blended line strip (the original's PRIM 0x4A). */
static void FlagWindowEmitStripOpen(void) {
    mefDrawOpen(&mefFlagWindowDraw, X2_DRAW_LINE_STRIP, 1);
}

/*
 * Adds a point to the strip: vertex, the point MMathRotTransPersClip projected, in colour. A point with the ADC mark
 * 0x8000 in its last word closes no segment.
 */
static void FlagWindowEmitStripPoint(const MEfGsColor *colour, const MEfGsVertex *vertex) {
    mefDrawAdd(&mefFlagWindowDraw, vertex, colour->rgba);
}

/* Draws the strip of pointCount points; a strip without point draws nothing. */
static void FlagWindowEmitStripClose(int pointCount) {
    (void)pointCount;
    mefDrawClose(&mefFlagWindowDraw);
}

/*
 * Draw callback: sets the drawing state, then draws sixteen line strips around the
 * window. Each strip takes the 25 history points whose status word is set,
 * rotated by the strip angle and pushed out by a cosine of their age.
 */
void x2_MEfDrawFlagWindow(FlagWindowHost *object) {
    FlagWindowBlock *block;
    MGsPacket *packet;
    Matrix4 pointFrame;
    Vector4 worldPoint;
    MEfGsVertex vertex;
    AlignedVector4 localOffset;
    MEfGsColor rgbaq;
    Vector4 cosine;
    AlignedVector4 *pointAngle;
    struct XglCamera *camera;
    Matrix4 *cameraMatrix;
    int statusWord;
    short startFlag;
    short endFlag;
    int pointCount;
    int hiddenRun;
    int clipResult;
    int historyIndex;
    int stripIndex;
    float stripAngle;
    float phase;

    block = &object->block;
    packet = &object->block.packet;
    camera = x2_MEfCamParams.camera;
    cameraMatrix = &x2_MEfCamParams.viewMatrix;
    x2_MGsGPInit(packet, 0, 0);
    FlagWindowEmitSetup();

    Vu0SetOrigin(&localOffset);
    /* The strip colour: dark red, opaque. */
    rgbaq.rgba[0] = 0x40;
    rgbaq.rgba[1] = 0x00;
    rgbaq.rgba[2] = 0x00;
    rgbaq.rgba[3] = 0xFF;

    for (stripIndex = 0; stripIndex < FLAG_WINDOW_STRIPS; stripIndex++) {
        FlagWindowEmitStripOpen();
        phase = (float)block->ticks * -0.10471976f;
        stripAngle = (float)stripIndex * 0.39269906f + phase;
        pointCount = 0;
        hiddenRun = 0;
        for (historyIndex = 0; historyIndex < FLAG_WINDOW_POINTS; historyIndex++) {
            statusWord = block->statusWords[historyIndex];
            if ((short)block->statusWords[historyIndex] == 0) {
                continue;
            }
            phase = (float)(historyIndex - block->ticks) * 1.0471976f;
            Vu0Cos(cosine.x, phase);
            localOffset.x = cosine.x * 0.2f + 0.25f;
            if ((startFlag = statusWord & FLAG_WINDOW_START) != 0 || (endFlag = statusWord & FLAG_WINDOW_END) != 0) {
                localOffset.x = 0.0f;
            }
            pointAngle = &block->angles[historyIndex];
            pointAngle->z = stripAngle;
            x2_MMathRotateMatrixYXZ(&pointFrame, 0, pointAngle);
            Vu0MMathSetTranslation(pointFrame, &block->positions[historyIndex]);
            x2_MMathApplyMatrix(&worldPoint, &pointFrame, &localOffset);
            clipResult = x2_MMathRotTransPersClip(&vertex.vector, camera, cameraMatrix, &worldPoint);
            pointCount++;
            if (clipResult != 0) {
                hiddenRun = 1;
            } else if (hiddenRun != 0) {
                hiddenRun--;
                vertex.words[3] = 0x8000;
            }
            FlagWindowEmitStripPoint(&rgbaq, &vertex);
        }
        FlagWindowEmitStripClose(pointCount);
    }
    x2_MGsGPTerm(&block->packet);
}

void x2_MEfAdvanceFlagWindow(FlagWindowHost *object) {
    FlagWindowBlock *block;
    int historyIndex;
    s16 ticks;

    block = &object->block;
    if (x2_ov01EffectPauseGet() != 0) {
        return;
    }
    for (historyIndex = FLAG_WINDOW_POINTS - 1; historyIndex > 0; historyIndex--) {
        block->statusWords[historyIndex] = block->statusWords[historyIndex - 1];
    }
    ticks = block->ticks + 1;
    block->ticks = block->ticks + 1;
    if (ticks >= FLAG_WINDOW_LIFETIME_TICKS) {
        x2_MSeObjRequestFree(object);
    }
}
