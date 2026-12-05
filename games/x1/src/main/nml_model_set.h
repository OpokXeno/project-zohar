/*
 * Declarations of the model library's entry and flush file
 * (src/main/nml_model_set.c): its limits, its records and its functions.
 */

#ifndef SRC_MAIN_NML_MODEL_SET_H
#define SRC_MAIN_NML_MODEL_SET_H

#include "shared.h"
#include "main/nml_model_set.h"
#include "main/xgl_2.h"

/*
 * Per-frame capacities.  s_apBlock / s_aBlockLayout hold the opaque blocks
 * from the bottom and the alpha blocks from the top (NML_BLOCK_POOL_LAST
 * downwards); both group lists keep their last slot free.
 */
#define NML_MODEL_MAX 512
#define NML_GROUP_MAX 512
#define NML_GROUP_LIMIT (NML_GROUP_MAX - 1)
#define NML_BLOCK_POOL_SIZE 4096
#define NML_BLOCK_POOL_LAST (NML_BLOCK_POOL_SIZE - 1)
#define NML_PARENT_BUF_MAX 512
#define NML_DIRECT_MAX 5500
#define NML_SHAPE_MAX 32
#define NML_TOUMEI_MAX 16
#define NML_POINT_LIGHT_MAX 3U
#define NML_WINDOW_COUNT 4
#define NML_CIRCLE_SHADOW_SIZE 64 /* side of the circle shadow texture */
#define NML_FADE_LEVEL_MAX 128    /* fade level 0..128 */
#define NML_MOVIE_FADE_CANCEL_FRAMES 30
#define NML_BACK_BUFFER_TIME 0x28 /* frames of the battle / event-skip back buffer */

#define NML_BLOCK_HIDDEN 0x8u

/* The vertex program families, by the library's own numbers. */
enum NmlFamily {
    NML_FAMILY_ENV = 1,     /* skinned blocks */
    NML_FAMILY_PLAIN = 2,   /* ordinary blocks */
    NML_FAMILY_PROREAL = 3, /* projected texture pass */
    NML_FAMILY_ADD_ENV = 4, /* point lights, skinned blocks */
    NML_FAMILY_ADD = 5,     /* point lights */
    NML_FAMILY_TEX_ENV = 6, /* silhouette */
    NML_FAMILY_DROP = 7     /* drop shadow */
};

/*
 * The pixel test word of a pass, in the original's encoding: the alpha test
 * switch (with the comparison "never" in the words used here) and what a
 * failed alpha test still writes, the destination alpha test and the value it
 * wants, and the depth test with its comparison.
 */
enum NmlPixelTest {
    NML_TEST_ALPHA_ON = 0x1,
    NML_TEST_ALPHA_FAIL_COLOR_ONLY = 0x1000, /* a failed alpha test writes color, not depth */
    NML_TEST_DEST_ALPHA_ON = 0x4000,
    NML_TEST_DEST_ALPHA_ONE = 0x8000, /* passes where the destination alpha bit is set */
    NML_TEST_DEPTH_ON = 0x10000,
    NML_TEST_DEPTH_ALWAYS = 0x20000,
    NML_TEST_DEPTH_GEQUAL = 0x50000 /* depth test on, greater or equal passes */
};

/* The blend word of a pass, in the original's encoding. A fixed alpha sits in
 * bits 32 to 39. */
enum NmlBlend {
    NML_BLEND_SUBTRACT = 0x42,      /* destination - source * source alpha */
    NML_BLEND_NORMAL = 0x44,        /* (source - destination) * source alpha + destination */
    NML_BLEND_ADD = 0x48,           /* source * source alpha + destination */
    NML_BLEND_FIXED_ADD = 0x68,     /* source * fixed alpha + destination */
    NML_BLEND_DEST_BY_SOURCE = 0x89 /* destination * source alpha */
};

/* The scissor word of the whole 512 x 448 picture: x from 0 to 511 in bits 0
 * and 16, y from 0 to 447 in bits 32 and 48. */
#define NML_SCISSOR_WHOLE_PICTURE 0x01bf000001ff0000ULL
#define NML_SCISSOR_LAST_X 0x1ff
#define NML_SCISSOR_LAST_Y 0x1bf

/*
 * One render group: a run of block slots drawn together.  The alpha groups
 * (s_aAlphaGroup) and the non-alpha groups (s_aNonAlphaGroup) share this
 * record and its render-kind flags (enum NmlGroupFlag), so the render helpers
 * take either.  Only alpha groups are depth sorted.  An alpha group's slots
 * run downward from firstBlock, a non-alpha group's upward.
 */
typedef struct NmlBlockGroup {
    short firstBlock;
    short blockCount;
    /* Of blockCount, the blocks the entry's view rule keeps for the game's camera: the
     * original's count. The others are drawn only in other views (nml_model_set.c). */
    short gameBlockCount;
    /* Whether the view being flushed draws any block of the group, by kind of pass (NML_DRAW_). */
    unsigned short draw;
    float sortDistance; /* alpha groups only */
    /* What sortDistance was computed from (alpha groups of the entry): the point and the sort
     * offset, so that a view of another camera can sort them again. */
    Vector4 sortPosition;
    float sortOffset;
    u32 flags;
    struct {
        union LayoutStore *layout; /* layout record this group was built from */
    } owner;
} NmlBlockGroup;

/*
 * One fade controller (the four instances are s_inFadeIn, s_inFadeOut,
 * s_inActiveFadeIn and s_inActiveFadeOut):
 *   - color: red, green and blue scaled to 0..255
 *   - level: the computed fade level, frame / duration * 128
 *   - frame: countdown frame counter, -1 while inactive
 *   - duration: fade length in frames
 *   - skipRender: the fade counts down without drawing its sprite
 *   - direction: 0 for a fade-out (the level rises), 1 for a fade-in
 *   - mode: the mode argument of the setter, stored and not read here
 *   - dispose: a request to end the fade at its next step
 *   - cancelFrames: frames during which the fade is suppressed. Counted down
 *     once per flush by nmlModelFadeDoit
 *   - startDelay: frames to wait before the fade starts
 *   - locked: holds the fade at its last frame instead of letting it finish
 */
typedef struct {
    int color[3];
    int level;
    int frame;
    int duration;
    int skipRender;
    int direction;
    int mode;
    int dispose;
    int cancelFrames;
    int startDelay;
    int locked;
    /* The frame count that the step of the last logic frame drew the fade at, and whether it
     * drew it: the frames drawn before the next logic frame show the fade on its way from there. */
    int drawnFrame;
    int drawn;
} FadeControl;

/* Parent records reference render layouts, with the two counters of the
 * blocks the parent added to its alpha and non-alpha groups. */
typedef struct NmlParentBuffer {
    LayoutStore *layout;
    int nonAlphaCount;
    int alphaCount;
} NmlParentBuffer;

typedef NmlParentBuffer NmlParentBuf;

/* The projected texture parameters a caller hands to nmlModelSetProreal. */
struct NmlProRealState;

/* The mode of each of the four windows: 0 off, 1 only the models entered
 * for it, 2 only the models of window 0. */
extern int x1_g_aSubWindow[NML_WINDOW_COUNT];

/*
 * The passes of the flush, as the draw items name them in their pass number
 * (the low byte, with the viewport in the byte above it).
 */
enum NmlPass {
    NML_PASS_OPAQUE = 1,      /* nmlModelFlushSubNonAlpha */
    NML_PASS_ALPHA_DEPTH = 2, /* the depth pass of an alpha group */
    NML_PASS_ALPHA_COLOR = 3, /* the color pass of an alpha group */
    NML_PASS_SILHOUETTE = 4,  /* nmlModelRenderTexture, into the texture area */
    NML_PASS_PROREAL = 5,     /* nmlModelRenderProreal */
    NML_PASS_DROP = 6         /* nmlModelRenderDrop */
};

/* ---- The library's functions ---- */

/* Queues a function that draws with the frame services at the place of the
 * flush where the original sent direct data of the same mode
 * (nmlModelDirectSend). Every sender of console drawing commands as direct
 * data draws through such a function. */
void x1_nmlModelDirectDraw(int mode, void (*draw)(void *user), void *user);

int x1_nmlModelLexDataCheck(NmlModel *model);
void x1_nmlModelEntry(NmlModel *model);
void x1_nmlModelEntryEffect(NmlModel *model);
void x1_nmlModelEntryCard(NmlModel *model);
void x1_nmlModelInit(void);

void x1_nmlModelSetMatrix(void *matrix);
void x1_nmlModelSetParent(void *parent);
void x1_nmlModelSetFaceModel(int enabled);
void x1_nmlModelSetHumanModel(int enabled);
void x1_nmlModelSetShapeId(int shapeId, float weight);
void x1_nmlModelSetToumeiParts(int partId, float alpha);
void x1_nmlModelSetPixelAlpha(int alpha);
void x1_nmlModelSetPartsPixelAlpha(int partId, int alpha);
void x1_nmlModelSetScale(const Vector4 *scale);
void x1_nmlModelSetTexfunc(int texfunc);
void x1_nmlModelSetMulColor(const Vector4 *color);
void x1_nmlModelSetGlobalFogCol(const Vector4 *color);
void x1_nmlModelSetPointLight(unsigned int index, const Vector4 *position, const Vector4 *color);
void x1_nmlModelSetGlobalPointLight(int index, const Vector4 *position, const Vector4 *color);
void x1_nmlModelSetShadowHeight(float height);
void x1_nmlModelSetShadowVec(const Vector4 *shadowVector);
void x1_nmlModelSetShadowMapEntry(void);
void x1_nmlModelSetMapEntry(void);
void x1_nmlModelSetProreal(struct NmlProRealState *input);
int x1_nmlModelSetTexProreal(void);
int x1_nmlModelSetAxisSymmetry(float symmetry);
void x1_nmlModelSetTexOffset(const char *name, float offsetU, float offsetV);
void x1_nmlModelInitPartsVisible(NmlModel *model, int visible);
void x1_nmlModelSetPartsVisible(NmlModel *model, int partId, int visible);
void x1_nmlModelSetNameVisible(NmlModel *model, const char *name, int visible, int match);
unsigned int x1_nmlModelGetFogPara(const Vector4 *position);
unsigned int x1_nmlModelGetFogParaStudio(const Vector4 *position, int studio);
int x1_nmlModelAskNonLinearCamera(void);

void x1_nmlModelSetBackBufferClear(void);
void x1_nmlModelSetBackBufferToEventSkip(int ownerIndex);
void x1_nmlModelSendBackBufferSignal(void);
int x1_nmlModelIsBackBufferRequest(void);
void x1_nmlModelSendPacketChangeSignal(void);
void x1_nmlModelSendPauseSignal(int pause);
void x1_nmlModelSendMenuStart(void);
void x1_nmlModelSendMenuEnd(void);
int x1_nmlModelGetMenuStatus(void);
void x1_nmlModelSendSignalStartBattle(void);
void x1_nmlModelSendSignalEventFinish(void);
void x1_nmlModelSendSignalMovieStart(void);
void x1_nmlModelSendSignalMovieFinish(int mode);
void x1_nmlModelSetMpeg2CrossFadeTime(int time);
void x1_nmlModelSendRenderCancel(void);
int x1_nmlModelGetRenderCancel(void);

void x1_nmlModelSetFadeOut(int duration, int mode);
void x1_nmlModelSetFadeInInterrupt(int frames, float red, float green, float blue);
void x1_nmlModelSetActiveFadeOut(int duration, int packedColor, int startDelay);
void x1_nmlModelSetActiveFadeIn(int duration, int packedColor, int startDelay);
void x1_nmlModelSetActiveFadeInCancel(int frames);
void x1_nmlModelSetActiveFadeOutCancel(int frames);
void x1_nmlModelSetFadeOutLock(void);
void x1_nmlModelSetFadeOutLockOff(void);
void x1_nmlModelSetFadeOutDispose(void);
void x1_nmlModelSetFadeInDispose(void);
void x1_nmlModelFadeDoit(void);
int x1_nmlModelGetFadeLevel(void);

/* ---- The entry side's records, for the flush and for tests ---- */

/* The program family of a block under a layout, by the rule of the original's
 * program loader: the pass bits of the render status first (silhouette,
 * projected texture, drop shadow), then point lights, then the skin bit. */
int x1_nmlModelBlockFamily(const NmlModelBlock *block, const LayoutStore *layout);

typedef struct NmlEntryGroupInfo {
    int firstSlot; /* first block slot. An alpha group runs downward from it */
    int blockCount;
    int gameBlockCount; /* of blockCount, the blocks the entry's view rule keeps */
    float sortDistance;
    u32 flags; /* enum NmlGroupFlag */
    const LayoutStore *layout;
} NmlEntryGroupInfo;

typedef struct NmlEntrySlotInfo {
    const NmlModelBlock *block;
    int blockIndex; /* index of the block in its model */
    int modelIndex; /* index of the entered model */
    const LayoutStore *layout;
    int family;        /* enum NmlMicrocode, outside the shadow passes */
    unsigned int cull; /* what the entry's view rule says of the block (ZR_CULL_ of zohar/zr_scene.h) */
} NmlEntrySlotInfo;

int x1_nmlModelEntryCount(void);
const LayoutStore *x1_nmlModelEntryLayout(int modelIndex);
/* alpha 0: the non-alpha groups. alpha 1: the alpha groups. */
int x1_nmlModelGroupCount(int alpha);
int x1_nmlModelGroupInfo(int alpha, int groupIndex, NmlEntryGroupInfo *out);
/* The groups of blocks the entry's view rule left out, of models without a group of that kind
 * otherwise, which only views of other cameras draw. */
int x1_nmlModelOutGroupCount(int alpha);
int x1_nmlModelOutGroupInfo(int alpha, int groupIndex, NmlEntryGroupInfo *out);
int x1_nmlModelSlotInfo(int slot, NmlEntrySlotInfo *out);
/* Blocks waiting in the map's last entry list. */
int x1_nmlModelLastEntryCount(void);
/* The two steps the flush starts with: the sort of the alpha groups, far to
 * near, and one group per block of the last entry list behind them. */
void x1_nmlModelGroupSort(void);
void x1_nmlModelGroupLastEntry(void);
/* Replaces the alpha groups with count empty groups of the given distances, group i with
 * first slot i, for tests of the sort. Returns the count set, at most the group limit. */
int x1_nmlModelGroupSetDistances(const float *distances, int count);
/* The back buffer record, by the index of the documentation (0 to 9). */
int x1_nmlModelBackBufferWord(int index);
const LayoutStore *x1_nmlModelInputLayout(void);

#endif /* SRC_MAIN_NML_MODEL_SET_H */
