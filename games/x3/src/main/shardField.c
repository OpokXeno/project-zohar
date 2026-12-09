#include "common.h"
#include "x3_shard.h"
#include "main/gameLoop.h"
#include "main/xgl_2.h"
#include "main/xgl_render.h"
#include "main/nml_model_set.h"
#include "main/shardField.h"
#include "main/step_loop.h"
#include "main/xgl_thread.h"
#include "x3_frame.h"
#include "zohar/zstep.h"

#include "main/padStatus.h"
f32 x3_xglFRand(void);
s32 x3_menuBgLoadSections(void);
void x3_xglCameraSetWindow(XglCamera *camera, s32 x, s32 y, s32 width, s32 height);

/* PORT: shard draw state kept by the logic frame of x3_shardFieldUpdate so draw runs between two
 * logic frames (x3_StepDrawRun) draw the same shards with interpolated alpha without stepping timers
 * or touching the RNG. */
typedef struct ShardDrawKept {
    const ShardField *owner;
    uint64_t logic;
    unsigned char drawn[4];
    unsigned char prevDrawn[4];
    unsigned char alpha[4];
    unsigned char prevAlpha[4];
} ShardDrawKept;

static ShardDrawKept sShardDrawKept = {0, ~(uint64_t)0, {0}, {0}, {0}, {0}};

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

    x3_gGameLoopRuntimeStorage.loopFlags |= 0x400;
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
    sShardDrawKept.owner = 0;
    sShardDrawKept.logic = ~(uint64_t)0;
}

void x3_menuBgClearSections(void);

/* Releases what shardFieldInit loaded: clears flag 0x400 of x3_gGameLoopRuntimeStorage.loopFlags, then the payload sections
   (menuBgClearSections). The block is not read. */
void x3_shardFieldRelease(ShardFieldBlock *block) {
    s32 remainingFlags;

    remainingFlags = x3_gGameLoopRuntimeStorage.loopFlags & ~0x400;
    x3_gGameLoopRuntimeStorage.loopFlags = remainingFlags;
    x3_menuBgClearSections();
}

extern f32 x3_gQuadTexOffsetT;

/* Resets gQuadTexOffsetT, the T texture offset that xglDirectQueueAppendTexQuad advances by the scale of each quad
   (it is not a depth), to 0. */
void x3_quadTexOffsetReset(void) {
    x3_gQuadTexOffsetT = 0.0f;
}

s32 x3__CurRotTransPersClipScreen(ScreenVector4 *screenOut, const Vector4 *point);
s32 x3_xglFontScaleColorAlpha(u32 color);
void x3__CurMatrixSet(Matrix4 *matrix);
void x3__CurSetViewScaleTrans(Vector4 *scale, Vector4 *offset);
void x3_quadTexOffsetReset(void);

/* Draws one quad of a shard through the glue (x3_shard.h): projects the four corners and gives them the two colours and
 * the texture rows. The original wrote them as the PRIM, RGBAQ, ST and XYZ2 words of its direct queue. */
void x3_xglDirectQueueAppendTexQuad(Vector4 *corners, u32 colorA, u32 colorB, f32 scale) {
    ScreenVector4 screen[4];
    X3ShardCorner shardCorners[4];
    u32 remainingBits;
    f32 remainingFloat;
    f32 texT;
    f32 texTNext;
    s32 i;

    remainingBits = 512 - (x3_menuPulseCounterGet() & 0x1ff);
    remainingFloat = remainingBits;
    if (x3_StepShownNoting() && x3_StepShown < 1.0f && (x3_menuPulseCounterGet() & 0x1ff) != 0) {
        remainingFloat += 1.0f - x3_StepShown;
    }
    texT = remainingFloat * 0.00048828125f + x3_gQuadTexOffsetT;
    x3_gQuadTexOffsetT += scale;
    for (i = 0; i < 4; i++) {
        if (x3__CurRotTransPersClipScreen(&screen[i], &corners[i]) != 0) {
            return;
        }
    }
    colorA = x3_xglFontScaleColorAlpha(colorA);
    colorB = x3_xglFontScaleColorAlpha(colorB);
    texTNext = texT + scale;
    for (i = 0; i < 4; i++) {
        shardCorners[i].x = screen[i].x;
        shardCorners[i].y = screen[i].y;
        shardCorners[i].z = screen[i].z;
        shardCorners[i].w = screen[i].w;
    }
    x3_shardQuadDraw(shardCorners, colorA, colorB, texT, texTNext);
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
    x3__CurMatrixSet(&camera->volume[0].viewMatrix);
    x3__CurSetViewScaleTrans(&camera->screen.screenScale, &camera->screen.screenOffset);
    /* The state the quads are drawn with (depth always passes and is not written, the work page as a clamped linear
     * texture, additive blend) is set by the glue in each quad: the original's header words were TEST_1 0x30000,
     * ZBUF_1, CLAMP_1, TEX0_1, TEX1_1 0x60 and ALPHA_1 0x48. */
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
extern void *x3_gMenuBgModel;
extern void *x3_gMenuBgTexture;
s32 x3_xglFontGetAlphaScale(void);
void x3_xglFontSetAlphaScale(s32 scale);
void x3_xglFontPrintTitle(void);
void x3_xglFontSetColor(s32 red, s32 green, s32 blue);
void x3_xglFontPrintIndexed(s32 x, s32 y, const void *text);
void x3_nmlModelSetDrawMatrix(Matrix4 matrix);
void x3_nmlModelSetStencil(s32 enable);
void x3_nmlModelSetTransparency(f32 alpha);
void x3_nmlModelSetTexture(void *texture);
int x3_pxySubmitModel(void *model);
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
    x3_frame_set_cinema(0);
    *(Vector4 *)shardSeedX = x3_gShardSeedX;
    *(Vector4 *)shardSeedY = x3_gShardSeedY;

    if (!x3_StepShownNoting()) {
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
    } else if (!x3_StepDrawRun) {
        f32 beforeSpring[5];
        f32 scrollBefore;
        s32 i;

        for (i = 0; i < 5; i++) {
            x3_StepShownLogical(&shardField->springPos[i]);
            beforeSpring[i] = shardField->springPos[i];
        }
        x3_StepShownLogical(&shardField->scroll);
        scrollBefore = shardField->scroll;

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
        if (!(springRoll4 & 0x7F)) {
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
            scrollBefore += 16.0f;
        }

        for (i = 0; i < 5; i++) {
            x3_StepShownMoved(&shardField->springPos[i], X3_STEP_SHOWN_FLOAT, &beforeSpring[i]);
        }
        x3_StepShownMoved(&shardField->scroll, X3_STEP_SHOWN_FLOAT, &scrollBefore);
    } else {
        s32 i;

        for (i = 0; i < 5; i++) {
            x3_StepShownAgain(&shardField->springPos[i]);
        }
        x3_StepShownAgain(&shardField->scroll);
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

    x3_fontQueueFrameBuffer(x3_gRenderStateBlock.work_buffer_base, 2);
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

    if (x3_StepDrawRun && x3_StepShownNoting()) {
        if (sShardDrawKept.owner == shardField) {
            for (shardIndex = 0; shardIndex < 4; shardIndex++) {
                if (sShardDrawKept.drawn[shardIndex]) {
                    u8 curAlpha = sShardDrawKept.alpha[shardIndex];
                    u8 shownAlpha = (sShardDrawKept.prevDrawn[shardIndex] && x3_StepShown < 1.0f)
                                        ? (u8)x3_StepShownBetween(sShardDrawKept.prevAlpha[shardIndex], curAlpha,
                                                                  x3_StepShown)
                                        : curAlpha;

                    shard = shardField->shards + shardIndex;
                    x3_shardFieldDrawShard(&shard->position, &shard->rotation, &shard->offset, shownAlpha,
                                           (ShardFieldTilt *)shardField);
                }
            }
        }
    } else {
        const int noting = x3_StepShownNoting();
        const uint64_t logic = noting ? x3_xglStepPictureLogicFrame() : 0;

        if (noting) {
            if (sShardDrawKept.owner == shardField && sShardDrawKept.logic + 1 == logic) {
                for (shardIndex = 0; shardIndex < 4; shardIndex++) {
                    sShardDrawKept.prevDrawn[shardIndex] = sShardDrawKept.drawn[shardIndex];
                    sShardDrawKept.prevAlpha[shardIndex] = sShardDrawKept.alpha[shardIndex];
                }
            } else {
                for (shardIndex = 0; shardIndex < 4; shardIndex++) {
                    sShardDrawKept.prevDrawn[shardIndex] = 0;
                    sShardDrawKept.prevAlpha[shardIndex] = 0;
                }
            }
            sShardDrawKept.owner = shardField;
            sShardDrawKept.logic = logic;
            for (shardIndex = 0; shardIndex < 4; shardIndex++) {
                sShardDrawKept.drawn[shardIndex] = 0;
                sShardDrawKept.alpha[shardIndex] = 0;
            }
        }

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
            case 1: {
                u8 curAlpha = (u8)(0x80 - (u8)shard->timer * 4);
                u8 shownAlpha = curAlpha;

                if (noting) {
                    sShardDrawKept.drawn[shardIndex] = 1;
                    sShardDrawKept.alpha[shardIndex] = curAlpha;
                    if (sShardDrawKept.prevDrawn[shardIndex] && x3_StepShown < 1.0f) {
                        shownAlpha = (u8)x3_StepShownBetween(sShardDrawKept.prevAlpha[shardIndex], curAlpha,
                                                             x3_StepShown);
                    }
                }
                x3_shardFieldDrawShard(&shard->position, &shard->rotation, &shard->offset, shownAlpha,
                                       (ShardFieldTilt *)shardField);
                if (shard->timer == 0) {
                    shard->state = 2;
                    shard->timer = (x3_xglSRand() & 0x1FF) + 64;
                }
                break;
            }
            case 2: {
                u8 shownAlpha = 0x80U;

                if (noting) {
                    sShardDrawKept.drawn[shardIndex] = 1;
                    sShardDrawKept.alpha[shardIndex] = 0x80U;
                    if (sShardDrawKept.prevDrawn[shardIndex] && x3_StepShown < 1.0f) {
                        shownAlpha =
                            (u8)x3_StepShownBetween(sShardDrawKept.prevAlpha[shardIndex], 0x80, x3_StepShown);
                    }
                }
                x3_shardFieldDrawShard(&shardField->shards[shardIndex].position,
                                       &shardField->shards[shardIndex].rotation,
                                       &shardField->shards[shardIndex].offset, shownAlpha,
                                       (ShardFieldTilt *)shardField);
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
            }
            case 3: {
                u8 curAlpha = (u8)(((u8)shard->timer * 4) & 0xFC);
                u8 shownAlpha = curAlpha;

                if (noting) {
                    sShardDrawKept.drawn[shardIndex] = 1;
                    sShardDrawKept.alpha[shardIndex] = curAlpha;
                    if (sShardDrawKept.prevDrawn[shardIndex] && x3_StepShown < 1.0f) {
                        shownAlpha = (u8)x3_StepShownBetween(sShardDrawKept.prevAlpha[shardIndex], curAlpha,
                                                             x3_StepShown);
                    }
                }
                x3_shardFieldDrawShard(&shard->position, &shard->rotation, &shard->offset, shownAlpha,
                                       (ShardFieldTilt *)shardField);
                if (shard->timer == 0) {
                    shard->state = 0;
                    shard->timer = (x3_xglSRand() & 0x7F) + 128;
                }
                break;
            }
            }
            shardIndex += 1;
        } while (shardIndex < 4);
    }

    x3_fontQueueSpriteBlack();
}

f32 x3_gQuadTexOffsetT = 0.0f;

const Vector4 x3_gShardSeedX = {-1.0f, 1.0f, -1.0f, 1.0f};
const Vector4 x3_gShardSeedY = {-1.0f, -1.0f, 1.0f, 1.0f};
const unsigned char x3_gShardFieldTitleText[16] = {21, 2, 1, 8, 18, 5, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0};
