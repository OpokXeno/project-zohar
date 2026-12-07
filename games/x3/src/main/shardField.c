#include "common.h"
#include "gs.h"
#include "main/xgl_2.h"
#include "main/xgl_render.h"
#include "main/nml_model_set.h"
#include "main/shardField.h"

typedef struct GameLoopRuntime {
    s32 loopFlags;
} GameLoopRuntime;

extern unsigned char x3_gGameLoopRuntimeStorage[];

#define gGameLoopRuntime (*(GameLoopRuntime *)x3_gGameLoopRuntimeStorage)

s32 x3_xglSRand(void);
f32 x3_xglFRand(void);
void x3_menuBgLoadSections(void);
void x3_xglCameraSetWindow(XglCamera *camera, s32 x, s32 y, s32 width, s32 height);

/* Resets a shard field block: the camera window, random NUL-terminated text (letters, spaces and up to 16 newlines),
   four slot starts with cleared flags, and the lane seeds copied down to lanes 1 and 0. */
void x3_shardFieldInit(ShardFieldBlock *block) {
    XglCamera *camera;
    s8 *textCursor;
    s32 charIndex;
    s32 newlineCount;
    s32 letterRoll;
    s32 slot0Seed;
    s32 slot1Seed;
    s32 slot2Seed;
    s32 slot3Seed;
    f32 signedRandom;
    s32 newlineRoll = 31;
    s32 newlineChar = 10;

    gGameLoopRuntime.loopFlags |= 0x400;
    x3_menuBgLoadSections();
    camera = x3_xglStudioGetCamera2(0);
    camera->cameraState = 4;
    camera->travel.position.z = 30.0f;
    camera->travel.fov = 0.69813174f;
    camera->travel.position.x = 0.0f;
    camera->travel.position.y = 0.0f;
    camera->travel.rotation.z = 0.0f;
    camera->travel.rotation.y = 0.0f;
    camera->travel.rotation.x = 0.0f;
    x3_xglCameraSetWindow(camera, 0, 0, 512, 448);
    x3_gEnvFlags.color.red = 0;
    x3_gEnvFlags.color.green = 0;
    x3_gEnvFlags.color.blue = 0;

    textCursor = block->randomText;
    charIndex = 0;
    newlineCount = 0;
    /* kept: the goto shares the letter branch with the newline test; a plain if/else chain changes the emitted order.
     */
    do {
        letterRoll = x3_xglSRand() & 0x1f;
        if (letterRoll >= 26) {
            if (letterRoll >= 31) {
                if (letterRoll == newlineRoll) {
                    *textCursor = newlineChar;
                    newlineCount++;
                } else {
                    goto letter;
                }
            } else {
                *textCursor = ' ';
            }
        } else {
        letter:
            *textCursor = letterRoll + 'a';
        }
        charIndex++;
        textCursor++;
    } while (newlineCount < 16 && charIndex < 511);
    *textCursor = 0;

    block->slotFlag0 = 0;
    slot0Seed = x3_xglSRand();
    block->slotFlag1 = 0;
    block->slotStart0 = (slot0Seed & 0x3f) + 1;
    slot1Seed = x3_xglSRand();
    block->slotFlag2 = 0;
    block->slotStart1 = (slot1Seed & 0x3f) + 80;
    slot2Seed = x3_xglSRand();
    block->slotFlag3 = 0;
    block->slotStart2 = (slot2Seed & 0x3f) + 160;
    slot3Seed = x3_xglSRand();
    block->scroll = 0;
    block->lanes[2].offsetY = 0;
    block->lanes[2].rotationX = 0;
    block->slotStart3 = (slot3Seed & 0x3f) + 240;
    signedRandom = x3_xglFRand() - 1.0f;
    block->lanes[2].offsetX = 0;
    block->lanes[2].distance = 30.0f;
    block->lanes[2].targetAngle = (signedRandom * 3.14159265f * 0.7f) - 1.0995574f;
    block->lanes[1] = block->lanes[2];
    block->lanes[0] = block->lanes[1];
}

s32 x3_menuBgClearSections();

/* Releases what shardFieldInit loaded: clears flag 0x400 of gGameLoopRuntime.loopFlags, then the payload sections
   (menuBgClearSections). The block is not read. */
void x3_shardFieldRelease(ShardFieldBlock *block) {
    s32 remainingFlags;

    remainingFlags = gGameLoopRuntime.loopFlags & ~0x400;
    gGameLoopRuntime.loopFlags = remainingFlags;
    x3_menuBgClearSections();
}

extern f32 x3_gQuadTexOffsetT;

/* Resets gQuadTexOffsetT, the T texture offset that xglDirectQueueAppendTexQuad advances by the scale of each quad
   (it is not a depth), to 0. */
void x3_quadTexOffsetReset(void) {
    x3_gQuadTexOffsetT = 0.0f;
}

s32 x3_menuPulseCounterGet(void *block);
s32 x3__CurRotTransPersClipScreen(ScreenVector4 *screenOut, const Vector4 *point);
s32 x3_xglFontScaleColorAlpha(u32 color);
s32 x3_nmlPacketGsInit(void);
void x3_xglDirectQueueSubmitRef(void);
extern s32 x3_xglDirectQueueCount;

/* The direct queue buffer pointer as a one-member record: its load does not conflict with the packet stores. */
typedef struct DirectQueueBuffer {
    u64 *queueBase;
} DirectQueueBuffer;

extern DirectQueueBuffer x3_xglDirectQueueBuffer;
void x3__CurMatrixSet(Matrix4 matrix);
void x3__CurSetViewScaleTrans(Vector4 *scale, Vector4 *offset);
void x3_quadTexOffsetReset(void);
extern u16 x3_gRenderStateBlock[];

/* Appends one quad to the direct queue: clips four corners, then writes the PRIM tag and RGBAQ, ST and XYZ2
   words of each corner and advances the queue count. */
void x3_xglDirectQueueAppendTexQuad(Vector4 *corners, u32 colorA, u32 colorB, f32 scale) {
    union ScreenVertex {
        ScreenVector4 point;
        s32 words[4];
        f32 floats[4];
    } screen[4];
    union {
        s32 words[2];
        f32 floats[2];
    } stValue;
    u32 remainingBits;
    f32 remainingFloat;
    f32 stScale;
    u64 rgbaColorA;
    u64 rgbaColorB;
    u64 primTag;
    u64 *queueBuffer;
    f32 texT;
    f32 texTNext;
    u64 *packetStart;
    u64 *packet;
    s32 queueCount;
    ScreenVector4 *firstPoint;

    firstPoint = &screen[0].point;
    remainingBits = 512 - (x3_menuPulseCounterGet(corners) & 0x1ff);
    remainingFloat = remainingBits;
    texT = remainingFloat * 0.00048828125f + x3_gQuadTexOffsetT;
    x3_gQuadTexOffsetT += scale;
    if (x3__CurRotTransPersClipScreen(firstPoint, &corners[0]) != 0) {
        return;
    }
    if (x3__CurRotTransPersClipScreen(&screen[1].point, &corners[1]) != 0) {
        return;
    }
    if (x3__CurRotTransPersClipScreen(&screen[2].point, &corners[2]) != 0) {
        return;
    }
    if (x3__CurRotTransPersClipScreen(&screen[3].point, &corners[3]) != 0) {
        return;
    }
    colorA = x3_xglFontScaleColorAlpha(colorA);
    colorB = x3_xglFontScaleColorAlpha(colorB);
    x3_nmlPacketGsInit();
    rgbaColorB = colorB;
    rgbaColorA = colorA;
    queueCount = x3_xglDirectQueueCount;
    queueBuffer = x3_xglDirectQueueBuffer.queueBase;
    packet = queueBuffer + queueCount * 2;
    primTag = 93;
    packetStart = packet;
    GS_PUT(packet, GS_PRIM, primTag);
    GS_PUT(packet, GS_RGBAQ, rgbaColorA | ((u64)screen[0].words[3] << 32));
    stScale = 0.4f;
    stValue.floats[0] = 0.0f;
    stValue.floats[1] = texT * screen[0].floats[3];
    GS_PUT(packet, GS_ST, (u64)stValue.words[0] | ((u64)stValue.words[1] << 32));
    GS_PUT(packet, GS_XYZ2, GS_SET_XYZ(screen[0].point.x, screen[0].point.y, screen[0].point.z));
    GS_PUT(packet, GS_RGBAQ, rgbaColorA | ((u64)screen[1].words[3] << 32));
    stValue.floats[0] = screen[1].floats[3] * stScale;
    stValue.floats[1] = texT * screen[1].floats[3];
    GS_PUT(packet, GS_ST, (u64)stValue.words[0] | ((u64)stValue.words[1] << 32));
    GS_PUT(packet, GS_XYZ2, GS_SET_XYZ(screen[1].point.x, screen[1].point.y, screen[1].point.z));
    GS_PUT(packet, GS_RGBAQ, rgbaColorB | ((u64)screen[2].words[3] << 32));
    texTNext = texT + scale;
    stValue.floats[0] = screen[2].floats[3] * stScale;
    stValue.floats[1] = texTNext * screen[2].floats[3];
    GS_PUT(packet, GS_ST, (u64)stValue.words[0] | ((u64)stValue.words[1] << 32));
    GS_PUT(packet, GS_XYZ2, GS_SET_XYZ(screen[2].point.x, screen[2].point.y, screen[2].point.z));
    GS_PUT(packet, GS_RGBAQ, rgbaColorB | ((u64)screen[3].words[3] << 32));
    stValue.floats[0] = 0.0f;
    stValue.floats[1] = texTNext * screen[3].floats[3];
    GS_PUT(packet, GS_ST, (u64)stValue.words[0] | ((u64)stValue.words[1] << 32));
    GS_PUT(packet, GS_XYZ2, GS_SET_XYZ(screen[3].point.x, screen[3].point.y, screen[3].point.z));
    x3_xglDirectQueueCount = queueCount + (((u32)packet - (u32)packetStart) >> 4);
    x3_xglDirectQueueSubmitRef();
}

/* Subdivides the patch into four corner points, draws the two halves through xglDirectQueueAppendTexQuad with a GS
   state header, and advances the direct queue. */
void x3_shardFieldDrawPatch(Vector4 *patchCorners, s32 colorIndex, f32 scale) {
    XglCamera *camera;
    Vector4 point[4];
    Vector4 midpointBC;
    Vector4 subPatch[4];
    f32 outerScale;
    u32 colorWithAlpha;
    u64 *packet;
    s32 queueCount;
    u64 *packetStart;
    u32 alphaByte;

    alphaByte = colorIndex & 0xFF;
    camera = x3_xglStudioGetCamera2(0);
    if (camera == 0) {
        return;
    }
    point[0].x = (patchCorners[0].x + (patchCorners[0].x + patchCorners[3].x) * 0.5f) * 0.5f;
    point[0].y = (patchCorners[0].y + (patchCorners[0].y + patchCorners[3].y) * 0.5f) * 0.5f;
    point[0].z = (patchCorners[0].z + (patchCorners[0].z + patchCorners[3].z) * 0.5f) * 0.5f;
    midpointBC.x = (patchCorners[1].x + patchCorners[2].x) * 0.5f;
    midpointBC.y = (patchCorners[1].y + patchCorners[2].y) * 0.5f;
    midpointBC.z = (patchCorners[1].z + patchCorners[2].z) * 0.5f;
    point[3].x = (patchCorners[3].x + (patchCorners[0].x + patchCorners[3].x) * 0.5f) * 0.5f;
    point[3].y = (patchCorners[3].y + (patchCorners[0].y + patchCorners[3].y) * 0.5f) * 0.5f;
    point[3].z = (patchCorners[3].z + (patchCorners[0].z + patchCorners[3].z) * 0.5f) * 0.5f;
    point[1].x = (patchCorners[1].x + midpointBC.x) * 0.5f;
    point[1].y = (patchCorners[1].y + midpointBC.y) * 0.5f;
    point[1].z = (patchCorners[1].z + midpointBC.z) * 0.5f;
    point[2].x = (patchCorners[2].x + midpointBC.x) * 0.5f;
    point[2].y = (patchCorners[2].y + midpointBC.y) * 0.5f;
    point[2].z = (patchCorners[2].z + midpointBC.z) * 0.5f;
    x3__CurMatrixSet(camera->volume[0].viewMatrix);
    x3__CurSetViewScaleTrans(&camera->screen.screenScale, &camera->screen.screenOffset);
    x3_nmlPacketGsInit();
    queueCount = x3_xglDirectQueueCount;
    packet = x3_xglDirectQueueBuffer.queueBase + queueCount * 2;
    packetStart = packet;
    GS_PUT(packet, GS_TEST_1, 0x30000);
    GS_PUT(packet, GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock[4], 1, 1));
    GS_PUT(packet, GS_CLAMP_1, GS_SET_CLAMP(3, 3, 0x1FF, 0, 0x7F, 0));
    GS_PUT(packet, GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock[7] << 5, 8, 2, 9, 9, 1, 0, 0, 0, 0, 0, 0));
    GS_PUT(packet, GS_TEX1_1, 0x60);
    GS_PUT(packet, GS_ALPHA_1, 0x48);
    x3_xglDirectQueueCount = queueCount + (((u32)packet - (u32)packetStart) >> 4);
    x3_xglDirectQueueSubmitRef();
    x3_quadTexOffsetReset();
    outerScale = scale * 0.025f;
    subPatch[0] = patchCorners[0];
    subPatch[1] = patchCorners[1];
    subPatch[2] = point[1];
    subPatch[3] = point[0];
    colorWithAlpha = (alphaByte << 24) | 0x562E2D;
    x3_xglDirectQueueAppendTexQuad(subPatch, 0x562E2D, colorWithAlpha, outerScale);
    x3_xglDirectQueueAppendTexQuad(point, colorWithAlpha, colorWithAlpha, scale * 0.05f);
    subPatch[0] = point[3];
    subPatch[1] = point[2];
    subPatch[2] = patchCorners[2];
    subPatch[3] = patchCorners[3];
    x3_xglDirectQueueAppendTexQuad(subPatch, colorWithAlpha, 0x562E2D, outerScale);
}

/* The spring angles of a ShardField at 0x100 (springPos[0] and springPos[1]). */
typedef struct ShardFieldTilt {
    unsigned char unmodeled_000[0x100];
    f32 springRotX;
    f32 springRotZ;
} ShardFieldTilt;

void x3_xglMatrixStackUnit(void);
void x3_xglMatrixStackRotX(float angle);
void x3_xglMatrixStackRotY(float angle);
void x3_xglMatrixStackRotZ(float angle);
void x3_xglMatrixStackTrans(const Vector4 *vector);
void x3_xglMatrixStackSave(Matrix4 matrix);
void x3_xglMatrixStackLoad(Matrix4 matrix);

/* Draws one shard: builds the tilted base transform from the field's spring angles, takes the four corners
   from the offset pivots (sign flips per corner), and hands them to shardFieldDrawPatch. */
void x3_shardFieldDrawShard(Vector4 *position, Vector4 *rotation, Vector4 *shardOffset, u8 colorIndex,
                         ShardFieldTilt *tilt) {
    Vector4 corners[4];
    Vector4 cornerOffset;
    Matrix4 cornerMatrix;
    Matrix4 baseMatrix;

    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotZ(tilt->springRotZ);
    x3_xglMatrixStackRotX(tilt->springRotX);
    x3_xglMatrixStackTrans(position);
    x3_xglMatrixStackRotZ(rotation->z);
    x3_xglMatrixStackRotY(rotation->y);
    x3_xglMatrixStackRotX(rotation->x);
    x3_xglMatrixStackSave(baseMatrix);

    cornerOffset = *shardOffset;
    cornerOffset.x = -cornerOffset.x;
    cornerOffset.y = -cornerOffset.y;
    x3_xglMatrixStackTrans(&cornerOffset);
    x3_xglMatrixStackSave(cornerMatrix);
    corners[0].x = cornerMatrix[3][0];
    corners[0].y = cornerMatrix[3][1];
    corners[0].z = cornerMatrix[3][2];
    corners[0].w = 1.0f;
    x3_xglMatrixStackLoad(baseMatrix);

    cornerOffset = *shardOffset;
    cornerOffset.y = -cornerOffset.y;
    x3_xglMatrixStackTrans(&cornerOffset);
    x3_xglMatrixStackSave(cornerMatrix);
    corners[1].x = cornerMatrix[3][0];
    corners[1].y = cornerMatrix[3][1];
    corners[1].z = cornerMatrix[3][2];
    corners[1].w = 1.0f;
    x3_xglMatrixStackLoad(baseMatrix);

    cornerOffset = *shardOffset;
    x3_xglMatrixStackTrans(&cornerOffset);
    x3_xglMatrixStackSave(cornerMatrix);
    corners[2].x = cornerMatrix[3][0];
    corners[2].y = cornerMatrix[3][1];
    corners[2].z = cornerMatrix[3][2];
    corners[2].w = 1.0f;
    x3_xglMatrixStackLoad(baseMatrix);

    cornerOffset = *shardOffset;
    cornerOffset.x = -cornerOffset.x;
    x3_xglMatrixStackTrans(&cornerOffset);
    x3_xglMatrixStackSave(cornerMatrix);
    {
        f32 offsetY = shardOffset->y;
        corners[3].x = cornerMatrix[3][0];
        corners[3].y = cornerMatrix[3][1];
        corners[3].z = cornerMatrix[3][2];
        corners[3].w = 1.0f;
        x3_shardFieldDrawPatch(corners, colorIndex, offsetY);
    }
}

/* One spring step for a float: the velocity (position minus previous position) and the pull toward the target scaled by
 * stiffness move it; position and previous position both take the new value. */
void x3_springFloatStep(f32 *position, f32 *previousPosition, f32 *targetPosition, f32 stiffness) {
    f32 currentPosition;
    f32 nextPosition;

    currentPosition = *position;
    nextPosition =
        currentPosition + ((currentPosition - *previousPosition) + ((*targetPosition - currentPosition) * stiffness));
    *position = nextPosition;
    *previousPosition = nextPosition;
}

extern const Vector4 x3_gShardSeedX;
extern const Vector4 x3_gShardSeedY;
extern const unsigned char x3_gShardFieldTitleText[];
extern s32 x3_gMenuBgModel;
extern s32 x3_gMenuBgTexture;
extern u16 gRenderWorkBufferBase[];
s32 x3_xglFontGetAlphaScale(void);
void x3_xglFontSetAlphaScale(s32 scale);
void x3_xglFontPrintTitle(void);
void x3_xglFontSetColor(s32 red, s32 green, s32 blue);
void x3_xglFontPrintIndexed(s32 x, s32 y, const void *text);
void x3_nmlModelSetDrawMatrix(Matrix4 matrix);
void x3_nmlModelSetStencil(s32 enable);
void x3_nmlModelSetTransparency(f32 alpha);
void x3_nmlModelSetTexture(s32 texture);
void x3_pxySubmitModel(s32 model);
void x3_xglFontPrintOutlineEffect(s32 a, s32 b, s32 c, s32 d);
void x3_fontQueueFrameBuffer(u16 page, s32 mode);
void x3_fontQueueSpriteReset(void);
void x3_fontQueueSpriteBlack(void);
void x3_fontQueueDisplayFrameBuffer(void);
void x3_xglFontFlush(void);

/* One frame of the shard field: steps the four springs, scrolls, draws the backdrop models and the random text,
   then runs the shard state machine (0 waits, 1 and 3 move a shard, 2 holds it until two shards hold). */
void x3_shardFieldUpdate(ShardField *shardField) {
    Matrix4 drawMatrix;
    Vector4 drawOffset;
    f32 shardSeedX[4];
    f32 shardSeedY[4];
    f32 modelTransparency;
    s32 springRoll4;
    s32 springRoll3;
    s32 fontAlphaScale;
    s32 shardIndex;
    s32 heldShardCount;
    s32 scanIndex;
    FieldShard *shard;

    memset(&drawOffset, 0, 16);
    drawOffset.w = 1.0f;
    *(Vector4 *)shardSeedX = x3_gShardSeedX;
    *(Vector4 *)shardSeedY = x3_gShardSeedY;

    if (!(x3_xglSRand() & 0xFF)) {
        shardField->springTarget[0] = ((x3_xglFRand() - 1.0f) * 3.14159265f * 0.5f) - 0.7853982f;
    }
    if (!(x3_xglSRand() & 0x1FF)) {
        shardField->springTarget[1] = ((x3_xglFRand() - 1.0f) * 3.14159265f * 0.7f) - 1.0995574f;
    }
    springRoll3 = x3_xglSRand();
    if (!(springRoll3 & 0x7F)) {
        shardField->springTarget[3] = ((x3_xglFRand() - 1.0f) * 8.0f) - 4.0f;
    }
    springRoll4 = x3_xglSRand();
    /* kept: the empty then-branch decides the emitted branch sense. */
    if (springRoll4 & 0x7F) {
    } else {
        shardField->springTarget[4] = 30.0f + ((x3_xglFRand() - 1.0f) * 15.0f);
    }

    x3_springFloatStep(&shardField->springPos[2], &shardField->springPrev[2], &shardField->springTarget[2], 0.01f);
    x3_springFloatStep(&shardField->springPos[0], &shardField->springPrev[0], &shardField->springTarget[0], 0.0002f);
    x3_springFloatStep(&shardField->springPos[1], &shardField->springPrev[1], &shardField->springTarget[1], 0.0001f);
    x3_springFloatStep(&shardField->springPos[3], &shardField->springPrev[3], &shardField->springTarget[3], 0.001f);
    x3_springFloatStep(&shardField->springPos[4], &shardField->springPrev[4], &shardField->springTarget[4], 0.0005f);

    shardField->scroll -= 0.004f;
    while (shardField->scroll < -16.0f) {
        shardField->scroll += 16.0f;
    }
    drawOffset.x = shardField->springPos[3];
    drawOffset.y = shardField->springPos[2] + shardField->scroll;
    while (drawOffset.y < -16.0f) {
        drawOffset.y += 16.0f;
    }
    while (drawOffset.y > 16.0f) {
        drawOffset.y -= 16.0f;
    }

    fontAlphaScale = x3_xglFontGetAlphaScale();
    modelTransparency = fontAlphaScale * 0.0078125f;

    if (x3_gMenuBgModel != 0 && x3_gMenuBgTexture != 0) {
        x3_xglMatrixStackUnit();
        x3_xglMatrixStackRotZ(shardField->springPos[1]);
        x3_xglMatrixStackRotX(shardField->springPos[0]);
        x3_xglMatrixStackTrans(&drawOffset);
        x3_xglMatrixStackSave(drawMatrix);
        x3_nmlModelSetDrawMatrix(drawMatrix);
        x3_nmlModelSetStencil(1);
        x3_nmlModelSetTransparency(modelTransparency);
        x3_nmlModelSetTexture(x3_gMenuBgTexture);
        x3_pxySubmitModel(x3_gMenuBgModel);
        x3_xglMatrixStackLoad(drawMatrix);

        drawOffset.x = 0.0f;
        drawOffset.y = 16.0f;
        x3_xglMatrixStackTrans(&drawOffset);
        x3_xglMatrixStackSave(drawMatrix);
        x3_nmlModelSetDrawMatrix(drawMatrix);
        x3_nmlModelSetStencil(1);
        x3_nmlModelSetTransparency(modelTransparency);
        x3_nmlModelSetTexture(x3_gMenuBgTexture);
        x3_pxySubmitModel(x3_gMenuBgModel);
        x3_xglMatrixStackLoad(drawMatrix);

        x3_xglMatrixStackTrans(&drawOffset);
        x3_xglMatrixStackSave(drawMatrix);
        x3_nmlModelSetDrawMatrix(drawMatrix);
        x3_nmlModelSetStencil(1);
        x3_nmlModelSetTransparency(modelTransparency);
        x3_nmlModelSetTexture(x3_gMenuBgTexture);
        x3_pxySubmitModel(x3_gMenuBgModel);
        x3_xglMatrixStackLoad(drawMatrix);

        drawOffset.y = -48.0f;
        x3_xglMatrixStackTrans(&drawOffset);
        x3_xglMatrixStackSave(drawMatrix);
        x3_nmlModelSetDrawMatrix(drawMatrix);
        x3_nmlModelSetStencil(1);
        x3_nmlModelSetTransparency(modelTransparency);
        x3_nmlModelSetTexture(x3_gMenuBgTexture);
        x3_pxySubmitModel(x3_gMenuBgModel);
        x3_pxyFlush();
    }

    x3_fontQueueFrameBuffer(gRenderWorkBufferBase[0], 2);
    x3_fontQueueSpriteReset();
    x3_xglFontSetAlphaScale(0x80);
    x3_xglFontPrintTitle();
    x3_xglFontPrintOutlineEffect(0x40, 0x40, 0x40, 2);
    x3_xglFontSetColor(0x80, 0x80, 0x80);
    x3_xglFontPrintIndexed(0, 0, x3_gShardFieldTitleText);
    x3_xglFontPrintIndexed(0, 0, shardField->randomText);
    x3_xglFontFlush();
    x3_fontQueueDisplayFrameBuffer();
    x3_xglFontSetAlphaScale(fontAlphaScale);

    shardIndex = 0;
    do {
        shard = shardField->shards + shardIndex;
        if (shard->timer > 0) {
            shard->timer -= 1;
        }
        switch (shard->state) {
        case 0:
            if (shard->timer == 0) {
                shard->state = 1;
                shard->timer = 31;
                shard->position.x = ((x3_xglFRand() - 1.0f) * 8.0f - 4.0f) + shardSeedX[shardIndex] * 14.0f;
                shard->position.y = ((x3_xglFRand() - 1.0f) * 5.0f + 2.0f) + shardSeedY[shardIndex] * 8.0f;
                shard->position.z = (x3_xglFRand() - 1.0f) * 16.0f - 14.0f;
                shard->position.w = 1.0f;
                shard->offset.x = 5.0f;
                shard->offset.y = (x3_xglFRand() - 1.0f) * 20.0f - 18.0f;
                shard->offset.z = 0.0f;
                shard->offset.w = 1.0f;
                shard->rotation.x = 0.0f;
                shard->rotation.y = -shard->position.x / 12.0f;
                shard->rotation.z = 0.0f;
                shard->rotation.w = 1.0f;
                if (shard->position.x < 0.0f) {
                    shard->rotation.y = shard->rotation.y + 3.14159265f;
                }
            }
            break;
        case 1:
            x3_shardFieldDrawShard(&shard->position, &shard->rotation, &shard->offset, (0x80 - (u8)shard->timer * 4),
                                (ShardFieldTilt *)shardField);
            if (shard->timer == 0) {
                shard->state = 2;
                shard->timer = (x3_xglSRand() & 0x1FF) + 64;
            }
            break;
        case 2:
            x3_shardFieldDrawShard(&shardField->shards[shardIndex].position, &shardField->shards[shardIndex].rotation,
                                &shardField->shards[shardIndex].offset, 0x80U, (ShardFieldTilt *)shardField);
            if (shard->timer == 0) {
                heldShardCount = 0;
                for (scanIndex = 0; scanIndex < 4; scanIndex++) {
                    if (shardField->shards[scanIndex].state == 2) {
                        heldShardCount++;
                    }
                }
                if (heldShardCount >= 2) {
                    shard->state = 3;
                    shard->timer = 31;
                }
            }
            break;
        case 3:
            x3_shardFieldDrawShard(&shard->position, &shard->rotation, &shard->offset, ((u8)shard->timer * 4) & 0xFC,
                                (ShardFieldTilt *)shardField);
            if (shard->timer == 0) {
                shard->state = 0;
                shard->timer = (x3_xglSRand() & 0x7F) + 128;
            }
            break;
        }
        shardIndex += 1;
    } while (shardIndex < 4);

    x3_fontQueueSpriteBlack();
}

f32 x3_gQuadTexOffsetT = 0.0f;

const Vector4 x3_gShardSeedX = {-1.0f, 1.0f, -1.0f, 1.0f};
const Vector4 x3_gShardSeedY = {-1.0f, -1.0f, 1.0f, 1.0f};
const unsigned char x3_gShardFieldTitleText[16] = {21, 2, 1, 8, 18, 5, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0};
