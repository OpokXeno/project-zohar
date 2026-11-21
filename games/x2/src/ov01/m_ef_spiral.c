#include "common.h"

#include "shared.h"
#include "ov01/m_ef.h"
#include "ov01/m_ef_missile_trail.h"
#include "main/m_math.h"

#include "quadword.h"

#include "ov01/m_gs.h"

#include "vu0_macro.h"

#include "main/m_se_obj.h"
#include "main/sm_initilize.h"
#include "ov01/m_ef_draw.h"

#include <stddef.h>

/* Spiral effect constants. The GS register values and names (MEF_GS_*) are in ov01/m_gs.h. */
#define MEF_COUNTER_KEYS 25                 /* keys of the path, one flag word each */
#define MEF_COUNTER_SEGMENT_KEYS 8          /* keys per Hermite segment */
#define MEF_COUNTER_ACTIVE_STEPS 10         /* steps 0..9 of the window hold a live key */
#define MEF_COUNTER_LIFETIME 0x23           /* step at which the object is freed */
#define MEF_COUNTER_STRIPS 8                /* triangle strips per draw */
#define MEF_COUNTER_STRIP_ANGLE 0.7853981f  /* pi / 4 between strips */
#define MEF_COUNTER_KEY_ANGLE 0.5235988f    /* pi / 6 between keys of a strip */
#define MEF_COUNTER_STEP_SPIN -0.052359879f /* pi / 60 per step */
#define MEF_COUNTER_WIDTH 0.13f             /* half width of a strip at a live key */
#define MEF_COUNTER_KEY_ACTIVE 0x01U        /* key drawn (set for steps 0..9) */
#define MEF_COUNTER_KEY_HEAD 0x10U          /* key of step 0: its strip has no width */
#define MEF_COUNTER_KEY_TAIL 0x20           /* key of step 9: its strip has no width */

/* The block of the object these functions update, from MSeObj.entry on. It starts with the fire request MSeFire
 * copied in: the link actor and part give coord_a and matrix, the target actor and part give coord_b. key_flags[0]
 * holds the flags of the newest key (MEF_COUNTER_KEY_*); the functions shift the window by one entry per call. */
typedef struct MEfSpiralBlock {
    MSeFireEntry entry;
    MGsPacket gs;
    unsigned short step;
    _Alignas(16) Vector4 coord_a;
    Vector4 coord_b;
    Matrix4 matrix;
    short key_flags[MEF_COUNTER_KEYS];
    _Alignas(16) Vector4 keys[MEF_COUNTER_KEYS];
    Vector4 angles[MEF_COUNTER_KEYS];
} MEfSpiralBlock;

/* The MSe object (MSeObj, main/m_se_obj.h) as MEfCreateSpiral uses it: its callbacks are modeProc[0] (step),
 * modeProc[2] (draw) and modeProc[3] (advance), and its block takes the place of MSeObj.entry and the bytes after
 * it. The checks below keep the two layouts together. */
typedef struct MEfSpiralObject {
    unsigned short flags;
    unsigned char unmodeled_02[2];
    unsigned int imageMapper;
    void (*stepFunc)(struct MEfSpiralObject *);
    MSeObjCallback modeProc1;
    void (*drawFunc)(struct MEfSpiralObject *);
    void (*advanceFunc)(struct MEfSpiralObject *);
    unsigned char unmodeled_18[8];
    MEfSpiralBlock block;
} MEfSpiralObject;

_Static_assert(offsetof(MEfSpiralObject, stepFunc) == offsetof(MSeObj, modeProc[0]), "spiral step is modeProc[0]");
_Static_assert(offsetof(MEfSpiralObject, drawFunc) == offsetof(MSeObj, modeProc[2]), "spiral draw is modeProc[2]");
_Static_assert(offsetof(MEfSpiralObject, advanceFunc) == offsetof(MSeObj, modeProc[3]), "spiral advance is modeProc[3]");
_Static_assert(offsetof(MEfSpiralObject, block) == offsetof(MSeObj, entry), "the spiral block starts at the entry");
_Static_assert(sizeof(MEfSpiralObject) <= sizeof(MSeObj), "the spiral object fits an MSe object");

void x2_MEfBuildSpiralCurve(MEfSpiralBlock *block);
void x2_MEfFillSpiralKeys(MEfSpiralBlock *block);
void x2_MEfSetSpiralPhaseFlags(MEfSpiralObject *object);
void x2_MEfDrawSpiralStrips(MEfSpiralObject *object);
void x2_MEfAdvanceSpiral(MEfSpiralObject *object);

/* Create callback: reads the actor placements, clears the key tables, builds the path and keys, and installs the three
 * callbacks. */
int x2_MEfCreateSpiral(MEfSpiralObject *object) {
    MEfSpiralBlock *block;

    block = &object->block;
    block->step = 0;
    x2_MEfGetActorCoord(&block->coord_a, block->entry.link, block->entry.linkPart);
    x2_MEfGetActorCoord(&block->coord_b, block->entry.target, block->entry.targetPart);
    x2_MSeGetActorMatrix(&block->matrix, block->entry.link, block->entry.linkPart);
    memset(block->key_flags, 0, sizeof(block->key_flags));
    memset(block->keys, 0, sizeof(block->keys));
    memset(block->angles, 0, sizeof(block->angles));
    x2_MEfBuildSpiralCurve(block);
    x2_MEfFillSpiralKeys(block);
    x2_MGsGPInit(&block->gs, 0, 0);
    object->stepFunc = x2_MEfSetSpiralPhaseFlags;
    object->drawFunc = x2_MEfDrawSpiralStrips;
    object->advanceFunc = x2_MEfAdvanceSpiral;
    return 1;
}

/* Builds the path curve from the block's two endpoints and the matrix. */
void x2_MEfBuildSpiralCurve(MEfSpiralBlock *block) {
    MEfPathCurve *curve;
    AlignedVector4 handle;
    AlignedVector4 angleA;
    AlignedVector4 angleB;
    Matrix4 rotation;

    curve = &x2_mefPathCurve.curve;
    x2_MEfHermitePathInit(curve, 4);
    QuadwordCopy(&curve->points[0], &block->coord_a);
    QuadwordCopy(&curve->points[3], &block->coord_b);
    Vu0SetOrigin(&handle);
    handle.z = x2_MMathCalcDist(&block->coord_a, &block->coord_b) * 0.333333f;
    x2_MMathApplyMatrix(&curve->points[1], &block->matrix, &handle);
    x2_MMathCalcAngle(&angleA, &curve->points[0], &curve->points[1]);
    x2_MMathCalcAngle(&angleB, &curve->points[1], &curve->points[3]);
    x2_MMathVectorInterpolation(&angleA, &angleA, &angleB, 0.5f);
    x2_MMathRotateMatrixYX(&rotation, 0, &angleA);
    Vu0MMathSetTranslation(&rotation, &curve->points[1]);
    Vu0SetOrigin(&handle);
    handle.z = x2_MMathCalcDist(&curve->points[1], &curve->points[3]) * 0.5f;
    x2_MMathApplyMatrix(&curve->points[2], &rotation, &handle);
}

/* Samples the path curve into the 25 keys, then the 24 angles between neighbouring keys (the last angle repeats the one
 * before). */
void x2_MEfFillSpiralKeys(MEfSpiralBlock *block) {
    MEfPathCurve *curve;
    Matrix4 matrix;
    AlignedVector4 sample;
    int keyIndex;
    int segment;
    int fraction;

    curve = &x2_mefPathCurve.curve;
    QuadwordCopyMatrixT0(matrix, block->matrix);
    Vu0MMathSetTranslation(matrix, &x2_MMathUnitVector);
    for (keyIndex = 0; keyIndex < MEF_COUNTER_KEYS; keyIndex++) {
        segment = keyIndex / MEF_COUNTER_SEGMENT_KEYS;
        fraction = keyIndex % MEF_COUNTER_SEGMENT_KEYS;
        if (segment == 3) {
            segment = 2;
            fraction = 8;
        }
        x2_MMathCalcHermiteKeyPrm(curve, segment);
        x2_MMathCalcHermiteKey(&sample, curve, segment, (float)fraction * 0.125f);
        QuadwordCopy(&block->keys[keyIndex], &sample);
    }
    for (keyIndex = 0; keyIndex < MEF_COUNTER_KEYS - 1; keyIndex++) {
        x2_MMathCalcAngle(&block->angles[keyIndex], &block->keys[keyIndex], &block->keys[keyIndex + 1]);
    }
    QuadwordCopyT0(&block->angles[MEF_COUNTER_KEYS - 1], &block->angles[MEF_COUNTER_KEYS - 2]);
}

/* Step callback: sets the flags of the newest key from the step (HEAD at step 0, TAIL at the last active step). */
void x2_MEfSetSpiralPhaseFlags(MEfSpiralObject *object) {
    MEfSpiralBlock *block;
    short step;

    block = &object->block;
    if (x2_ov01EffectPauseGet() == 0) {
        step = (short)block->step;
        block->key_flags[0] = 0U;
        if (step < MEF_COUNTER_ACTIVE_STEPS) {
            block->key_flags[0] = MEF_COUNTER_KEY_ACTIVE;
            if (step == 0) {
                block->key_flags[0] = (MEF_COUNTER_KEY_ACTIVE | MEF_COUNTER_KEY_HEAD);
            }
            if (step == MEF_COUNTER_ACTIVE_STEPS - 1) {
                block->key_flags[0] |= MEF_COUNTER_KEY_TAIL;
            }
        }
    }
}

/* The drawing of the spiral (m_ef_draw.h). */
static MEfDraw mefSpiralDraw;

/* The state of the strips: depth test greater or equal, no alpha test, no depth write, additive blending by the
 * source alpha ((Cs - 0) * As + Cd), the original's TEST_1, ZBUF_1 and ALPHA_1 values. The first strip opens here:
 * the draw has no open of its own, its keys follow the state or the end of the strip before. */
static void spiralEmitState(void) {
    mefDrawSetup(&mefSpiralDraw, MEF_GS_TEST_1_ZGEQUAL, MEF_GS_ZBUF_1_NO_DEPTH_WRITE, MEF_GS_ALPHA_1_ADDITIVE);
    mefDrawOpen(&mefSpiralDraw, X2_DRAW_TRIANGLE_STRIP, 1);
}

/* One key of a strip (a Gouraud-shaded, blended triangle strip, the original's MEF_GS_STRIP_PRIM): the upper vertex
 * in the outer edge's colour and the lower one in the inner edge's, the points MMathRotTransPersClip projected. A
 * vertex with MEF_GS_XYZ_ADC in word 3 (the two after a clipped one) closes no triangle. */
static void spiralEmitStripKey(const MEfGsColor *outer, const MEfGsVertex *upper, const MEfGsColor *inner,
                               const MEfGsVertex *lower) {
    mefDrawAdd(&mefSpiralDraw, upper, outer->rgba);
    mefDrawAdd(&mefSpiralDraw, lower, inner->rgba);
}

/* The end of a strip of keyCount keys: draws it and opens the next one (a strip without key draws nothing). */
static void spiralEmitStripEnd(int keyCount) {
    (void)keyCount;
    mefDrawClose(&mefSpiralDraw);
    mefDrawOpen(&mefSpiralDraw, X2_DRAW_TRIANGLE_STRIP, 1);
}

/*
 * Draw callback: emits the GS state, then eight triangle strips around the
 * path. Each strip takes the 25 keys whose key flags are set and gives every
 * key two vertices, pushed apart along the rotated z axis.
 */
void x2_MEfDrawSpiralStrips(MEfSpiralObject *object) {
    MEfSpiralBlock *block;
    MGsPacket *packet;
    Matrix4 matrix;
    Vector4 point;
    MEfGsVertex upper;
    MEfGsVertex lower;
    AlignedVector4 offset;
    Vector4 *rotation;
    struct XglCamera *camera;
    Matrix4 *view;
    int keyCount;
    int clipRemaining;
    int keyIndex;
    int stripIndex;
    float angle;
    float width;
    /* RGBAQ of the outer and inner edge of each strip. */
    static const MEfGsColor outerColor = {{0x00, 0x40, 0x80, 0xC0}};
    static const MEfGsColor innerColor = {{0x00, 0x00, 0x80, 0x30}};
    MEfGsColor outer;
    MEfGsColor inner;

    block = &object->block;
    packet = &object->block.gs;
    camera = x2_MEfCamParams.camera;
    view = &x2_MEfCamParams.viewMatrix;
    x2_MGsGPInit(packet, 0, 0);

    spiralEmitState();

    Vu0SetOrigin(&offset);
    offset.x = 0.4f;

    for (stripIndex = 0; stripIndex < MEF_COUNTER_STRIPS; stripIndex++) {
        outer = outerColor;
        inner = innerColor;
        angle = (float)stripIndex * MEF_COUNTER_STRIP_ANGLE + (float)(short)block->step * MEF_COUNTER_STEP_SPIN;
        keyCount = 0;
        clipRemaining = 0;
        for (keyIndex = 0; keyIndex < MEF_COUNTER_KEYS; keyIndex++, angle += MEF_COUNTER_KEY_ANGLE) {
            if (block->key_flags[keyIndex] == 0) {
                continue;
            }
            rotation = &block->angles[keyIndex];
            rotation->z = angle;
            x2_MMathRotateMatrixYXZ(&matrix, 0, rotation);
            Vu0MMathCopyPoint(matrix[3], &block->keys[keyIndex]);
            if (((unsigned short)block->key_flags[keyIndex] & (MEF_COUNTER_KEY_HEAD | MEF_COUNTER_KEY_TAIL)) != 0 ||
                keyIndex == 0 || keyIndex == MEF_COUNTER_KEYS - 1) {
                width = 0.0f;
            } else {
                width = MEF_COUNTER_WIDTH;
            }
            offset.z = width;
            x2_MMathApplyMatrix(&point, &matrix, &offset);
            if (x2_MMathRotTransPersClip(&upper.vector, camera, view, &point) != 0) {
                clipRemaining = 2;
            } else if (clipRemaining != 0) {
                clipRemaining--;
                upper.words[3] = MEF_GS_XYZ_ADC;
            }
            offset.z = -width;
            x2_MMathApplyMatrix(&point, &matrix, &offset);
            if (x2_MMathRotTransPersClip(&lower.vector, camera, view, &point) != 0) {
                clipRemaining = 2;
            } else if (clipRemaining != 0) {
                clipRemaining--;
                lower.words[3] = MEF_GS_XYZ_ADC;
            }
            keyCount++;
            spiralEmitStripKey(&outer, &upper, &inner, &lower);
        }
        spiralEmitStripEnd(keyCount);
    }
    x2_MGsGPTerm(&block->gs);
}

/* Advance callback: shifts the key flags by one entry, steps the counter and frees the object at MEF_COUNTER_LIFETIME.
 */
void x2_MEfAdvanceSpiral(MEfSpiralObject *object) {
    MEfSpiralBlock *block;
    int keyIndex;
    int nextStep;

    block = &object->block;
    if (x2_ov01EffectPauseGet() != 0) {
        return;
    }
    for (keyIndex = MEF_COUNTER_KEYS - 1; keyIndex > 0; keyIndex--) {
        block->key_flags[keyIndex] = block->key_flags[keyIndex - 1];
    }
    nextStep = block->step + 1;
    block->step = nextStep;
    if ((short)nextStep >= MEF_COUNTER_LIFETIME) {
        x2_MSeObjRequestFree(object);
    }
}
