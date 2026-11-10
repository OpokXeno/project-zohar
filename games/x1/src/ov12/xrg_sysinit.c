/*
 * OV12 original TU 87: 0x00a4c840..0x00a4caf8 (4 functions)
 */
#include "common.h"
#include "shared.h"
#include "main/xgl_thread.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_singleton_id.h"
#include "ov12/xrg_rand_int.h"
#include "xrg_sysinit.h"
#include "main/act_1.h"
#include "main/xgl_light.h"
#include "main/xgl_studio.h"
#include "ov12/xrg_v_log.h"
#include "main/xgl_render.h"

extern StudioLight *x1_xglStudioGetLight2(void);

/* The two heaps live back to back in the extended RAM the game reserves. */
#define XRG_CODE_HEAP_BASE 0x01000000
#define XRG_CODE_HEAP_SIZE 0x00100000
#define XRG_DATA_HEAP_BASE 0x01100000
#define XRG_DATA_HEAP_SIZE 0x00f00000

/* The number of lights the default set holds. */
#define XRG_DEFAULT_LIGHT_COUNT 3

static const char xrg_system_init_log_1[16] = "sys init 1\n";
const char x1_xrg_system_init_source_file[24] = "../xrg_sysinit.euc.c";
static const char xrg_system_init_log_2[16] = "sys init 2\n";
static const char xrg_system_init_log_3[48] = "sys init 3\n\0\0\0\0\0over 32 M (tail %x %x,%x)\n";
static const char xrg_system_init_log_4[16] = "sys init 4\n";
static const char xrg_system_init_log_5[16] = "sys init 5\n";
static const char xrg_system_init_log_6[16] = "sys init 6\n";
static const char xrg_system_init_log_7[16] = "sys init 7\n";
static const char xrg_system_init_log_8[16] = "sys init 8\n";

static RgVector ainLight_0[XRG_DEFAULT_LIGHT_COUNT] = {
    {1.0f, -1.0f, -0.5f, 0.0f},
    {-1.0f, 1.0f, 0.5f, 0.0f},
    {0.0f, 0.0f, 0.0f, 0.0f},
};
static RgVector ainLightCol_1[XRG_DEFAULT_LIGHT_COUNT] = {
    {0.5f, 0.5f, 0.5f, 1.0f},
    {0.3f, 0.38f, 0.3f, 1.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};

/* Writes the normalized directions and the colors of the default lights, then calculates the light set matrix. */
static void _SetDefaultLight(void) {
    StudioLight *lightSet;
    float *directionDst;
    float *colorPtr;
    float *colorDst;
    RgVector direction;
    int i;

    lightSet = x1_xglStudioGetLight2();
    directionDst = &lightSet->normal_matrix[0][0];
    colorPtr = &lightSet->color_modifier_matrix[0][0];
    x1_XrgUnitMatrix(directionDst);
    colorDst = colorPtr;
    x1_XrgUnitMatrix(colorPtr);

    for (i = 0; i < XRG_DEFAULT_LIGHT_COUNT; i++) {
        x1_XrgCopyVector(direction, ainLight_0[i]);
        x1_XrgNormalizeVector(direction, direction);
        directionDst[i] = direction[0];
        directionDst[4 + i] = direction[1];
        directionDst[8 + i] = direction[2];
        directionDst[12 + i] = 0.0f;

        colorDst[i * 4] = ainLightCol_1[i][0];
        colorDst[i * 4 + 1] = ainLightCol_1[i][1];
        colorDst[i * 4 + 2] = ainLightCol_1[i][2];
        colorDst[i * 4] = 1.0f;
    }

    x1_xglLightCalcMatrix(lightSet);
}

/* Initializes the code and data heaps and the default render state, logging each stage. */
void x1_XrgSystemInit(void) {
    const char *source_file = x1_xrg_system_init_source_file;

    x1_XrgLogSys(xrg_system_init_log_1, source_file, 0x47);
    x1_XrgLogSys(xrg_system_init_log_2, source_file, 0x4c);
    x1_XrgLogSys(xrg_system_init_log_3, source_file, 0x5b);
    x1_InitRgHeap(x1_InstanceOfRgHeap(), (void *)XRG_CODE_HEAP_BASE, XRG_CODE_HEAP_SIZE);
    x1_InitRgHeap(x1_InstanceOfRgHeapData(), (void *)XRG_DATA_HEAP_BASE, XRG_DATA_HEAP_SIZE);
    x1_XrgLogSys(xrg_system_init_log_4, source_file, 0x65);
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(0x80000000u);
    x1_XrgLogSys(xrg_system_init_log_5, source_file, 0x6a);
    x1_RgSingletonIDClear();
    x1_ClearRgHeap(x1_InstanceOfRgHeap());
    x1_XrgLogSys(xrg_system_init_log_6, source_file, 0x70);
    _SetDefaultLight();
    x1_XrgLogSys(xrg_system_init_log_7, source_file, 0x75);
    x1_XrgLogSys(xrg_system_init_log_8, source_file, 0x7a);
}

static const char sysInitDisposeHeapDumpLabel[16] = "system dispose";
static const char sysInitDisposeHeapDumpLabel2[24] = "system dispose 2";

/* Disposes the singletons, dumps and clears both heaps, then calls ACT_init. */
void x1_XrgSystemDispose(void) {
    x1_RgSingletonDispose();
    x1_RgHeapDump_sub(x1_InstanceOfRgHeap(), sysInitDisposeHeapDumpLabel, x1_xrg_system_init_source_file, 0x85);
    x1_RgHeapDump_sub(x1_InstanceOfRgHeapData(), sysInitDisposeHeapDumpLabel2, x1_xrg_system_init_source_file, 0x86);
    x1_ClearRgHeap(x1_InstanceOfRgHeap());
    x1_ACT_init();
}

void x1_XrgSleep(void) {
    x1_xglSleep();
}
