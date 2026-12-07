/*
 * OV04 original TU 9: 0x00a9a2a0..0x00a9a640 (3 functions)
 */
#include "common.h"
#include "main/sound_driver.h"

#include "ov04/board.h"
#include "ov04/edge_buffer.h"
#include "ov04/voice.h"
#include "ov04/transform_pool.h"
#include "ov04/lights.h"
#include "ov04/backgroundModel.h"
#include "main/xgl_thread.h"
#include "zohar/zstep.h"

/* PORT: previous logic-frame background fade colour for smooth interpolation at 120+ fps. */
static Vector4 sFadeColorPrev = {1.0f, 1.0f, 1.0f, 1.0f};
static uint64_t sFadeColorLogic = ~(uint64_t)0;

/* The background fade lasts BACKGROUND_FADE_END frames; at BACKGROUND_FADE_MIDPOINT the next model replaces the old. */
#define BACKGROUND_FADE_MIDPOINT 30
#define BACKGROUND_FADE_END 60

/* The background model kinds: the segment table index of a model is kind - 45 and its sound id is kind - 44.
   The background is shown in transform slot 5. */
#define BACKGROUND_MODEL_SEGMENT_BASE 45
#define BACKGROUND_MODEL_SOUND_BASE 44
#define BACKGROUND_TRANSFORM_SLOT 5

/*
 * Advances the background fade by one frame. fadeFrame counts 0..59 (-1 = no fade): fadeColor goes from 1 to 0
 * over the first half, and back to 1 over the second. At the midpoint the next background model is placed in
 * transform slot 5 and its sound plays.
 */
void x3_backgroundFadeUpdate(void) {
    Vector4 spawnPosition;

    sFadeColorPrev = x3_gScreenModeControlStorage.fadeColor;
    if (x3_gScreenModeControlStorage.fadeFrame != -1) {
        spawnPosition.x = 9.5f;
        spawnPosition.y = 0.0f;
        spawnPosition.z = 9.5f;
        spawnPosition.w = 1.0f;
        if (x3_gScreenModeControlStorage.fadeFrame <= BACKGROUND_FADE_MIDPOINT) {
            x3_gScreenModeControlStorage.fadeColor.x = x3_gScreenModeControlStorage.fadeColor.y =
                x3_gScreenModeControlStorage.fadeColor.z = x3_gScreenModeControlStorage.fadeColor.w =
                    1.0f - x3_gScreenModeControlStorage.fadeFrame / 30.0f;
            if (x3_gScreenModeControlStorage.fadeFrame == BACKGROUND_FADE_MIDPOINT) {
                x3_transformSlotSetup(BACKGROUND_TRANSFORM_SLOT, x3_gScreenModeControlStorage.nextKind, &spawnPosition, 1.0f);
                x3_gScreenModeControlStorage.soundHandle =
                    x3_soundPlay(-1, 4, x3_gScreenModeControlStorage.nextKind - BACKGROUND_MODEL_SOUND_BASE);
            }
            x3_gScreenModeControlStorage.fadeFrame++;
        } else {
            x3_gScreenModeControlStorage.fadeColor.x = x3_gScreenModeControlStorage.fadeColor.y =
                x3_gScreenModeControlStorage.fadeColor.z = x3_gScreenModeControlStorage.fadeColor.w =
                    (x3_gScreenModeControlStorage.fadeFrame - BACKGROUND_FADE_MIDPOINT) / 30.0f;
            if (++x3_gScreenModeControlStorage.fadeFrame >= BACKGROUND_FADE_END) {
                x3_gScreenModeControlStorage.fadeFrame = -1;
            }
        }
    }
    sFadeColorLogic = x3_xglStepLogicFrame();
}

/* PORT: returns the background fade colour interpolated at r (0..1) within the current logic frame. */
void x3_backgroundFadeColorShown(Vector4 *out, f32 r) {
    const Vector4 *cur = &x3_gScreenModeControlStorage.fadeColor;

    if (!zstep_active() || r >= 1.0f || sFadeColorLogic != x3_xglStepLogicFrame()) {
        *out = *cur;
        return;
    }
    out->x = sFadeColorPrev.x + (cur->x - sFadeColorPrev.x) * r;
    out->y = sFadeColorPrev.y + (cur->y - sFadeColorPrev.y) * r;
    out->z = sFadeColorPrev.z + (cur->z - sFadeColorPrev.z) * r;
    out->w = sFadeColorPrev.w + (cur->w - sFadeColorPrev.w) * r;
}

/*
 * Starts a fade to the background model of kind (-1 for none). A sound still tied to the previous fade is released
 * (soundIdVoicesReset) and the segment points of the new kind load. Does nothing when transform slot 5 already has
 * kind.
 */
void x3_backgroundModelSet(short modelKind) {
    if (modelKind == x3_gTransformPool->slots[BACKGROUND_TRANSFORM_SLOT].kind) {
        return;
    }
    if (x3_gScreenModeControlStorage.soundHandle != -1) {
        x3_soundIdVoicesReset(x3_gScreenModeControlStorage.soundHandle);
    }
    x3_gScreenModeControlStorage.nextKind = modelKind;
    x3_gScreenModeControlStorage.fadeFrame = 0;
    if (modelKind != -1) {
        x3_backgroundLightsLoad(modelKind - BACKGROUND_MODEL_SEGMENT_BASE);
    }
}

/*
 * Resets the three light sets of gScreenModeControlStorage.edgeBuffers to defaults: no clear bits, unit w, white
 * colours and ambient 0.8. The colour slots at +0x70 also hold segment ends in edgeBuffers[2].
 */
void x3_edgeBuffersReset(void) {
    HakoxLightSet *edgeBuffer;
    s32 lightSetIndex;

    sFadeColorLogic = ~(uint64_t)0;

    edgeBuffer = 0;
    lightSetIndex = 0;
    do {
        switch (lightSetIndex) {
        case 0: edgeBuffer = &x3_gScreenModeControlStorage.lightSets[0]; break;

        case 2: edgeBuffer = &x3_gScreenModeControlStorage.lightSets[2]; break;

        case 1:
            /* kept: the switch and both branches of case 1 decide the branch layout. */
            if (edgeBuffer) {
                edgeBuffer = &x3_gScreenModeControlStorage.lightSets[1];
                break;
            } else {
                edgeBuffer = &x3_gScreenModeControlStorage.lightSets[1];
                break;
            }
        }

        lightSetIndex += 1;
        edgeBuffer->clearBits.directions[0].x = 0;
        edgeBuffer->clearBits.directions[0].y = 0;
        edgeBuffer->clearBits.directions[0].z = 0;
        edgeBuffer->light.directions[0][3] = 1.0f;
        edgeBuffer->clearBits.directions[1].x = 0;
        edgeBuffer->clearBits.directions[1].y = 0;
        edgeBuffer->clearBits.directions[1].z = 0;
        edgeBuffer->light.directions[1][3] = 1.0f;
        edgeBuffer->clearBits.directions[2].x = 0;
        edgeBuffer->clearBits.directions[2].y = 0;
        edgeBuffer->clearBits.directions[2].z = 0;
        edgeBuffer->light.directions[2][3] = 1.0f;
        edgeBuffer->clearBits.directions[3].x = 0;
        edgeBuffer->clearBits.directions[3].y = 0;
        edgeBuffer->clearBits.directions[3].z = 0;
        edgeBuffer->light.directions[3][3] = 1.0f;
        edgeBuffer->clearBits.directions[4].x = 0;
        edgeBuffer->clearBits.directions[4].y = 0;
        edgeBuffer->clearBits.directions[4].z = 0;
        edgeBuffer->light.directions[4][3] = 1.0f;
        edgeBuffer->clearBits.directions[5].x = 0;
        edgeBuffer->clearBits.directions[5].y = 0;
        edgeBuffer->clearBits.directions[5].z = 0;
        edgeBuffer->light.directions[5][3] = 1.0f;
        edgeBuffer->clearBits.viewDirection.x = 0;
        edgeBuffer->clearBits.viewDirection.y = 0;
        edgeBuffer->clearBits.viewDirection.z = 0;
        edgeBuffer->light.viewDirection.w = 1.0f;
        edgeBuffer->light.colors[0][0] = 1.0f;
        edgeBuffer->light.colors[0][1] = 1.0f;
        edgeBuffer->light.colors[0][2] = 1.0f;
        edgeBuffer->light.colors[0][3] = 1.0f;
        edgeBuffer->light.colors[1][0] = 1.0f;
        edgeBuffer->light.colors[1][1] = 1.0f;
        edgeBuffer->light.colors[1][2] = 1.0f;
        edgeBuffer->light.colors[1][3] = 1.0f;
        edgeBuffer->light.colors[2][0] = 1.0f;
        edgeBuffer->light.colors[2][1] = 1.0f;
        edgeBuffer->light.colors[2][2] = 1.0f;
        edgeBuffer->light.colors[2][3] = 1.0f;
        edgeBuffer->light.colors[3][0] = 1.0f;
        edgeBuffer->light.colors[3][1] = 1.0f;
        edgeBuffer->light.colors[3][2] = 1.0f;
        edgeBuffer->light.colors[3][3] = 1.0f;
        edgeBuffer->light.colors[4][0] = 1.0f;
        edgeBuffer->light.colors[4][1] = 1.0f;
        edgeBuffer->light.colors[4][2] = 1.0f;
        edgeBuffer->light.colors[4][3] = 1.0f;
        edgeBuffer->light.colors[5][0] = 1.0f;
        edgeBuffer->light.colors[5][1] = 1.0f;
        edgeBuffer->light.colors[5][2] = 1.0f;
        edgeBuffer->light.colors[5][3] = 1.0f;
        edgeBuffer->light.ambientColor.x = 0.8f;
        edgeBuffer->light.ambientColor.y = 0.8f;
        edgeBuffer->light.ambientColor.z = 0.8f;
        edgeBuffer->light.ambientColor.w = 1.0f;
        edgeBuffer->light.ambientColorLower.x = 1.0f;
        edgeBuffer->light.ambientColorLower.y = 1.0f;
        edgeBuffer->light.ambientColorLower.z = 1.0f;
        edgeBuffer->light.ambientColorLower.w = 1.0f;
        edgeBuffer->clearBits.shadows[0].x = 0;
        edgeBuffer->clearBits.shadows[0].y = 0;
        edgeBuffer->clearBits.shadows[0].z = 0;
        edgeBuffer->clearBits.shadows[0].w = 0;
        edgeBuffer->clearBits.shadows[1].x = 0;
        edgeBuffer->clearBits.shadows[1].y = 0;
        edgeBuffer->clearBits.shadows[1].z = 0;
        edgeBuffer->clearBits.shadows[1].w = 0;
        edgeBuffer->clearBits.shadows[2].x = 0;
        edgeBuffer->clearBits.shadows[2].y = 0;
        edgeBuffer->clearBits.shadows[2].z = 0;
        edgeBuffer->clearBits.shadows[2].w = 0;
        edgeBuffer->clearBits.pointPositions[0].x = 0;
        edgeBuffer->clearBits.pointPositions[0].y = 0;
        edgeBuffer->clearBits.pointPositions[0].z = 0;
        edgeBuffer->light.pointPositions[0][3] = 1.0f;
        edgeBuffer->clearBits.pointPositions[1].x = 0;
        edgeBuffer->clearBits.pointPositions[1].y = 0;
        edgeBuffer->clearBits.pointPositions[1].z = 0;
        edgeBuffer->light.pointPositions[1][3] = 1.0f;
        edgeBuffer->clearBits.pointPositions[2].x = 0;
        edgeBuffer->clearBits.pointPositions[2].y = 0;
        edgeBuffer->clearBits.pointPositions[2].z = 0;
        edgeBuffer->light.pointPositions[2][3] = 1.0f;
        edgeBuffer->clearBits.pointColors[0].x = 0;
        edgeBuffer->clearBits.pointColors[0].y = 0;
        edgeBuffer->clearBits.pointColors[0].z = 0;
        edgeBuffer->light.pointColors[0][3] = 1.0f;
        edgeBuffer->clearBits.pointColors[1].x = 0;
        edgeBuffer->clearBits.pointColors[1].y = 0;
        edgeBuffer->clearBits.pointColors[1].z = 0;
        edgeBuffer->light.pointColors[1][3] = 1.0f;
        edgeBuffer->clearBits.pointColors[2].x = 0;
        edgeBuffer->clearBits.pointColors[2].y = 0;
        edgeBuffer->clearBits.pointColors[2].z = 0;
        edgeBuffer->light.pointColors[2][3] = 1.0f;
    } while (lightSetIndex < EDGE_LIGHT_SET_COUNT);
}
