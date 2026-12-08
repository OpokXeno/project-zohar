/*
 * Lens flare drawing of the sdv effect player: sdvFlareBlockDraw projects the lights of a flare owner and draws their
 * glow and ghost sprites (sdvFlareQueueDraw).
 *
 * PORT: the original wrote the drawing registers of each sprite into the direct queue. The sprites are drawn here
 * through the 2D interface with the same corners, texture coordinates, colours and blends, in the effects layer:
 * - the corners are pixels of the camera's picture, which takes the width of a wider picture (anchor
 *   ZR_ANCHOR_PICTURE), from the origin of that picture as the original took them from 1792 and 1824 (half the
 *   picture's width and height left of and above 2048), with the original's offsets of half a pixel;
 * - a second image pair is drawn first into the alpha of the picture alone, then the first pair into red, green and
 *   blue with the blend of the record, which reads that alpha;
 * - the mask pass had no colour of its own: it drew with the colour the drawing register held, 128 in every channel
 *   after the depth sample of the flare and the colour of the sprite before it after that. sdvFlareLastColour keeps it;
 * - the original filled a buffer with the scene's depth found at the light's pixel and tested every sprite against it
 *   at the light's depth. x3_flare_light_test (x3_flare.h) stands for that test;
 * - the studio block's 32-bit word at +0x34 that could name another sprite set is the pointer
 *   x3_sdvFlareSpriteOverride (no code of the game sets it, the flag that selects it is only cleared).
 */
#include <stdint.h>
#include <string.h>

#include "common.h"
#include "shared.h"
#include "main/cur_matrix_asm.h"
#include "main/sdvFlare.h"
#include "main/sefGeometry.h"
#include "main/sv_get_image_item.h"
#include "main/xgl_2.h"
#include "main/xgl_matrix_stack.h"
#include "main/xgl_render.h"
#include "x3_draw.h"
#include "x3_effect.h"
#include "x3_flare.h"
#include "x3_frame.h"
#include "x3_original_defect.h"

/* The state of one flare sprite as sdvFlareBlockDraw fills it for sdvFlareQueueDraw. */
typedef struct FlareSpriteDraw {
    float (*transform)[4]; /* 0 selects the axis-aligned sprite */
    float centre[3];       /* pixel x and y of the light, its depth */
    float halfExtent;
    float scale;
    float offset[2]; /* from the light to the centre of the camera's window */
    float tint[3];
    float fade;
    u64 pictureTex0;
    u64 maskTex0;
    u8 uvU;
    u8 uvV;
    u8 blendMode;
    u8 colourB;
    u8 colourG;
    u8 colourR;
} FlareSpriteDraw;

/* One ghost of a sprite set: half size, offset in percent of the vector from the light to the centre, colour
 * 0x00RRGGBB. */
typedef struct SpriteStep {
    int a;
    int b;
    u32 c;
} SpriteStep;

/* A sprite set: the glow at the light (kind 1), the far sprite (kind 3) and up to 16 ghosts (kind 2). */
typedef struct SpriteDef {
    int size0;
    int size4;
    u32 colour8;
    int size12;
    int size16;
    u32 colour20;
    SpriteStep steps[16];
} SpriteDef;

extern XglRenderStateBlock x3_gRenderStateBlock;
extern u64 x3_gSbStudioBlock[];
extern SvTypeList x3_svResourceTypeLists[];
XglCamera *x3_xglStudioGetActiveCamera(void);
Vector4 *x3_MMathApplyMatrix(Vector4 *outVector, Matrix4 *matrix, const Vector4 *vector);
SefEffectRecord *x3_sefGetNowScheduler(void);
int x3_svLoadImageList(SvTypeList *list);
void x3_svRefMapperPacket(void);
float x3_xglAtan2(float y, float x);

/* The sprite set the studio block can name in place of the set of the key's tag (see the file's comment). */
const void *x3_sdvFlareSpriteOverride;

/* The colour the drawing register held for the mask pass of the next sprite (red in the low byte, alpha on the
 * original's scale). */
static uint32_t sdvFlareLastColour = 0x80808080u;
/* The light's pixel and depth of the flare being drawn, for x3_flare_light_test. */
static int sdvFlareLightX;
static int sdvFlareLightY;
static uint32_t sdvFlareLightDepth;

/* The drawing coordinate of a pixel (sixteenths, the picture's origin taken away) as the original placed a vertex:
 * x * 16 + 0x6FF8 and y * 16 + 0x71F7 on the console, half a pixel and a little more left of and above it. */
static int32_t flareX(int x) {
    return x * 16 - 8;
}

static int32_t flareY(int y) {
    return y * 16 - 9;
}

/* The state of one pass: texture word, blend word and which channels it writes. Returns 0 when the texture word names
 * no picture: the pass draws nothing. */
static int flarePassState(ZrState *state, u64 tex0, u64 alpha, int colorMask, int *width, int *height) {
    float stScale[2];

    /* TEST_1 0x50000: depth test greater or equal, CLAMP_1 0: repeat. */
    if (!x3_effect_state(state, tex0, 0x50000, alpha, 0, stScale)) {
        return 0;
    }
    state->anchor = ZR_ANCHOR_PICTURE;
    state->color_mask = (uint8_t)colorMask;
    x3_flare_light_test(state, sdvFlareLightX, sdvFlareLightY, sdvFlareLightDepth);
    *width = 0;
    *height = 0;
    if (tex0 != 0) {
        /* The picture's own size: UV coordinates are texels of it. */
        *width = (int)(zgs_console_div((float)(1 << ((tex0 >> 26) & 0xF)), stScale[0]) + 0.5f);
        *height = (int)(zgs_console_div((float)(1 << ((tex0 >> 30) & 0xF)), stScale[1]) + 0.5f);
    }
    return 1;
}

/* Draws one pass of a sprite: the four corners as a strip (the rotated sprite) or two corners as a sprite. */
static void flareDrawPass(const ZrState *state, int width, int height, const FlareSpriteDraw *flare, const int *xy,
                          int cornerCount, uint32_t depth, uint32_t rgba) {
    static const unsigned char uSet[4] = {0, 1, 0, 1};
    static const unsigned char vSet[4] = {0, 0, 1, 1};
    X2DrawVertex vertices[4];
    int i;

    for (i = 0; i < cornerCount; i++) {
        int corner = cornerCount == 2 ? i * 3 : i;

        vertices[i].x = flareX(xy[i * 2]);
        vertices[i].y = flareY(xy[i * 2 + 1]);
        vertices[i].z = depth;
        vertices[i].rgba = rgba;
        vertices[i].u = uSet[corner] ? (int32_t)flare->uvU << 4 : 0;
        vertices[i].v = vSet[corner] ? (int32_t)flare->uvV << 4 : 0;
    }
    x3_draw_primitives(state, cornerCount == 2 ? X3_DRAW_SPRITES : X3_DRAW_TRIANGLE_STRIP, vertices, cornerCount, width,
                       height);
}

/* The ALPHA_1 words of the main pass by blend mode, textured mask or not: additive Cs * Ad + Cd (Cs * As + Cd),
 * subtractive Cd - Cs * Ad (Cd - Cs * As), else (Cs - Cd) * Ad + Cd ((Cs - Cd) * As + Cd), FIX 0x80. */
static u64 flareBlendWord(int blendMode, int masked) {
    switch (blendMode) {
    case 1: return (0x80ULL << 32) | (masked ? 0x58 : 0x48);
    case 2: return (0x80ULL << 32) | (masked ? 0x52 : 0x42);
    default: return (0x80ULL << 32) | (masked ? 0x54 : 0x44);
    }
}

/* Draws one flare sprite: a sprite for an axis-aligned record (transform == 0), else a rotated quad around the
   projected centre (the quad points along the line to the screen centre). A second image pair, when present, is drawn
   first into the alpha channel as a mask. */
void x3_sdvFlareQueueDraw(FlareSpriteDraw *flare) {
    float corner[4][4];
    int xy[8];
    int cornerCount;
    ZrState state;
    uint32_t rgba;
    float centreX;
    float centreY;
    float mirrorX0;
    float mirrorY0;
    float mirrorX1;
    float mirrorY1;
    int originX;
    int originY;
    int red;
    int green;
    int blue;
    int depth;
    int width;
    int height;

    red = (flare->colourR >> 1) + (int)flare->tint[0] - 128;
    green = (flare->colourG >> 1) + (int)flare->tint[1] - 128;
    blue = (flare->colourB >> 1) + (int)flare->tint[2] - 128;
    flare->colourR = (red >= 256) ? 0xFF : ((red < 0) ? 0 : red);
    flare->colourG = (green >= 256) ? 0xFF : ((green < 0) ? 0 : green);
    flare->colourB = (blue >= 256) ? 0xFF : ((blue < 0) ? 0 : blue);

    depth = (int)flare->centre[2];
    if (flare->transform != 0) {
        originX = (int)(flare->centre[0] + flare->offset[0] * flare->scale);
        originY = (int)(flare->centre[1] + flare->offset[1] * flare->scale);
        corner[0][0] = -flare->halfExtent;
        corner[0][1] = -flare->halfExtent;
        corner[0][2] = 0;
        corner[0][3] = 1;
        corner[1][0] = flare->halfExtent;
        corner[1][1] = -flare->halfExtent;
        corner[1][2] = 0;
        corner[1][3] = 1;
        x3_xglVectorMulMat((Vector4 *)corner[0], flare->transform, (Vector4 *)corner[0]);
        x3_xglVectorMulMat((Vector4 *)corner[1], flare->transform, (Vector4 *)corner[1]);
        mirrorX0 = -corner[0][0];
        mirrorY0 = -corner[0][1];
        mirrorX1 = -corner[1][0];
        mirrorY1 = -corner[1][1];
        corner[0][0] = corner[0][0] + (float)originX;
        corner[0][1] = corner[0][1] + (float)originY;
        corner[1][0] = corner[1][0] + (float)originX;
        corner[1][1] = corner[1][1] + (float)originY;
        corner[2][0] = mirrorX1 + (float)originX;
        corner[2][1] = mirrorY1 + (float)originY;
        corner[3][0] = mirrorX0 + (float)originX;
        corner[3][1] = mirrorY0 + (float)originY;
        for (cornerCount = 0; cornerCount < 4; cornerCount++) {
            xy[cornerCount * 2] = (int)corner[cornerCount][0];
            xy[cornerCount * 2 + 1] = (int)corner[cornerCount][1];
        }
        cornerCount = 4;
    } else {
        centreX = flare->centre[0] + flare->offset[0] * flare->scale;
        centreY = flare->centre[1] + flare->offset[1] * flare->scale;
        xy[0] = (int)(centreX - flare->halfExtent);
        xy[2] = (int)(centreX + flare->halfExtent);
        xy[1] = (int)(centreY - flare->halfExtent);
        xy[3] = (int)(centreY + flare->halfExtent);
        cornerCount = 2;
    }

    x3_frame_layer_begin(ZR_LAYER_EFFECTS);
    if (flare->maskTex0 != 0) {
        /* FRAME_1 mask 0x00FFFFFF: alpha alone. ALPHA_1 0xA8 with FIX 0x80: Cs * 128 / 128. */
        if (flarePassState(&state, flare->maskTex0, (0x80ULL << 32) | 0xA8, ZR_WRITE_A, &width, &height)) {
            flareDrawPass(&state, width, height, flare, xy, cornerCount, (uint32_t)depth, sdvFlareLastColour);
        }
    }
    /* RGBAQ: the sprite's colour, the head's alpha in the alpha byte, Q 1.0. */
    rgba = (uint32_t)flare->colourR | ((uint32_t)flare->colourG << 8) | ((uint32_t)flare->colourB << 16) |
           ((uint32_t)(zgs_console_to_ulong(flare->fade) & 0xFF) << 24);
    /* FRAME_1 mask 0xFF000000: red, green and blue. */
    if (flarePassState(&state, flare->pictureTex0, flareBlendWord(flare->blendMode, flare->maskTex0 != 0), ZR_WRITE_RGB,
                       &width, &height)) {
        flareDrawPass(&state, width, height, flare, xy, cornerCount, (uint32_t)depth, rgba);
    }
    x3_frame_layer_end();
    sdvFlareLastColour = rgba;
}

const SpriteDef x3_gSdvFlareSprites[5] = {
    {
        120,
        0,
        0x00FFFFFF,
        160,
        250,
        0x00FFFFFF,
        {
            {31, -27, 0x00121217},
            {177, -25, 0x0007070A},
            {7, 36, 0x001E2C2E},
            {26, 51, 0x000A0E1A},
            {20, 67, 0x00141713},
            {3, 77, 0x005C5C66},
            {2, 106, 0x00B76669},
            {16, 119, 0x000F0C06},
            {37, 132, 0x00161408},
            {23, 143, 0x00140807},
            {15, 155, 0x0006041B},
            {60, 182, 0x00080D05},
            {0, 0, 0x00000000},
            {0, 0, 0x00000000},
            {0, 0, 0x00000000},
            {0, 0, 0x00000000},
        },
    },
    {
        120,
        0,
        0x00FFFFFF,
        183,
        192,
        0x000F0F1C,
        {
            {31, -27, 0x00121217},
            {177, -25, 0x00161619},
            {20, 23, 0x000B1117},
            {2, 54, 0x00876A28},
            {22, 65, 0x0020282D},
            {3, 78, 0x00666684},
            {40, 117, 0x00211E1C},
            {99, 122, 0x00222314},
            {9, 125, 0x00292C29},
            {10, 172, 0x00352915},
            {2, 175, 0x00C8DCDC},
            {21, 176, 0x00282F08},
            {3, 204, 0x003C5AD2},
            {4, 206, 0x00555D98},
            {3, 208, 0x005A6EA6},
            {0, 0, 0x00000000},
        },
    },
    {
        120,
        0,
        0x00FFFFFF,
        160,
        250,
        0x00FFFFFF,
        {
            {140, -4, 0x000A0A0A},
            {177, -8, 0x00040406},
            {2, 36, 0x000A143C},
            {3, 52, 0x000A0A32},
            {8, 67, 0x00280505},
            {2, 77, 0x00281E05},
            {2, 140, 0x00323CB4},
            {20, 177, 0x00050F14},
            {23, 182, 0x0005140F},
            {0, 0, 0x00000000},
            {0, 0, 0x00000000},
            {0, 0, 0x00000000},
            {0, 0, 0x00000000},
            {0, 0, 0x00000000},
            {0, 0, 0x00000000},
            {0, 0, 0x00000000},
        },
    },
    {
        150,
        0,
        0x00FFFFFF,
        160,
        250,
        0x00FFFFFF,
        {
            {7, 36, 0x001E2C2E},
            {26, 51, 0x000A0E1A},
            {20, 67, 0x00141713},
            {11, 97, 0x000C142A},
            {7, 109, 0x00143214},
            {25, 118, 0x000F0C10},
            {37, 129, 0x000F1D0D},
            {20, 126, 0x00160A09},
            {17, 150, 0x000F2F2D},
            {56, 184, 0x000F191E},
            {0, 0, 0x00000000},
            {0, 0, 0x00000000},
            {0, 0, 0x00000000},
            {0, 0, 0x00000000},
            {0, 0, 0x00000000},
            {0, 0, 0x00000000},
        },
    },
    {
        120,
        0,
        0x00FFFFFF,
        160,
        250,
        0x00FFFFFF,
        {
            {40, -30, 0x00444A53},
            {30, 50, 0x00878960},
            {20, 70, 0x00AAA63F},
            {30, 120, 0x00031744},
            {60, 140, 0x001534AF},
            {20, 150, 0x003F4965},
            {10, 170, 0x00C7C6D6},
            {30, 100, 0x00837DA1},
            {20, 190, 0x000B0749},
            {80, 200, 0x000B0749},
            {0, 0, 0x00000000},
            {0, 0, 0x00000000},
            {0, 0, 0x00000000},
            {0, 0, 0x00000000},
            {0, 0, 0x00000000},
            {0, 0, 0x00000000},
        },
    },
};

/* Draws the lens flares of a flare owner (four flare heads): each claimed head is projected to the screen, its image
   records are drawn as a glow at the light (kind 1), a chain of ghost sprites along the line to the screen centre
   (kind 2) and a far sprite (kind 3), and resourceType 2 and up loads the image list first. */
void x3_sdvFlareBlockDraw(SdvFlareOwner *block, int resourceType) {
    SdvFlareImage *images[SDV_FLARE_HEAD_IMAGES];
    Matrix4 transform;
    FlareSpriteDraw flareDraw;
    Vector4 position;
    SdvFlareHead *head;
    const SpriteDef *sprite;
    XglCamera *camera;
    SefEffectRecord *scheduler;
    const Vector4 *viewRect;
    ScreenVector4 screen;
    SdvFlareImage *image;
    float dx;
    float dy;
    int flarePos;
    int imagePos;
    int drawIndex;
    int stepIndex;
    int cellX;
    int cellY;
    int gsOffsetX;
    int gsOffsetY;
    int originX16;
    int originY16;
    float angle;

    if (block == 0 || block->sequence.keys == 0) {
        return;
    }
    /* The drawing origin of the picture (0x6FF8 and 0x71F7 in sixteenths for the original's 512 by 448). */
    originX16 = (2048 - x3_gRenderStateBlock.frame_width / 2) * 16 - 8;
    originY16 = (2048 - x3_gRenderStateBlock.frame_height / 2) * 16 - 9;
    for (flarePos = 0; flarePos < SDV_FLARE_OWNER_HEADS; flarePos++) {
        head = x3_sdvFlareHeadGet(block->headIds[flarePos]);
        if (head == 0) {
            continue;
        }
        memset(images, 0, sizeof(images));
        memset(&flareDraw, 0, sizeof(flareDraw));

        camera = x3_xglStudioGetActiveCamera();
        viewRect = &camera->screen.window.vector;
        x3_MMathApplyMatrix(&position, &head->placement, &head->position);
        scheduler = x3_sefGetNowScheduler();
        if ((scheduler->flags & 0x01000000) != 0) {
            scheduler = x3_sefGetNowScheduler();
            position.x = position.x + scheduler->position.x;
            position.y = position.y + scheduler->position.y;
            position.z = position.z + scheduler->position.z;
        }
        x3__CurMatrixSet(&camera->volume[0].viewMatrix);
        x3__CurSetViewScaleTrans(&camera->screen.screenScale, &camera->screen.screenOffset);
        if (x3__CurRotTransPersClipScreen(&screen, &position) != 0) {
            continue;
        }

        gsOffsetX = screen.x - originX16;
        if (gsOffsetX < 0) {
            gsOffsetX += 15;
        }
        gsOffsetY = screen.y - originY16;
        if (gsOffsetY < 0) {
            gsOffsetY += 15;
        }
        cellX = gsOffsetX >> 4;
        cellY = gsOffsetY >> 4;
        flareDraw.centre[0] = (float)cellX;
        flareDraw.centre[1] = (float)cellY;
        flareDraw.centre[2] = (float)screen.z;

        if (flareDraw.centre[0] < viewRect->x || viewRect->z < flareDraw.centre[0] ||
            flareDraw.centre[1] < viewRect->y || viewRect->w < flareDraw.centre[1]) {
            continue;
        }
        dx = (viewRect->z - viewRect->x) * 0.5f - flareDraw.centre[0];
        dy = (viewRect->w - viewRect->y) * 0.5f - flareDraw.centre[1];
        flareDraw.offset[0] = dx;
        flareDraw.offset[1] = dy;

        for (imagePos = 0; imagePos < SDV_FLARE_HEAD_IMAGES; imagePos++) {
            image = x3_sdvFlareImageGet(head->imageIds[imagePos]);
            images[imagePos] = image;
            if (image == 0) {
                break;
            }
        }

        if (resourceType >= 2) {
            if (x3_svResourceTypeLists[resourceType].userCount > 0) {
                x3_svLoadImageList(&x3_svResourceTypeLists[resourceType]);
                x3_svRefMapperPacket();
            }
        }

        /* The depth sample of the light: the original drew the depth found at the light's pixel over a whole buffer
         * here, with the colour 128 in every channel, which the next mask pass drew with. */
        sdvFlareLightX = cellX;
        sdvFlareLightY = cellY;
        sdvFlareLightDepth = (uint32_t)screen.z;
        sdvFlareLastColour = 0x80808080u;

        flareDraw.tint[0] = head->heading.x;
        flareDraw.tint[1] = head->heading.y;
        flareDraw.tint[2] = head->heading.z;
        flareDraw.fade = head->heading.w;

        if (head->keyFlags & SDV_FLARE_TURN_GHOSTS) {
            x3_xglMatrixUnit(transform);
            angle = x3_xglAtan2(flareDraw.offset[0], flareDraw.offset[1]);
            x3_xglMatrixRotZ(transform, transform, -angle);
            flareDraw.transform = transform;
        }

        if ((int)(x3_gSbStudioBlock[6] & 1) != 0) {
            sprite = x3_sdvFlareSpriteOverride;
        } else {
            sprite = &x3_gSdvFlareSprites[head->tag];
        }
        if (sprite == 0) {
            continue;
        }
        /* B31: a head with all 16 image records claimed has no null entry after them, and the original
           read the word after the array. The walk stops at the end of the array. */
        for (drawIndex = 0; drawIndex < SDV_FLARE_HEAD_IMAGES && images[drawIndex] != 0; drawIndex++) {
            flareDraw.pictureTex0 = images[drawIndex]->pictureTex0;
            flareDraw.maskTex0 = images[drawIndex]->maskTex0;
            flareDraw.blendMode = images[drawIndex]->blend;
            flareDraw.uvU = images[drawIndex]->width;
            flareDraw.uvV = images[drawIndex]->height;
            switch (images[drawIndex]->kind) {
            case 1:
                flareDraw.halfExtent = (float)sprite->size0 * images[drawIndex]->weight;
                flareDraw.scale = ((float)sprite->size4 / 100.0f) * head->previousScale;
                flareDraw.colourB = (u8)sprite->colour8;
                flareDraw.colourG = (u8)(sprite->colour8 >> 8);
                flareDraw.colourR = (u8)(sprite->colour8 >> 16);
                x3_sdvFlareQueueDraw(&flareDraw);
                break;
            case 2:
                for (stepIndex = 0; sprite->steps[stepIndex].a != 0; stepIndex++) {
                    flareDraw.halfExtent = (float)sprite->steps[stepIndex].a * images[drawIndex]->weight;
                    flareDraw.scale = ((float)sprite->steps[stepIndex].b / 100.0f) * head->previousScale;
                    flareDraw.colourB = (u8)sprite->steps[stepIndex].c;
                    flareDraw.colourG = (u8)(sprite->steps[stepIndex].c >> 8);
                    flareDraw.colourR = (u8)(sprite->steps[stepIndex].c >> 16);
                    x3_sdvFlareQueueDraw(&flareDraw);
                }
                break;
            case 3:
                flareDraw.halfExtent = (float)sprite->size12 * images[drawIndex]->weight;
                flareDraw.scale = ((float)sprite->size16 / 100.0f) * head->previousScale;
                flareDraw.colourB = (u8)sprite->colour20;
                flareDraw.colourG = (u8)(sprite->colour20 >> 8);
                flareDraw.colourR = (u8)(sprite->colour20 >> 16);
                x3_sdvFlareQueueDraw(&flareDraw);
                break;
            }
        }
    }
}

/* Releases the flare heads of a flare owner (every head index that is not negative) and clears the owner to no flares.
 */
void x3_sdvReleaseFlareBlock(SdvFlareOwner *block) {
    int i;
    int headId;

    for (i = 0; i < SDV_FLARE_OWNER_HEADS; i++) {
        headId = block->headIds[i];
        if (headId >= 0) {
            x3_sdvFlareHeadRelease(headId);
        }
    }
    memset(&block->sequence, 0, sizeof(block->sequence));
    memset(block->headIds, -1, sizeof(block->headIds));
}
