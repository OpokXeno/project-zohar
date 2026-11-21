/* The 31-sample path effect, from MEfCreateThunder31. */

#include "common.h"

#include "shared.h"
#include "main/m_math.h"
#include "ov01/m_ef.h"
#include "ov01/m_ef_thunder25.h"
#include "ov01/m_ef_path.h"

#include "quadword.h"

#include "ov01/m_gs.h"

#include "vu0_macro.h"

#include "main/m_se_obj.h"
#include "main/sm_initilize.h"
#include "ov01/m_ef_draw.h"

/* Samples of the 31-sample path; the tick count at which its effect ends. */
#define MEF_PATH_SAMPLES 31
#define MEF_PATH_LIFETIME_TICKS 0x22

/*
 * The block of the 31-sample path effect (MSeObj.entry on): the request MSeFire copied in (its link and target are
 * the first and second actor, linkPart and targetPart their coordinates), then the packet and a 16-bit tick count
 * that the tick callback advances, ending the effect at its threshold, the actor points, the path end, the matrix
 * and the 31 samples.
 */
typedef struct MEfThunder31Block {
    MSeFireEntry entry;
    MGsPacket gsPacket; /* the GS packet of MGsGPInit */
    unsigned short ticks;
    Vector4 firstPoint;
    Vector4 secondPoint;
    Vector4 pathEnd; /* the last path point */
    Matrix4 matrix;
    AlignedVector4 samples[MEF_PATH_SAMPLES];
} MEfThunder31Block;

/* The effect object: the head of MSeObj (main/m_se_obj.h) with its mode callbacks, then the block. */
typedef struct MEfThunder31Effect {
    unsigned short flags; /* MSeObj.flags */
    unsigned char unmodeled_02[2];
    int paramName;                                       /* MSeObj.imageMapper */
    void (*modeProc0)(struct MEfThunder31Effect *);      /* MSeObj.modeProc[0], not set by this effect */
    void (*drawCallback)(struct MEfThunder31Effect *);   /* MSeObj.modeProc[1] */
    void (*updateCallback)(struct MEfThunder31Effect *); /* MSeObj.modeProc[2] */
    void (*tickCallback)(struct MEfThunder31Effect *);   /* MSeObj.modeProc[3] */
    unsigned char unmodeled_18[8];
    MEfThunder31Block block; /* MSeObj.entry */
} MEfThunder31Effect;

_Static_assert(offsetof(MEfThunder31Effect, paramName) == offsetof(MSeObj, imageMapper), "MSeObj.imageMapper");
_Static_assert(offsetof(MEfThunder31Effect, modeProc0) == offsetof(MSeObj, modeProc), "callbacks are modeProc");
_Static_assert(offsetof(MEfThunder31Effect, block) == offsetof(MSeObj, entry), "the block starts at MSeObj.entry");
_Static_assert(sizeof(MEfThunder31Effect) <= sizeof(MSeObj), "the effect object fits in an MSeObj");


void x2_MEfMakeRotatedPath(MEfThunder31Block *effect);
void x2_MEfFillThunderSamples31(MEfThunder31Block *block);
void x2_MEfDrawThunderSparks31(MEfThunder31Effect *object);
void x2_MEfDrawThunderQuads31(MEfThunder31Effect *object);
void x2_MEfAdvanceThunder31(MEfThunder31Effect *object);

/*
 * MEfCreateThunder31: start the 31-sample path effect in the object's block.
 * The two points and the matrix come from the actors, the samples are filled
 * from the path curve, and the three callbacks are installed on the object.
 */
int x2_MEfCreateThunder31(MEfThunder31Effect *object) {
    MEfThunder31Block *block;

    block = &object->block;
    block->ticks = 0;
    x2_MEfGetActorCoord(&block->firstPoint, block->entry.link, block->entry.linkPart);
    x2_MEfGetActorCoord(&block->secondPoint, block->entry.target, block->entry.targetPart);
    x2_MSeGetActorMatrix(&block->matrix, block->entry.link, block->entry.linkPart);
    memset(block->samples, 0, sizeof(block->samples));
    x2_MEfMakeRotatedPath(block);
    x2_MEfFillThunderSamples31(block);
    x2_MGsGPInit(&block->gsPacket, 0, 0);
    object->drawCallback = x2_MEfDrawThunderSparks31;
    object->updateCallback = x2_MEfDrawThunderQuads31;
    object->tickCallback = x2_MEfAdvanceThunder31;
    return 1;
}

/*
 * MEfMakeRotatedPath: build the four path-curve points of the effect. The
 * curve starts at the first point, ends at a point beyond the second one
 * (1.4 times their distance along the line between them), pushed sideways
 * by a random angle and spread; the middle points sit a third of the way
 * along, oriented by the actor matrix and by the mean of the two angles.
 */
void x2_MEfMakeRotatedPath(MEfThunder31Block *block) {
    MEfPathCurve *curve;
    Vector4 *first;
    Vector4 *point;
    Vector4 *mid;
    Vector4 *start;
    Vector4 *dest;
    Vector4 offset;
    Vector4 tip;
    Vector4 angles;
    Vector4 endAngles;
    Matrix4 rotation;
    Matrix4 *matrix;
    Vector4 cosine;
    Vector4 sine;
    float value;
    float spread;
    float third;

    curve = &x2_mefPathCurve.curve;
    first = &block->firstPoint;
    x2_MMathCalcAngle(&angles, first, &block->secondPoint);
    matrix = &rotation;
    x2_MMathRotateMatrixYX(matrix, 0, &angles);
    Vu0MMathSetTranslation(*matrix, first);
    value = x2_MMathCalcDist(first, &block->secondPoint);
    Vu0SetOrigin(&offset);
    offset.z = value * 1.4f;
    point = &tip;
    x2_MMathApplyMatrix(point, matrix, &offset);
    x2_MEfHermitePathInit(curve, 4);
    start = &curve->points[0];
    QuadwordCopy(start, first);
    Vu0SetOrigin(&offset);
    value = x2_MMathMakeRandom2PI();
    spread = x2_MMathMakeRandom() * 1.5f + 0.4f;
    Vu0Cos(cosine.x, value);
    offset.x = cosine.x * spread;
    Vu0Sin(sine.x, value);
    offset.y = sine.x * spread;
    Vu0MMathSetTranslation(*matrix, point);
    x2_MMathApplyMatrix(&curve->points[3], matrix, &offset);
    value = x2_MMathCalcDist(&curve->points[0], &curve->points[3]);
    Vu0SetOrigin(&offset);
    third = value * 0.333333f;
    offset.z = third;
    mid = &curve->points[1];
    x2_MMathApplyMatrix(mid, &block->matrix, &offset);
    x2_MMathCalcAngle(&angles, &curve->points[0], mid);
    x2_MMathCalcAngle(&endAngles, mid, &curve->points[3]);
    x2_MMathVectorInterpolation(&angles, &angles, &endAngles, 0.5f);
    x2_MMathRotateMatrixYX(matrix, 0, &angles);
    Vu0MMathSetTranslation(*matrix, mid);
    Vu0SetOrigin(&offset);
    offset.z = third;
    x2_MMathApplyMatrix(&curve->points[2], matrix, &offset);
    dest = &block->pathEnd;
    QuadwordCopy(dest, &curve->points[3]);
}

void x2_MEfFillThunderSamples31(MEfThunder31Block *block) {
    MEfPathCurve *curve;
    Matrix4 matrix;
    AlignedVector4 sample;
    AlignedVector4 *store;
    int index;
    int segment;
    int step;
    int perSegment;

    curve = &x2_mefPathCurve.curve;
    QuadwordCopyMatrixT0(&matrix, &block->matrix);
    Vu0MMathSetTranslation(matrix, &x2_MMathUnitVector);
    index = 0;
    perSegment = 10;
    for (; index < MEF_PATH_SAMPLES; index++) {
        segment = index / perSegment;
        step = index % perSegment;
        if (segment == 3) {
            segment = 2;
            step = 10;
        }
        x2_MMathCalcHermiteKeyPrm(curve, segment);
        x2_MMathCalcHermiteKey(&sample, curve, segment, (float)step * 0.1f);
        store = block->samples + index;
        QuadwordCopy(store, &sample);
    }
}

/* The drawing of the 31-sample path effect's squares (m_ef_draw.h). */
static MEfDraw mefThunder31Draw;

/* The original's TEX1_1 (linear filtering), CLAMP_1 (clamp in S and T) and ALPHA_1 ((Cs - 0) * As + Cd with a FIX
 * of 0x80 that it does not select) of the squares. */
#define MEF_THUNDER31_TEX1 0x60
#define MEF_THUNDER31_CLAMP 5
#define MEF_THUNDER31_ALPHA 0x8000000048ULL

/* The texture positions of the corners in strip order (the original's McEfSTQtbl: S and T, Q 1.0). */
static const float mefThunder31Corners[4][2] = {{0.0f, 0.0f}, {0.0f, 1.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}};
/* The colour of the squares: grey at half alpha. */
static const unsigned int mefThunder31Colour[4] = {0x80, 0x80, 0x80, 0x40};

/*
 * The state of the squares: alpha test (a pixel of alpha 0 is not drawn), depth test greater or equal, linear
 * filtering, the texture clamped at its edges, no depth write, additive blending by the source alpha, the
 * original's TEST_1 0x5000D, TEX1_1, CLAMP_1, ZBUF_1 0x131000000 and ALPHA_1.
 */
static void MEfThunder31EmitSetup(void) {
    mefDrawSetup(&mefThunder31Draw, MEF_GS_TEST_1_ATE_ATST_GREATER_ZGEQUAL, MEF_GS_ZBUF_1_NO_DEPTH_WRITE,
                 MEF_THUNDER31_ALPHA);
    mefDrawSetTextureMode(&mefThunder31Draw, MEF_THUNDER31_TEX1, MEF_THUNDER31_CLAMP);
}

/*
 * One textured square: the four corners verts[i] MEfMake4Vertex2 projected, in strip order, in grey at half alpha,
 * drawn as a blended, textured strip (the original's PRIM 0x54) with the picture tex0 names ("sh_hikari.bmp" of the
 * effect's resources, svGetPrmFromName). Until the effect pictures can be found by their place the square is drawn
 * in its colour alone (mefDrawTexturedSquare).
 */
static void MEfThunder31EmitQuad(u64 tex0, const Vector4 verts[4]) {
    mefDrawTexturedSquare(&mefThunder31Draw, tex0, verts, mefThunder31Corners, mefThunder31Colour);
}

/*
 * Adds one textured quad around a point to the packet: a randomly turned square of the given size, drawn with the
 * texture and a fixed half-alpha grey. Returns 0 when the quad is culled.
 */
int x2_MEfAppendThunderQuad31(MGsPacket *packet, u64 *texture, Vector4 *point, float size) {
    Vector4 verts[4];
    int culled;

    (void)packet;
    culled = x2_MEfMake4Vertex2(verts, point, size, x2_MMathMakeRandom2PI());
    if (culled != 0) {
        return 0;
    }
    MEfThunder31EmitQuad(*texture, verts);
    return 1;
}

extern long long x2_mefSparkStencilAlpha31;
extern float x2_mefSampleJitter31[4];
extern float x2_mefQuadSize31[4];

/*
 * Draw callback of the 31-sample path effect: while the head sample exists,
 * draws six randomly rotated and scaled spark models at it.
 */
void x2_MEfDrawThunderSparks31(MEfThunder31Effect *object) {
    MEfThunder31Block *block;
    Vector4 angles;
    Matrix4 rotation;
    SvTexParam param;
    int i;

    block = &object->block;
    if ((short)block->ticks < MEF_PATH_SAMPLES) {
        x2_svGetPrmFromName("tex_thun01.pxy", object->paramName, &param);
        for (i = 0; i < 6; i++) {
            x2_MEfMakeRandomVector(&angles);
            x2_MMathRotateMatrixXYZ(&rotation, 0, &angles);
            x2_MMathScaleMatrixRotS(&rotation, &rotation, x2_MMathMakeRandom() * 0.4f + 0.4f);
            Vu0MMathSetTranslation(rotation, &block->samples[(short)block->ticks]);
            x2_nmlModelSetTexture(param.companionData);
            x2_nmlModelSetDrawMatrix(rotation);
            x2_nmlModelSetStencilAlpha(x2_mefSparkStencilAlpha31);
            x2_nmlModelSetStencil(1);
            x2_pxySubmitModel(param.primaryData);
        }
    }
}

/*
 * Update callback of the 31-sample path effect: starts the drawing with the
 * state for additive textured sprites (TEST, TEX1, CLAMP, ZBUF, ALPHA), then
 * for each of the four trail segments still within the samples draws two
 * sprites at the sample, jittered by the segment's spread and sized by its
 * size, then the head sprite at the path end, and closes the packet.
 */
void x2_MEfDrawThunderQuads31(MEfThunder31Effect *object) {
    Vector4 point;
    SvTexParam param;
    MEfThunder31Block *block;
    MGsPacket *packet;
    int segment;
    int sample;
    int quad;
    AlignedVector4 *source;

    block = &object->block;
    packet = &block->gsPacket;
    x2_MGsGPInit(packet, 0, 0);
    MEfThunder31EmitSetup();
    x2_svGetPrmFromName("sh_hikari.bmp", object->paramName, &param);
    for (segment = 0; segment < 4; segment++) {
        sample = (short)block->ticks - segment;
        if ((unsigned int)sample < MEF_PATH_SAMPLES) {
            source = &block->samples[sample];
            for (quad = 0; quad < 2; quad++) {
                QuadwordCopy(&point, source);
                point.x += x2_MMathMakeRandomSigned() * x2_mefSampleJitter31[segment];
                point.y += x2_MMathMakeRandomSigned() * x2_mefSampleJitter31[segment];
                point.z += x2_MMathMakeRandomSigned() * x2_mefSampleJitter31[segment];
                x2_MEfAppendThunderQuad31(&block->gsPacket, &param.tex0, &point, x2_mefQuadSize31[segment]);
            }
        }
    }
    x2_MEfDrawPathEndMarker(&block->gsPacket, &block->pathEnd, 0.2f);
    x2_MGsGPTerm(&block->gsPacket);
}

void x2_MEfAdvanceThunder31(MEfThunder31Effect *object) {
    MEfThunder31Block *block;
    int ticks;

    block = &object->block;
    if (x2_ov01EffectPauseGet() != 0) {
        return;
    }
    ticks = block->ticks + 1;
    block->ticks = ticks;
    if ((short)ticks >= MEF_PATH_LIFETIME_TICKS) {
        x2_MSeObjRequestFree(object);
    }
}

/* Path-effect tables of the 31-sample effect: the spark stencil alpha, the sample jitter and the quad sizes. */
long long x2_mefSparkStencilAlpha31 = 0x48;

float x2_mefSampleJitter31[4] = {0.05f, 0.04f, 0.03f, 0.02f};

float x2_mefQuadSize31[4] = {1.0f, 0.55f, 0.35f, 0.2f};
