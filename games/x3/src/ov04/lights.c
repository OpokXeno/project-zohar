/*
 * OV04 original TU 10: 0x00a9a640..0x00a9a8d8 (4 functions)
 */
#include "common.h"
#include "ov04/lights.h"
#include "ov04/main_calls.h"
#include "ov04/edge_buffer.h"
#include "ov04/get.h"
#include "main/xgl_thread.h"
#include "zohar/zstep.h"

/* PORT: previous logic-frame current light set for smooth interpolation at 120+ fps. */
static HakoxLightSet sLightPrev;
static uint64_t sLightLogic = ~(uint64_t)0;

/* The three light sets (edgeBuffers): the current one, its target and the characters' light set (the third also
 * receives the background light presets). */

/* Light set sizes: the seven vectors of the light set (six directions and the view direction) and its three colours. */
#define EDGE_LIGHT_VECTOR_COUNT 7
#define EDGE_LIGHT_COLOR_COUNT 3

/* Each BackgroundLights preset holds three directional lights. */
#define BACKGROUND_LIGHT_COUNT 3

/* One directional light of a preset: its direction and its colour (stored at vertex +7 of the light set). */
typedef struct DirectionalLight {
    f32 directionX;
    f32 directionY;
    f32 directionZ;
    f32 colorR;
    f32 colorG;
    f32 colorB;
} DirectionalLight;

typedef struct BackgroundLights {
    DirectionalLight lights[BACKGROUND_LIGHT_COUNT];
} BackgroundLights;

/* Index of the first light colour in HakoxLightSet.vertices: directions are vertices 0..2, colours 7..9 (see
 * edge_buffer.h). */
#define BACKGROUND_LIGHT_COLOR_VERTEX 7

extern BackgroundLights x3_gBackgroundLightTable[];

/* Moves the current light set (edgeBuffers[0]) towards the target one (edgeBuffers[1]) by 4.0 per call:
   the seven direction vectors and the first three colours. Called once per frame from the main loop in minigame_main.c.
 */
void x3_lightSetApproachTarget(void) {
    HakoxLightSet *currentLights;
    HakoxLightSet *targetLights;
    s32 i;

    currentLights = &x3_gScreenModeControlStorage.lightSets[EDGE_BUFFER_CURRENT];
    sLightPrev = *currentLights;
    targetLights = currentLights + 1;
    for (i = 0; i < EDGE_LIGHT_VECTOR_COUNT; i++) {
        currentLights->lightVectors[i][0] =
            x3_floatApproach(currentLights->lightVectors[i][0], targetLights->lightVectors[i][0], 4.0f);
        currentLights->lightVectors[i][1] =
            x3_floatApproach(currentLights->lightVectors[i][1], targetLights->lightVectors[i][1], 4.0f);
        currentLights->lightVectors[i][2] =
            x3_floatApproach(currentLights->lightVectors[i][2], targetLights->lightVectors[i][2], 4.0f);
    }
    for (i = 0; i < EDGE_LIGHT_COLOR_COUNT; i++) {
        currentLights->light.colors[i][0] =
            x3_floatApproach(currentLights->light.colors[i][0], targetLights->light.colors[i][0], 4.0f);
        currentLights->light.colors[i][1] =
            x3_floatApproach(currentLights->light.colors[i][1], targetLights->light.colors[i][1], 4.0f);
        currentLights->light.colors[i][2] =
            x3_floatApproach(currentLights->light.colors[i][2], targetLights->light.colors[i][2], 4.0f);
        currentLights->light.colors[i][3] =
            x3_floatApproach(currentLights->light.colors[i][3], targetLights->light.colors[i][3], 4.0f);
    }
    sLightLogic = x3_xglStepLogicFrame();
}

/* PORT: returns the board light set interpolated at r (0..1) within the current logic frame. */
void x3_lightSetShown(XglLightSet *out, f32 r) {
    const HakoxLightSet *cur = &x3_gScreenModeControlStorage.lightSets[EDGE_BUFFER_CURRENT];
    HakoxLightSet blended;
    s32 i;
    s32 c;

    if (!zstep_active() || r >= 1.0f || sLightLogic != x3_xglStepLogicFrame()) {
        *out = cur->light;
        return;
    }
    blended = *cur;
    for (i = 0; i < EDGE_LIGHT_VECTOR_COUNT; i++) {
        for (c = 0; c < 3; c++) {
            blended.lightVectors[i][c] =
                sLightPrev.lightVectors[i][c] + (cur->lightVectors[i][c] - sLightPrev.lightVectors[i][c]) * r;
        }
    }
    for (i = 0; i < EDGE_LIGHT_COLOR_COUNT; i++) {
        for (c = 0; c < 4; c++) {
            blended.light.colors[i][c] =
                sLightPrev.light.colors[i][c] + (cur->light.colors[i][c] - sLightPrev.light.colors[i][c]) * r;
        }
    }
    *out = blended.light;
}

/* Normalizes (x, y, z) and stores it as direction index of the target light set (edgeBuffers[1]), with w = 1. */
void x3_lightSetTargetDirection(s16 directionIndex, f32 x, f32 y, f32 z) {
    Vector4 directionInput;
    Vector4 normalizedDirection;
    HakoxLightSet *targetLights;

    targetLights = &x3_gScreenModeControlStorage.lightSets[EDGE_BUFFER_TARGET];

    directionInput.x = x;
    directionInput.y = y;
    directionInput.z = z;
    normalizedDirection = *x3_MMathNormalizeVector2(&directionInput, &directionInput);
    targetLights->light.directions[directionIndex][0] = normalizedDirection.x;
    targetLights->light.directions[directionIndex][1] = normalizedDirection.y;
    targetLights->light.directions[directionIndex][2] = normalizedDirection.z;
    targetLights->light.directions[directionIndex][3] = 1.0f;
}

/* Stores (x, y, z) with alpha 1 as colour index of the target light set (edgeBuffers[1]). */
void x3_lightSetTargetColor(s16 colorIndex, f32 x, f32 y, f32 z) {
    HakoxLightSet *targetLights = &x3_gScreenModeControlStorage.lightSets[EDGE_BUFFER_TARGET];

    targetLights->light.colors[colorIndex][0] = x;
    targetLights->light.colors[colorIndex][1] = y;
    targetLights->light.colors[colorIndex][2] = z;
    targetLights->light.colors[colorIndex][3] = 1.0f;
}

/* Loads the three directional lights of background preset gBackgroundLightTable[backgroundIndex] into the character
   light set (edgeBuffers[2]): the directions in vertices 0..2 and the colours in vertices 7..9. */
void x3_backgroundLightsLoad(s16 backgroundIndex) {
    f32 directionX;
    f32 directionY;
    f32 directionZ;
    f32 colorR;
    f32 colorG;
    f32 colorB;
    Vector4 *vertexOut;
    DirectionalLight *light;
    s32 i;

    vertexOut = x3_gScreenModeControlStorage.lightSets[EDGE_BUFFER_ACTOR].vertices;
    light = x3_gBackgroundLightTable[backgroundIndex].lights;
    for (i = 0; i < BACKGROUND_LIGHT_COUNT; i++) {
        directionX = light->directionX;
        directionY = light->directionY;
        directionZ = light->directionZ;
        colorR = light->colorR;
        colorG = light->colorG;
        colorB = light->colorB;
        light++;
        vertexOut->x = directionX;
        vertexOut->y = directionY;
        vertexOut->z = directionZ;
        vertexOut[BACKGROUND_LIGHT_COLOR_VERTEX].x = colorR;
        vertexOut[BACKGROUND_LIGHT_COLOR_VERTEX].y = colorG;
        vertexOut[BACKGROUND_LIGHT_COLOR_VERTEX].z = colorB;
        vertexOut->w = 1.0f;
        vertexOut[BACKGROUND_LIGHT_COLOR_VERTEX].w = 1.0f;
        vertexOut++;
    }
}
