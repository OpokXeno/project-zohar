#include "common.h"
#include "shared.h"
#include "xgl_light.h"
#include "main/xgl_light.h"
#include "main/xgl_2.h"
#include "quadword.h"
#include "vu0_macro.h"

void x1_xglLightIntensityAmbient(StudioLight *lightSet, const XglLightQuadword *intensity);

void x1_xglLightIntensityParallel(StudioLight *lightSet, unsigned int index, const XglLightQuadword *intensity);

/* Sets the default ambient intensity and the intensity and direction of the three parallel lights. */
void x1_xglLightSetDefault(StudioLight *lightSet) {
    static XglLightVector asIntensity[4] = {{.value = {0.25f, 0.25f, 0.25f, 1.0f}},
                                            {.value = {0.8f, 0.8f, 0.8f, 1.0f}},
                                            {.value = {0.5f, 0.5f, 0.5f, 1.0f}},
                                            {.value = {0.5f, 0.5f, 0.5f, 1.0f}}};
    static XglLightVector asDirection[4] = {{.value = {0.0f, 0.0f, 0.0f, 1.0f}},
                                            {.value = {-0.26195645f, 0.53120846f, -0.019844394f, 1.0f}},
                                            {.value = {2.3561945f, 1.2733574f, 3.1415927f, 1.0f}},
                                            {.value = {0.36123082f, 3.775898f, 0.028536133f, 1.0f}}};
    int i;

    for (i = 0; i < 4; i++) {
        if (i == 0) {
            x1_xglLightIntensityAmbient(lightSet, &asIntensity[0].quadword);
        } else {
            x1_xglLightIntensityParallel(lightSet, i - 1, &asIntensity[i].quadword);
            x1_xglLightAngle(lightSet, i - 1, &asDirection[i].value);
        }
    }
}

void x1_xglLightIntensityAmbient(StudioLight *lightSet, const XglLightQuadword *intensity) {
    /* SDK-style quadword transfer: original uses fixed scratch $2. */
    QuadwordCopy(lightSet, intensity);
}

/* Copies intensity into the color of parallel light index; indices 3 and up are ignored. */
void x1_xglLightIntensityParallel(StudioLight *lightSet, unsigned int index, const XglLightQuadword *intensity) {
    if (index < 3U) {
        StudioLightEntry *parallelLight = &lightSet->lights[index];
        /* SDK-style quadword transfer to the selected intensity. */
        QuadwordCopy(&parallelLight->color, intensity);
    }
}

/* Stores the normalized source vector as the direction of parallel light index (0 to 2). */
void x1_xglLightDirection(StudioLight *lightSet, unsigned int index, const Vector4 *source) {
    if (index < 3U) {
        x1_xglVectorNormal(&lightSet->lights[index].direction, source);
    }
}

/*
 * Builds a rotation from angle's z, y and x components, applied in that order, and stores the
 * matrix's third row as the direction of parallel light index (0 to 2).
 */
void x1_xglLightAngle(StudioLight *lightSet, unsigned int index, const Vector4 *angle) {
    Matrix4 matrix;

    if (index < 3U) {
        StudioLightEntry *parallelLight;

        x1_xglMatrixStackUnit();
        x1_xglMatrixStackRotZ(angle->z);
        x1_xglMatrixStackRotY(angle->y);
        x1_xglMatrixStackRotX(angle->x);
        x1_xglMatrixStackSave(matrix);
        parallelLight = &lightSet->lights[index];
        /* SDK-style quadword transfer of the matrix's third row. */
        QuadwordCopy(&parallelLight->direction, &matrix[2]);
    }
}

/*
 * Runs the light matrix routine of the resident VU0 microprogram on the seven quadwords at
 * lightSet+0x00..0x60 and stores two 4x4 matrices: the transposed light directions at
 * lightSet+0x70, and the light intensities (w=0) with ambient intensity (w=1) as columns at +0xB0.
 */
void x1_xglLightCalcMatrix(StudioLight *lightSet) {
    x1_vu0_cmsar0 = X1_VU0_MICRO_LIGHT_CALC_MATRIX / 8;
    for (int index = 0; index < 7; index++)
        x1_vu0_lqc2(4 + index, &lightSet->parameters[index]);
    x1_vu0_micro_call((int)(x1_vu0_cmsar0 * 8));
    for (int row = 0; row < 4; row++)
        x1_vu0_sqc2(20 + row, lightSet->normal_matrix[row]);
    for (int row = 0; row < 4; row++)
        x1_vu0_sqc2(24 + row, lightSet->color_modifier_matrix[row]);
}

/*
 * Sets the ambient intensity to 1, and the intensity of each parallel light to 0 with its direction
 * set through xglLightDirection from the vector (1, 1, 1, 1).
 */
void x1_xglLightInit(StudioLight *lightSet) {
    static XglLightVector sIntensity0 = {.value = {0.0f, 0.0f, 0.0f, 0.0f}};
    static XglLightVector sIntensity1 = {.value = {1.0f, 1.0f, 1.0f, 1.0f}};
    int i;

    x1_xglLightIntensityAmbient(lightSet, &sIntensity1.quadword);
    for (i = 0; i < 3; i++) {
        x1_xglLightIntensityParallel(lightSet, i, &sIntensity0.quadword);
        x1_xglLightDirection(lightSet, i, &sIntensity1.value);
    }
}
