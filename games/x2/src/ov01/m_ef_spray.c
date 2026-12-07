/* The spray effect (MEfCreateSpray and its callbacks). */

#include "common.h"
#include "shared.h"
#include "main/m_math.h"
#include "vu0_macro.h"
#include "main/m_se_obj.h"
#include "main/xgl_thread.h"
#include "quadword.h"
#include "ov01/m_gs.h"
#include "ov01/m_ef.h"
#include "ov01/m_ef_draw.h"

/* Spray points (one streak each) in the spray block. */
#define MEF_SPRAY_POINT_COUNT 20
/* Points per streak: a line strip of four vertices. */
#define MEF_SPRAY_STRIP_POINTS 4
/* Tick at which the origins switch from steps to scaled steps, and the tick at which the anchors start moving. */
#define MEF_SPRAY_STEP_TICKS 30
#define MEF_SPRAY_ANCHOR_TICKS 91
/* Tick count at which MEfAdvanceSpray ends the spray (one tick per frame). */
#define MEF_SPRAY_LIFETIME_TICKS 0x79

typedef struct SprayBlock SprayBlock;

typedef struct SprayHost SprayHost;

/*
 * The spray block (MSeObj.entry on): the request MSeFire copied in (the spray reads nothing of it), the GS packet
 * passed to MGsGPInit, the 16-bit tick count the tick callback advances (it ends the effect at its threshold), then
 * four arrays of MEF_SPRAY_POINT_COUNT vectors, one entry per spray point, filled in the same loop.
 */
struct SprayBlock {
    MSeFireEntry entry;
    MGsPacket gs; /* GS packet of the draw callback */
    u16 ticks;
    AlignedVector4 origins[MEF_SPRAY_POINT_COUNT]; /* spray point positions */
    AlignedVector4 anchors[MEF_SPRAY_POINT_COUNT];
    AlignedVector4 steps[MEF_SPRAY_POINT_COUNT];
    AlignedVector4 scaledSteps[MEF_SPRAY_POINT_COUNT];
};

/* The effect object: the head of MSeObj (main/m_se_obj.h) with its mode callbacks, then the block. */
struct SprayHost {
    unsigned short flags; /* MSeObj.flags */
    unsigned char unmodeled_02[2];
    unsigned int imageMapper;          /* MSeObj.imageMapper */
    void (*stepPoints)(SprayHost *);   /* MSeObj.modeProc[0] */
    void (*modeProc1)(SprayHost *);    /* MSeObj.modeProc[1], not set by this effect */
    void (*draw)(SprayHost *);         /* MSeObj.modeProc[2] */
    void (*tickLifetime)(SprayHost *); /* MSeObj.modeProc[3] */
    unsigned char unmodeled_18[8];
    SprayBlock block; /* MSeObj.entry */
};

_Static_assert(offsetof(SprayHost, stepPoints) == offsetof(MSeObj, modeProc), "callbacks are modeProc");
_Static_assert(offsetof(SprayHost, block) == offsetof(MSeObj, entry), "the block starts at MSeObj.entry");
_Static_assert(sizeof(SprayHost) <= sizeof(MSeObj), "the effect object fits in an MSeObj");

extern const MEfGsColor x2_mefSprayColors[2]; /* the two spray colours */
extern const int x2_mefSprayAlphas[4][4];     /* alpha of the four points, per ring */

void x2_MEfStepSprayPoints(SprayHost *host);
void x2_MEfDrawSpray(SprayHost *host);
void x2_MEfAdvanceSpray(SprayHost *host);

int x2_MEfCreateSpray(SprayHost *host) {
    SprayBlock *block;
    AlignedVector4 origin;
    AlignedVector4 target;
    AlignedVector4 *targetPtr;
    Vector4 *step;
    float angle;
    float radius;
    float unitX;
    float jitter;
    int sprayIndex;

    block = &host->block;
    block->ticks = 0;
    targetPtr = &target;
    for (sprayIndex = 0; sprayIndex < MEF_SPRAY_POINT_COUNT; sprayIndex++) {
        angle = x2_MMathMakeRandom2PI();
        radius = x2_MMathMakeRandom() * 13.5f + 1.0f;
        Vu0SetOrigin(&origin);
        Vu0Cos(unitX, angle);
        origin.x = unitX * radius;
        origin.y = 30.0f;
        /* angle now holds its sine. */
        Vu0Sin(angle, angle);
        origin.z = angle * radius;
        Vu0SetOrigin(targetPtr);
        jitter = x2_MMathMakeRandomSigned() * 0.5f;
        target.y = 0.0f;
        target.x = origin.x + jitter;
        target.z = origin.z + x2_MMathMakeRandomSigned() * 0.5f;
        QuadwordCopyT0(&block->origins[sprayIndex], &origin);
        QuadwordCopyT0(&block->anchors[sprayIndex], &origin);
        step = &block->steps[sprayIndex];
        x2_MMathSubVectorMulS(step, targetPtr, &origin, 1.0f / 30.0f);
        Vu0SefScaleVectorXYZ(&block->scaledSteps[sprayIndex], step, 0.333f);
    }
    x2_MGsGPInit(&block->gs, 0, 0);
    host->stepPoints = x2_MEfStepSprayPoints;
    host->draw = x2_MEfDrawSpray;
    host->tickLifetime = x2_MEfAdvanceSpray;
    return 1;
}

void x2_MEfStepSprayPoints(SprayHost *host) {
    SprayBlock *block;
    unsigned short ticks;
    int index;

    block = &host->block;
    if (x2_ov01EffectPauseGet() != 0) {
        return;
    }
    if ((short)block->ticks < MEF_SPRAY_STEP_TICKS) {
        ticks = block->ticks;
        for (index = 0; index < MEF_SPRAY_POINT_COUNT; index++) {
            Vu0SefAddVectorXYZ(&block->origins[index], &block->origins[index], &block->steps[index]);
        }
    } else {
        ticks = block->ticks;
        for (index = 0; index < MEF_SPRAY_POINT_COUNT; index++) {
            Vu0SefAddVectorXYZ(&block->origins[index], &block->origins[index], &block->scaledSteps[index]);
        }
    }
    if ((short)ticks >= MEF_SPRAY_ANCHOR_TICKS) {
        for (index = 0; index < MEF_SPRAY_POINT_COUNT; index++) {
            Vu0SefAddVectorXYZ(&block->anchors[index], &block->anchors[index], &block->steps[index]);
        }
    }
}

/* The drawing of the spray (m_ef_draw.h). */
static MEfDraw mefSprayDraw;

/*
 * The state of the spray: no alpha test, depth test greater or equal, no depth write, additive blending by the
 * source alpha ((Cs - 0) * As + Cd), the original's TEST_1 0x5000C, ZBUF_1 0x131000000 and ALPHA_1 0x48.
 */
static void SprayEmitSetup(void) {
    mefDrawSetup(&mefSprayDraw, MEF_GS_TEST_1_ZGEQUAL, MEF_GS_ZBUF_1_NO_DEPTH_WRITE, MEF_GS_ALPHA_1_ADDITIVE);
}

/*
 * One streak: a Gouraud-shaded, blended line strip (the original's PRIM 0x4A) through the four points vertices[i]
 * that MMathRotTransPersClip projected, each in colours[i]. A point with MEF_GS_XYZ_ADC in its last word closes no
 * segment.
 */
static void SprayEmitStreak(const MEfGsColor colours[MEF_SPRAY_STRIP_POINTS],
                            const MEfGsVertex vertices[MEF_SPRAY_STRIP_POINTS]) {
    int i;

    mefDrawOpen(&mefSprayDraw, X2_DRAW_LINE_STRIP, 1);
    for (i = 0; i < MEF_SPRAY_STRIP_POINTS; i++) {
        mefDrawAdd(&mefSprayDraw, &vertices[i], colours[i].rgba);
    }
    mefDrawClose(&mefSprayDraw);
}

/* PORT: per-logic-frame tint cache for draw runs so intermediate high-FPS frames do not
 * advance the global MT19937 RNG or flicker spray streak colours. */
#define MEF_SPRAY_CACHE_MAX 128

typedef struct MEfSprayTintCache {
    const SprayHost *host;
    u32 tintMask;
} MEfSprayTintCache;

static MEfSprayTintCache mefSprayTintCache[MEF_SPRAY_CACHE_MAX];
static uint64_t mefSprayTintLogic = ~(uint64_t)0;
static int mefSprayTintCount;

/*
 * Draw callback of the spray: after the drawing state, each of the twenty streaks
 * is projected at four points between its origin and its anchor and drawn
 * seven times, side by side, with the alpha of each ring. The packet is
 * flushed after every tenth streak.
 */
void x2_MEfDrawSpray(SprayHost *host) {
    AlignedVector4 point;                       /* the interpolated point */
    MEfGsVertex vertex[MEF_SPRAY_STRIP_POINTS]; /* the four projected points */
    MEfGsColor colour[MEF_SPRAY_STRIP_POINTS];
    SprayBlock *block;
    MGsPacket *packet;
    MEfSprayTintCache *cache = 0;
    const uint64_t logic = x2_xglStepPictureLogicFrame();
    int tint; /* which of the two colours */
    struct XglCamera *camera;
    Matrix4 *view;
    int skip;
    int streak;
    int pointIndex;

    block = &host->block;
    packet = &host->block.gs;
    camera = x2_MEfCamParams.camera;
    view = &x2_MEfCamParams.viewMatrix;
    if (!x2_StepDrawRun) {
        if (mefSprayTintLogic != logic) {
            mefSprayTintLogic = logic;
            mefSprayTintCount = 0;
        }
        if (mefSprayTintCount < MEF_SPRAY_CACHE_MAX) {
            cache = &mefSprayTintCache[mefSprayTintCount++];
            cache->host = host;
            cache->tintMask = 0;
        }
    } else if (mefSprayTintLogic == logic) {
        for (streak = 0; streak < mefSprayTintCount; streak++) {
            if (mefSprayTintCache[streak].host == host) {
                cache = &mefSprayTintCache[streak];
                break;
            }
        }
    }
    x2_MGsGPInit(packet, 0, 0);
    SprayEmitSetup();

    for (streak = 0; streak < MEF_SPRAY_POINT_COUNT; streak++) {
        skip = 0;
        for (pointIndex = 0; pointIndex < MEF_SPRAY_STRIP_POINTS; pointIndex++) {
            x2_MMathVectorInterpolation(&point, &block->origins[streak], &block->anchors[streak],
                                     (float)pointIndex * 0.33333334f);
            if (x2_MMathRotTransPersClip(&vertex[pointIndex].vector, camera, view, &point) != 0) {
                skip = 1;
            } else if (skip != 0) {
                skip--;
                vertex[pointIndex].words[3] = MEF_GS_XYZ_ADC;
            }
        }
        if (!x2_StepDrawRun) {
            tint = x2_MMathRandomNext() & 1;
            if (cache != 0 && tint != 0) {
                cache->tintMask |= 1u << streak;
            }
        } else {
            tint = cache != 0 ? (int)((cache->tintMask >> streak) & 1u) : 0;
        }
        for (pointIndex = 0; pointIndex < MEF_SPRAY_STRIP_POINTS; pointIndex++) {
            colour[pointIndex].whole = x2_mefSprayColors[tint].whole;
            colour[pointIndex].rgba[3] = x2_mefSprayAlphas[0][pointIndex];
        }
        SprayEmitStreak(colour, vertex);
        for (pointIndex = 0; pointIndex < MEF_SPRAY_STRIP_POINTS; pointIndex++) {
            colour[pointIndex].rgba[3] = x2_mefSprayAlphas[1][pointIndex];
            vertex[pointIndex].words[0] -= 16;
        }
        SprayEmitStreak(colour, vertex);
        for (pointIndex = 0; pointIndex < MEF_SPRAY_STRIP_POINTS; pointIndex++) {
            vertex[pointIndex].words[0] += 32;
        }
        SprayEmitStreak(colour, vertex);
        for (pointIndex = 0; pointIndex < MEF_SPRAY_STRIP_POINTS; pointIndex++) {
            colour[pointIndex].rgba[3] = x2_mefSprayAlphas[2][pointIndex];
            vertex[pointIndex].words[0] -= 48;
        }
        SprayEmitStreak(colour, vertex);
        for (pointIndex = 0; pointIndex < MEF_SPRAY_STRIP_POINTS; pointIndex++) {
            vertex[pointIndex].words[0] += 64;
        }
        SprayEmitStreak(colour, vertex);
        for (pointIndex = 0; pointIndex < MEF_SPRAY_STRIP_POINTS; pointIndex++) {
            colour[pointIndex].rgba[3] = x2_mefSprayAlphas[3][pointIndex];
            vertex[pointIndex].words[0] -= 80;
        }
        SprayEmitStreak(colour, vertex);
        for (pointIndex = 0; pointIndex < MEF_SPRAY_STRIP_POINTS; pointIndex++) {
            vertex[pointIndex].words[0] += 96;
        }
        SprayEmitStreak(colour, vertex);
        if (streak % 10 == 9) {
            x2_MGsGPTerm(&block->gs);
        }
    }
}

void x2_MEfAdvanceSpray(SprayHost *host) {
    SprayBlock *block;
    int ticks;

    block = &host->block;
    if (x2_ov01EffectPauseGet() != 0) {
        return;
    }
    ticks = block->ticks + 1;
    block->ticks = ticks;
    if ((short)ticks >= MEF_SPRAY_LIFETIME_TICKS) {
        x2_MSeObjRequestFree(host);
    }
}

/* The two spray colours (RGBA words of each quadword), then the alpha of the four points per ring. */
const MEfGsColor x2_mefSprayColors[2] = {
    {.rgba = {0x70, 0x60, 0x40, 0xff}},
    {.rgba = {0x70, 0x68, 0x50, 0xff}},
};

const int x2_mefSprayAlphas[4][4] = {
    {0xff, 0xaa, 0x55, 0x00},
    {0x58, 0x3a, 0x1d, 0x00},
    {0x38, 0x25, 0x12, 0x00},
    {0x28, 0x1a, 0x0d, 0x00},
};
