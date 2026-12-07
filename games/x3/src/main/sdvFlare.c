/*
 * Lens flare drawing of the SDV effect player: sdvFlareBlockDraw projects the lights of a flare owner and draws their
 * glow and ghost sprites (the "shadow" in the names is a leftover label; nothing here draws a shadow).
 */
#include "common.h"
#include "gs.h"
#include "main/xgl_render.h"
#include "vu0_macro.h"
/* One GS register write of the direct queue: the data word, then the register address. */
#define GS_QUEUE_PUT(q, reg, value) ((q)->registerValue = (value), (q)->registerAddress = (reg), (q)++)

typedef struct XglGsPacket {
    u64 registerValue;
    u64 registerAddress;
} XglGsPacket;

typedef union RenderStateHalves {
    u16 h[8];
    int w[4];
} RenderStateHalves;

typedef union FlareCorner {
    struct {
        float x, y, z, w;
    };
    int raw[4];
    Vector4 v;
} FlareCorner;

typedef union FlareSpriteRecord {
    struct {
        float (*transform)[4]; /* 0x00: 0 selects the axis-aligned path */
        u8 unmodeled_04[12];
        float centre[3]; /* 0x10 */
        u8 unmodeled_1C[4];
        float halfExtent; /* 0x20 */
        u8 unmodeled_24[4];
        float scale; /* 0x28 */
        u8 unmodeled_2C[4];
        float offset[2]; /* 0x30 */
        u8 unmodeled_38[4];
        float unitRow3C; /* 0x3C */
        float tint[3];   /* 0x40 */
        float fade;      /* 0x4C */
        u8 unmodeled_50[8];
        u64 texture1; /* 0x58 */
        u64 texture0; /* 0x60 */
        u8 uvU;       /* 0x68 */
        u8 uvV;       /* 0x69 */
        u8 blendMode; /* 0x6A */
        u8 unmodeled_6B;
        u8 colourB; /* 0x6C */
        u8 colourG; /* 0x6D */
        u8 colourR; /* 0x6E */
    };
    int raw[32];
} FlareSpriteRecord;

void x3_nmlPacketGsInit(void);
void x3_xglDirectQueueSubmitRef(void);
void x3_xglVectorMulMat(Vector4 *dst, Matrix4 matrix, const Vector4 *src);

#include "main/xgl_direct_queue.h"

extern XglDirectQueueEntry *x3_xglDirectQueueBuffer;

typedef struct QueueCountView {
    int n;
} QueueCountView;

extern int x3_xglDirectQueueCount;
extern XglRenderStateBlock x3_gRenderStateBlock;

/* Packs an integer vertex into a GS XYZ2 word: x and y in 1/16 pixel offset from the GS origin (0x6FF8, 0x71F7), z in
 * the upper 32 bits. */
static inline u64 gsXYZ(int x, int y, int z) {
    return (u64)(x * 16 + 0x6FF8) | ((u64)(y * 16 + 0x71F7) << 16) | ((u64)z << 32);
}

/* Queues the GS packets of one flare sprite: a sprite for an axis-aligned record (transform == 0), else a rotated quad
   around the projected centre (the quad points along the line to the screen centre). Both paths first write the Z
   buffer and the Z test; a second image pair, when present, is drawn first as an alpha mask. */
void x3_sdvFlareQueueDraw(FlareSpriteRecord *flare) {
    FlareCorner corner[4];
    XglRenderStateBlock *state;
    XglGsPacket *queue;
    XglGsPacket *start;
    u64 rgbaq;
    float centreX;
    float centreY;
    float mirrorX0;
    float mirrorY0;
    float mirrorX1;
    float mirrorY1;
    int originX;
    int originY;
    int maxX;
    int maxY;
    int minX;
    int minY;
    int red;
    int green;
    int blue;

    state = &x3_gRenderStateBlock;
    x3_nmlPacketGsInit();
    queue = (XglGsPacket *)&x3_xglDirectQueueBuffer[((QueueCountView *)&x3_xglDirectQueueCount)->n];
    start = queue;
    GS_QUEUE_PUT(queue, GS_ZBUF_1, (u64)((RenderStateHalves *)state)->h[7] | (0x9880ULL << 17));
    GS_QUEUE_PUT(queue, GS_TEST_1, 0x50000);

    red = (flare->colourR >> 1) + (int)flare->tint[0] - 128;
    green = (flare->colourG >> 1) + (int)flare->tint[1] - 128;
    blue = (flare->colourB >> 1) + (int)flare->tint[2] - 128;
    flare->colourR = (red >= 256) ? -1 : ((red < 0) ? 0 : red);
    flare->colourG = (green >= 256) ? -1 : ((green < 0) ? 0 : green);
    flare->colourB = (blue >= 256) ? -1 : ((blue < 0) ? 0 : blue);

    if (flare->transform != 0) {
        int depth;

        depth = (int)flare->centre[2];
        originX = (int)(flare->centre[0] + flare->offset[0] * flare->scale);
        originY = (int)(flare->centre[1] + flare->offset[1] * flare->scale);
        corner[0].x = -flare->halfExtent;
        corner[0].y = -flare->halfExtent;
        corner[0].z = 0;
        corner[0].w = 1;
        corner[1].x = flare->halfExtent;
        corner[1].y = -flare->halfExtent;
        corner[1].z = 0;
        corner[1].w = 1;
        x3_xglVectorMulMat(&corner[0], flare->transform, &corner[0]);
        x3_xglVectorMulMat(&corner[1], flare->transform, &corner[1]);
        mirrorX0 = -corner[0].x;
        mirrorY0 = -corner[0].y;
        mirrorX1 = -corner[1].x;
        mirrorY1 = -corner[1].y;
        corner[0].x = corner[0].x + (float)originX;
        corner[0].y = corner[0].y + (float)originY;
        corner[1].x = corner[1].x + (float)originX;
        corner[1].y = corner[1].y + (float)originY;
        corner[2].x = mirrorX1 + (float)originX;
        corner[2].y = mirrorY1 + (float)originY;
        corner[3].x = mirrorX0 + (float)originX;
        corner[3].y = mirrorY0 + (float)originY;
        if (flare->texture0 != 0) {
            GS_QUEUE_PUT(queue, GS_FRAME_1, (u64)x3_gRenderStateBlock.display_buffer_base | 0x00FFFFFF00080000ULL);
            GS_QUEUE_PUT(queue, GS_TEX0_1, flare->texture0);
            GS_QUEUE_PUT(queue, GS_TEX1_1, 0x60);
            GS_QUEUE_PUT(queue, GS_ALPHA_1, (0x80ULL << 32) | 0xA8);
            GS_QUEUE_PUT(queue, GS_PRIM, 0x154);
            GS_QUEUE_PUT(queue, GS_UV, 0);
            GS_QUEUE_PUT(queue, GS_XYZF2, gsXYZ((int)corner[0].x, (int)corner[0].y, depth));
            GS_QUEUE_PUT(queue, GS_UV, (u64)flare->uvU << 4);
            GS_QUEUE_PUT(queue, GS_XYZF2, gsXYZ((int)corner[1].x, (int)corner[1].y, depth));
            GS_QUEUE_PUT(queue, GS_UV, (u64)flare->uvV << 20);
            GS_QUEUE_PUT(queue, GS_XYZF2, gsXYZ((int)corner[2].x, (int)corner[2].y, depth));
            GS_QUEUE_PUT(queue, GS_UV, ((u64)flare->uvU << 4) | ((u64)flare->uvV << 20));
            GS_QUEUE_PUT(queue, GS_XYZF2, gsXYZ((int)corner[3].x, (int)corner[3].y, depth));
        }
        switch (flare->blendMode) {
        case 1: GS_QUEUE_PUT(queue, GS_ALPHA_1, (0x80ULL << 32) | (flare->texture0 != 0 ? 0x58 : 0x48)); break;
        case 2: GS_QUEUE_PUT(queue, GS_ALPHA_1, (0x80ULL << 32) | (flare->texture0 != 0 ? 0x52 : 0x42)); break;
        default: GS_QUEUE_PUT(queue, GS_ALPHA_1, (0x80ULL << 32) | (flare->texture0 != 0 ? 0x54 : 0x44)); break;
        }
        GS_QUEUE_PUT(queue, GS_FRAME_1, (u64)x3_gRenderStateBlock.display_buffer_base | 0xFF00000000080000ULL);
        GS_QUEUE_PUT(queue, GS_TEX0_1, flare->texture1);
        GS_QUEUE_PUT(queue, GS_TEX1_1, 0x60);
        rgbaq = (u64)flare->colourR | ((u64)flare->colourG << 8) | ((u64)flare->colourB << 16) |
                ((u64)flare->fade << 24) | (0xFE00ULL << 46);
        GS_QUEUE_PUT(queue, GS_RGBAQ, rgbaq);
        GS_QUEUE_PUT(queue, GS_PRIM, 0x154);
        GS_QUEUE_PUT(queue, GS_UV, 0);
        GS_QUEUE_PUT(queue, GS_XYZF2, gsXYZ((int)corner[0].x, (int)corner[0].y, depth));
        GS_QUEUE_PUT(queue, GS_UV, (u64)flare->uvU << 4);
        GS_QUEUE_PUT(queue, GS_XYZF2, gsXYZ((int)corner[1].x, (int)corner[1].y, depth));
        GS_QUEUE_PUT(queue, GS_UV, (u64)flare->uvV << 20);
        GS_QUEUE_PUT(queue, GS_XYZF2, gsXYZ((int)corner[2].x, (int)corner[2].y, depth));
        GS_QUEUE_PUT(queue, GS_UV, ((u64)flare->uvU << 4) | ((u64)flare->uvV << 20));
        GS_QUEUE_PUT(queue, GS_XYZF2, gsXYZ((int)corner[3].x, (int)corner[3].y, depth));
    } else {
        int depth;

        depth = (int)flare->centre[2];
        centreX = flare->centre[0] + flare->offset[0] * flare->scale;
        centreY = flare->centre[1] + flare->offset[1] * flare->scale;
        minX = (int)(centreX - flare->halfExtent);
        maxX = (int)(centreX + flare->halfExtent);
        minY = (int)(centreY - flare->halfExtent);
        maxY = (int)(centreY + flare->halfExtent);
        if (flare->texture0 != 0) {
            GS_QUEUE_PUT(queue, GS_FRAME_1, (u64)x3_gRenderStateBlock.display_buffer_base | 0x00FFFFFF00080000ULL);
            GS_QUEUE_PUT(queue, GS_TEX0_1, flare->texture0);
            GS_QUEUE_PUT(queue, GS_TEX1_1, 0x60);
            GS_QUEUE_PUT(queue, GS_ALPHA_1, (0x80ULL << 32) | 0xA8);
            GS_QUEUE_PUT(queue, GS_PRIM, 0x156);
            GS_QUEUE_PUT(queue, GS_UV, 0);
            GS_QUEUE_PUT(queue, GS_XYZF2, gsXYZ(minX, minY, depth));
            GS_QUEUE_PUT(queue, GS_UV, ((u64)flare->uvU << 4) | ((u64)flare->uvV << 20));
            GS_QUEUE_PUT(queue, GS_XYZF2, gsXYZ(maxX, maxY, depth));
        }
        switch (flare->blendMode) {
        case 1: GS_QUEUE_PUT(queue, GS_ALPHA_1, (0x80ULL << 32) | (flare->texture0 != 0 ? 0x58 : 0x48)); break;
        case 2: GS_QUEUE_PUT(queue, GS_ALPHA_1, (0x80ULL << 32) | (flare->texture0 != 0 ? 0x52 : 0x42)); break;
        default: GS_QUEUE_PUT(queue, GS_ALPHA_1, (0x80ULL << 32) | (flare->texture0 != 0 ? 0x54 : 0x44)); break;
        }
        GS_QUEUE_PUT(queue, GS_FRAME_1, (u64)x3_gRenderStateBlock.display_buffer_base | 0xFF00000000080000ULL);
        GS_QUEUE_PUT(queue, GS_TEX0_1, flare->texture1);
        GS_QUEUE_PUT(queue, GS_TEX1_1, 0x60);
        rgbaq = (u64)flare->colourR | ((u64)flare->colourG << 8) | ((u64)flare->colourB << 16) |
                ((u64)flare->fade << 24) | (0xFE00ULL << 46);
        GS_QUEUE_PUT(queue, GS_RGBAQ, rgbaq);
        GS_QUEUE_PUT(queue, GS_PRIM, 0x156);
        GS_QUEUE_PUT(queue, GS_UV, 0);
        GS_QUEUE_PUT(queue, GS_XYZF2, gsXYZ(minX, minY, depth));
        GS_QUEUE_PUT(queue, GS_UV, ((u64)flare->uvU << 4) | ((u64)flare->uvV << 20));
        GS_QUEUE_PUT(queue, GS_XYZF2, gsXYZ(maxX, maxY, depth));
    }

    x3_xglDirectQueueCount += (unsigned int)((u8 *)queue - (u8 *)start) >> 4;
    x3_xglDirectQueueSubmitRef();
}

#define GS_QUEUE_PUT(q, reg, value) ((q)->registerValue = (value), (q)->registerAddress = (reg), (q)++)

typedef struct FlareSpriteDraw {
    float (*transform)[4]; /* 0x00: 0 selects the axis-aligned path */
    u8 unmodeled_04[12];
    float centre[3];  /* 0x10 */
    float unit1C;     /* 0x1C: 1.0 at the start of each draw */
    float halfExtent; /* 0x20 */
    u8 unmodeled_24[4];
    float scale;     /* 0x28 */
    float unit2C;    /* 0x2C: 1.0 at the start of each draw */
    float offset[2]; /* 0x30 */
    u8 unmodeled_38[4];
    float unitRow3C; /* 0x3C */
    float tint[3];   /* 0x40 */
    float fade;      /* 0x4C */
    u8 unmodeled_50[8];
    u64 texture1; /* 0x58 */
    u64 texture0; /* 0x60 */
    u8 uvU;       /* 0x68 */
    u8 uvV;       /* 0x69 */
    u8 blendMode; /* 0x6A */
    u8 unmodeled_6B;
    u8 colourB; /* 0x6C */
    u8 colourG; /* 0x6D */
    u8 colourR; /* 0x6E */
} FlareSpriteDraw;

typedef union FloatWord {
    float value;
    u32 bits;
} FloatWord;

typedef struct FlareHeadView {
    u8 unmodeled_00[0x50]; /* +0x00: source block of MMathApplyMatrix */
    u64 extentA;           /* +0x50 */
    u64 extentB;           /* +0x58 */
    float scale;           /* +0x60 */
    u8 unmodeled_64[4];
    short indexBase; /* +0x68: row of the sprite table */
    u8 unmodeled_6A[6];
    signed char imageIds[16]; /* +0x70: indices into the image records of gSdvFlareTable (+0x900) */
    u64 flags;                /* +0x80 */
    u8 unmodeled_88[8];
} FlareHeadView;

typedef struct FlareImageView {
    u64 lo;           /* +0x00 */
    u64 hi;           /* +0x08 */
    float weight;     /* +0x10 */
    signed char kind; /* +0x14: 1, 2 or 3 selects a draw path */
    u8 tailB;         /* +0x15 */
    u8 tailC;         /* +0x16 */
    u8 tailA;         /* +0x17 */
} FlareImageView;

typedef union ColourWord {
    u32 word;
    u8 bytes[4];
} ColourWord;

typedef struct SpriteStep {
    int a;
    int b;
    ColourWord c;
} SpriteStep;

typedef struct SpriteDef {
    int size0;            /* +0x00 */
    int size4;            /* +0x04 */
    ColourWord colour8;   /* +0x08 */
    int size12;           /* +0x0C */
    int size16;           /* +0x10 */
    ColourWord colour20;  /* +0x14 */
    SpriteStep steps[16]; /* +0x18 */
} SpriteDef;

typedef struct ImageEntry {
    u8 unmodeled_00[40];
    short loadCount; /* +0x28 */
    u8 unmodeled_2A[5084 - 42];
} ImageEntry;

typedef struct FlareOwnerView {
    u8 unmodeled_00[4];
    int count; /* +0x04 */
    u8 unmodeled_08[4];
    signed char headIds[4]; /* +0x0C */
} FlareOwnerView;

extern signed char x3_gSdvFlareTable[];
extern long long x3_gSbStudioBlock[];
extern ImageEntry x3_svResourceTypeLists[];
void *x3_xglStudioGetActiveCamera(void);
void x3_MMathApplyMatrix(Vector4 *dst, void *src, void *matrix);
void *x3_sefGetNowScheduler(void);
void x3__CurMatrixSet(void *matrix);
void x3__CurSetViewScaleTrans(void *scale, void *trans);
int x3__CurRotTransPersClipScreen(int *screen, Vector4 *vec);
void x3_svLoadImageList(void *list);
void x3_svRefMapperPacket(void);
void x3_xglMatrixRotZ(Matrix4 destination, Matrix4 source, float angle);
float x3_xglAtan2(float originY, float originX);
void x3_xglMatrixUnit(Matrix4 destination);

const SpriteDef x3_gSdvFlareSprites[5] = {
    {
        120,
        0,
        {0x00FFFFFF},
        160,
        250,
        {0x00FFFFFF},
        {
            {31, -27, {0x00121217}},
            {177, -25, {0x0007070A}},
            {7, 36, {0x001E2C2E}},
            {26, 51, {0x000A0E1A}},
            {20, 67, {0x00141713}},
            {3, 77, {0x005C5C66}},
            {2, 106, {0x00B76669}},
            {16, 119, {0x000F0C06}},
            {37, 132, {0x00161408}},
            {23, 143, {0x00140807}},
            {15, 155, {0x0006041B}},
            {60, 182, {0x00080D05}},
            {0, 0, {0x00000000}},
            {0, 0, {0x00000000}},
            {0, 0, {0x00000000}},
            {0, 0, {0x00000000}},
        },
    },
    {
        120,
        0,
        {0x00FFFFFF},
        183,
        192,
        {0x000F0F1C},
        {
            {31, -27, {0x00121217}},
            {177, -25, {0x00161619}},
            {20, 23, {0x000B1117}},
            {2, 54, {0x00876A28}},
            {22, 65, {0x0020282D}},
            {3, 78, {0x00666684}},
            {40, 117, {0x00211E1C}},
            {99, 122, {0x00222314}},
            {9, 125, {0x00292C29}},
            {10, 172, {0x00352915}},
            {2, 175, {0x00C8DCDC}},
            {21, 176, {0x00282F08}},
            {3, 204, {0x003C5AD2}},
            {4, 206, {0x00555D98}},
            {3, 208, {0x005A6EA6}},
            {0, 0, {0x00000000}},
        },
    },
    {
        120,
        0,
        {0x00FFFFFF},
        160,
        250,
        {0x00FFFFFF},
        {
            {140, -4, {0x000A0A0A}},
            {177, -8, {0x00040406}},
            {2, 36, {0x000A143C}},
            {3, 52, {0x000A0A32}},
            {8, 67, {0x00280505}},
            {2, 77, {0x00281E05}},
            {2, 140, {0x00323CB4}},
            {20, 177, {0x00050F14}},
            {23, 182, {0x0005140F}},
            {0, 0, {0x00000000}},
            {0, 0, {0x00000000}},
            {0, 0, {0x00000000}},
            {0, 0, {0x00000000}},
            {0, 0, {0x00000000}},
            {0, 0, {0x00000000}},
            {0, 0, {0x00000000}},
        },
    },
    {
        150,
        0,
        {0x00FFFFFF},
        160,
        250,
        {0x00FFFFFF},
        {
            {7, 36, {0x001E2C2E}},
            {26, 51, {0x000A0E1A}},
            {20, 67, {0x00141713}},
            {11, 97, {0x000C142A}},
            {7, 109, {0x00143214}},
            {25, 118, {0x000F0C10}},
            {37, 129, {0x000F1D0D}},
            {20, 126, {0x00160A09}},
            {17, 150, {0x000F2F2D}},
            {56, 184, {0x000F191E}},
            {0, 0, {0x00000000}},
            {0, 0, {0x00000000}},
            {0, 0, {0x00000000}},
            {0, 0, {0x00000000}},
            {0, 0, {0x00000000}},
            {0, 0, {0x00000000}},
        },
    },
    {
        120,
        0,
        {0x00FFFFFF},
        160,
        250,
        {0x00FFFFFF},
        {
            {40, -30, {0x00444A53}},
            {30, 50, {0x00878960}},
            {20, 70, {0x00AAA63F}},
            {30, 120, {0x00031744}},
            {60, 140, {0x001534AF}},
            {20, 150, {0x003F4965}},
            {10, 170, {0x00C7C6D6}},
            {30, 100, {0x00837DA1}},
            {20, 190, {0x000B0749}},
            {80, 200, {0x000B0749}},
            {0, 0, {0x00000000}},
            {0, 0, {0x00000000}},
            {0, 0, {0x00000000}},
            {0, 0, {0x00000000}},
            {0, 0, {0x00000000}},
            {0, 0, {0x00000000}},
        },
    },
};

/* Draws the lens flares of a flare owner (four flare heads): each claimed head is projected to the screen, its image
   records are drawn as a glow at the light (kind 1), a chain of ghost sprites along the line to the screen centre
   (kind 2) and a far sprite (kind 3), and resourceType 2 and up loads the image list first. */
void x3_sdvFlareBlockDraw(FlareOwnerView *block, int resourceType) {
    FlareImageView *images[16];
    Matrix4 transform;
    FlareSpriteDraw flareDraw;
    Vector4 position;
    FlareHeadView *head;
    SpriteDef *sprite;
    XglGsPacket *queue;
    XglGsPacket *start;
    u8 *camera;
    u8 *scheduler;
    float *viewRect;
    int screen[3];
    int zbuf;
    int frame;
    XglRenderStateBlock *state;
    FlareImageView *image;
    float dx;
    float dy;
    int flarePos;
    int headId;
    int imagePos;
    int drawIndex;
    int stepIndex;
    int imageId;
    int cellX;
    int cellY;
    int gsOffsetX;
    int texU;
    int texV;
    int gsOffsetY;
    float angle;

    if (block == 0 || block->count == 0) {
        return;
    }
    for (flarePos = 0; flarePos < 4; flarePos++) {
        headId = block->headIds[flarePos];
        head = ((unsigned int)headId < 16 && x3_gSdvFlareTable[0xF00 + headId] == 1)
                   ? &((FlareHeadView *)x3_gSdvFlareTable)[headId]
                   : 0;
        if (head == 0) {
            continue;
        }
        memset(images, 0, 64);
        memset(&flareDraw, 0, 112);
        flareDraw.unit1C = 1.0f;
        flareDraw.unit2C = 1.0f;
        flareDraw.unitRow3C = 1.0f;

        camera = x3_xglStudioGetActiveCamera();
        viewRect = (float *)(camera + 96);
        x3_MMathApplyMatrix(&position, head, (u8 *)head + 64);
        scheduler = x3_sefGetNowScheduler();
        if ((*(u32 *)(scheduler + 4) & 0x01000000) != 0) {
            scheduler = x3_sefGetNowScheduler();
            __asm__ __volatile__("lqc2 vf1, 0(%1)\n"
                                 "lqc2 vf2, 0(%2)\n"
                                 "vadd.xyz vf1, vf1, vf2\n"
                                 "sqc2 vf1, 0(%0)\n"
                                 :
                                 : "r"(&position), "r"(&position), "r"(scheduler + 16), "r"(&position)
                                 : "memory");
        }
        x3__CurMatrixSet(camera + 1136);
        x3__CurSetViewScaleTrans(camera + 128, camera + 112);
        if (x3__CurRotTransPersClipScreen(screen, &position) != 0) {
            return;
        }

        gsOffsetX = screen[0] - 0x6FF8;
        if (gsOffsetX < 0) {
            gsOffsetX += 15;
        }
        gsOffsetY = screen[1] - 0x71F7;
        if (gsOffsetY < 0) {
            gsOffsetY += 15;
        }
        cellX = gsOffsetX >> 4;
        cellY = gsOffsetY >> 4;
        flareDraw.centre[0] = (float)cellX;
        flareDraw.centre[1] = (float)cellY;
        flareDraw.centre[2] = (float)screen[2];

        if (flareDraw.centre[0] < viewRect[0] || viewRect[2] < flareDraw.centre[0] ||
            flareDraw.centre[1] < viewRect[1] || viewRect[3] < flareDraw.centre[1]) {
            continue;
        }
        dx = (viewRect[2] - viewRect[0]) * 0.5f - flareDraw.centre[0];
        dy = (viewRect[3] - viewRect[1]) * 0.5f - flareDraw.centre[1];
        flareDraw.offset[0] = dx;
        flareDraw.offset[1] = dy;

        for (imagePos = 0; imagePos < 16; imagePos++) {
            imageId = (signed char)head->imageIds[imagePos];
            image = ((unsigned int)imageId < 64 && x3_gSdvFlareTable[0xF10 + imageId] == 1)
                        ? &((FlareImageView *)(x3_gSdvFlareTable + 0x900))[imageId]
                        : 0;
            images[imagePos] = image;
            if (image == 0) {
                break;
            }
        }

        if (resourceType >= 2) {
            if (x3_svResourceTypeLists[resourceType].loadCount > 0) {
                x3_svLoadImageList(&x3_svResourceTypeLists[resourceType]);
                x3_svRefMapperPacket();
            }
        }

        state = &x3_gRenderStateBlock;
        x3_nmlPacketGsInit();
        start = queue = (XglGsPacket *)&x3_xglDirectQueueBuffer[x3_xglDirectQueueCount];
        frame = *(u16 *)((u8 *)state + 0x0E);
        GS_QUEUE_PUT(queue, GS_FBA_1, 0);
        zbuf = state->zbuf_base;
        GS_QUEUE_PUT(queue, GS_ZBUF_1, (u64)state->zbuf_base | 0x31000000ULL);
        GS_QUEUE_PUT(queue, GS_TEST_1, 0x31001);
        GS_QUEUE_PUT(queue, GS_CLAMP_1, 0);
        GS_QUEUE_PUT(queue, GS_FRAME_1, (u64)frame | 0xFF00000030080000ULL);
        GS_QUEUE_PUT(queue, GS_ALPHA_1, (0x80ULL << 32) | 0xA8);
        GS_QUEUE_PUT(queue, GS_TEX0_1, (u64)(0x27020000 | (zbuf << 5)) | (0xC800ULL << 19));
        GS_QUEUE_PUT(queue, GS_TEX1_1, 0);
        GS_QUEUE_PUT(queue, GS_RGBAQ, 0x3F80000080808080ULL);
        GS_QUEUE_PUT(queue, GS_PRIM, 0x156);
        texU = cellX << 4;
        texV = cellY << 4;
        GS_QUEUE_PUT(queue, GS_UV, (u64)texU | ((u64)texV << 16));
        GS_QUEUE_PUT(queue, GS_XYZF2, 0x71F76FF8ULL);
        GS_QUEUE_PUT(queue, GS_UV, (u64)(texU + 16) | ((u64)(texV + 16) << 16));
        GS_QUEUE_PUT(queue, GS_XYZF2, 0x8DF78FF8ULL);
        x3_xglDirectQueueCount += (unsigned int)((u8 *)queue - (u8 *)start) >> 4;
        x3_xglDirectQueueSubmitRef();

        *(u64 *)&flareDraw.tint[0] = head->extentA;
        *(u64 *)&flareDraw.tint[2] = head->extentB;

        if (head->flags & 2) {
            x3_xglMatrixUnit(transform);
            angle = x3_xglAtan2(flareDraw.offset[0], flareDraw.offset[1]);
            x3_xglMatrixRotZ(transform, transform, -angle);
            flareDraw.transform = transform;
        }

        if ((int)(x3_gSbStudioBlock[6] & 1) != 0) {
            sprite = (SpriteDef *)((int *)x3_gSbStudioBlock)[13];
        } else {
            sprite = &x3_gSdvFlareSprites[head->indexBase];
        }
        if (sprite == 0) {
            return;
        }
        for (drawIndex = 0; images[drawIndex] != 0; drawIndex++) {
            flareDraw.texture1 = images[drawIndex]->lo;
            flareDraw.texture0 = images[drawIndex]->hi;
            flareDraw.blendMode = images[drawIndex]->tailB;
            flareDraw.uvU = images[drawIndex]->tailC;
            flareDraw.uvV = images[drawIndex]->tailA;
            switch (images[drawIndex]->kind) {
            case 1: {
                ((FloatWord *)&flareDraw.halfExtent)->value = (float)sprite->size0 * images[drawIndex]->weight;
                ((FloatWord *)&flareDraw.scale)->value = ((float)sprite->size4 / 100.0f) * head->scale;
                ((ColourWord *)&flareDraw.colourB)->word = sprite->colour8.word;
                x3_sdvFlareQueueDraw(&flareDraw);
            } break;
            case 2: {
                for (stepIndex = 0; sprite->steps[stepIndex].a != 0; stepIndex++) {
                    ((FloatWord *)&flareDraw.halfExtent)->value =
                        (float)sprite->steps[stepIndex].a * images[drawIndex]->weight;
                    ((FloatWord *)&flareDraw.scale)->value = ((float)sprite->steps[stepIndex].b / 100.0f) * head->scale;
                    ((ColourWord *)&flareDraw.colourB)->word = sprite->steps[stepIndex].c.word;
                    x3_sdvFlareQueueDraw(&flareDraw);
                }
            } break;
            case 3: {
                ((FloatWord *)&flareDraw.halfExtent)->value = (float)sprite->size12 * images[drawIndex]->weight;
                ((FloatWord *)&flareDraw.scale)->value = ((float)sprite->size16 / 100.0f) * head->scale;
                ((ColourWord *)&flareDraw.colourB)->word = sprite->colour20.word;
                x3_sdvFlareQueueDraw(&flareDraw);
            } break;
            }
        }
    }
}

void x3_sdvFlareHeadRelease(int slot);

typedef struct FlareOwnerHeads {
    unsigned char unmodeled_00[12];
    signed char headIds[4];
} FlareOwnerHeads;

/* Releases the flare heads of a flare owner (every head index that is not negative) and clears the owner to no flares.
 */
void x3_sdvReleaseFlareBlock(FlareOwnerHeads *block) {
    int i;
    int headId;

    for (i = 0; i < 4; i++) {
        headId = block->headIds[i];
        if (headId >= 0) {
            x3_sdvFlareHeadRelease(headId);
        }
    }
    memset(block, 0, 12);
    memset(block->headIds, -1, 4);
}
