#include "common.h"
#include "shared.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "gs.h"
#include "main/Packet.h"
#include "main/xgl_2.h"
#include "main/xgl_render.h"
#include "main/xc_decode.h"

/* One value of the scratchpad block at 0x70000000 (the effect work area). */
#define SEF_SCRATCHPAD(type, offset) (*(type *)(0x70000000 + (offset)))
/* Row-major 4x4 float matrix. */
#define GIF_REGS_RGBAQ_XYZ2_X4 0x055551ee
#define GIF_REGS_RGBAQ_ST_XYZ2_X4 0x252521ee
#define GS_SET_FRAME(fbp, fbw, psm, fbmsk) ((u64)(fbp) | ((u64)(fbw) << 16) | ((u64)(psm) << 24) | ((u64)(fbmsk) << 32))

void x3_ACT_DrawShadowBegin(void);
void x3_ACT_DrawShadowEnd(void);

extern XglRenderState sRender;
int x3_F2I(float value);
float x3_I2F(int value);
void x3_xglRotTransPersN(ScreenVector4 *destination, Matrix4 matrix, const Vector4 *source, int count, int cameraId);
void x3_xglMatrixMul(Matrix4 destination, Matrix4 left, Matrix4 right);
void x3_xglMatrixStackUnit(void);
void x3_xglMatrixStackTrans(const Vector4 *vector);
void x3_xglMatrixStackRotY(float angle);
void x3_xglMatrixStackMulVector(Vector4 *destination, const Vector4 *source);
union Matrix;
void x3_nmlModelDirectSend(int key, void *data, int qwc);

typedef struct {
    u32 loopAndEndFlags;
    u32 primFlagsAndRegCount;
    u32 registers_low;
    u32 registers_high;
} GifTag;

/* One A+D register write of the GIF packets: the value word, then the register address word. */
typedef struct {
    u64 registerValue;
    u64 register_address;
} GifAdQuad;

/* Each source point contributes three words to the rear-shadow packet. */
typedef struct {
    int x;
    int y;
    int z;
} DropShadowSourcePoint;

typedef struct {
    DropShadowSourcePoint *points[4];
} DropShadowBackEntry;

typedef struct {
    u32 x;
    u32 y;
    int z;
    u32 w;
} DropShadowPacketPoint;

typedef struct {
    DropShadowSourcePoint point;
    u32 valid;
} DropShadowSourceVertex;

/* The projected vertices of a shadow: xglRotTransPersN stores them as screen vectors, then the draw code
   reads the point and keeps the valid flag in the fourth word. */
typedef union {
    ScreenVector4 screen[128];
    DropShadowSourceVertex vertices[128];
} DropShadowProjection;

typedef struct {
    float s;
    float t;
    u8 unmodeled_08[8];
    DropShadowPacketPoint point;
} DropShadowTexturedPoint;

typedef struct {
    u32 quadwordCountAndId;
    u32 tagAddress;
} GifDmaTag;

/* One shadow quad packet: the back passes send RGBAQ + four XYZ2 (GIF
 * registers 0x055551ee), the front pass RGBAQ + four ST/XYZ2 pairs
 * (0x252521ee), so the vertex block is either point kind. */
typedef struct {
    GifDmaTag dma_tag;
    u32 vif_nop;
    u32 vif_direct;
    GifTag gif_tag;
    u32 packet_header_20;
    u8 unmodeled_24[4];
    u32 test_environment_register;
    u8 unmodeled_2c[4];
    u32 render_state_register;
    u32 packet_header_34;
    u32 shadow_context_register;
    u32 unmodeled_3c;
    u32 color[4];
    union {
        DropShadowPacketPoint points[4];
        DropShadowTexturedPoint textured_points[4];
    };
} ActDropShadowPacket;

typedef struct {
    Matrix4 rows;
} ActShadowMatrix;

/* An actor shadow matrix, also viewed as the xgl Matrix union the matrix helpers take. */
typedef union {
    ActShadowMatrix shadow;
    Matrix matrix;
} ActShadowMatrixView;

typedef struct {
    Vector4Elements temporary; /* built as four floats, passed to the Vector4 helpers as a whole */
    Vector4 outer_offset;
    Vector4 inner_offset;
    Vector4 axial_offset;
    u8 unmodeled_40[0x10];
    Vector4 perpendicular;
    ActShadowMatrix model;
    ActShadowMatrix flatten;
    ActShadowMatrixView translated_end;
    ActShadowMatrix first_world;
    ActShadowMatrix second_world;
    Vector4 vertices[128];
    DropShadowProjection projection;
    u8 back_shadow_status[16];
    DropShadowBackEntry back_shadow_entries[16];
    u8 unmodeled_12b0[8];
    u8 camera_index;
    u8 unmodeled_12b9[2];
    u8 alpha;
    u8 unmodeled_12bc[4];
    ActDropShadowPacket packet;
} ActDropShadowWorkspace;

typedef unsigned int ActShadowQuadword __attribute__((mode(TI)));

typedef union {
    ActShadowQuadword quadword;
    DropShadowPacketPoint packetPoint;
    ScreenVector4 screen;
} ActZeldaShadowPoint;

typedef union {
    ActShadowQuadword quadword;
    struct {
        u32 red;
        u32 green;
        u32 blue;
        u32 alpha;
    } rgba;
} ActZeldaShadowColor;

typedef struct {
    ActZeldaShadowColor color;
    ActZeldaShadowPoint point;
} ActZeldaShadowVertex;

typedef struct {
    u64 command_words[10];
    ActZeldaShadowVertex vertices[6];
    u64 trailer[2];
} ActZeldaShadowPacket;

typedef struct {
    Vector4 translation;
    ActShadowMatrix matrix;
    ActShadowMatrix transform;
    Vector4 vertices[5];
    ActZeldaShadowPoint projected[5];
    float height;
    float angle;
    float radius;
    u32 camera_index;
    ActZeldaShadowPacket packet;
} ActShadowScratchpad;

typedef struct {
    ActShadowMatrixView matrices[73];
} ActShadowMatrixSet;

/* The camera record xglStudioGetCamera2 returns is opaque here. Its first word is the active flag (lw $3,0($2) in
 * the loop of DrawZeldaShadow); the record's owner header is a shared-header need. */
struct XglCamera;
struct XglCamera *x3_xglStudioGetCamera2(int camera_index);

/* The model pack header (rsrc[XAct_Rsrc_MDL]): the magic "pxy" in its low three bytes, and the number of joint
 * matrices. */
typedef struct {
    u64 magic;
    u8 unmodeled_08[84];
    int jointCount;
} ActDropCircleLink;

/* The XenoActor fields the shadow functions read, at the offsets DrawZeldaShadow loads them from: centerOffset is
   vector70, lightDirection and shadowLight are light.directions[0] and light.shadows[0], globalMatrixPtr is pGlobalMat,
   jointMatrices the global joint matrices and groundHeight the ground height of the collision object (-1000 when none).
 */
typedef struct {
    u8 unmodeled_000[0x10];
    float shadow_radius;
    u8 unmodeled_014[0x20 - 0x14];
    float position[3];
    u8 unmodeled_02c[0x54 - 0x2c];
    float yaw;
    u8 unmodeled_058[0x70 - 0x58];
    Vector4 centerOffset;
    u8 unmodeled_080[0xa0 - 0x80];
    float shadowStrength;
    u8 unmodeled_a4[0xb0 - 0xa4];
    ActShadowMatrix localMatrix;
    u8 unmodeled_f0[0x140 - 0xf0];
    Vector4 lightDirection;
    u8 unmodeled_150[0x230 - 0x150];
    Vector4 shadowLight;
    u8 unmodeled_240[0x504 - 0x240];
    ActDropCircleLink *modelPack;
    u8 unmodeled_508[0x544 - 0x508];
    void *globalMatrixPtr;
    u8 unmodeled_548[0x650 - 0x548];
    ActShadowMatrixSet *jointMatrices;
    u8 unmodeled_654[0x6b8 - 0x654];
    float groundHeight;
} ActShadowActor;

#define SCREEN_CLIP_MASK 0xffff0000u

/* Status of a drop-shadow quad, set by DrawDropShadowSubChk: 1 back-facing, 2 front-facing. */
enum {
    DROP_SHADOW_STATUS_BACK = 1,
    DROP_SHADOW_STATUS_FRONT = 2,
};

/* Texture coordinate origin and scale of the textured drop-shadow quads. */
#define DROP_SHADOW_TEXTURE_U_ORIGIN 0x6ff8
#define DROP_SHADOW_TEXTURE_V_ORIGIN 0x71f7
#define DROP_SHADOW_TEXTURE_COORDINATE_SCALE (1.0f / 8192.0f)

extern GifAdQuad x3_actShadowBeginQuads[10];
extern GifAdQuad x3_Tail_10[3];
extern GifAdQuad x3_gDropShadowSetupQuads[5];
extern GifAdQuad x3_gDropShadowRestoreQuads[3];
/* The render state; the shadow packets read its display buffer base. */
extern XglRenderStateBlock x3_gRenderStateBlock;

/* Steps *decrementedValue down by decrementAmount and clamps the result into [lowerBound, upperBound];
 * the equal-to-bound cases pick the opposite bound as the original selects them. */
void x3_ActClampDecrementedFloat(f32 *decrementedValue, f32 decrementAmount, f32 lowerBound, f32 upperBound) {
    f32 valueBeforeStep;
    f32 stepped;
    f32 high_candidate;
    f32 low_candidate;

    high_candidate = upperBound;
    valueBeforeStep = *decrementedValue;
    stepped = valueBeforeStep - decrementAmount;
    low_candidate = lowerBound;
    if (high_candidate < stepped) {
        if (valueBeforeStep != high_candidate) {
            low_candidate = high_candidate;
        }
        *decrementedValue = low_candidate;
        return;
    }
    if (stepped < lowerBound) {
        if (valueBeforeStep != lowerBound) {
            high_candidate = lowerBound;
        }
        *decrementedValue = high_candidate;
        return;
    }
    *decrementedValue = stepped;
}

/* Literals the asm of itemLinksLoadFromChr reads through their labels. */
extern const char x3_itemLinksPointName[8];

extern const char x3_xenoActorUnpackFileName[32];

const char x3_itemLinksPointName[8] = "pChr";
const char x3_xenoActorUnpackFileName[32] = "XenoActorUnpack.euc.c";

typedef struct ItemLinkEntry {
    u8 unmodeled_000[0x504];
    void *firstLink;
    void *secondLink;
    void *thirdLink;
    u8 unmodeled_510[0x52c - 0x510];
    XcPayloadLinks *payload;
    void *fourthLink;
} ItemLinkEntry;

int x3_xcLocatePayload(XcPayloadLinks **payload, u8 *source);
void x3_assertFailed(const char *message, const char *file, int line);

/* Finds the payload of the chr file pChr and stores its four optional link pointers (each
   present one is the payload base plus its offset) in itemLinkEntry. Returns 0 when no payload is found. */
int x3_itemLinksLoadFromChr(ItemLinkEntry *itemLinkEntry, u8 *pChr) {
    void *linkTargets[4];
    XcPayloadLinks *payloadLinks;
    XcPayloadLinks *payloadHeader;

    memset(linkTargets, 0, 16);
    if (pChr == 0) {
        x3_assertFailed(x3_itemLinksPointName, x3_xenoActorUnpackFileName, 16);
    }
    if (x3_xcLocatePayload(&payloadLinks, pChr) == 0) {
        return 0;
    }
    /* kept: the payloadHeader copy decides the emitted load order. */
    payloadHeader = payloadLinks;
    itemLinkEntry->payload = payloadHeader;
    if (payloadHeader->firstPresent != 0) {
        linkTargets[0] = (u8 *)payloadHeader + payloadHeader->firstOffset;
    }
    if (payloadHeader->secondPresent != 0) {
        linkTargets[1] = (u8 *)payloadHeader + payloadHeader->secondOffset;
    }
    if (payloadHeader->thirdPresent != 0) {
        linkTargets[2] = (u8 *)payloadHeader + payloadHeader->thirdOffset;
    }
    if (payloadHeader->fourthPresent != 0) {
        linkTargets[3] = (u8 *)payloadHeader + payloadHeader->fourthOffset;
    }
    itemLinkEntry->firstLink = linkTargets[0];
    itemLinkEntry->secondLink = linkTargets[1];
    itemLinkEntry->thirdLink = linkTargets[2];
    itemLinkEntry->fourthLink = linkTargets[3];
    return 1;
}

void x3_xglMatrixRotY(Matrix4 destination, Matrix4 source, float angle);

typedef struct {
    u8 unmodeled_000[0x10];
    float shadow_radius;
    u8 unmodeled_014[0x20 - 0x14];
    float position[3];
    u8 unmodeled_02c[0x54 - 0x2c];
    float yaw;
    u8 unmodeled_058[0x70 - 0x58];
    Vector4 centerOffset;
    u8 unmodeled_080[0x9c - 0x80];
    s16 shadow_type;
    u8 unmodeled_09e[0xa0 - 0x9e];
    float shadowStrength;
    u8 unmodeled_a4[0xb0 - 0xa4];
    ActShadowMatrix localMatrix;
    u8 unmodeled_f0[0x140 - 0xf0];
    Vector4 lightDirection;
    u8 unmodeled_150[0x230 - 0x150];
    Vector4 shadowLight;
    u8 unmodeled_240[0x504 - 0x240];
    ActDropCircleLink *modelPack;
    u8 unmodeled_508[0x544 - 0x508];
    void *globalMatrixPtr;
    u8 unmodeled_548[0x650 - 0x548];
    ActShadowMatrixSet *jointMatrices;
    u8 unmodeled_654[0x6b8 - 0x654];
    float groundHeight;
} ActShadowActorView;

typedef struct {
    u64 command_words[4];
    ActZeldaShadowVertex vertices[8];
} ActCircleShadowPacket;

typedef struct {
    u8 unmodeled_000[0x10];
    ActShadowMatrix transform;
    ActShadowMatrix model;
    Vector4 vertices[16];
    ActZeldaShadowPoint projected[16];
    u32 camera_index : 32;
    u8 unmodeled_294[0x0c];
    ActCircleShadowPacket packet;
} ActCircleShadowScratchpad;

extern u8 x3_circleShadowPointFlags[16];

extern GifAdQuad x3_circleShadowSetupQuads[5];

extern GifAdQuad x3_circleShadowRestoreQuads[3];

/* Circle shadow of an actor: 16 template points on the xz plane (radius and corner), moved to the
   actor position, projected and sent as two packets of eight vertices plus the setup and restore quads.
   Skipped when a point is clipped or behind the camera. */
void x3_DrawCircleShadow(ActShadowActorView *actor) {
    ActCircleShadowScratchpad *scratchpad = &SEF_SCRATCHPAD(ActCircleShadowScratchpad, 0x0);
    float radius;
    float corner;
    int cameraIndex;
    int vertexIndex;
    int batchIndex;
    ActZeldaShadowPoint *projectedPoint;
    ActZeldaShadowVertex *outputVertex;
    u8 *pointFlags;

    x3_xglMatrixUnit(scratchpad->model.rows);
    scratchpad->model.rows[3][0] = actor->position[0];
    scratchpad->model.rows[3][2] = actor->position[2];
    if (actor->groundHeight == -1000.0f) {
        scratchpad->model.rows[3][1] = actor->position[1] + 0.02f;
    } else {
        scratchpad->model.rows[3][1] = actor->groundHeight + 0.02f;
    }
    x3_xglMatrixRotY(scratchpad->transform.rows, scratchpad->model.rows, actor->yaw);
    cameraIndex = 0;
    while (cameraIndex < 2 && x3_xglStudioGetCamera2(cameraIndex)->active != 1) {
        cameraIndex++;
    }
    scratchpad->camera_index = cameraIndex;
    radius = actor->shadow_radius;
    corner = radius * 0.7f;
    /* kept: the chained template assignments below set the point order and the codegen. */
    scratchpad->vertices[0].x = scratchpad->vertices[1].x = scratchpad->vertices[5].x = scratchpad->vertices[14].x =
        scratchpad->vertices[15].x = 0.0f;
    scratchpad->vertices[6].x = scratchpad->vertices[7].x = scratchpad->vertices[8].x = scratchpad->vertices[9].x =
        scratchpad->vertices[13].x = -scratchpad->vertices[0].x;
    scratchpad->vertices[2].x = scratchpad->vertices[4].x = radius - (radius - corner);
    scratchpad->vertices[10].x = scratchpad->vertices[12].x = -scratchpad->vertices[2].x;
    scratchpad->vertices[3].x = radius;
    scratchpad->vertices[11].x = -radius;
    scratchpad->vertices[1].y = scratchpad->vertices[2].y = scratchpad->vertices[3].y = scratchpad->vertices[4].y =
        scratchpad->vertices[5].y = scratchpad->vertices[6].y = scratchpad->vertices[7].y = scratchpad->vertices[8].y =
            scratchpad->vertices[9].y = scratchpad->vertices[10].y = scratchpad->vertices[11].y =
                scratchpad->vertices[12].y = scratchpad->vertices[13].y = scratchpad->vertices[14].y =
                    scratchpad->vertices[15].y = scratchpad->vertices[0].x;
    scratchpad->vertices[0].y = scratchpad->vertices[0].x;
    scratchpad->vertices[3].z = scratchpad->vertices[7].z = scratchpad->vertices[8].z = scratchpad->vertices[11].z =
        scratchpad->vertices[15].z = scratchpad->vertices[0].x;
    scratchpad->vertices[0].z = scratchpad->vertices[0].x;
    scratchpad->vertices[2].z = scratchpad->vertices[12].z = corner;
    scratchpad->vertices[4].z = scratchpad->vertices[10].z = -corner;
    scratchpad->vertices[1].z = scratchpad->vertices[13].z = scratchpad->vertices[14].z = radius;
    scratchpad->vertices[5].z = scratchpad->vertices[6].z = scratchpad->vertices[9].z = -radius;
    scratchpad->vertices[0].w = scratchpad->vertices[1].w = scratchpad->vertices[2].w = scratchpad->vertices[3].w =
        scratchpad->vertices[4].w = scratchpad->vertices[5].w = scratchpad->vertices[6].w = scratchpad->vertices[7].w =
            scratchpad->vertices[8].w = scratchpad->vertices[9].w = scratchpad->vertices[10].w =
                scratchpad->vertices[11].w = scratchpad->vertices[12].w = scratchpad->vertices[13].w =
                    scratchpad->vertices[14].w = scratchpad->vertices[15].w = 1.0f;
    x3_xglRotTransPersN(&scratchpad->projected[0].screen, scratchpad->transform.rows, scratchpad->vertices, 16,
                     cameraIndex);
    {
        ActZeldaShadowPoint *clipPoint = scratchpad->projected;
        int clipIndex;

        for (clipIndex = 0; clipIndex < 16; clipIndex++, clipPoint++) {
            if (clipPoint->screen.x & SCREEN_CLIP_MASK) {
                return;
            }
            if (clipPoint->screen.y & SCREEN_CLIP_MASK) {
                return;
            }
            if (clipPoint->screen.z < 0) {
                return;
            }
        }
    }
    x3_nmlModelDirectSend(8, x3_circleShadowSetupQuads, 5);
    pointFlags = x3_circleShadowPointFlags;
    /* GIF tag and register words of the circle packet. */
    scratchpad->packet.command_words[1] = 0x5100001100000000ULL;
    scratchpad->packet.command_words[2] = 0x0026c00000008001ULL;
    scratchpad->packet.command_words[3] = 0x5151515151515151ULL;
    projectedPoint = scratchpad->projected;
    scratchpad->packet.command_words[0] = 0;
    for (batchIndex = 0; batchIndex < 2; batchIndex++) {
        outputVertex = scratchpad->packet.vertices;
        for (vertexIndex = 7; vertexIndex >= 0; vertexIndex--, outputVertex++, projectedPoint++, pointFlags++) {
            outputVertex->color.rgba.red = 0;
            outputVertex->color.rgba.green = 0;
            outputVertex->color.rgba.blue = 0;
            if ((*pointFlags & 1) == 0) {
                outputVertex->color.rgba.alpha = (u32)(int)(actor->shadowStrength * 90.0f);
            } else {
                outputVertex->color.rgba.alpha = 0;
            }
            outputVertex->point.packetPoint.x = projectedPoint->screen.x;
            outputVertex->point.packetPoint.y = projectedPoint->screen.y;
            outputVertex->point.packetPoint.z = projectedPoint->screen.z;
            outputVertex->point.packetPoint.w = (*pointFlags & 2) ? 0x8000 : 0;
        }
        x3_nmlModelDirectSend(8, &scratchpad->packet, 18);
    }
    x3_nmlModelDirectSend(8, x3_circleShadowRestoreQuads, 3);
}

/* Projects the five points of one Zelda shadow contact and sends them as one
 * packet. The shadow is skipped when a point is outside the GS window or behind
 * the camera. */
void x3_DrawZeldaShadowSub(ActShadowScratchpad *scratchpad, ActShadowMatrix *matrix) {
    float alpha;
    int i;
    ActZeldaShadowPoint *point;

    x3_xglMatrixMul(scratchpad->transform.rows, scratchpad->matrix.rows, matrix->rows);
    scratchpad->translation.x = scratchpad->transform.rows[3][0];
    scratchpad->translation.y = scratchpad->transform.rows[3][1];
    scratchpad->translation.z = scratchpad->transform.rows[3][2];
    scratchpad->translation.w = 1.0f;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackTrans(&scratchpad->translation);
    x3_xglMatrixStackRotY(scratchpad->angle);

    scratchpad->translation.x = 0.0f;
    scratchpad->translation.y = 0.0f;
    scratchpad->translation.z = 0.0f;
    x3_xglMatrixStackMulVector(&scratchpad->vertices[0], &scratchpad->translation);
    scratchpad->translation.x = -0.1f;
    x3_xglMatrixStackMulVector(&scratchpad->vertices[1], &scratchpad->translation);
    scratchpad->translation.x = 0.1f;
    x3_xglMatrixStackMulVector(&scratchpad->vertices[3], &scratchpad->translation);
    scratchpad->translation.x = 0.0f;
    scratchpad->translation.z = -0.15f;
    x3_xglMatrixStackMulVector(&scratchpad->vertices[2], &scratchpad->translation);
    scratchpad->translation.z = scratchpad->radius;
    x3_xglMatrixStackMulVector(&scratchpad->vertices[4], &scratchpad->translation);

    x3_xglRotTransPersN(&scratchpad->projected[0].screen, 0, scratchpad->vertices, 5, scratchpad->camera_index);
    for (point = scratchpad->projected, i = 0; i < 5; i++, point++) {
        if (point->packetPoint.x & SCREEN_CLIP_MASK) {
            return;
        }
        if (point->packetPoint.y & SCREEN_CLIP_MASK) {
            return;
        }
        if (point->packetPoint.z < 0) {
            return;
        }
        point->packetPoint.w = 0;
    }

    scratchpad->packet.command_words[1] = 0x5100001100000000ULL;
    scratchpad->packet.command_words[2] = 0x0026c00000008001ULL;
    scratchpad->packet.command_words[3] = 0xe515151515151eeeULL;
    scratchpad->packet.command_words[4] = 0x0000000131000000ULL;
    scratchpad->packet.command_words[0] = 0;
    scratchpad->packet.command_words[5] = 0x4e;
    scratchpad->packet.command_words[6] = 0x53001;
    scratchpad->packet.command_words[7] = 0x47;
    scratchpad->packet.command_words[8] = 0x44;
    scratchpad->packet.command_words[9] = 0x42;
    /* Alpha falls off with the matrix height above the shadow height, clamped to 0..1. */
    alpha = (0.05f - ((matrix->rows[3][1] - scratchpad->height) - 0.13f)) * 20.0f;
    if (alpha < 0.0f) {
        alpha = 0.0f;
    }
    if (alpha > 1.0f) {
        alpha = 1.0f;
    }

    scratchpad->packet.vertices[0].color.rgba.red = 0;
    scratchpad->packet.vertices[0].color.rgba.green = 0;
    scratchpad->packet.vertices[0].color.rgba.blue = 0;
    scratchpad->packet.vertices[0].color.rgba.alpha = x3_F2I(alpha * 96.0f);
    scratchpad->packet.vertices[1].color.rgba.red = 0;
    scratchpad->packet.vertices[1].color.rgba.green = 0;
    scratchpad->packet.vertices[1].color.rgba.blue = 0;
    scratchpad->packet.vertices[1].color.rgba.alpha = 0;
    /* Vertex-copy block, kept as the original inline asm: vertex 0/1 points
     * from projected[0..1], then vertex 1's colour quadword (in $2) copied to
     * vertices 2..5 and the remaining points (in $3) from projected[1..4].
     * Plain 128-bit C copies emit the same lq/sq but cannot reproduce the
     * original $2/$3 allocation around the packet trailer. */
    __asm__ __volatile__("lq $2, 0(%1)\n\t"
                         "lq $3, 16(%1)\n\t"
                         "sq $2, 16(%0)\n\t"
                         "sq $3, 48(%0)\n\t"
                         "lq $2, 32(%0)\n\t"
                         "sq $2, 160(%0)\n\t"
                         "sq $3, 176(%0)\n\t"
                         "lq $3, 32(%1)\n\t"
                         "sq $2, 64(%0)\n\t"
                         "sq $3, 80(%0)\n\t"
                         "lq $3, 48(%1)\n\t"
                         "sq $2, 96(%0)\n\t"
                         "sq $3, 112(%0)\n\t"
                         "lq $3, 64(%1)\n\t"
                         "sq $2, 128(%0)\n\t"
                         "sq $3, 144(%0)\n\t"
                         :
                         : "r"(&scratchpad->packet.vertices[0].color), "r"(scratchpad->projected)
                         : "$2", "$3", "memory");
    scratchpad->packet.trailer[0] = 0x31000000;
    scratchpad->packet.trailer[1] = 0x4e;
    x3_nmlModelDirectSend(8, &scratchpad->packet, 18);
}

/* Draws the Zelda-style shadow of one actor: the ground height, the first active camera, a copy of the matrix,
   a radius from the light's vertical component (at least 0.15), and two DrawZeldaShadowSub passes. */
void x3_DrawZeldaShadow(ActShadowActor *actor) {
    ActShadowScratchpad *scratchpad = &SEF_SCRATCHPAD(ActShadowScratchpad, 0x0);
    int shadowCameraIndex;
    float *direction;

    if (actor->jointMatrices == 0) {
        return;
    }
    if (actor->groundHeight == -1000.0f) {
        scratchpad->height = actor->position[1] + 0.02f;
    } else {
        scratchpad->height = actor->groundHeight + 0.02f;
    }
    for (shadowCameraIndex = 0; shadowCameraIndex < 2; shadowCameraIndex++) {
        if (x3_xglStudioGetCamera2(shadowCameraIndex)->active == 1) {
            break;
        }
    }
    scratchpad->camera_index = shadowCameraIndex;
    {
        ActShadowMatrix *scratchMatrix = &scratchpad->matrix;
        ActShadowMatrix *matrix = &actor->jointMatrices->matrices[1].shadow;
        QuadwordCopyMatrix(scratchMatrix, matrix);
    }
    if (actor->shadowLight.w == 0.0f) {
        direction = &actor->lightDirection.x;
    } else {
        direction = &actor->shadowLight.x;
    }
    scratchpad->radius = __builtin_sqrtf(1.0f - direction[1] * direction[1]) * 0.5f;
    if (scratchpad->radius < 0.15f) {
        scratchpad->radius = 0.15f;
    }
    scratchpad->angle = atan2f(-direction[0], -direction[2]);
    x3_DrawZeldaShadowSub(scratchpad, &actor->jointMatrices->matrices[9].shadow);
    x3_DrawZeldaShadowSub(scratchpad, &actor->jointMatrices->matrices[5].shadow);
}

/* Classifies the quadsToProcess quads of one segment: each quad's four corners (picked by quadIndices) go to
 * back_shadow_entries, and its facing status (1 back, 2 front, from the sign of the projected cross product) to
 * back_shadow_status. Returns the sum of the statuses, or 0 when a corner is not valid. */
int x3_DrawDropShadowSubChk(ActDropShadowWorkspace *shadow, u8 *quadIndices, int segmentVertexBase, int quadsToProcess) {
    int processed = 0;
    int facingStatusSum = 0;
    u8 *quadFacing = shadow->back_shadow_status;
    DropShadowBackEntry *backEntry = shadow->back_shadow_entries;
    DropShadowSourceVertex *vertices;

    if (quadsToProcess > 0) {
        vertices = &shadow->projection.vertices[segmentVertexBase];
        do {
            DropShadowSourceVertex *firstCorner = &vertices[quadIndices[0]];
            DropShadowSourceVertex *secondCorner = &vertices[quadIndices[1]];
            DropShadowSourceVertex *thirdCorner = &vertices[quadIndices[2]];
            DropShadowSourceVertex *fourthCorner = &vertices[quadIndices[3]];
            int firstCornerX;
            int secondCornerX;
            int thirdCornerX;
            int firstCornerY;
            int secondCornerY;
            int thirdCornerY;
            int orientationValue;

            if (firstCorner->valid == 0 || secondCorner->valid == 0 || thirdCorner->valid == 0 ||
                fourthCorner->valid == 0) {
                return 0;
            }
            firstCornerX = firstCorner->point.x;
            thirdCornerX = thirdCorner->point.x;
            firstCornerY = firstCorner->point.y;
            secondCornerY = secondCorner->point.y;
            secondCornerX = secondCorner->point.x;
            thirdCornerY = thirdCorner->point.y;
            backEntry->points[3] = &fourthCorner->point;
            backEntry->points[0] = &firstCorner->point;
            backEntry->points[1] = &secondCorner->point;
            backEntry->points[2] = &thirdCorner->point;
            backEntry++;

            orientationValue = thirdCornerX * firstCornerY + firstCornerX * secondCornerY +
                               secondCornerX * thirdCornerY - thirdCornerX * secondCornerY -
                               firstCornerX * thirdCornerY - secondCornerX * firstCornerY;
            if ((float)orientationValue >= 0.0f) {
                *quadFacing = DROP_SHADOW_STATUS_BACK;
            } else {
                *quadFacing = DROP_SHADOW_STATUS_FRONT;
            }
            facingStatusSum += *quadFacing;
            quadFacing++;
            quadIndices += 4;
            processed++;
        } while (processed < quadsToProcess);
    }
    return facingStatusSum;
}

/* Sends each back-facing shadow quad (status 1) as one packet of four XYZ2 points. */
void x3_DrawDropShadowSubBack(ActDropShadowWorkspace *shadow, int quadsToProcess, int draw_mode) {
    int remaining;
    u8 *quadFacing;
    DropShadowBackEntry *backEntry;
    int active_status;

    backEntry = shadow->back_shadow_entries;
    shadow->packet.vif_direct = 0x51000008;
    shadow->packet.gif_tag.primFlagsAndRegCount = 0x70024000;
    shadow->packet.gif_tag.registers_low = GIF_REGS_RGBAQ_XYZ2_X4;
    shadow->packet.packet_header_20 = 0x00071001;
    shadow->packet.packet_header_34 = 0x7fffffff;
    shadow->packet.color[3] = draw_mode;
    shadow->packet.color[0] = 0;
    shadow->packet.color[1] = 0;
    shadow->packet.color[2] = 0;
    shadow->packet.points[0].w = 0;
    shadow->packet.points[1].w = 0;
    shadow->packet.points[2].w = 0;
    shadow->packet.points[3].w = 0;

    if (quadsToProcess <= 0) {
        return;
    }

    remaining = quadsToProcess;
    active_status = DROP_SHADOW_STATUS_BACK;
    quadFacing = shadow->back_shadow_status;

    /* Status bytes and back-shadow entries advance together, one per quad. */
    do {
        if (*quadFacing == active_status) {
            /* Pointer form: a store through the vertex union itself is alias
             * set 0 and keeps the backEntry->points loads behind it. */
            (shadow->packet.points + 0)->x = backEntry->points[0]->x;
            (shadow->packet.points + 0)->y = backEntry->points[0]->y;
            (shadow->packet.points + 0)->z = backEntry->points[0]->z;
            (shadow->packet.points + 1)->x = backEntry->points[1]->x;
            (shadow->packet.points + 1)->y = backEntry->points[1]->y;
            (shadow->packet.points + 1)->z = backEntry->points[1]->z;
            (shadow->packet.points + 2)->x = backEntry->points[2]->x;
            (shadow->packet.points + 2)->y = backEntry->points[2]->y;
            (shadow->packet.points + 2)->z = backEntry->points[2]->z;
            (shadow->packet.points + 3)->x = backEntry->points[3]->x;
            (shadow->packet.points + 3)->y = backEntry->points[3]->y;
            (shadow->packet.points + 3)->z = backEntry->points[3]->z;
            x3_nmlModelDirectSend(8, &shadow->packet, 9);
        }
        remaining--;
        quadFacing++;
        backEntry++;
    } while (remaining != 0);
}

/* Sends each front-facing shadow quad (status 2) as one textured packet. */
void x3_DrawDropShadowSubFront(ActDropShadowWorkspace *shadow, int quadsToProcess) {
    float coordinate_scale = DROP_SHADOW_TEXTURE_COORDINATE_SCALE;
    DropShadowTexturedPoint *points = shadow->packet.textured_points;
    DropShadowBackEntry *backEntry = shadow->back_shadow_entries;
    u8 *quadFacing;
    int remaining;

    shadow->packet.vif_direct = 0x5100000c;
    {
        u64 primitive = ((u64)shadow->alpha << 4) | 0x70009;
        u32 alpha = shadow->alpha;
        shadow->packet.gif_tag.primFlagsAndRegCount = 0xb02a4000;
        shadow->packet.gif_tag.registers_low = GIF_REGS_RGBAQ_ST_XYZ2_X4;
        shadow->packet.gif_tag.registers_high = 0x525;
        shadow->packet.packet_header_20 = primitive;
        shadow->packet.color[3] = alpha;
    }
    shadow->packet.packet_header_34 = 0;
    shadow->packet.color[0] = 0;
    shadow->packet.color[1] = 0;
    shadow->packet.color[2] = 0;
    points[0].point.w = 0;
    points[1].point.w = 0;
    points[2].point.w = 0;
    points[3].point.w = 0;
    if (quadsToProcess > 0) {
        remaining = quadsToProcess;
        quadFacing = shadow->back_shadow_status;
        do {
            if (*quadFacing == DROP_SHADOW_STATUS_FRONT) {
                points[0].s = x3_I2F(backEntry->points[0]->x - DROP_SHADOW_TEXTURE_U_ORIGIN) * coordinate_scale;
                points[0].t = x3_I2F(backEntry->points[0]->y - DROP_SHADOW_TEXTURE_V_ORIGIN) * coordinate_scale;
                points[0].point.x = backEntry->points[0]->x;
                points[0].point.y = backEntry->points[0]->y;
                points[0].point.z = backEntry->points[0]->z;
                points[1].s = x3_I2F(backEntry->points[1]->x - DROP_SHADOW_TEXTURE_U_ORIGIN) * coordinate_scale;
                points[1].t = x3_I2F(backEntry->points[1]->y - DROP_SHADOW_TEXTURE_V_ORIGIN) * coordinate_scale;
                points[1].point.x = backEntry->points[1]->x;
                points[1].point.y = backEntry->points[1]->y;
                points[1].point.z = backEntry->points[1]->z;
                points[2].s = x3_I2F(backEntry->points[2]->x - DROP_SHADOW_TEXTURE_U_ORIGIN) * coordinate_scale;
                points[2].t = x3_I2F(backEntry->points[2]->y - DROP_SHADOW_TEXTURE_V_ORIGIN) * coordinate_scale;
                points[2].point.x = backEntry->points[2]->x;
                points[2].point.y = backEntry->points[2]->y;
                points[2].point.z = backEntry->points[2]->z;
                points[3].s = x3_I2F(backEntry->points[3]->x - DROP_SHADOW_TEXTURE_U_ORIGIN) * coordinate_scale;
                points[3].t = x3_I2F(backEntry->points[3]->y - DROP_SHADOW_TEXTURE_V_ORIGIN) * coordinate_scale;
                points[3].point.x = backEntry->points[3]->x;
                points[3].point.y = backEntry->points[3]->y;
                points[3].point.z = backEntry->points[3]->z;
                x3_nmlModelDirectSend(8, &shadow->packet, 13);
            }
            quadFacing++;
            remaining--;
            backEntry++;
        } while (remaining != 0);
    }
}

#define GROUND_HEIGHT_NONE (-1000.0f)
#define SHADOW_CONTACT_END 255
#define SHADOW_VERTEX_COUNT 16
#define SHADOW_CIRCLE_QUAD_COUNT 14
#define SHADOW_DROP_CONTACT_DEPTH 0.5f
#define SHADOW_CONTACT_COORDINATE_SCALE 0.01f
#define SHADOW_RENDER_STATE_FLAG 0x80000
#define SHADOW_ALPHA_SCALE 90.0f
#define SHADOW_GROUND_LIFT 0.02f
#define SHADOW_CAMERA_SLOT_COUNT 2
#define SHADOW_RING_CORNER_SCALE 0.7f
#define SHADOW_GROUND_SEARCH_START 100000.0f
#define SHADOW_LINK_MAGIC 0x797870

void x3_xglVectorOuter(Vector4 *destination, const Vector4 *first, const Vector4 *second);
void x3_xglVectorLength(float *destination, const Vector4 *vector);
void x3_xglVectorScaleXYZ(Vector4 *destination, const Vector4 *source, float scale);
void x3_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, const Vector4 *vector);
void x3_xglMatrixTrans(Matrix *destination, Matrix *source, const Vector4 *translation);

/* One contact of a drop-shadow list: the matrix index, then either the segment
 * widths or, on the terminal record, the offset and axis of the end point. */
typedef union {
    struct {
        signed char end_width;
        signed char midpoint_width;
    } segmentWidths;
    struct {
        signed char terminalOffset;
        signed char axisIndex;
    } terminal;
} DropShadowContactPayload;

typedef struct {
    u8 matrix_index;
    DropShadowContactPayload widthsOrTerminal;
} DropShadowContactRecord;

typedef struct {
    u8 quad_indices[14][4];
} DropShadowQuadIndexTable;

extern const DropShadowQuadIndexTable x3_gDropShadowSubQuadIndices;
extern GifAdQuad x3_gDropShadowPassSwitchQuads[3];
extern const DropShadowQuadIndexTable x3_gDropCircleQuadIndices;
extern GifAdQuad x3_gDropCircleSetupQuads[5];
extern GifAdQuad x3_gDropCirclePassSwitchQuads[3];
extern GifAdQuad x3_gDropCircleRestoreQuads[3];

/* Draws the drop-shadow contact chain of one actor: for each segment (until the terminator record) it builds the
 * end and middle matrices and the 16 vertices, projects them, and when any vertex is inside the screen sends the
 * back and front quads of the segment. Returns the record after the terminator. */
DropShadowContactRecord *x3_DrawDropShadowSub(ActShadowActor *actor, ActDropShadowWorkspace *shadowWork,
                                           DropShadowContactRecord *contacts) {
    float ground_height;
    float length;
    int segments;
    int vertex_count;
    int visible;
    int i;
    ActShadowMatrixView *translated_end;
    Matrix4 *model;
    Vector4 *perpendicular;
    Vector4 *inner_offset;
    Vector4 *axial_offset;
    Vector4 *lightDirection;
    Matrix4 *second_world;
    Vector4 *vertices = shadowWork->vertices;
    Matrix4 *first_world;
    float *first_position;
    float *second_position;
    Vector4 *points = vertices;
    DropShadowSourceVertex *projected;

    if (actor->groundHeight == GROUND_HEIGHT_NONE) {
        ground_height = actor->position[1] - SHADOW_DROP_CONTACT_DEPTH;
    } else {
        ground_height = actor->groundHeight - SHADOW_DROP_CONTACT_DEPTH;
    }
    segments = 0;
    if (contacts[0].matrix_index != SHADOW_CONTACT_END) {
        first_world = &shadowWork->first_world.rows;
        second_world = &shadowWork->second_world.rows;
        lightDirection = &actor->lightDirection;
        translated_end = &shadowWork->translated_end;
        model = &shadowWork->model.rows;
        perpendicular = &shadowWork->perpendicular;
        inner_offset = &shadowWork->inner_offset;
        axial_offset = &shadowWork->axial_offset;
        first_position = (*first_world)[3];
        second_position = (*second_world)[3];

        do {
            ActShadowMatrixView *firstMatrix = &actor->jointMatrices->matrices[contacts[segments].matrix_index];
            ActShadowMatrixView *secondMatrix;
            Vector4 *selected_light;
            float *minuend;
            float *subtrahend;
            DropShadowContactRecord *next_contact = &contacts[segments + 1];
            DropShadowContactRecord *contact = &contacts[segments];

            if (next_contact->matrix_index != SHADOW_CONTACT_END) {
                secondMatrix = &actor->jointMatrices->matrices[next_contact->matrix_index];
            } else {
                shadowWork->temporary.component[0] = 0.0f;
                shadowWork->temporary.component[1] = 0.0f;
                shadowWork->temporary.component[2] = 0.0f;
                shadowWork->temporary.component[next_contact->widthsOrTerminal.terminal.axisIndex] =
                    x3_I2F(next_contact->widthsOrTerminal.terminal.terminalOffset) * SHADOW_CONTACT_COORDINATE_SCALE;
                shadowWork->temporary.component[3] = 1.0f;
                x3_xglMatrixTrans(&translated_end->matrix, &firstMatrix->matrix, &shadowWork->temporary.vector);
                secondMatrix = translated_end;
            }
            x3_xglMatrixMul(*first_world, *model, firstMatrix->shadow.rows);
            x3_xglMatrixMul(*second_world, *model, secondMatrix->shadow.rows);

            subtrahend = first_position;
            minuend = second_position;
            selected_light = lightDirection;
            if (actor->shadowLight.w != 0.0f) {
                selected_light = &actor->shadowLight;
            }
            Vu0SubVectorXYZ(shadowWork->temporary.component, minuend, subtrahend);
            x3_xglVectorOuter(perpendicular, &shadowWork->temporary.vector, selected_light);
            x3_xglVectorLength(&length, perpendicular);
            x3_xglVectorScaleXYZ(&shadowWork->outer_offset, perpendicular,
                              x3_I2F(contact->widthsOrTerminal.segmentWidths.end_width) * SHADOW_CONTACT_COORDINATE_SCALE /
                                  length);
            x3_xglVectorScaleXYZ(inner_offset, perpendicular,
                              x3_I2F(contact->widthsOrTerminal.segmentWidths.midpoint_width) *
                                  SHADOW_CONTACT_COORDINATE_SCALE / length);
            x3_xglVectorLength(&length, &shadowWork->temporary.vector);
            x3_xglVectorScaleXYZ(axial_offset, &shadowWork->temporary.vector,
                              x3_I2F(contact->widthsOrTerminal.segmentWidths.end_width) * SHADOW_CONTACT_COORDINATE_SCALE /
                                  length);

            shadowWork->temporary.component[3] = ground_height;
            shadowWork->temporary.component[0] = first_position[0];
            shadowWork->temporary.component[1] = first_position[1];
            shadowWork->temporary.component[2] = first_position[2];
            Vu0AddVectorXYZ(&points[0], shadowWork->temporary.component, &shadowWork->outer_offset);
            x3_xglVectorMulMat(&points[8], shadowWork->flatten.rows, &points[0]);
            points[0].w = 1.0f;
            points[8].w = 1.0f;
            Vu0SubVectorXYZ(&points[1], shadowWork->temporary.component, &shadowWork->outer_offset);
            x3_xglVectorMulMat(&points[9], shadowWork->flatten.rows, &points[1]);
            points[1].w = 1.0f;
            points[9].w = 1.0f;
            Vu0SubVectorXYZ(&points[4], shadowWork->temporary.component, axial_offset);
            x3_xglVectorMulMat(&points[12], shadowWork->flatten.rows, &points[4]);
            points[4].w = 1.0f;
            points[12].w = 1.0f;

            shadowWork->temporary.component[0] = second_position[0];
            shadowWork->temporary.component[1] = second_position[1];
            shadowWork->temporary.component[2] = second_position[2];
            Vu0AddVectorXYZ(&points[2], shadowWork->temporary.component, &shadowWork->outer_offset);
            x3_xglVectorMulMat(&points[10], shadowWork->flatten.rows, &points[2]);
            points[2].w = 1.0f;
            points[10].w = 1.0f;
            Vu0SubVectorXYZ(&points[3], shadowWork->temporary.component, &shadowWork->outer_offset);
            x3_xglVectorMulMat(&points[11], shadowWork->flatten.rows, &points[3]);
            points[3].w = 1.0f;
            points[11].w = 1.0f;
            Vu0AddVectorXYZ(&points[5], shadowWork->temporary.component, axial_offset);
            x3_xglVectorMulMat(&points[13], shadowWork->flatten.rows, &points[5]);
            points[5].w = 1.0f;
            points[13].w = 1.0f;

            shadowWork->temporary.component[0] = (first_position[0] + second_position[0]) * 0.5f;
            shadowWork->temporary.component[1] = (first_position[1] + second_position[1]) * 0.5f;
            shadowWork->temporary.component[2] = (first_position[2] + second_position[2]) * 0.5f;
            Vu0AddVectorXYZ(&points[6], shadowWork->temporary.component, inner_offset);
            x3_xglVectorMulMat(&points[14], shadowWork->flatten.rows, &points[6]);
            points[6].w = 1.0f;
            points[14].w = 1.0f;
            Vu0SubVectorXYZ(&points[7], shadowWork->temporary.component, inner_offset);
            x3_xglVectorMulMat(&points[15], shadowWork->flatten.rows, &points[7]);
            points[7].w = 1.0f;
            points[15].w = 1.0f;
            points += 16;
            segments++;
        } while (contacts[segments].matrix_index != SHADOW_CONTACT_END);
    }

    /* Project every segment vertex, then mark the ones outside the GS window or
     * behind the camera as invalid. */
    vertex_count = segments * SHADOW_VERTEX_COUNT;
    x3_xglRotTransPersN(shadowWork->projection.screen, 0, vertices, vertex_count, shadowWork->camera_index);
    visible = 0;
    projected = shadowWork->projection.vertices;
    if (vertex_count > 0) {
        int remaining = vertex_count;

        do {
            if ((projected->point.x & SCREEN_CLIP_MASK) || (projected->point.y & SCREEN_CLIP_MASK) ||
                projected->point.z < 0) {
                projected->valid = 0;
            } else {
                visible = 1;
            }
            projected++;
        } while (--remaining != 0);
    }
    if (!visible) {
        return contacts + segments + 1;
    }

    shadowWork->alpha = (int)(actor->shadowStrength * SHADOW_ALPHA_SCALE);
    shadowWork->packet.gif_tag.loopAndEndFlags = 0x8001;
    shadowWork->packet.test_environment_register = GS_TEST_1;
    shadowWork->packet.shadow_context_register = GS_FRAME_1;
    shadowWork->packet.dma_tag.quadwordCountAndId = 0;
    shadowWork->packet.dma_tag.tagAddress = 0;
    shadowWork->packet.vif_nop = 0;
    shadowWork->packet.render_state_register = sRender.display_buffer_base | SHADOW_RENDER_STATE_FLAG;
    for (i = 0; i < segments; i++) {
        DropShadowQuadIndexTable indices = x3_gDropShadowSubQuadIndices;

        if (x3_DrawDropShadowSubChk(shadowWork, &indices.quad_indices[0][0], i * SHADOW_VERTEX_COUNT,
                                 SHADOW_CIRCLE_QUAD_COUNT)) {
            x3_DrawDropShadowSubBack(shadowWork, SHADOW_CIRCLE_QUAD_COUNT, 0);
            x3_nmlModelDirectSend(9, x3_gDropShadowPassSwitchQuads, 3);
            x3_DrawDropShadowSubFront(shadowWork, SHADOW_CIRCLE_QUAD_COUNT);
            x3_DrawDropShadowSubBack(shadowWork, SHADOW_CIRCLE_QUAD_COUNT, 128);
        }
    }
    return contacts + segments + 1;
}

/* Draws the drop shadow of one actor: sends the setup quads (alpha and render state), finds the first active camera,
   copies the model matrix, builds the flatten matrix from the light direction (the alternate light when its w is set)
   and sends the restore quads. */
void x3_DrawDropShadow(ActShadowActor *actor) {
    ActDropShadowWorkspace *shadowWork = &SEF_SCRATCHPAD(ActDropShadowWorkspace, 0x0);
    Vector4 *light;
    int shadowCameraIndex;

    {
        u64 alpha_descriptor = ((u64)(int)(actor->shadowStrength * 90.0f) << 32) | 100;
        x3_gDropShadowSetupQuads[2].registerValue = alpha_descriptor;
    }
    {
        int render_state_bits = 0x24020000 | (x3_gRenderStateBlock.display_buffer_base << 5);
        x3_gDropShadowSetupQuads[3].registerValue = ((u64)0xC800 << 19) | render_state_bits;
    }
    x3_nmlModelDirectSend(8, x3_gDropShadowSetupQuads, 5);
    for (shadowCameraIndex = 0; shadowCameraIndex < 2; shadowCameraIndex++) {
        if (x3_xglStudioGetCamera2(shadowCameraIndex)->active == 1) {
            break;
        }
    }
    shadowWork->camera_index = shadowCameraIndex;
    QuadwordCopyMatrix(&shadowWork->model, &actor->localMatrix);
    light = &actor->lightDirection;
    if (actor->shadowLight.w != 0.0f) {
        light = &actor->shadowLight;
    }
    {
        float light_x = light->x;
        float light_z = light->z;
        shadowWork->flatten.rows[0][0] = 1.0f;
        shadowWork->flatten.rows[0][1] = 0.0f;
        shadowWork->flatten.rows[0][2] = 0.0f;
        shadowWork->flatten.rows[0][3] = 0.0f;
        shadowWork->flatten.rows[1][0] = -light_x;
        shadowWork->flatten.rows[1][1] = 0.0f;
        shadowWork->flatten.rows[1][2] = -light_z;
        shadowWork->flatten.rows[1][3] = 0.0f;
        shadowWork->flatten.rows[2][0] = 0.0f;
        shadowWork->flatten.rows[2][1] = 0.0f;
        shadowWork->flatten.rows[2][2] = 1.0f;
        shadowWork->flatten.rows[2][3] = 0.0f;
        shadowWork->flatten.rows[3][0] = light_x;
        shadowWork->flatten.rows[3][1] = 1.0f;
        shadowWork->flatten.rows[3][2] = light_z;
        shadowWork->flatten.rows[3][3] = 0.0f;
    }
    {
        u64 shadow_register = (u64)x3_gRenderStateBlock.display_buffer_base | 0x80000;
        x3_gDropShadowRestoreQuads[2].registerValue = shadow_register;
    }
    x3_nmlModelDirectSend(8, x3_gDropShadowRestoreQuads, 3);
}

/* Draws the drop-circle shadow of one actor: sends the setup quads, finds the first active camera, centres the ring
   at the actor (or, with a shadow centre offset and a matching drop-circle link, at the lowest joint), builds the 16
   ring vertices, projects them, and sends the circle quads when any vertex is inside the screen. */
void x3_DrawDropCircle(ActShadowActor *actor) {
    ActDropShadowWorkspace *shadowScratch = &SEF_SCRATCHPAD(ActDropShadowWorkspace, 0x0);
    Vector4 *vertices = shadowScratch->vertices;
    float *center = shadowScratch->temporary.component;
    float radius;
    float corner;
    float groundHeight;
    int camera;
    int visible;
    int i;
    DropShadowQuadIndexTable indices;
    DropShadowSourceVertex *projected;
    ActDropCircleLink *modelPack;

    {
        u64 alpha_descriptor = ((u64)(int)(actor->shadowStrength * SHADOW_ALPHA_SCALE) << 32) | 100;
        x3_gDropCircleSetupQuads[2].registerValue = alpha_descriptor;
    }
    {
        u64 render_state_bits = 0x24020000 | (x3_gRenderStateBlock.display_buffer_base << 5);
        x3_gDropCircleSetupQuads[3].registerValue = render_state_bits | ((u64)0xC800 << 19);
    }
    x3_nmlModelDirectSend(8, x3_gDropCircleSetupQuads, 5);
    for (camera = 0; camera < SHADOW_CAMERA_SLOT_COUNT; camera++) {
        if (x3_xglStudioGetCamera2(camera)->active == 1) {
            break;
        }
    }
    shadowScratch->camera_index = camera;
    center[0] = actor->position[0];
    center[2] = actor->position[2];
    if (actor->groundHeight == GROUND_HEIGHT_NONE) {
        center[1] = actor->position[1] + SHADOW_GROUND_LIFT;
    } else {
        center[1] = actor->groundHeight + SHADOW_GROUND_LIFT;
    }
    if (actor->globalMatrixPtr != 0) {
        if (actor->centerOffset.x != 0.0f || actor->centerOffset.y != 0.0f || actor->centerOffset.z != 0.0f) {
            x3_xglVectorMulMat(&shadowScratch->temporary.vector, actor->localMatrix.rows, &actor->centerOffset);
            modelPack = actor->modelPack;
            if (modelPack != 0 && (modelPack->magic & 0xffffff) == SHADOW_LINK_MAGIC) {
                ActShadowMatrixView *joint = &actor->jointMatrices->matrices[2];
                groundHeight = SHADOW_GROUND_SEARCH_START;
                i = modelPack->jointCount;
                if (i > 0) {
                    int remaining = i;
                    do {
                        if (joint->shadow.rows[3][1] + actor->position[1] < groundHeight) {
                            groundHeight = joint->shadow.rows[3][1] + actor->position[1];
                        }
                        joint++;
                        remaining--;
                    } while (remaining != 0);
                }
                center[1] = groundHeight;
            }
        }
    }
    radius = actor->shadow_radius;
    vertices[4].x = vertices[5].x = center[0];
    corner = radius * SHADOW_RING_CORNER_SCALE;
    vertices[0].x = vertices[2].x = center[0] + corner;
    vertices[1].x = vertices[3].x = center[0] - corner;
    vertices[6].x = center[0] + radius;
    vertices[7].x = center[0] - radius;
    vertices[0].y = vertices[1].y = vertices[2].y = vertices[3].y = vertices[4].y = vertices[5].y = vertices[6].y =
        vertices[7].y = center[1] + 0.2f;
    vertices[6].z = vertices[7].z = center[2];
    vertices[0].z = vertices[1].z = center[2] + corner;
    vertices[2].z = vertices[3].z = center[2] - corner;
    vertices[4].z = center[2] + radius;
    vertices[5].z = center[2] - radius;
    vertices[0].w = vertices[1].w = vertices[2].w = vertices[3].w = vertices[4].w = vertices[5].w = vertices[6].w =
        vertices[7].w = 1.0f;
    vertices[8].x = vertices[0].x;
    vertices[8].z = vertices[0].z;
    vertices[9].x = vertices[1].x;
    vertices[9].z = vertices[1].z;
    vertices[10].x = vertices[2].x;
    vertices[10].z = vertices[2].z;
    vertices[11].x = vertices[3].x;
    vertices[11].z = vertices[3].z;
    vertices[12].x = vertices[4].x;
    vertices[12].z = vertices[4].z;
    vertices[13].x = vertices[5].x;
    vertices[13].z = vertices[5].z;
    vertices[14].x = vertices[6].x;
    vertices[14].z = vertices[6].z;
    vertices[15].x = vertices[7].x;
    vertices[15].z = vertices[7].z;
    vertices[8].y = vertices[9].y = vertices[10].y = vertices[11].y = vertices[12].y = vertices[13].y = vertices[14].y =
        vertices[15].y = center[1] - 0.5f;
    vertices[8].w = vertices[9].w = vertices[10].w = vertices[11].w = vertices[12].w = vertices[13].w = vertices[14].w =
        vertices[15].w = 1.0f;
    x3_xglRotTransPersN(shadowScratch->projection.screen, 0, shadowScratch->vertices, SHADOW_VERTEX_COUNT,
                     shadowScratch->camera_index);
    projected = shadowScratch->projection.vertices;
    visible = 0;
    for (i = 0; i < SHADOW_VERTEX_COUNT; i++, projected++) {
        if ((projected->point.x & SCREEN_CLIP_MASK) != 0) {
            projected->valid = 0;
        } else if ((projected->point.y & SCREEN_CLIP_MASK) != 0) {
            projected->valid = 0;
        } else if (projected->point.z < 0) {
            projected->valid = 0;
        } else {
            visible = 1;
        }
    }
    if (visible == 0) {
        return;
    }
    shadowScratch->packet.gif_tag.loopAndEndFlags = 0x8001;
    shadowScratch->alpha = (int)(actor->shadowStrength * SHADOW_ALPHA_SCALE);
    shadowScratch->packet.test_environment_register = GS_TEST_1;
    shadowScratch->packet.render_state_register = SHADOW_RENDER_STATE_FLAG | x3_gRenderStateBlock.display_buffer_base;
    shadowScratch->packet.shadow_context_register = GS_FRAME_1;
    indices = x3_gDropCircleQuadIndices;
    shadowScratch->packet.dma_tag.quadwordCountAndId = 0;
    shadowScratch->packet.dma_tag.tagAddress = 0;
    shadowScratch->packet.vif_nop = 0;
    if (x3_DrawDropShadowSubChk(shadowScratch, &indices.quad_indices[0][0], 0, SHADOW_CIRCLE_QUAD_COUNT) != 0) {
        x3_DrawDropShadowSubBack(shadowScratch, SHADOW_CIRCLE_QUAD_COUNT, 0);
        x3_nmlModelDirectSend(9, x3_gDropCirclePassSwitchQuads, 3);
        x3_DrawDropShadowSubFront(shadowScratch, SHADOW_CIRCLE_QUAD_COUNT);
        x3_DrawDropShadowSubBack(shadowScratch, SHADOW_CIRCLE_QUAD_COUNT, 128);
        x3_gDropCircleRestoreQuads[2].registerValue =
            (u64)x3_gRenderStateBlock.display_buffer_base | SHADOW_RENDER_STATE_FLAG;
        x3_nmlModelDirectSend(8, x3_gDropCircleRestoreQuads, 3);
    }
}

/* Sets the frame register of the shadow-begin packet (display buffer base, width 8): one entry with a color-write
   mask, the other with none. Then sends the ten quads. */
void x3_ACT_DrawShadowBegin(void) {
    x3_actShadowBeginQuads[5].registerValue = GS_SET_FRAME(sRender.display_buffer_base, 8, 0, 0x00ffffff);
    x3_actShadowBeginQuads[9].registerValue = GS_SET_FRAME(sRender.display_buffer_base, 8, 0, 0);
    x3_nmlModelDirectSend(8, x3_actShadowBeginQuads, 10);
}

/* Sends the three-quad tail packet that ends the shadow pass. */
void x3_ACT_DrawShadowEnd(void) {
    x3_nmlModelDirectSend(8, x3_Tail_10, 3);
}

u8 x3_circleShadowPointFlags[16] = {2, 3, 1, 1, 1, 1, 1, 0, 2, 3, 1, 1, 1, 1, 1, 0};

GifAdQuad x3_circleShadowSetupQuads[5] = {
    {0x0ULL, 0x5100000400000000ULL},
    {0x3000000000008001ULL, 0xeeeULL},
    {0x131000000ULL, 0x4eULL},
    {0x53001ULL, 0x47ULL},
    {0x44ULL, 0x42ULL},
};

GifAdQuad x3_circleShadowRestoreQuads[3] = {
    {0x0ULL, 0x5100000200000000ULL},
    {0x1000000000008001ULL, 0xeULL},
    {0x31000000ULL, 0x4eULL},
};

GifAdQuad x3_gDropShadowPassSwitchQuads[3] = {
    {0x0ULL, 0x5100000200000000ULL},
    {0x1000000000008001ULL, 0xeULL},
    {0x0ULL, 0x3fULL},
};

GifAdQuad x3_gDropShadowSetupQuads[5] = {
    {0x0ULL, 0x5100000400000000ULL},
    {0x3000000000008001ULL, 0xeeeULL},
    {0x0ULL, 0x42ULL},
    {0x0ULL, 0x6ULL},
    {0x0ULL, 0x14ULL},
};

GifAdQuad x3_gDropShadowRestoreQuads[3] = {
    {0x0ULL, 0x5100000200000000ULL},
    {0x1000000000008001ULL, 0xeULL},
    {0x0ULL, 0x4cULL},
};

GifAdQuad x3_gDropCircleSetupQuads[5] = {
    {0x0ULL, 0x5100000400000000ULL},
    {0x3000000000008001ULL, 0xeeeULL},
    {0x0ULL, 0x42ULL},
    {0x0ULL, 0x6ULL},
    {0x0ULL, 0x14ULL},
};

GifAdQuad x3_gDropCirclePassSwitchQuads[3] = {
    {0x0ULL, 0x5100000200000000ULL},
    {0x1000000000008001ULL, 0xeULL},
    {0x0ULL, 0x3fULL},
};

GifAdQuad x3_gDropCircleRestoreQuads[3] = {
    {0x0ULL, 0x5100000200000000ULL},
    {0x1000000000008001ULL, 0xeULL},
    {0x0ULL, 0x4cULL},
};

GifAdQuad x3_actShadowBeginQuads[10] = {
    {0x0ULL, 0x5100000900000000ULL},  {0x8003400000008001ULL, 0xe551eeeeULL},
    {0x131000000ULL, 0x4eULL},        {0x71001ULL, 0x47ULL},
    {0x6fc007fc00aULL, 0x8ULL},       {0x0ULL, 0x4cULL},
    {0x0ULL, 0x8000000000ULL},        {0x71f700006ff8ULL, 0xf00000ULL},
    {0x8df700008ff8ULL, 0xf00000ULL}, {0x0ULL, 0x4cULL},
};

GifAdQuad x3_Tail_10[3] = {
    {0x0ULL, 0x5100000200000000ULL},
    {0x1000000000008001ULL, 0xeULL},
    {0x31000000ULL, 0x4eULL},
};

u8 x3_gXglFontStatePacket[112] = {0,  0,  0, 0,  0, 0,   0, 0, 0, 0, 0,  0, 6, 1,   0,  81, 4, 0,  0,  0,  0, 0, 0,
                               16, 14, 0, 0,  0, 0,   0, 0, 0, 0, 0,  0, 0, 192, 63, 5,  0, 80, 0,  0,  0, 0, 0,
                               0,  0,  0, 0,  0, 0,   0, 0, 0, 0, 81, 0, 0, 0,   0,  0,  0, 0,  32, 0,  0, 0, 32,
                               0,  0,  0, 82, 0, 0,   0, 0, 0, 0, 0,  0, 0, 0,   0,  0,  0, 0,  0,  83, 0, 0, 0,
                               0,  0,  0, 0,  0, 129, 0, 0, 0, 0, 0,  8, 0, 0,   0,  0,  0, 0,  0,  0};
