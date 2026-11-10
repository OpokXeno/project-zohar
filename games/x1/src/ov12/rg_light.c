/*
 * OV12 original TU 46: 0x00a285e0..0x00a28858 (4 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/rg_singleton_id.h"
#include "ov12/rg_light.h"
#include "ov12/assert_prog.h"
#include "ov12/xrg_rand_int.h"
#include "ov12/rg_heap.h"

const char x1_lightAssertLightNotNil[] = "pLight != NIL";
const char x1_lightSourcePath[] = "../rg_light.euc.c";
const char x1_lightAssertSourceNotNil[] = "pSrc != NIL";

/* Sets the default ambient color, directions and colors of a light. */
void x1_InitRgLight(RgLight *light) {
    if (light == 0) {
        x1_assert_prog(x1_lightAssertLightNotNil, x1_lightSourcePath, 18);
    }
    x1_XrgSetVectorXYZ(light->ambient_color, 0.08f, 0.08f, 0.11f);
    x1_XrgSetVectorXYZ(light->direction[0], -0.5f, 1.0f, 0.5f);
    x1_XrgSetVectorXYZ(light->direction[1], 0.5f, -1.0f, -0.5f);
    x1_XrgClearVector(light->direction[2]);
    x1_XrgSetVectorXYZ(light->color[0], 0.7f, 0.7f, 0.7f);
    x1_XrgSetVectorXYZ(light->color[1], 0.15f, 0.15f, 0.2f);
    x1_XrgClearVector(light->color[2]);
}

static void _DisposeGlobalLight(void *light) {
    x1_RgHeapFree(x1_InstanceOfRgHeap(), light, x1_lightSourcePath, 35);
}

/* Returns the global light singleton, creating it on first use. */
RgLight *x1_InstanceOfGlobalLight(void) {
    RgLight *light;

    light = x1_RgSingletonIDGet(RG_SINGLETON_GLOBAL_LIGHT);
    if (light == 0) {
        light = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgLight), x1_lightSourcePath, 42);
        x1_InitRgLight(light);
        x1_RgSingletonIDEntry(RG_SINGLETON_GLOBAL_LIGHT, light, _DisposeGlobalLight);
    }
    return light;
}

/* Copies the ambient color and the colors and directions of pSrc into pLight. */
void x1_RgLightCopy(RgLight *pLight, RgLight *pSrc) {
    int i;

    if (pLight == 0) {
        x1_assert_prog(x1_lightAssertLightNotNil, x1_lightSourcePath, 55);
    }
    if (pSrc == 0) {
        x1_assert_prog(x1_lightAssertSourceNotNil, x1_lightSourcePath, 56);
    }

    x1_XrgCopyVector(pLight->ambient_color, pSrc->ambient_color);
    for (i = 0; i < 3; i++) {
        x1_XrgCopyVector(pLight->color[i], pSrc->color[i]);
        x1_XrgCopyVector(pLight->direction[i], pSrc->direction[i]);
    }
}
