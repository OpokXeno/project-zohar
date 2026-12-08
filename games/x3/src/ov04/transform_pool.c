/*
 * OV04 original TU 7: 0x00a974e0..0x00a98450 (8 functions)
 */
#include "common.h"
#include "ov04/transform_pool.h"
#include "ov04/board.h"
#include "ov04/main_calls.h"
#include <string.h>
#include "main/xgl_render.h"
#include "main/fontQueue.h"
#include "ov04/placed_record.h"
#include "ov04/hud.h"
#include "ov04/get.h"
#include "ov04/libc.h"
#include "ov04/minigame_main.h"
#include "ov04/text_util.h"
#include "main/pxy_packet_state.h"
#include "main/xgl_thread.h"
#include "x3_frame.h"
#include "zohar/zr.h"
#include "zohar/zstep.h"

#include "main/xenoActor.h"
extern char x3_gRankTextPrefix[];
extern char x3_gRankTextSuffix[];
extern char x3_gBoardTextPrefix[];
extern char x3_gBoardTextSuffix[];

/* Text table entries of the templates that stageTextTemplatesInit builds. */
#define TEXT_ENTRY_BEST_TIMES 0x376
#define TEXT_ENTRY_BEST_SCORES 0x377
#define TEXT_ENTRY_BOARD_STATUS 0x378
#define TEXT_ENTRY_BOARD_CURSOR 0x379

/* Digit fields of the template texts: the 5 best times with 3 fields each, 5 best scores, 6 board status fields and
 * 3 board cursor fields (the sizes of the arrays declared in the header). */

/* The placed records of gPlacedRecordTable that placedRecordsDraw steps and draws. */
/* Frames a placed record fades out after its lifetime ends (placed_record.h fadeFrames). */
/* Lifetime in frames of a particle (transformParticleSpawn). */

/* Fills the text templates of the best times, best scores, board status and board cursor (prefix, the entry text and
 * suffix) and the offsets of their digit fields. */
void x3_stageTextTemplatesInit(void) {
    char *timeText = TEXT_ENTRY(TEXT_ENTRY_BEST_TIMES);
    char *scoreText = TEXT_ENTRY(TEXT_ENTRY_BEST_SCORES);
    char *statusText = TEXT_ENTRY(TEXT_ENTRY_BOARD_STATUS);
    char *cursorText = TEXT_ENTRY(TEXT_ENTRY_BOARD_CURSOR);
    s16 i = 0;

    x3_gBestTimesText[0] = 0;
    strcat(x3_gBestTimesText, x3_gRankTextPrefix);
    strcat(x3_gBestTimesText, timeText);
    strcat(x3_gBestTimesText, x3_gRankTextSuffix);
    x3_gBestScoresText[0] = 0;
    strcat(x3_gBestScoresText, x3_gRankTextPrefix);
    strcat(x3_gBestScoresText, scoreText);
    strcat(x3_gBestScoresText, x3_gRankTextSuffix);
    x3_gBoardStatusText[0] = 0;
    strcat(x3_gBoardStatusText, x3_gBoardTextPrefix);
    strcat(x3_gBoardStatusText, statusText);
    strcat(x3_gBoardStatusText, x3_gBoardTextSuffix);
    x3_gBoardCursorText[0] = 0;
    strcat(x3_gBoardCursorText, x3_gBoardTextPrefix);
    strcat(x3_gBoardCursorText, cursorText);
    strcat(x3_gBoardCursorText, x3_gBoardTextSuffix);
    x3_gBestTimesDigitOffsets[0][0] = x3_textFindString(timeText, "h1");
    x3_gBestTimesDigitOffsets[0][1] = x3_textFindString(timeText, "m1");
    x3_gBestTimesDigitOffsets[0][2] = x3_textFindString(timeText, "s1");
    x3_gBestTimesDigitOffsets[1][0] = x3_textFindString(timeText, "h2");
    x3_gBestTimesDigitOffsets[1][1] = x3_textFindString(timeText, "m2");
    x3_gBestTimesDigitOffsets[1][2] = x3_textFindString(timeText, "s2");
    x3_gBestTimesDigitOffsets[2][0] = x3_textFindString(timeText, "h3");
    x3_gBestTimesDigitOffsets[2][1] = x3_textFindString(timeText, "m3");
    x3_gBestTimesDigitOffsets[2][2] = x3_textFindString(timeText, "s3");
    x3_gBestTimesDigitOffsets[3][0] = x3_textFindString(timeText, "h4");
    x3_gBestTimesDigitOffsets[3][1] = x3_textFindString(timeText, "m4");
    x3_gBestTimesDigitOffsets[3][2] = x3_textFindString(timeText, "s4");
    x3_gBestTimesDigitOffsets[4][0] = x3_textFindString(timeText, "h5");
    x3_gBestTimesDigitOffsets[4][1] = x3_textFindString(timeText, "m5");
    x3_gBestTimesDigitOffsets[4][2] = x3_textFindString(timeText, "s5");
    for (i = 0; i < BEST_TIMES_DIGIT_COUNT; i++) {
        x3_gBestTimesDigitOffsets[i / 3][i % 3] += strlen(x3_gRankTextPrefix);
    }
    x3_gBestScoresDigitOffsets[0] = x3_textFindString(scoreText, "num1");
    x3_gBestScoresDigitOffsets[1] = x3_textFindString(scoreText, "num2");
    x3_gBestScoresDigitOffsets[2] = x3_textFindString(scoreText, "num3");
    x3_gBestScoresDigitOffsets[3] = x3_textFindString(scoreText, "num4");
    x3_gBestScoresDigitOffsets[4] = x3_textFindString(scoreText, "num5");
    for (i = 0; i < BEST_SCORES_DIGIT_COUNT; i++) {
        x3_gBestScoresDigitOffsets[i] += strlen(x3_gRankTextPrefix);
    }
    x3_gBoardStatusDigitOffsets[0] = x3_textFindString(statusText, "#l");
    x3_gBoardStatusDigitOffsets[1] = x3_textFindString(statusText, "#n");
    x3_gBoardStatusDigitOffsets[2] = x3_textFindString(statusText, "#bl");
    x3_gBoardStatusDigitOffsets[3] = x3_textFindString(statusText, "#g");
    x3_gBoardStatusDigitOffsets[4] = x3_textFindString(statusText, "$");
    x3_gBoardStatusDigitOffsets[5] = x3_textFindString(statusText, "#m");
    for (i = 0; i < BOARD_STATUS_DIGIT_COUNT; i++) {
        x3_gBoardStatusDigitOffsets[i] += strlen(x3_gBoardTextPrefix);
    }
    x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[0]] = x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[0] + 1] =
        x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[1]] = x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[1] + 1] =
            x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[2]] =
                x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[2] + 1] =
                    x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[2] + 2] =
                        x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[3]] =
                            x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[3] + 1] =
                                x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[4]] =
                                    x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[5]] =
                                        x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[5] + 1] = '0';
    x3_gBoardCursorDigitOffsets[0] = x3_textFindString(cursorText, "xx");
    x3_gBoardCursorDigitOffsets[1] = x3_textFindString(cursorText, "yy");
    x3_gBoardCursorDigitOffsets[2] = x3_textFindString(cursorText, "zz");
    for (i = 0; i < BOARD_CURSOR_DIGIT_COUNT; i++) {
        x3_gBoardCursorDigitOffsets[i] += strlen(x3_gBoardTextPrefix);
    }
    x3_gBoardCursorText[x3_gBoardCursorDigitOffsets[0]] = x3_gBoardCursorText[x3_gBoardCursorDigitOffsets[0] + 1] =
        x3_gBoardCursorText[x3_gBoardCursorDigitOffsets[1]] = x3_gBoardCursorText[x3_gBoardCursorDigitOffsets[1] + 1] =
            x3_gBoardCursorText[x3_gBoardCursorDigitOffsets[2]] =
                x3_gBoardCursorText[x3_gBoardCursorDigitOffsets[2] + 1] = '0';
}

/* Starts body motion motionIndex on the actor in slot actorIndex: blend length 5, a local blend requested, the motion
 * set only when it differs from the running one, and the body play speed set to playSpeed. */
void x3_actorTableStartBodyMotion(s16 actorIndex, s16 motionIndex, f32 playSpeed) {
    MovingActorSlot *actorSlot;
    f32 stateSpeed;
    s16 requestedMotion;
    struct XenoActor *actor;

    requestedMotion = motionIndex;
    actorSlot = &x3_gMovingActorSlots.slots[actorIndex];
    stateSpeed = playSpeed;
    actor = actorSlot->model;
    x3_XenoActorSetBlendFrames(actor, 5.0f);
    x3_XenoActorRequestLocalBlend(actor);
    x3_XenoActorCheckMode(actor, requestedMotion);
    actor->stateSpeed = stateSpeed;
}

void x3_XenoActorSetFaceBlendFrames(struct XenoActor *actor, float playSpeed);
void x3_XenoActorRequestLocalBlendB(struct XenoActor *actor);
void x3_XenoActorSetFaceMode(struct XenoActor *actor, int faceEntry);

/* Starts face entry faceEntry on the actor in slot actorIndex: blend length 5 for the second (face) channel and a
 * local blend requested. */
void x3_actorTableStartFaceEntry(s16 actorIndex, s16 faceEntry) {
    MovingActorSlot *actorSlot;
    struct XenoActor *actor;

    actorSlot = x3_gMovingActorSlots.slots + actorIndex;
    actor = actorSlot->model;
    x3_XenoActorSetFaceBlendFrames(actor, 5.0f);
    x3_XenoActorRequestLocalBlendB(actor);
    x3_XenoActorSetFaceMode(actor, faceEntry);
}

/* Returns the actor in slot actorIndex to body motion 0 with blend length 4 and play speed 1 (no caller). */
void x3_actorTableResetBodyMotion(s16 actorIndex) {
    MovingActorSlot *actorSlot;
    struct XenoActor *actor;

    actorSlot = &x3_gMovingActorSlots.slots[actorIndex];
    actor = actorSlot->model;
    x3_XenoActorCheckMode(actor, 0);
    x3_XenoActorSetBlendFrames(actor, 4.0f);
    actor->stateSpeed = 1.0f;
}

/* Resets all 277 transform slots: hidden (kind -1), at the origin, unrotated, unit scale, at rest, opaque, unit matrix.
 */
void x3_transformPoolInit(void) {
    s32 i;
    TransformSlot *transform;

    for (i = 0; i < TRANSFORM_POOL_COUNT; i++) {
        transform = &x3_gTransformPool->slots[i];
        transform->kind = -1;
        transform->flags = 0;
        transform->lifetime = -1;
        transform->phase = 0;
        transform->position.vector.x = transform->position.vector.y = transform->position.vector.z = 0.0f;
        transform->position.vector.w = 1.0f;
        transform->rotation.vector.x = transform->rotation.vector.y = transform->rotation.vector.z = 0.0f;
        transform->rotation.vector.w = 1.0f;
        transform->scale.vector.x = transform->scale.vector.y = transform->scale.vector.z = 1.0f;
        transform->scale.vector.w = 1.0f;
        transform->velocity.x = transform->velocity.y = transform->velocity.z = 0.0f;
        transform->velocity.w = 1.0f;
        transform->opacity = 1.0f;
        x3_xglMatrixStackUnit();
        x3_xglMatrixStackSave(transform->matrix);
    }
}

/* Sets up transform slot transformIndex: its kind, an optional position, no rotation, a uniform scale, at rest, a
 * random phase 0..59 and the unit matrix saved. */
void x3_transformSlotSetup(s16 transformIndex, s16 transformKind, const Vector4 *position, f32 scale) {
    TransformSlot *transform = &x3_gTransformPool->slots[transformIndex];

    transform->kind = transformKind;
    transform->flags = 0;
    if (position != 0) {
        transform->position.vector = *position;
    }
    transform->rotation.vector.x = transform->rotation.vector.y = transform->rotation.vector.z = 0.0f;
    transform->rotation.vector.w = 1.0f;
    transform->scale.vector.x = transform->scale.vector.y = transform->scale.vector.z = scale;
    transform->scale.vector.w = 1.0f;
    transform->velocity.x = transform->velocity.y = transform->velocity.z = 0.0f;
    transform->velocity.w = 1.0f;
    transform->phase = x3_Get_Rnd(0, 59);
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackSave(transform->matrix);
}

/* Spawns a falling, shrinking particle of kind in the first free slot from PARTICLE_FIRST_SLOT, with velocity x, y, z
 * and a lifetime of 30 frames. Does nothing when the pool is full. */
void x3_transformParticleSpawn(s16 transformKind, Vector4 *position, f32 x, f32 y, f32 z, f32 scale) {
    s32 i;
    TransformSlot *transform;

    for (i = PARTICLE_FIRST_SLOT; i < TRANSFORM_POOL_COUNT; i++) {
        if ((&x3_gTransformPool->slots[i])->kind == -1) {
            break;
        }
    }
    if (i == TRANSFORM_POOL_COUNT) {
        return;
    }
    transform = &x3_gTransformPool->slots[i];
    transform->kind = transformKind;
    transform->flags = TRANSFORM_FLAG_FALLING | TRANSFORM_FLAG_SHRINKING;
    if (position != 0) {
        transform->position.vector = *position;
    }
    transform->rotation.vector.x = transform->rotation.vector.y = transform->rotation.vector.z = 0.0f;
    transform->rotation.vector.w = 1.0f;
    transform->scale.vector.x = transform->scale.vector.y = transform->scale.vector.z = scale;
    transform->scale.vector.w = 1.0f;
    transform->velocity.x = x;
    transform->velocity.y = y;
    transform->velocity.z = z;
    transform->velocity.w = 1.0f;
    transform->lifetime = TRANSFORM_PARTICLE_LIFETIME;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackSave(transform->matrix);
}

typedef struct RecordSprite {
    unsigned short x;
    unsigned short y;
    unsigned short u;
    unsigned short v;
    unsigned short width;
    unsigned short height;
    unsigned short clut;
    unsigned short z;
} RecordSprite;

/* The font atlas of the font queue: a sheet of 8-bit pixels, 16 buffer widths of 64 pixels wide, at the font base
   block (x3_gRenderStateBlock.texture_base << 5). A record's clut is the offset of its palette from the texture base.
 */
#define FONT_ATLAS_BUFFER_WIDTH 16
#define FONT_ATLAS_PIXEL_FORMAT 0x13

extern s32 x3_gFontStateMask;
int x3_fontColorModulateRgba(int mask);

/* Converts a pixel X to GS 12.4 fixed point and adds the constant offset 0x7000. */
static inline int gsPrimitiveX(f32 pixelX) {
    return (int)(pixelX * 16.0f) + 0x7000;
}

/* Converts a pixel Y to GS 12.4 fixed point and adds the constant offset 0x7200. */
static inline int gsPrimitiveY(f32 pixelY) {
    return (int)(pixelY * 16.0f) + 0x7200;
}

/* Converts a texel coordinate to GS 12.4 fixed point. */
static inline int gsTexel(int texel) {
    texel <<= 4;
    return texel;
}

/* PORT: per-slot logic-frame snapshot of placed records so flying letters, HUD counters and fades
 * interpolate smoothly on draw runs without mutating record state or re-running fades/wave updates. */
typedef struct PlacedRecordSnap {
    s16 kind;
    unsigned char valid;
    int depth;
    f32 fromX;
    f32 toX;
    f32 fromY;
    f32 toY;
    f32 fromScale;
    f32 toScale;
    f32 fromAlpha;
    f32 toAlpha;
    f32 fromColor[4];
    f32 toColor[4];
} PlacedRecordSnap;

static PlacedRecordSnap sPlacedSnap[PLACED_RECORD_COUNT];
static uint64_t sPlacedSnapLogic = ~(uint64_t)0;

void x3_placedRecordSnapInvalidate(s32 index) {
    if (index >= 0 && index < PLACED_RECORD_COUNT) {
        sPlacedSnap[index].valid = 0;
    }
}

void x3_placedRecordSnapInvalidateRange(s32 first, s32 last) {
    s32 i;

    if (first < 0) {
        first = 0;
    }
    if (last >= PLACED_RECORD_COUNT) {
        last = PLACED_RECORD_COUNT - 1;
    }
    for (i = first; i <= last; i++) {
        sPlacedSnap[i].valid = 0;
    }
}

void x3_placedRecordSnapResetAll(void) {
    s32 i;

    sPlacedSnapLogic = ~(uint64_t)0;
    for (i = 0; i < PLACED_RECORD_COUNT; i++) {
        sPlacedSnap[i].kind = -1;
        sPlacedSnap[i].valid = 0;
    }
}

static void placedRecordEmitSprite(s32 index, s16 kind, int depth, f32 x, f32 y, f32 scale, s32 alpha,
                                   const f32 color[4]) {
    RecordSprite sprite;
    ZrState state;
    X2DrawVertex corners[2];
    u32 spriteRgba;
    unsigned int fontBase;
    int atlasWidth;
    int atlasHeight;
    s32 spriteColor;
    f32 spriteWidth;
    f32 spriteHeight;
    const RecordImage *image = x3_gRecordImages + kind;

    if (alpha < 0) {
        alpha = 0;
    } else if (alpha > 255) {
        alpha = 255;
    }
    /* Preserve sub-pixel precision in 12.4 GS coordinates when interpolating above 30 fps. */
    sprite.x = (unsigned short)(gsPrimitiveX(x - image->width * scale * 0.5f) - 8);
    sprite.y = (unsigned short)(gsPrimitiveY(y - image->height * scale * 0.5f) - 8);
    sprite.u = gsTexel(image->u);
    sprite.v = gsTexel(image->v);
    sprite.width = gsTexel(image->width);
    sprite.height = gsTexel(image->height);
    sprite.clut = image->clut;
    sprite.z = depth;
    spriteColor = (s32)color[0] + ((s32)color[1] << 8) + ((s32)color[2] << 16) + ((s32)color[3] << 24);
    x3_xglFontSetAlphaScale((u8)alpha);
    x3_gFontStateMask = spriteColor;
    spriteRgba = (u32)x3_fontColorModulateRgba(spriteColor);
    x3_xglFontSetDepthIndex(-1);
    x3_xglFontSetColorScale(0x80);
    spriteWidth = sprite.width * scale;
    spriteHeight = sprite.height * scale;
    x3_draw_state(&state);
    if ((index >= 102 && index <= 104) || (index >= 107 && index <= 116)) {
        state.anchor = ZR_ANCHOR_LEFT;
    } else if (index == 106 || (index >= 117 && index <= 125)) {
        state.anchor = ZR_ANCHOR_RIGHT;
    } else {
        state.anchor = ZR_ANCHOR_CENTRE;
    }
    x3_draw_test(&state, 0, 0, 0, 0, 0, 0, 1, 1);
    x3_draw_depth_write(&state, 0);
    x3_draw_blend(&state, 0, 1, 0, 1, 0x80);
    x3_draw_filter(&state, 1);
    fontBase = (unsigned int)x3_gRenderStateBlock.texture_base << 5;
    if (x3_draw_texture(&state, fontBase, FONT_ATLAS_BUFFER_WIDTH, FONT_ATLAS_PIXEL_FORMAT,
                        (x3_gRenderStateBlock.texture_base << 5) + sprite.clut, 1, 0, &atlasWidth, &atlasHeight)) {
        state.clamp_u = 1;
        state.clamp_v = 1;
        memset(corners, 0, sizeof(corners));
        corners[0].x = X3_DRAW_X(sprite.x);
        corners[0].y = X3_DRAW_Y(sprite.y);
        corners[0].z = (u32)x3_xglFontGetDepthIndex() & 0xFFFFFF;
        corners[0].rgba = spriteRgba;
        corners[0].u = sprite.u;
        corners[0].v = sprite.v;
        corners[1].x = X3_DRAW_X((int)(sprite.x + spriteWidth));
        corners[1].y = X3_DRAW_Y((int)(sprite.y + spriteHeight));
        corners[1].z = corners[0].z;
        corners[1].rgba = spriteRgba;
        corners[1].u = sprite.u + sprite.width;
        corners[1].v = sprite.v + sprite.height;
        x3_draw_primitives(&state, X3_DRAW_SPRITES, corners, 2, atlasWidth, atlasHeight);
    }
}

/* Steps and draws the placed records: each one is a sprite of the font texture, queued as GS packets. */
void x3_placedRecordsDraw(void) {
    const int stepping = zstep_active();
    const uint64_t picLogic = x3_xglStepPictureLogicFrame();
    const int follows = sPlacedSnapLogic != ~(uint64_t)0 && sPlacedSnapLogic + 1 == picLogic;
    const int interp = stepping && x3_StepShown < 1.0f;
    const f32 r = interp ? x3_StepShown : 1.0f;
    s32 i;
    PlacedRecord *placedRecord;

    if (x3_StepDrawRun) {
        x3_frame_keep_replay(X3_KEEP_RENDER_HOOKS + FINAL_PACKET_CALLBACK_PLACED_RECORDS);
        x3_xglFontQueueTextureBind(x3_gLoadedResources[1]);
        if (sPlacedSnapLogic != picLogic) {
            return;
        }
        for (i = 0; i < PLACED_RECORD_COUNT; i++) {
            const PlacedRecordSnap *snap = &sPlacedSnap[i];
            f32 drawColor[4];
            f32 drawX;
            f32 drawY;
            f32 drawScale;
            s32 drawAlpha;

            if (snap->kind == -1) {
                continue;
            }
            if (interp) {
                drawX = snap->fromX + (snap->toX - snap->fromX) * r;
                drawY = snap->fromY + (snap->toY - snap->fromY) * r;
                drawScale = snap->fromScale + (snap->toScale - snap->fromScale) * r;
                drawAlpha = (s32)(snap->fromAlpha + (snap->toAlpha - snap->fromAlpha) * r + 0.5f);
                drawColor[0] = snap->fromColor[0] + (snap->toColor[0] - snap->fromColor[0]) * r;
                drawColor[1] = snap->fromColor[1] + (snap->toColor[1] - snap->fromColor[1]) * r;
                drawColor[2] = snap->fromColor[2] + (snap->toColor[2] - snap->fromColor[2]) * r;
                drawColor[3] = snap->fromColor[3] + (snap->toColor[3] - snap->fromColor[3]) * r;
            } else {
                drawX = snap->toX;
                drawY = snap->toY;
                drawScale = snap->toScale;
                drawAlpha = (s32)snap->toAlpha;
                drawColor[0] = snap->toColor[0];
                drawColor[1] = snap->toColor[1];
                drawColor[2] = snap->toColor[2];
                drawColor[3] = snap->toColor[3];
            }
            placedRecordEmitSprite(i, snap->kind, snap->depth, drawX, drawY, drawScale, drawAlpha, drawColor);
        }
        return;
    }

    if (stepping) {
        x3_frame_keep_begin();
        x3_gsLetterboxFadeDraw();
        x3_gsMenuDimFadeDraw();
        x3_frame_keep_end(X3_KEEP_RENDER_HOOKS + FINAL_PACKET_CALLBACK_PLACED_RECORDS);
    } else {
        x3_gsLetterboxFadeDraw();
        x3_gsMenuDimFadeDraw();
    }
    x3_xglRenderClearFrame();
    x3_backgroundNetUpdate();
    x3_xglFontQueueTextureBind(x3_gLoadedResources[1]);
    for (i = 0; i < PLACED_RECORD_COUNT; i++) {
        PlacedRecordSnap *snap = &sPlacedSnap[i];
        f32 fromX;
        f32 fromY;
        f32 fromScale;
        f32 fromAlpha;
        f32 fromColor[4];
        f32 drawColor[4];
        f32 drawX;
        f32 drawY;
        f32 drawScale;
        s32 drawAlpha;

        placedRecord = &x3_gPlacedRecordTable[i];
        if (placedRecord->kind == -1) {
            snap->kind = -1;
            snap->valid = 0;
            continue;
        }
        /* PORT: keep continuity from the previous logic frame's drawn end-state so direct
         * per-frame overwrites (e.g., the jumping title 'O', pulse pops and colour flashes)
         * interpolate smoothly without 30 Hz sawtooth jitter; freshly created/cleared slots
         * have snap->valid cleared and start from their pre-approach state. */
        if (follows && snap->valid) {
            fromX = snap->toX;
            fromY = snap->toY;
            fromScale = snap->toScale;
            fromAlpha = snap->toAlpha;
            fromColor[0] = snap->toColor[0];
            fromColor[1] = snap->toColor[1];
            fromColor[2] = snap->toColor[2];
            fromColor[3] = snap->toColor[3];
        } else {
            fromX = placedRecord->currentX;
            fromY = placedRecord->currentY;
            fromScale = placedRecord->pulseScale;
            fromAlpha = (f32)placedRecord->alpha;
            fromColor[0] = placedRecord->color.vector.x;
            fromColor[1] = placedRecord->color.vector.y;
            fromColor[2] = placedRecord->color.vector.z;
            fromColor[3] = placedRecord->color.vector.w;
        }

        placedRecord->currentX = x3_floatApproach(placedRecord->currentX, placedRecord->targetX, placedRecord->speedX);
        placedRecord->currentY = x3_floatApproach(placedRecord->currentY, placedRecord->targetY, placedRecord->speedY);
        placedRecord->pulseScale =
            x3_floatApproach(placedRecord->pulseScale, placedRecord->targetPulseScale, placedRecord->pulseScaleSpeed);
        placedRecord->color.vector.x = x3_floatApproach(
            placedRecord->color.vector.x, placedRecord->targetColor.vector.x, placedRecord->colorSpeed.vector.x);
        placedRecord->color.vector.y = x3_floatApproach(
            placedRecord->color.vector.y, placedRecord->targetColor.vector.y, placedRecord->colorSpeed.vector.y);
        placedRecord->color.vector.z = x3_floatApproach(
            placedRecord->color.vector.z, placedRecord->targetColor.vector.z, placedRecord->colorSpeed.vector.z);
        placedRecord->color.vector.w = x3_floatApproach(
            placedRecord->color.vector.w, placedRecord->targetColor.vector.w, placedRecord->colorSpeed.vector.w);
        if (placedRecord->lifetime >= 0) {
            if (placedRecord->lifetime-- <= 0) {
                placedRecord->fadeFrames = PLACED_RECORD_FADE_FRAMES;
            }
        }
        if (placedRecord->fadeFrames == -1) {
            placedRecord->alpha =
                (int)(x3_floatApproach(placedRecord->alpha, placedRecord->targetAlpha, placedRecord->alphaSpeed));
        } else {
            placedRecord->alpha = (int)(x3_floatApproach(placedRecord->alpha, 0.0f, 4.0f));
        }

        snap->kind = placedRecord->kind;
        snap->valid = 1;
        snap->depth = placedRecord->depth;
        snap->fromX = fromX;
        snap->toX = placedRecord->currentX;
        snap->fromY = fromY;
        snap->toY = placedRecord->currentY;
        snap->fromScale = fromScale;
        snap->toScale = placedRecord->pulseScale;
        snap->fromAlpha = fromAlpha;
        snap->toAlpha = (f32)placedRecord->alpha;
        snap->fromColor[0] = fromColor[0];
        snap->fromColor[1] = fromColor[1];
        snap->fromColor[2] = fromColor[2];
        snap->fromColor[3] = fromColor[3];
        snap->toColor[0] = placedRecord->color.vector.x;
        snap->toColor[1] = placedRecord->color.vector.y;
        snap->toColor[2] = placedRecord->color.vector.z;
        snap->toColor[3] = placedRecord->color.vector.w;

        if (interp) {
            drawX = snap->fromX + (snap->toX - snap->fromX) * r;
            drawY = snap->fromY + (snap->toY - snap->fromY) * r;
            drawScale = snap->fromScale + (snap->toScale - snap->fromScale) * r;
            drawAlpha = (s32)(snap->fromAlpha + (snap->toAlpha - snap->fromAlpha) * r + 0.5f);
            drawColor[0] = snap->fromColor[0] + (snap->toColor[0] - snap->fromColor[0]) * r;
            drawColor[1] = snap->fromColor[1] + (snap->toColor[1] - snap->fromColor[1]) * r;
            drawColor[2] = snap->fromColor[2] + (snap->toColor[2] - snap->fromColor[2]) * r;
            drawColor[3] = snap->fromColor[3] + (snap->toColor[3] - snap->fromColor[3]) * r;
        } else {
            drawX = snap->toX;
            drawY = snap->toY;
            drawScale = snap->toScale;
            drawAlpha = (s32)snap->toAlpha;
            drawColor[0] = snap->toColor[0];
            drawColor[1] = snap->toColor[1];
            drawColor[2] = snap->toColor[2];
            drawColor[3] = snap->toColor[3];
        }
        placedRecordEmitSprite(i, snap->kind, snap->depth, drawX, drawY, drawScale, drawAlpha, drawColor);
        if (placedRecord->fadeFrames != -1) {
            if (placedRecord->fadeFrames-- <= 1) {
                placedRecord->kind = -1;
                snap->valid = 0;
            }
        }
    }
    sPlacedSnapLogic = picLogic;
}

/* OV04 data of this TU, in address order. */
s16 x3_gBestTimesDigitOffsets[5][3] = {0};
s16 x3_gBestScoresDigitOffsets[5] = {0};
s16 x3_gBoardStatusDigitOffsets[6] = {0};
s16 x3_gBoardCursorDigitOffsets[3] = {0};
char x3_gStageMenuTexts[10][32] = {0};
s16 x3_gTitleInputCharacters[8] = {0};
s16 x3_gBackgroundColorPresets[10][3] = {
    {0, 0, 128}, {48, 128, 48},  {128, 32, 32}, {128, 128, 128}, {0, 128, 128},
    {0, 128, 0}, {128, 64, 128}, {0, 128, 128}, {0, 64, 128},    {96, 96, 96},
};

/* gBackgroundLightTable: the seven BackgroundLights (three DirectionalLight) records read by lights.c. */
typedef struct DirectionalLight {
    f32 directionX;
    f32 directionY;
    f32 directionZ;
    f32 colorR;
    f32 colorG;
    f32 colorB;
} DirectionalLight;
typedef struct BackgroundLights {
    DirectionalLight lights[3];
} BackgroundLights;
BackgroundLights x3_gBackgroundLightTable[7] = {
    {{{0.0f, 0.20000000298023224f, 0.0f, 1.0f, 1.0f, 1.0f},
      {0.0f, -0.5f, 1.0f, 0.0f, 1.0f, 1.0f},
      {1.0f, -0.5f, 0.0f, 0.25f, 0.25f, 1.0f}}},
    {{{1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f},
      {0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f},
      {0.0f, -1.0f, 0.0f, 0.5f, 0.5f, 0.5f}}},
    {{{0.5f, 1.0f, 0.5f, 1.0f, 1.0f, 1.0f},
      {0.0f, 0.0f, 0.0f, 0.75f, 0.75f, 0.75f},
      {0.0f, -0.5f, 0.0f, 0.5f, 0.5f, 0.5f}}},
    {{{0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f},
      {0.0f, -1.0f, 0.0f, 1.0f, 0.0f, 0.0f},
      {0.0f, -1.0f, 0.0f, 1.0f, 0.0f, 0.0f}}},
    {{{1.0f, 5.0f, 1.0f, 0.6000000238418579f, 0.6000000238418579f, 1.0f},
      {-1.0f, 5.0f, -1.0f, 0.6000000238418579f, 1.0f, 0.6000000238418579f},
      {0.0f, 0.0f, 0.0f, 0.5f, 0.5f, 0.5f}}},
    {{{0.0f, -1.0f, 0.0f, 1.0f, 1.0f, 1.0f},
      {-1.0f, -0.5f, 1.0f, 0.20000000298023224f, 0.20000000298023224f, 1.0f},
      {1.0f, -0.5f, -1.0f, 1.0f, 1.0f, 1.0f}}},
    {{{0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f},
      {1.0f, 0.4000000059604645f, 1.0f, 0.5f, 1.0f, 0.5f},
      {-1.0f, -0.20000000298023224f, -1.0f, 0.5f, 1.0f, 0.5f}}},
};

RecordImage x3_gRecordImages[79] = {
    {0, 0, 76, 48, 776},     {125, 48, 58, 42, 776},  {77, 0, 70, 48, 776},    {0, 48, 60, 42, 776},
    {0, 48, 60, 42, 776},    {61, 48, 63, 42, 776},   {148, 0, 16, 48, 776},   {165, 0, 52, 48, 776},
    {0, 210, 256, 10, 808},  {0, 98, 95, 96, 796},    {256, 0, 32, 32, 840},   {288, 0, 32, 32, 840},
    {320, 0, 32, 32, 840},   {352, 0, 32, 32, 840},   {384, 0, 32, 32, 840},   {416, 0, 32, 32, 840},
    {448, 0, 32, 32, 840},   {480, 0, 32, 32, 840},   {256, 32, 32, 32, 840},  {288, 32, 32, 32, 840},
    {320, 32, 32, 32, 840},  {352, 32, 32, 32, 840},  {384, 32, 32, 32, 840},  {416, 32, 32, 32, 840},
    {448, 32, 32, 32, 840},  {480, 32, 32, 32, 840},  {256, 64, 32, 32, 840},  {288, 64, 32, 32, 840},
    {320, 64, 32, 32, 840},  {352, 64, 32, 32, 840},  {384, 64, 32, 32, 840},  {416, 64, 32, 32, 840},
    {448, 64, 32, 32, 840},  {480, 64, 32, 32, 840},  {256, 96, 32, 32, 840},  {288, 96, 32, 32, 840},
    {352, 128, 32, 32, 840}, {320, 96, 32, 32, 840},  {352, 96, 32, 32, 840},  {384, 96, 32, 32, 840},
    {416, 96, 32, 32, 840},  {448, 96, 32, 32, 840},  {480, 96, 32, 32, 840},  {256, 128, 32, 32, 840},
    {288, 128, 32, 32, 840}, {320, 128, 32, 32, 840}, {384, 128, 32, 32, 840}, {384, 160, 32, 32, 840},
    {416, 160, 32, 32, 840}, {448, 160, 32, 32, 840}, {480, 128, 32, 32, 840}, {256, 160, 32, 32, 840},
    {288, 160, 32, 32, 840}, {320, 160, 32, 32, 840}, {480, 160, 32, 32, 840}, {0, 194, 14, 16, 780},
    {14, 194, 14, 16, 780},  {28, 194, 14, 16, 780},  {42, 194, 14, 16, 780},  {56, 194, 14, 16, 780},
    {70, 194, 14, 16, 780},  {84, 194, 14, 16, 780},  {98, 194, 14, 16, 780},  {112, 194, 14, 16, 780},
    {126, 194, 14, 16, 780}, {140, 194, 14, 16, 780}, {154, 194, 14, 16, 780}, {256, 192, 26, 26, 844},
    {282, 192, 26, 26, 844}, {334, 192, 26, 26, 844}, {360, 192, 26, 26, 844}, {386, 192, 26, 26, 844},
    {411, 192, 26, 26, 844}, {308, 192, 26, 26, 844}, {436, 192, 52, 26, 844}, {96, 98, 37, 36, 812},
    {167, 98, 32, 31, 812},  {134, 98, 32, 31, 812},  {0, 0, 256, 187, 776},
};
