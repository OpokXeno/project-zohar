/*
 * OV02 original TU 6: 0x00a02d68..0x00a03450 (5 functions)
 * The rotating background cube of the umn screens and the entry fade over the picture
 * that was shown before.
 */
#include "common.h"
#include "main/step_loop.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "main/xgl_camera.h"
#include "main/xgl_font.h"
#include "main/xgl_light.h"
#include "main/xgl_studio.h"
#include "main/xgl_task.h"
#include "main/nml_model_set.h"
#include "nml_model_set.h"
#include "ov02/ov02.h"
#include "ov02/title_hdd_install.h"
#include "ov02/umn_interface2.h"
#include "x1_frame.h"
#include "zohar/zr.h"
#include "x1_item_key.h"

/* tskUmnBgCubeMain states. */
#define UMN_BG_CUBE_INIT 0
#define UMN_BG_CUBE_RUN 1
#define UMN_BG_CUBE_END 99

/* Both intensity counters start at UMN_IF2_INTENSITY_MAX and drop by their own step each frame. */
#define UMN_IF2_INTENSITY_MAX 0x80
#define UMN_IF2_FADE_STEP_A 8
#define UMN_IF2_FADE_STEP_B 2

/* Vertices of the fan DrawUmnInterface2 draws: the centre of the screen, then its corners. */
#define UMN_IF2_VERTEX_COUNT 6

/* Ordering bucket and depth of the fade's draw callback. */
#define UMN_IF2_ORDER 0x03FFFFF0

/* The cube's vectors are copied whole and read as components. */
typedef union UmnBgCubeVec {
    Vector4 v;
    float f[4];
    XglLightQuadword quadword;
} UmnBgCubeVec;

typedef struct UmnBgCubeLights {
    UmnBgCubeVec v[7];
} UmnBgCubeLights;

/* The cube's place, kept in the work area behind the task (UmnBgCubeInit). */
typedef struct UmnBgCubeData {
    UmnBgCubeVec position;
    UmnBgCubeVec rotation;
    UmnBgCubeVec spare;
    UmnBgCubeVec scale;
    Matrix4 matrix;
} UmnBgCubeData;

/* The cube task in its scheduler slot: the texture set and the model are the files that
 * UmnFirstLoad reads to UmnBgCubeXtx and UmnBgCubeLex. */
typedef struct UmnBgCubeMainTask {
    XglTaskPrefix base;
    unsigned char state;
    unsigned char enabled;
    unsigned char camera_id;
    unsigned char unmodeled_13;
    const unsigned char *texture;
    unsigned char *model;
    UmnBgCubeData *data;
} UmnBgCubeMainTask;
_Static_assert(sizeof(UmnBgCubeMainTask) <= 0x80, "the cube task fits a task slot");

typedef struct UmnIf2Coordinates {
    int values[UMN_IF2_VERTEX_COUNT];
} UmnIf2Coordinates;

extern const UmnBgCubeLights x1_bgCubeLightTable;
extern const UmnIf2Coordinates x1_backdropQuadXTable;
extern const UmnIf2Coordinates x1_backdropQuadYTable;

/* The cube's turn before the last pass: the picture shows it between this and the turn
 * after the pass. */
static float umnBgCubeFrom[3];

/*
 * Task callback for the background cube: runs the INIT/RUN/END state machine,
 * then builds the cube's matrix and submits its lights and model.
 */
int x1_tskUmnBgCubeMain(XglTaskPrefix *task_opaque) {
    UmnBgCubeMainTask *task = (UmnBgCubeMainTask *)task_opaque;
    UmnBgCubeVec *position = &task->data->position;
    UmnBgCubeVec *rotation = &task->data->rotation;
    UmnBgCubeVec *spare = &task->data->spare;
    UmnBgCubeVec *scale = &task->data->scale;
    float (*matrix)[4] = task->data->matrix;
    UmnBgCubeVec zero;
    UmnBgCubeVec scale_init;
    StudioLight work;
    UmnBgCubeLights lights;
    StudioCamera *camera;
    int i;

    float shown[3];

    /* A draw run (main/step_loop.h) draws the cube as the last pass left it, turned to the
     * part of the step that the picture has reached. It starts and ends nothing. */
    if (x1_StepDrawRun && task->state != UMN_BG_CUBE_RUN)
        return 0;
    /* Ends the cube task when UmnWork.mode is UMN_MODE_NONE. */
    if (!x1_StepDrawRun && x1_UmnWork.mode == UMN_MODE_NONE)
        task->state = UMN_BG_CUBE_END;

    switch (x1_StepDrawRun ? -1 : task->state) {
    case UMN_BG_CUBE_INIT:
        task->state = UMN_BG_CUBE_RUN;
        task->enabled = 1;
        memset(&zero, 0, sizeof(zero));
        zero.v.w = 1.0f;
        scale_init = (UmnBgCubeVec){{1.0f, 1.0f, 1.0f, 1.0f}};
        *position = zero;
        *rotation = zero;
        *spare = zero;
        *scale = scale_init;
        rotation->v.x = x1_xglFRand();
        rotation->v.y = x1_xglFRand();
        rotation->v.z = x1_xglFRand();
        spare->v.x = x1_xglFRand();
        spare->v.y = x1_xglFRand();
        spare->v.z = x1_xglFRand();
        scale->v.z = 7.5f;
        scale->v.y = 7.5f;
        scale->v.x = 7.5f;
        /* fall through */
    case UMN_BG_CUBE_RUN:
        for (i = 0; i < 3; i++) {
            umnBgCubeFrom[i] = rotation->f[i];
            rotation->f[i] += 0.001f;
        }
        break;
    case UMN_BG_CUBE_END: x1_xglTaskWaitRemove(task_opaque); return 0;
    }
    if (task->enabled == 0)
        return 0;
    /* Build the cube matrix and save it, then submit the lights and model. */
    camera = x1_xglStudioGetCamera2(task->camera_id);
    camera->active = 1;
    x1_xglMatrixStackUnit();
    x1_xglMatrixStackScale(scale->f);
    x1_xglMatrixStackTrans(position->f);
    for (i = 0; i < 3; i++)
        shown[i] = x1_StepBetweenF(umnBgCubeFrom[i], rotation->f[i], x1_StepDrawReached);
    x1_xglMatrixStackRotZ(shown[2]);
    x1_xglMatrixStackRotY(shown[1]);
    x1_xglMatrixStackRotX(shown[0]);
    x1_xglMatrixStackSave(matrix);
    lights = x1_bgCubeLightTable;
    x1_xglLightIntensityAmbient(&work, &lights.v[0].quadword);
    x1_xglLightIntensityParallel(&work, 0, &lights.v[1].quadword);
    x1_xglLightDirection(&work, 0, &lights.v[4].v);
    x1_xglLightIntensityParallel(&work, 1, &lights.v[2].quadword);
    x1_xglLightDirection(&work, 1, &lights.v[5].v);
    x1_xglLightIntensityParallel(&work, 2, &lights.v[3].quadword);
    x1_xglLightDirection(&work, 2, &lights.v[6].v);
    x1_xglLightCalcMatrix(&work);
    x1_nmlModelSetLight(&work.color_modifier_matrix, &work.normal_matrix);
    x1_nmlModelSetTexture((const char *)task->texture);
    x1_nmlModelSetPlace(&task->data->matrix);
    X1_KEY_OWNER(X1_KEY_MENU, X1_KEY_MENU_TITLE);
    x1_nmlModelEntry((NmlModel *)task->model);
    X1_KEY_OWNER_END();
    return 0;
}

int x1_UmnBgCubeDrawable(void);

/* 1 while the cube is the only task of task_xmx and it runs: a draw run can draw it. */
int x1_UmnBgCubeDrawable(void) {
    XglTaskPrefix *task;
    int found = 0;

    if (x1_task_xmx == 0)
        return 0;
    for (task = x1_task_xmx->active_head; task != 0; task = task->next) {
        if (task->callback != x1_tskUmnBgCubeMain || ((UmnBgCubeMainTask *)task)->state != UMN_BG_CUBE_RUN)
            return 0;
        found = 1;
    }
    return found;
}

/*
 * Creates the background-cube task on task_xmx with its UmnBgCubeData at the next
 * 16-byte boundary of memory, and sets up studio camera 0.
 * Returns the first byte after that data.
 */
void *x1_UmnBgCubeInit(void *memory) {
    unsigned char *address = x1_UmnWorkAlign(memory);
    XglTaskScheduler *scheduler = x1_task_xmx;
    UmnBgCubeMainTask *task;
    StudioCamera *camera;

    task = (UmnBgCubeMainTask *)x1_xglTaskEntryNext(scheduler, x1_tskUmnBgCubeMain,
                                                    scheduler != 0 ? scheduler->active_tail : 0);
    task->data = (UmnBgCubeData *)address;
    address += sizeof(UmnBgCubeData);
    task->state = UMN_BG_CUBE_INIT;
    task->enabled = 0;
    camera = x1_xglStudioGetCamera2(0);
    task->camera_id = 0;
    x1_xglCameraInit(camera);
    camera->rotation.vector.x = 0.0f;
    camera->rotation.vector.y = 0.0f;
    camera->rotation.vector.z = 0.0f;
    camera->position.vector.x = 0.0f;
    camera->position.vector.y = 0.0f;
    camera->position.vector.z = 4.0f;
    camera->fov = 0.91593236f;
    camera->active = 1;
    camera->state = 1;
    task->texture = x1_UmnBgCubeXtx;
    task->model = x1_UmnBgCubeLex;
    return address;
}

/*
 * Font draw callback: the picture of the flip buffer over the whole screen as a fan of six
 * vertices, the centre with the colour and intensity of color_a and the corners with
 * those of color_b. As the intensities fall the old picture fades from the centre out.
 *
 * The original sent its own register settings before the fan, decoded here:
 *  TEXFLUSH.
 *  ALPHA_1 0x44: A = Cs, B = Cd, C = As, D = Cd, so (Cs - Cd) * As + Cd.
 *  TEX0_1: the flip buffer (TBP0 = flip_base << 5) as a 512 by 512 texture of 24-bit
 *   texels (TBW 8, PSMCT24, TW 9, TH 9), TCC 1, TFX MODULATE. A 24-bit texel takes the
 *   alpha of TEXA, which is 0x80, so the vertex alpha alone remains.
 *  TEST_1 0x5000D: alpha test GREATER than 0, depth test GEQUAL. The frame and depth
 *   masks were not touched, so depth is written.
 * The GIF tag: six loops, PRIM 0x15D (triangle fan, Gouraud, textured, blended, texel
 *  coordinates), registers RGBAQ, UV and XYZ2 per vertex. UV are the texels under the
 *  vertex, so the picture is mapped one to one. XYZ2 takes UmnInterface2State.base_color
 *  as the depth. TEX1 was not set and kept the font's setting: the one to one mapping
 *  samples texel centres, so nearest sampling gives the same pixels.
 * In the port the flip buffer is the capture slot X1_FRAME_CAPTURE_FLIP, which UmnMain
 * fills with the picture shown before the umn.
 */
static void DrawUmnInterface2(FontDrawCursor *x1_cursor, void *argument) {
    UmnInterface2State *parameters = argument;
    Zr2dVertex vertices[UMN_IF2_VERTEX_COUNT];
    UmnIf2Coordinates x_coordinates;
    UmnIf2Coordinates y_coordinates;
    ZrState state;
    int i;

    zr_state_default(&state);
    state.blend = ZR_BLEND_NORMAL;
    state.alpha_test = ZR_ATEST_GREATER;
    state.alpha_ref = 0;
    state.depth_test = ZR_DEPTH_GEQUAL;
    state.depth_write = 1;
    state.texture_function = ZR_TFX_MODULATE;
    state.texture_alpha = 0;
    state.filter_linear = 0;
    state.clamp_u = 1;
    state.clamp_v = 1;
    state.texture.kind = ZR_TEXTURE_CAPTURE;
    state.texture.slot = X1_FRAME_CAPTURE_FLIP;
    zr_2d_set_state(x1_cursor->frame, &state);

    x_coordinates = x1_backdropQuadXTable;
    y_coordinates = x1_backdropQuadYTable;
    memset(vertices, 0, sizeof(vertices));
    for (i = 0; i < UMN_IF2_VERTEX_COUNT; i++) {
        const unsigned char *color = i == 0 ? parameters->color_a : parameters->color_b;
        unsigned int alpha = i == 0 ? parameters->intensity_a : parameters->intensity_b;

        vertices[i].rgba = color[0] | (unsigned int)color[1] << 8 | (unsigned int)color[2] << 16 | alpha << 24;
        vertices[i].s = (float)x_coordinates.values[i] / (float)OV02_SCREEN_WIDTH;
        vertices[i].t = (float)y_coordinates.values[i] / (float)OV02_SCREEN_HEIGHT;
        vertices[i].q = 1.0f;
        vertices[i].x = (x_coordinates.values[i] << 4) + OV02_GS_VERTEX_X - OV02_GS_ORIGIN_X * 16;
        vertices[i].y = (y_coordinates.values[i] << 4) + OV02_GS_VERTEX_Y - OV02_GS_ORIGIN_Y * 16;
        vertices[i].z = parameters->base_color;
        vertices[i].fog = 255;
    }
    zr_2d_fan(x1_cursor->frame, vertices, UMN_IF2_VERTEX_COUNT);
}

/* Fades both intensity counters and draws the backdrop while either is still nonzero. The
 * picture shows the counters between their values before and after the last step
 * (main/step_loop.h): a draw run changes nothing. */
void x1_UmnInterface2Main(void) {
    static unsigned char fromA;
    static unsigned char fromB;
    static UmnInterface2State shown;
    int intensityA;
    int intensityB;

    if (!x1_StepDrawRun) {
        fromA = x1_UmnInterface2->intensity_a;
        fromB = x1_UmnInterface2->intensity_b;
        if (x1_UmnInterface2->intensity_a != 0) {
            x1_UmnInterface2->intensity_a -= UMN_IF2_FADE_STEP_A;
        }
        if (x1_UmnInterface2->intensity_b != 0) {
            x1_UmnInterface2->intensity_b -= UMN_IF2_FADE_STEP_B;
        }
    }
    intensityA = x1_StepBetween(fromA, x1_UmnInterface2->intensity_a, x1_StepDrawReached);
    intensityB = x1_StepBetween(fromB, x1_UmnInterface2->intensity_b, x1_StepDrawReached);
    if (intensityA != 0 || intensityB != 0) {
        /* The fade of the picture shown before covers the whole wide picture, which the capture
         * holds as a whole. */
        x1_frame_anchor_set(ZR_ANCHOR_FILL);
        if (x1_StepDrawReached >= 1.0f) {
            x1_xglFontPrintExtFunc(UMN_IF2_ORDER, DrawUmnInterface2, x1_UmnInterface2);
        } else {
            shown = *x1_UmnInterface2;
            shown.intensity_a = (unsigned char)intensityA;
            shown.intensity_b = (unsigned char)intensityB;
            x1_xglFontPrintExtFunc(UMN_IF2_ORDER, DrawUmnInterface2, &shown);
        }
        x1_frame_anchor_set(ZR_ANCHOR_CENTRE);
    }
}

/*
 * Places the state at the next 16-byte boundary of memory and resets its colors and
 * intensities. Returns the first byte after it, or null when memory is null.
 */
void *x1_UmnInterface2Init(void *memory) {
    unsigned char *aligned;
    UmnInterface2State *color_a_state;
    void *result;
    UmnInterface2State *color_b_state;

    result = 0;
    if (memory != 0) {
        aligned = x1_UmnWorkAlign(memory);
        x1_UmnInterface2 = (UmnInterface2State *)aligned;
        result = aligned + sizeof(UmnInterface2State);
    }

    color_a_state = x1_UmnInterface2;
    color_a_state->color_a[0] = UMN_IF2_INTENSITY_MAX;
    color_a_state->intensity_a = UMN_IF2_INTENSITY_MAX;
    color_a_state->color_a[2] = UMN_IF2_INTENSITY_MAX;
    color_a_state->color_a[1] = UMN_IF2_INTENSITY_MAX;
    color_a_state->base_color = 0x00fffffe;
    color_b_state = x1_UmnInterface2;
    color_b_state->intensity_b = UMN_IF2_INTENSITY_MAX;
    color_b_state->color_b[2] = UMN_IF2_INTENSITY_MAX;
    color_b_state->color_b[1] = UMN_IF2_INTENSITY_MAX;
    color_b_state->color_b[0] = UMN_IF2_INTENSITY_MAX;
    return result;
}

const UmnBgCubeLights x1_bgCubeLightTable = {{{{1.0f, 1.0f, 1.0f, 1.0f}},
                                              {{0.8f, 0.8f, 0.8f, 1.0f}},
                                              {{0.8f, 0.8f, 0.8f, 1.0f}},
                                              {{0.8f, 0.8f, 0.8f, 1.0f}},
                                              {{1.0f, 1.0f, 0.5f, 1.0f}},
                                              {{-1.0f, 1.0f, 0.0f, 1.0f}},
                                              {{0.0f, 1.0f, -1.0f, 1.0f}}}};

const UmnIf2Coordinates x1_backdropQuadXTable = {.values = {256, 0, 512, 512, 0, 0}};

const UmnIf2Coordinates x1_backdropQuadYTable = {.values = {224, 0, 0, 448, 448, 0}};
