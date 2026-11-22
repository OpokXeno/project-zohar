/* The wave effect (MEfCreateWaveEffect and its host callbacks). */

#include "common.h"
#include "shared.h"
#include "ov01/m_ef.h"
#include "main/m_math.h"
#include "vu0_macro.h"
#include "main/m_se_obj.h"
#include "quadword.h"
#include "ov01/m_gs.h"
#include "ov01/m_ef_draw.h"

#include <stddef.h>

/* Samples per wave: the rows of the sine, blend, trail and history tables. */
#define MEF_WAVE_SAMPLE_COUNT 26
/* Tick count at which MEfAdvanceHistoryTrail ends the wave (it adds 2 per frame). */
#define MEF_WAVE_LIFETIME_TICKS 0x2F
/* Passes of the two draw loops of MEfDrawWaveEffect, and rings per pass. */
#define MEF_WAVE_PASS_COUNT 10
#define MEF_WAVE_RING_COUNT 4
/* Bits 4 and 5 of a history entry: when either is set the wave uses the first colour. */
#define MEF_WAVE_HISTORY_FLAG_MASK 0x30

extern const MEfGsColor x2_mefWaveColors[5]; /* RGBAQ colours of the strips and lines */
extern const AlignedVector4
    x2_mefWaveTopOffsets[MEF_WAVE_RING_COUNT]; /* per-ring offset added to the top vertex (point0) */
extern const AlignedVector4
    x2_mefWaveBottomOffsets[MEF_WAVE_RING_COUNT]; /* per-ring offset added to the bottom vertex (point1) */

/*
 * The wave block, from MSeObj.entry on. It starts with the fire request MSeFire copied in: the owner actor and part
 * give the start vector (moved by the request's offset), the target actor and part the end vector. The tick
 * callback writes the first two entries of the history (flags and mode); MEfAdvanceHistoryTrail, the advance
 * callback, shifts the 26-entry history and counts the ticks in the frame counter.
 */
typedef struct WaveBlock {
    MSeFireEntry entry;
    MGsPacket gsState; /* passed to MGsGPInit */
    union {
        short frameCounter; /* the frame counter of the wave */
        u16 ticks;          /* tick count of MEfAdvanceHistoryTrail */
    };
    _Alignas(16) Vector4 startVector; /* first endpoint of the blend */
    Vector4 endVector;                /* second endpoint of the blend */
    float sampleScale;                /* multiplies the sine samples */
    _Alignas(16) Matrix4 matrix;      /* rotation matrix */
    Vector4 blendedSamples[MEF_WAVE_SAMPLE_COUNT]; /* one blended vector per sample */
    union {
        struct {
            unsigned short flags;
            short mode;
        };
        u16 history[MEF_WAVE_SAMPLE_COUNT]; /* shifted by MEfAdvanceHistoryTrail */
    };
    _Alignas(16) Vector4 sineSamples[MEF_WAVE_SAMPLE_COUNT]; /* one vector per sample */
    Vector4 trailPoints[MEF_WAVE_SAMPLE_COUNT];
    Vector4 trailAngles[MEF_WAVE_SAMPLE_COUNT]; /* direction angles of the trail */
} WaveBlock;

/* The MSe object (MSeObj, main/m_se_obj.h) as MEfCreateWaveEffect uses it: its callbacks are modeProc[0] (setMode),
 * modeProc[2] (draw) and modeProc[3] (advance), and its block takes the place of MSeObj.entry and the bytes after
 * it. The checks below keep the two layouts together. */
typedef struct WaveHost {
    unsigned short flags;
    unsigned char unmodeled_02[2];
    unsigned int imageMapper;
    void (*setMode)(struct WaveHost *);
    MSeObjCallback modeProc1;
    void (*draw)(struct WaveHost *);
    void (*advance)(struct WaveHost *);
    unsigned char unmodeled_18[8];
    WaveBlock block;
} WaveHost;

_Static_assert(offsetof(WaveHost, setMode) == offsetof(MSeObj, modeProc[0]), "wave setMode is modeProc[0]");
_Static_assert(offsetof(WaveHost, draw) == offsetof(MSeObj, modeProc[2]), "wave draw is modeProc[2]");
_Static_assert(offsetof(WaveHost, advance) == offsetof(MSeObj, modeProc[3]), "wave advance is modeProc[3]");
_Static_assert(offsetof(WaveHost, block) == offsetof(MSeObj, entry), "the wave block starts at the entry");
_Static_assert(sizeof(WaveHost) <= sizeof(MSeObj), "the wave object fits an MSe object");

void x2_MEfBlendSineSamples(WaveBlock *block);
void x2_MEfBuildSineSamples(WaveBlock *block);
void x2_MEfSetWaveMode(WaveHost *host);
void x2_MEfDrawWaveEffect(WaveHost *host);
void x2_MEfAdvanceHistoryTrail(WaveHost *host);

/* PORT: the pulse runs along the wave's fixed samples by one sample per logic frame (the history): between two
 * logic frames the samples it is drawn at are shown on their way from the sample before. */
static const MSeShownValues mefWaveShownValues[] = {
    {offsetof(WaveHost, block.blendedSamples), MEF_WAVE_SAMPLE_COUNT, MSE_SHOWN_TRAIL_POINTS},
    {offsetof(WaveHost, block.sineSamples), MEF_WAVE_SAMPLE_COUNT, MSE_SHOWN_TRAIL_POINTS},
};
static const MSeShownForm mefWaveShownForm = {mefWaveShownValues, 2, offsetof(WaveHost, block.frameCounter)};

int x2_MEfCreateWaveEffect(WaveHost *host) {
    WaveBlock *block;
    Vector4 *startPoint;
    Vector4 angles;
    float distance;

    block = &host->block;
    startPoint = &block->startVector;
    block->frameCounter = 0;
    x2_MEfGetActorCoord(&block->startVector, block->entry.owner, block->entry.ownerPart);
    Vu0SefAddVectorXYZ(startPoint, startPoint, &block->entry.offset);
    x2_MEfGetActorCoord(&block->endVector, block->entry.target, block->entry.targetPart);
    memset(block->blendedSamples, 0, sizeof(block->blendedSamples));
    memset(&block->flags, 0, sizeof(block->history));
    memset(block->sineSamples, 0, sizeof(block->sineSamples));
    memset(block->trailPoints, 0, sizeof(block->trailPoints));
    memset(block->trailAngles, 0, sizeof(block->trailAngles));
    distance = x2_MMathCalcDist(&block->startVector, &block->endVector);
    block->sampleScale = distance * 0.375f;
    startPoint = &block->startVector;
    x2_MMathCalcAngle(&angles, startPoint, &block->endVector);
    x2_MMathRotateMatrixYX(&block->matrix, 0, &angles);
    x2_MEfBlendSineSamples(block);
    x2_MEfBuildSineSamples(block);
    x2_MGsGPInit(&block->gsState, 0, 0);
    host->setMode = x2_MEfSetWaveMode;
    host->draw = x2_MEfDrawWaveEffect;
    host->advance = x2_MEfAdvanceHistoryTrail;
    x2_MSeObjShowForm(host, &mefWaveShownForm);
    return 1;
}

void x2_MEfBlendSineSamples(WaveBlock *block) {
    int sample;
    float angle;
    float sine;
    Vector4 *blended;
    Vector4 *start;
    Vector4 *end;
    float raised;

    sample = 0;
    start = &block->startVector;
    end = &block->endVector;
    for (; sample < MEF_WAVE_SAMPLE_COUNT; sample++) {
        angle = (float)sample / 25.0f * 3.1415927f + 4.712389f;
        Vu0Sin(sine, angle);
        raised = sine + 1.0f;
        blended = &block->blendedSamples[sample];
        x2_MMathVectorInterpolation(blended, start, end, raised * 0.5f);
    }
}

void x2_MEfBuildSineSamples(WaveBlock *block) {
    int sample;
    float angle;
    float sine;
    float scaledSine;
    Vector4 *sampleVector;
    Vector4 *sampleX;

    sampleVector = block->sineSamples;
    sample = 0;
    sampleX = sampleVector;
    for (; sample < MEF_WAVE_SAMPLE_COUNT; sample++) {
        angle = (float)sample / 25.0f * 3.1415927f;
        Vu0Sin(sine, angle);
        scaledSine = sine * block->sampleScale;
        Vu0SetOrigin(sampleVector);
        sampleX->x = scaledSine + 0.1f;
        sampleVector++;
        sampleX++;
    }
}

void x2_MEfSetWaveMode(WaveHost *host) {
    WaveBlock *block;
    short frameCounter;

    block = &host->block;
    if (x2_ov01EffectPauseGet() == 0) {
        frameCounter = block->frameCounter;
        block->flags = 0;
        if (frameCounter < 0x15) {
            block->flags = 1;
            block->mode = 1;
            if (frameCounter == 0) {
                block->mode = 0x11;
            }
            if (frameCounter == 0x14) {
                block->flags |= 0x20;
            }
        }
    }
}

/* The drawing of the wave (m_ef_draw.h). The draw has no open of its own: a strip begins with its first sample,
 * after the state or the end of the strip before, and its kind is that of its samples. */
static MEfDraw mefWaveDraw;

/* The state of the wave: depth test greater or equal, no alpha test, no depth write, additive blending by the source
 * alpha ((Cs - 0) * As + Cd), the original's TEST_1, ZBUF_1 and ALPHA_1 values. */
static void waveEmitState(void) {
    mefDrawSetup(&mefWaveDraw, MEF_GS_TEST_1_ZGEQUAL, MEF_GS_ZBUF_1_NO_DEPTH_WRITE, MEF_GS_ALPHA_1_ADDITIVE);
}

/* One sample of a ring strip (a Gouraud-shaded, blended triangle strip, the original's MEF_GS_STRIP_PRIM): the top
 * vertex in topColor and the bottom one in bottomColor, the points MMathRotTransPersClip projected. A vertex with
 * MEF_GS_XYZ_ADC in word 3 (the two after a clipped one) closes no triangle. */
static void waveEmitRingSample(const MEfGsColor *topColor, const MEfGsVertex *top, const MEfGsColor *bottomColor,
                               const MEfGsVertex *bottom) {
    if (mefWaveDraw.count == 0) {
        mefDrawOpen(&mefWaveDraw, X2_DRAW_TRIANGLE_STRIP, 1);
    }
    mefDrawAdd(&mefWaveDraw, top, topColor->rgba);
    mefDrawAdd(&mefWaveDraw, bottom, bottomColor->rgba);
}

/* One sample of a centre line (a Gouraud-shaded, blended line strip, the original's PRIM 0x4A): the vertex in color.
 * A vertex with MEF_GS_XYZ_ADC in word 3 (the one after a clipped one) closes no segment. */
static void waveEmitLineSample(const MEfGsColor *color, const MEfGsVertex *vertex) {
    if (mefWaveDraw.count == 0) {
        mefDrawOpen(&mefWaveDraw, X2_DRAW_LINE_STRIP, 1);
    }
    mefDrawAdd(&mefWaveDraw, vertex, color->rgba);
}

/* The end of a strip or line of sampleCount samples: draws it (one without sample draws nothing). */
static void waveEmitStripEnd(int sampleCount) {
    (void)sampleCount;
    if (mefWaveDraw.count != 0) {
        mefDrawClose(&mefWaveDraw);
    }
}

void x2_MEfDrawWaveEffect(WaveHost *host) {
    WaveBlock *block;
    MGsPacket *packet;
    Matrix4 matrix;
    Vector4 point0;
    Vector4 point1;
    MEfGsVertex top;
    MEfGsVertex bottom;
    struct XglCamera *camera;
    Matrix4 *view;
    int skip = 0; /* initialised here and again before each strip */
    int loopCount;
    int historyFlags;
    int clipped;
    int sample;
    int pass;
    int ring;
    float angle;
    const MEfGsColor *topColor;
    const MEfGsColor *bottomColor;

    block = &host->block;
    packet = &host->block.gsState;
    camera = x2_MEfCamParams.camera;
    view = &x2_MEfCamParams.viewMatrix;
    x2_MGsGPInit(packet, 0, 0);

    waveEmitState();

    for (pass = 0; pass < MEF_WAVE_PASS_COUNT; pass++) {
        angle = (float)pass * 0.46542114f + -0.52359879f;
        x2_MMathRotateMatrixZ(&matrix, &block->matrix, angle);

        for (sample = 0; sample < MEF_WAVE_SAMPLE_COUNT; sample++) {
            Vu0MMathCopyPoint(matrix[3], &block->blendedSamples[sample]);
            x2_MMathApplyMatrix(&block->trailPoints[sample], &matrix, &block->sineSamples[sample]);
        }
        for (sample = 0; sample < MEF_WAVE_SAMPLE_COUNT - 1; sample++) {
            x2_MMathCalcAngle(&block->trailAngles[sample], &block->trailPoints[sample], &block->trailPoints[sample + 1]);
        }
        QuadwordCopyT0(&block->trailAngles[25], &block->trailAngles[24]);

        for (ring = 0; ring < MEF_WAVE_RING_COUNT; ring++) {
            loopCount = 0;
            skip = 0;
            for (sample = 0; sample < MEF_WAVE_SAMPLE_COUNT; sample++) {
                if ((short)block->history[sample] == 0) {
                    continue;
                }
                historyFlags = block->history[sample] & MEF_WAVE_HISTORY_FLAG_MASK;
                if (historyFlags != 0) {
                    QuadwordCopy(&point0, &block->trailPoints[sample]);
                    QuadwordCopy(&point1, &block->trailPoints[sample]);
                } else {
                    x2_MMathRotateMatrixYXZ(&matrix, 0, &block->trailAngles[sample]);
                    Vu0MMathCopyPoint(matrix[3], &block->trailPoints[sample]);
                    x2_MMathApplyMatrix(&point0, &matrix, &x2_mefWaveTopOffsets[ring]);
                    x2_MMathApplyMatrix(&point1, &matrix, &x2_mefWaveBottomOffsets[ring]);
                }

                clipped = x2_MMathRotTransPersClip(&top.vector, camera, view, &point0);
                if (clipped != 0) {
                    skip = 2;
                } else if (skip != 0) {
                    skip--;
                    top.words[3] = MEF_GS_XYZ_ADC;
                }
                clipped = x2_MMathRotTransPersClip(&bottom.vector, camera, view, &point1);
                if (clipped != 0) {
                    skip = 2;
                } else if (skip != 0) {
                    skip--;
                    bottom.words[3] = MEF_GS_XYZ_ADC;
                }

                if (historyFlags != 0) {
                    topColor = &x2_mefWaveColors[0];
                } else {
                    topColor = &x2_mefWaveColors[1];
                }
                if (historyFlags != 0) {
                    bottomColor = &x2_mefWaveColors[0];
                } else {
                    bottomColor = &x2_mefWaveColors[2];
                }
                waveEmitRingSample(topColor, &top, bottomColor, &bottom);
                loopCount++;
            }
            waveEmitStripEnd(loopCount);
        }
        if (pass % 2 == 1) {
            x2_MGsGPTerm(&block->gsState);
        }
    }

    for (pass = 0; pass < MEF_WAVE_PASS_COUNT; pass++) {
        angle = (float)pass * 0.46542114f + -0.52359879f;
        x2_MMathRotateMatrixZ(&matrix, &block->matrix, angle);
        for (sample = 0; sample < MEF_WAVE_SAMPLE_COUNT; sample++) {
            Vu0MMathCopyPoint(matrix[3], &block->blendedSamples[sample]);
            x2_MMathApplyMatrix(&block->trailPoints[sample], &matrix, &block->sineSamples[sample]);
        }

        loopCount = 0;
        skip = 0;
        for (sample = 0; sample < MEF_WAVE_SAMPLE_COUNT; sample++) {
            if ((short)block->history[sample] == 0) {
                continue;
            }
            historyFlags = block->history[sample] & MEF_WAVE_HISTORY_FLAG_MASK;
            QuadwordCopy(&point0, &block->trailPoints[sample]);
            clipped = x2_MMathRotTransPersClip(&top.vector, camera, view, &point0);
            loopCount++;
            if (clipped != 0) {
                skip = 1;
            } else if (skip != 0) {
                skip--;
                top.words[3] = MEF_GS_XYZ_ADC;
            }
            if (historyFlags != 0) {
                topColor = &x2_mefWaveColors[3];
            } else {
                topColor = &x2_mefWaveColors[4];
            }
            waveEmitLineSample(topColor, &top);
        }
        waveEmitStripEnd(loopCount);
    }
    x2_MGsGPTerm(&block->gsState);
}

void x2_MEfAdvanceHistoryTrail(WaveHost *host) {
    WaveBlock *block;
    s16 nextTicks;
    int sample;

    block = &host->block;
    if (x2_ov01EffectPauseGet() != 0) {
        return;
    }
    /* The history shift is written twice, as the original does. */
    for (sample = MEF_WAVE_SAMPLE_COUNT - 1; sample > 0; sample--) {
        host->block.history[sample] = host->block.history[sample - 1];
    }
    for (sample = MEF_WAVE_SAMPLE_COUNT - 1; sample > 0; sample--) {
        block->history[sample] = block->history[sample - 1];
    }
    nextTicks = block->ticks + 2;
    block->ticks += 2;
    if (nextTicks >= MEF_WAVE_LIFETIME_TICKS) {
        x2_MSeObjRequestFree(host);
    }
}

/* Wave tables: the five RGBAQ colours (R, G, B, A), then the per-ring offsets of the top and bottom vertices. */
const MEfGsColor x2_mefWaveColors[5] = {
    {{0x00, 0x00, 0x00, 0xff}}, {{0x50, 0x42, 0x18, 0xff}}, {{0x04, 0x00, 0x00, 0xff}},
    {{0x00, 0x00, 0x00, 0xff}}, {{0x80, 0x70, 0x28, 0xff}},
};

const AlignedVector4 x2_mefWaveTopOffsets[MEF_WAVE_RING_COUNT] = {
    {-0.005f, 0.0f, 0.0f, 1.0f},
    {0.0f, -0.005f, 0.0f, 1.0f},
    {0.005f, 0.0f, 0.0f, 1.0f},
    {0.0f, 0.005f, 0.0f, 1.0f},
};

const AlignedVector4 x2_mefWaveBottomOffsets[MEF_WAVE_RING_COUNT] = {
    {0.3f, 0.0f, 0.0f, 1.0f},
    {0.0f, 0.3f, 0.0f, 1.0f},
    {-0.3f, 0.0f, 0.0f, 1.0f},
    {0.0f, -0.3f, 0.0f, 1.0f},
};
