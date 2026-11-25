/*
 * The event tools of the script debug menu: the 3D cursor and its camera modes (EvtTools,
 * game mode 7), the debug primitives they draw, the map part browser, the light editor and
 * the wind editor (DB_light and DB_wind of main/script.c), and the cursor access of the
 * visualizer (VW_*).
 *
 * The debug primitives of the original built a list of drawing commands in the scratchpad
 * and appended it to the current packet list: line strips, line pairs and a triangle strip
 * with one color per vertex and no blending. Here each primitive goes to the 2D interface of
 * the frame being built at the moment it is drawn, with the same vertices in the original's
 * drawing space (4 fraction bits) and the same colors. Their depth test is the one of the
 * model library's list (greater or equal, depth written). The work areas are locals.
 *
 * Text goes through xglFontDebugPrintf, which shows only while the font's debug print is
 * switched on (the debug option of the port, see x1_debug_tools.h).
 */
#include "common.h"
#include "shared.h"
#include "db_light_write.h"
#include "main/db_light_write.h"
#include "main/game_loop_state.h"
#include "main/nml_model_set.h"
#include "main/xgl_studio.h"
#include "main/xgl_2.h"
#include "main/xgl_light.h"
#include "main/Undulate.h"
#include "main/matrix_print.h"
#include "main/transform_vector.h"
#include "main/xgl_font.h"
#include "camera.h"
#include "xgl_render.h"
#include "quadword.h"
#include "x1_field_screens.h"

#include "zohar/zlog.h"

#include <math.h>
#include <stdio.h>

typedef struct DebugCursorColour {
    unsigned char red;
    unsigned char green;
    unsigned char blue;
    unsigned char alpha;
} DebugCursorColour;

/* One colour of the light table: read as a float[4] row by the light editor, as the
 * Vector4 that the light helpers take and as the quadword the light setters take. */
typedef union LightColour {
    RgVector components;
    Vector4 vector;
    XglLightVector light;
} LightColour;

extern CameraWork x1_tcamera[8];
extern const char x1_matrixRowFormat[];
extern const char x1_partsIndexFormat[];
extern const char x1_lightSetColorFormat[];
extern const char x1_lightSetDirection2Format[];
extern const char x1_stageSetColorFormat[];
extern const float x1_cursorDirectionLength;
extern const float x1_cursorPlaneRotateDecrement;
extern const float x1_cursorPlaneRotateIncrement;
extern const char x1_mapHeightFormat[];
extern const char x1_mapHoleHeightText[];
extern const float x1_cursorMode0RotateDecrement;
extern const float x1_cursorMode0RotateIncrement;
extern const char x1_cursorPositionFormat[];
extern const char x1_cameraPositionFormat[];
extern const char x1_cursorModeSpeedFormat[];
extern const char x1_windSettingsText[];
extern const char x1_windTypeText[];
extern const char x1_windOffText[];
extern const char x1_windPointText[];
extern const char x1_windShakeText[];
extern const char x1_windVectorText[];
extern const char x1_cursorMarkerText[];
extern const char x1_windOffSelectedText[];
extern const char x1_windDirectionalSelectedText[];
extern const char x1_windDirectionalText[];
extern const char x1_windPointSelectedText[];
extern const char x1_windPowerFormat[];
extern const char x1_windSpeedFormat[];
extern const char x1_windXFormat[];
extern const char x1_windYFormat[];
extern const char x1_windZFormat[];
extern const char x1_windWFormat[];
extern const char x1_windShakeCommandFormat[];
extern const char x1_directionalWindCommandFormat[];
extern const char x1_pointWindCommandFormat[];
extern const char x1_stopWindCommandFormat[];
extern DebugCursorColour x1_cCursor[6];
extern float x1_lightSpeedTbl[4];
extern const char x1_rgbColorFormat[];
extern const char x1_directionVectorFormat[];
extern const char x1_lightSpeedFormat[];
extern const char x1_ambientText[];
extern const char x1_backgroundText[];
extern const char x1_mapText[];
extern const char x1_DBCursorModeXzLabel[8];
extern const char x1_DBCursorModeFreeLabel[8];
extern const char x1_DBCursorModeYzLabel[8];
extern const char x1_DBCursorModeXyLabel[8];
extern const char x1_DBCursorModeFcvLabel[8];

void x1_nmlModelSetPartsVisible(NmlModel *model, int partId, int visible);
void x1_xglLightIntensityParallel(StudioLight *lightSet, unsigned int index, const XglLightQuadword *intensity);
void x1_xglLightIntensityAmbient(StudioLight *lightSet, const XglLightQuadword *intensity);
void x1_xglLightDirection(StudioLight *lightSet, unsigned int index, const Vector4 *source);
void x1_xglMatrixMul(Matrix *destination, Matrix *left, Matrix *right);
extern void x1_ACT_updateSequence(Actor *x1_actor);
void x1_updateCursorModePlane(void);
void x1_drawVector4(const Vector3 *vector, Matrix4 *matrix, int color_index);
void x1_drawCircle2(Matrix4 *matrix, float radius, int color_index);
void x1_drawVector2(const Vector3 *vector, Matrix4 *matrix, int color_index);
void x1_updateCursorMode0(void);
void x1_updateCursorMode2(void);
Actor *x1_prevActor(int startIndex);
Actor *x1_nextActor(int startIndex);

static int visible_0;

static Vector4 lightDir[6];

static LightColour lightCol[6];

static float cursorSpeed[9];

static const char *cursorModeName[5];

static int dispy_2;

static int csr_1;

static const DebugCursorColour col[14];

static Vector4 vRect[4];

static Vector4 vBox[5];

static Vector4 vGridXZ[5];

static Vector4 vCursor[6];

static int lightColIndex;

static int lightSpeed;

static int lightStateOffset;

static float cursorSpeed[9] = {0.010000000707805157f, 0.01666666753590107f, 0.066666670143604279f,
                               0.13333334028720856f,  0.26666668057441711f, 0.3333333432674408f,
                               0.53333336114883423f,  1.0666667222976685f,  4.2666668891906738f};

static Vector4 vGridXZ[5] = {{.x = -0.5f, .y = 0.0f, .z = -0.5f, .w = 1.0f},
                             {.x = 0.5f, .y = 0.0f, .z = -0.5f, .w = 1.0f},
                             {.x = 0.5f, .y = 0.0f, .z = 0.5f, .w = 1.0f},
                             {.x = -0.5f, .y = 0.0f, .z = 0.5f, .w = 1.0f},
                             {.x = -0.5f, .y = 0.0f, .z = -0.5f, .w = 1.0f}};

static Vector4 vCursor[6] = {
    {.x = -0.5f, .y = 0.0f, .z = 0.0f, .w = 1.0f}, {.x = 0.5f, .y = 0.0f, .z = 0.0f, .w = 1.0f},
    {.x = 0.0f, .y = -0.5f, .z = 0.0f, .w = 1.0f}, {.x = 0.0f, .y = 0.5f, .z = 0.0f, .w = 1.0f},
    {.x = 0.0f, .y = 0.0f, .z = -0.5f, .w = 1.0f}, {.x = 0.0f, .y = 0.0f, .z = 0.5f, .w = 1.0f}};

DebugCursorColour x1_cCursor[6] = {
    {.red = 192, .green = 192, .blue = 192, .alpha = 128}, {.red = 192, .green = 0, .blue = 0, .alpha = 128},
    {.red = 192, .green = 192, .blue = 192, .alpha = 128}, {.red = 0, .green = 192, .blue = 0, .alpha = 128},
    {.red = 192, .green = 192, .blue = 192, .alpha = 128}, {.red = 0, .green = 0, .blue = 192, .alpha = 128}};

static Vector4 vRect[4] = {{.x = 0.0f, .y = 0.0f, .z = 0.0f, .w = 1.0f},
                           {.x = 1.0f, .y = 0.0f, .z = 0.0f, .w = 1.0f},
                           {.x = 0.0f, .y = -1.0f, .z = 0.0f, .w = 1.0f},
                           {.x = 1.0f, .y = -1.0f, .z = 0.0f, .w = 1.0f}};

static Vector4 vBox[5] = {{.x = -0.5f, .y = 0.5f, .z = 0.0f, .w = 1.0f},
                          {.x = 0.5f, .y = 0.5f, .z = 0.0f, .w = 1.0f},
                          {.x = 0.5f, .y = -0.5f, .z = 0.0f, .w = 1.0f},
                          {.x = -0.5f, .y = -0.5f, .z = 0.0f, .w = 1.0f},
                          {.x = -0.5f, .y = 0.5f, .z = 0.0f, .w = 1.0f}};

static Vector4 lightDir[6] = {{.x = 0.0f, .y = 1.0f, .z = 0.77999997138977051f, .w = 1.0f},
                              {.x = 0.77999997138977051f, .y = 1.0f, .z = 0.0f, .w = 1.0f},
                              {.x = -0.61500000953674316f, .y = -1.0f, .z = -0.61500000953674316f, .w = 1.0f},
                              {.x = 0.0f, .y = 1.0f, .z = 0.0f, .w = 0.0f},
                              {.x = 0.0f, .y = 1.0f, .z = 0.0f, .w = 0.0f},
                              {.x = 0.0f, .y = 1.0f, .z = 0.0f, .w = 0.0f}};

float x1_lightSpeedTbl[4] = {0.004999999888241291f, 0.0099999997764825821f, 0.019999999552965164f, 0.029999999329447746f};

static const char *cursorModeName[5] = {x1_DBCursorModeFreeLabel, x1_DBCursorModeYzLabel, x1_DBCursorModeXzLabel,
                                        x1_DBCursorModeXyLabel, x1_DBCursorModeFcvLabel};

/*
 * The colours of the debug primitives, in pairs: a line from the origin (drawVector2,
 * drawVector4) takes both colours of pair n, the other shapes the second colour of pair n.
 * The original kept them as 56 bytes and indexed them by byte.
 */
static const DebugCursorColour col[14] = {
    {192, 192, 192, 128}, {192, 0, 0, 128},     {192, 192, 192, 128}, {0, 192, 0, 128},
    {192, 192, 192, 128}, {0, 0, 192, 128},     {192, 192, 192, 128}, {192, 192, 0, 128},
    {192, 192, 192, 128}, {0, 192, 192, 128},   {192, 192, 192, 128}, {192, 0, 192, 128},
    {16, 16, 16, 128},    {192, 192, 192, 128}};

static LightColour lightCol[6] = {{{0.6f, 0.6f, 0.6f, 1.0f}}, {{0.6f, 0.6f, 0.6f, 1.0f}}, {{0.6f, 0.6f, 0.6f, 1.0f}},
                                  {{0.2f, 0.2f, 0.2f, 1.0f}}, {{0.0f, 0.0f, 0.0f, 1.0f}}, {{1.0f, 1.0f, 1.0f, 1.0f}}};

/* Whether the game keeps running under the event tools (1) or stays frozen (0). */
static int mode_004DC5A8;

CursorState x1_cursor;

static int partsIndex;

static struct CursorPadKeyResult keyData;

static int toolFlags;

int x1_cursorMode;

static int lightIndex;

/* ---- The debug primitives ---- */

/* The kinds of primitive the original's command lists asked for. */
enum DebugPrimKind { DEBUG_PRIM_LINES, DEBUG_PRIM_LINE_STRIP, DEBUG_PRIM_TRIANGLE_STRIP };

#define DEBUG_PRIM_MAX_VERTICES 17

/* The original's depth for the shapes that should stay in front: its largest value. */
#define DEBUG_DEPTH_FRONT 0xFFFFFFFFu

/* One vertex of a debug primitive: a position of the drawing space in pixels (2048 is the
 * centre of the picture), a depth of the original and a colour. */
static void debugVertex(Zr2dVertex *vertex, float x, float y, uint32_t z, const DebugCursorColour *colour) {
    x1_screen_vertex(vertex, (int)(x * 16.0f), (int)(y * 16.0f), x1_screen_depth(z),
                     x1_screen_rgba(colour->red, colour->green, colour->blue, colour->alpha), 0.0f, 0.0f);
}

/* Draws the vertices as the given kind of primitive on the frame being built. */
static void debugPrimDraw(enum DebugPrimKind kind, const Zr2dVertex *vertices, int count) {
    ZrFrame *frame = x1_screen_frame();
    ZrState state;
    Zr2dVertex pairs[2 * (DEBUG_PRIM_MAX_VERTICES - 1)];
    int i;

    if (frame == 0 || count < 2) {
        return;
    }
    zr_state_default(&state);
    state.depth_test = ZR_DEPTH_GEQUAL;
    state.depth_write = 1;
    zr_2d_set_state(frame, &state);
    switch (kind) {
    case DEBUG_PRIM_LINES: zr_2d_lines(frame, vertices, count & ~1); break;
    case DEBUG_PRIM_LINE_STRIP:
        for (i = 0; i + 1 < count; i++) {
            pairs[i * 2] = vertices[i];
            pairs[i * 2 + 1] = vertices[i + 1];
        }
        zr_2d_lines(frame, pairs, (count - 1) * 2);
        break;
    case DEBUG_PRIM_TRIANGLE_STRIP: zr_2d_strip(frame, vertices, count); break;
    }
}

/* Fills the transform of a shape drawn in screen space: the world matrix is the unit
 * matrix of the matrix stack, y grows downwards, and the camera's screen offset. */
static void debugScreenTransform(TransformParams *transform, Matrix4 *matrix) {
    StudioCamera *camera;

    x1_xglStudioGetCamera(&camera, 0);
    x1_xglMatrixStackUnit();
    x1_xglMatrixStackSave(transform->world);
    transform->screenOffset = camera->screenOffset;
    transform->screenScale.x = 1.0f;
    transform->screenScale.y = -1.0f;
    transform->screenScale.z = 1.0f;
    transform->screenScale.w = 1.0f;
    transform->local = matrix;
}

/* Fills the transform of a shape drawn in the scene with the view of `camera`. */
static void debugCameraTransform(TransformParams *transform, const StudioCamera *camera, Matrix4 *matrix) {
    transform->screenOffset = camera->screenOffset;
    __builtin_memcpy(transform->world, camera->viewMatrix, sizeof(Matrix4));
    transform->screenScale = camera->screenScale;
    transform->local = matrix;
}

/* True when a transformed point lies inside the range the grid, the axes and the tags are
 * drawn in (a square of 1024 around the centre, in front of the camera). */
static int debugPointVisible(const Vector4 *position) {
    return !(position->x > 2560.0f || position->x < 1536.0f || position->y > 2560.0f || position->y < 1536.0f ||
             position->z < 0.0f);
}

/* One component of the translation of camera 0 of the camera table, 0 to 2 for x to z. */
static float *cameraTranslationAxis(int axis) {
    Vector4 *offset = &x1_tcamera[0].translate.constant.offset;

    switch (axis) {
    case 0: return &offset->x;
    case 1: return &offset->y;
    default: return &offset->z;
    }
}

/*
 * Writes the light setup as script lines: the ambient colour, the colour and direction of
 * lights 1 to 3, and the stage colour. The original wrote them to the file
 * descriptor, a file lgtNN.rc of the development host that DB_lightSave opened. The port
 * has no file the game may write to (the file layer reads the packs only, and the save
 * layer holds memory card blocks), so the lines go to the log, where a developer can copy
 * them into a script. DB_lightSave passes the file number NN as the descriptor, which
 * names the lines in the log.
 */
void x1_DB_lightWrite(int descriptor) {
    char buffer[128];
    StudioLight *light;
    int lightNumber;
    int lightIndex;
    int channel = zlog_channel("x1");

    x1_xglStudioGetLight(&light);
    sprintf(buffer, x1_lightSetColorFormat, 0, light->ambient_color.x, light->ambient_color.y, light->ambient_color.z);
    zlog_write(channel, ZLOG_INFO, "light file %d: %s", descriptor, buffer);

    for (lightIndex = 0; lightIndex < 3; lightIndex = lightNumber) {
        lightNumber = lightIndex + 1;
        sprintf(buffer, x1_lightSetColorFormat, lightNumber, light->lights[lightIndex].color_row[0],
                light->lights[lightIndex].color_row[1], light->lights[lightIndex].color_row[2]);
        zlog_write(channel, ZLOG_INFO, "light file %d: %s", descriptor, buffer);
        sprintf(buffer, x1_lightSetDirection2Format, lightNumber, light->lights[lightIndex].direction_row[0],
                light->lights[lightIndex].direction_row[1], light->lights[lightIndex].direction_row[2]);
        zlog_write(channel, ZLOG_INFO, "light file %d: %s", descriptor, buffer);
    }

    sprintf(buffer, x1_stageSetColorFormat, (double)x1_GameLoopState.map_color.x, (double)x1_GameLoopState.map_color.y,
            (double)x1_GameLoopState.map_color.z);
    zlog_write(channel, ZLOG_INFO, "light file %d: %s", descriptor, buffer);
}

/* Draws the unit rectangle vRect transformed by matrix as a filled strip, in the second
 * colour of pair color_index. */
void x1_drawRect2(Matrix4 *matrix, int color_index) {
    TransformParams transform;
    Vector4 positions[4];
    Zr2dVertex vertices[4];
    int i;

    debugScreenTransform(&transform, matrix);
    x1_transformVector(positions, vRect, 4, &transform);
    for (i = 0; i < 4; i++) {
        debugVertex(&vertices[i], positions[i].x, positions[i].y, DEBUG_DEPTH_FRONT, &col[color_index * 2 + 1]);
    }
    debugPrimDraw(DEBUG_PRIM_TRIANGLE_STRIP, vertices, 4);
}

/* Draws the box vBox transformed by matrix as a closed line, in the second colour of pair color_index. */
void x1_drawBox2(Matrix4 *matrix, int color_index) {
    TransformParams transform;
    Vector4 positions[5];
    Zr2dVertex vertices[5];
    int i;

    debugScreenTransform(&transform, matrix);
    x1_transformVector(positions, vBox, 5, &transform);
    for (i = 0; i < 5; i++) {
        debugVertex(&vertices[i], positions[i].x, positions[i].y, DEBUG_DEPTH_FRONT, &col[color_index * 2 + 1]);
    }
    debugPrimDraw(DEBUG_PRIM_LINE_STRIP, vertices, 5);
}

/*
 * Draws a circle of the given radius around the origin of matrix, as a closed
 * line loop of 16 segments in the second colour of pair color_index.
 */
void x1_drawCircle2(Matrix4 *matrix, float radius, int color_index) {
    TransformParams transform;
    Vector4 input;
    Vector4 centre;
    Zr2dVertex vertices[17];
    float angle;
    int segment;

    debugScreenTransform(&transform, matrix);
    input.x = 0.0f;
    input.y = 0.0f;
    input.z = 0.0f;
    input.w = 1.0f;
    x1_transformVector(&centre, &input, 1, &transform);
    angle = 0.0f;
    for (segment = 0; segment < 17; segment++) {
        debugVertex(&vertices[segment], centre.x + x1_xglSin(angle) * radius, centre.y + x1_xglCos(angle) * radius,
                    DEBUG_DEPTH_FRONT, &col[color_index * 2 + 1]);
        angle += 0.39269908f;
    }
    debugPrimDraw(DEBUG_PRIM_LINE_STRIP, vertices, 17);
}

/*
 * Draws a line from the origin to vector through transform, in the two colours of pair
 * color_index. The original gave the line the depth 2^32 minus the transformed depth, which
 * is beyond the depth range, so the line is drawn at the front.
 */
static void drawVectorWith(const Vector3 *vector, TransformParams *transform, int color_index) {
    Vector4 input[2];
    Vector4 output[2];
    Zr2dVertex vertices[2];
    int i;

    input[0].x = 0.0f;
    input[0].y = 0.0f;
    input[0].z = 0.0f;
    input[0].w = 1.0f;
    input[1].x = vector->x;
    input[1].y = vector->y;
    input[1].z = vector->z;
    input[1].w = 1.0f;
    x1_transformVector(output, input, 2, transform);
    for (i = 0; i < 2; i++) {
        debugVertex(&vertices[i], output[i].x, output[i].y, DEBUG_DEPTH_FRONT, &col[color_index * 2 + i]);
    }
    debugPrimDraw(DEBUG_PRIM_LINES, vertices, 2);
}

/* Draws a line from the origin to vector, transformed by matrix in screen space. */
void x1_drawVector2(const Vector3 *vector, Matrix4 *matrix, int color_index) {
    TransformParams transform;

    debugScreenTransform(&transform, matrix);
    drawVectorWith(vector, &transform, color_index);
}

/* Draws the same line as drawVector2, with the view of camera slot 0. The original passed
 * the address of its work area, which the port does not need. */
void x1_drawVector4S(const Vector3 *vector, Matrix4 *matrix, int color_index, void *work) {
    TransformParams transform;
    StudioCamera *camera;

    (void)work;
    x1_xglStudioGetCamera(&camera, 0);
    debugCameraTransform(&transform, camera, matrix);
    drawVectorWith(vector, &transform, color_index);
}

/*
 * Draws the ground grid vGridXZ, scaled by scale and transformed by matrix, in
 * the cCursor[0] colour. Draws nothing when a corner is outside the visible range.
 */
void x1_drawGrid(Matrix4 matrix, float scale) {
    Vector4 scale_vector;
    Matrix4 local_matrix;
    StudioCamera *camera;
    TransformParams transform;
    Vector4 positions[5];
    Zr2dVertex vertices[5];
    int vertex_index;

    x1_xglStudioGetCamera(&camera, 0);
    debugCameraTransform(&transform, camera, &local_matrix);
    scale_vector.x = scale;
    scale_vector.y = scale;
    scale_vector.z = scale;
    scale_vector.w = 1.0f;
    x1_xglMatrixStackLoad(matrix);
    x1_xglMatrixStackScale(&scale_vector.x);
    x1_xglMatrixStackSave(local_matrix);
    x1_transformVector(positions, vGridXZ, 5, &transform);
    for (vertex_index = 0; vertex_index < 5; vertex_index++) {
        if (!debugPointVisible(&positions[vertex_index]))
            return;
    }
    for (vertex_index = 0; vertex_index < 5; vertex_index++) {
        debugVertex(&vertices[vertex_index], positions[vertex_index].x, positions[vertex_index].y,
                    (uint32_t)zgs_console_to_uint(positions[vertex_index].z), &x1_cCursor[0]);
    }
    debugPrimDraw(DEBUG_PRIM_LINE_STRIP, vertices, 5);
}

/* Returns the first active studio camera among the first eight, or 0 when none is active. */
static StudioCamera *getCurrentCamera(void) {
    int camera_index;
    StudioCamera *camera;

    camera_index = 0;
    for (;;) {
        x1_xglStudioGetCamera(&camera, camera_index);
        camera_index++;
        if (camera->active != 0)
            return camera;
        if (camera_index >= 8)
            return 0;
    }
}

/*
 * Draws the axis markers vCursor around matrix, scaled by scale, using the
 * current camera. Draws nothing when the first point is outside the visible range.
 * The original read the first active camera without testing for none: the port draws
 * nothing then.
 */
void x1_drawAxis(Matrix4 matrix, float scale) {
    Vector4 scale_vector;
    Matrix4 local_matrix;
    StudioCamera *camera;
    TransformParams transform;
    Vector4 positions[6];
    Zr2dVertex vertices[6];
    int vertex_index;

    camera = getCurrentCamera();
    if (camera == 0)
        return;
    debugCameraTransform(&transform, camera, &local_matrix);
    scale_vector.x = scale;
    scale_vector.y = scale;
    scale_vector.z = scale;
    scale_vector.w = 1.0f;
    x1_xglMatrixStackLoad(matrix);
    x1_xglMatrixStackScale(&scale_vector.x);
    x1_xglMatrixStackSave(local_matrix);
    x1_transformVector(positions, vCursor, 6, &transform);
    if (!debugPointVisible(&positions[0]))
        return;
    /* The original's depth 0x7FFFFFFF is beyond the depth range: the axes are in front. */
    for (vertex_index = 0; vertex_index < 6; vertex_index++) {
        debugVertex(&vertices[vertex_index], positions[vertex_index].x, positions[vertex_index].y, 0x7FFFFFFFu,
                    &x1_cCursor[vertex_index]);
    }
    debugPrimDraw(DEBUG_PRIM_LINES, vertices, 6);
}

/*
 * Draws a circle around position, turned to face the camera, in the colour from
 * color_index. The radius is the absolute x offset from 2048 of the transformed point
 * (position->w, 0, 0). Like the original, it leaves matrix multiplied by the camera's
 * rotation.
 */
void x1_drawCircle3(const Vector4 *position, Matrix4 *matrix, int color_index) {
    StudioCamera *camera;
    Matrix rotation;
    Matrix product;
    TransformParams transform;
    Vector4 input;
    Vector4 centre;
    Vector4 edge;
    Zr2dVertex vertices[17];
    float radius;
    float angle;
    int segment;

    x1_xglStudioGetCamera(&camera, 0);
    debugCameraTransform(&transform, camera, matrix);
    input.x = position->x;
    input.y = position->y;
    input.z = position->z;
    input.w = 1.0f;
    x1_transformVector(&centre, &input, 1, &transform);
    /* Build the camera rotation (translation cleared, transposed) and apply it to matrix. */
    QuadwordCopyMatrix(&rotation, camera->cameraToWorldMatrix);
    rotation.elements[12] = 0.0f;
    rotation.elements[13] = 0.0f;
    rotation.elements[14] = 0.0f;
    x1_MATRIX_transpose3(rotation.rows);
    transform.local = &rotation.rows;
    __builtin_memcpy(product.rows, *matrix, sizeof(Matrix4));
    x1_xglMatrixMul(&product, &rotation, &product);
    __builtin_memcpy(*matrix, product.rows, sizeof(Matrix4));
    input.x = position->w;
    input.y = 0.0f;
    input.z = 0.0f;
    input.w = 1.0f;
    x1_transformVector(&edge, &input, 1, &transform);
    radius = fabsf(edge.x - 2048.0f);
    angle = 0.0f;
    for (segment = 0; segment < 17; segment++) {
        debugVertex(&vertices[segment], centre.x + x1_xglSin(angle) * radius, centre.y + x1_xglCos(angle) * radius,
                    DEBUG_DEPTH_FRONT, &col[color_index * 2 + 1]);
        angle += 0.39269908f;
    }
    debugPrimDraw(DEBUG_PRIM_LINE_STRIP, vertices, 17);
}

/* Prints label at the screen position of position, when that position is inside the visible range. */
void x1_drawTags(const Vector3 *position, Matrix4 *matrix, const char *label) {
    StudioCamera *camera;
    TransformParams transform;
    Vector4 input;
    Vector4 output;

    x1_xglStudioGetCamera(&camera, 0);
    debugCameraTransform(&transform, camera, matrix);
    input.x = position->x;
    input.y = position->y;
    input.z = position->z;
    input.w = 1.0f;
    x1_transformVector(&output, &input, 1, &transform);
    if (!debugPointVisible(&output))
        return;
    x1_xglFontDebugPrintf((int)((output.x - 2048.0f + 256.0f) * 0.5f), (int)((output.y - 2048.0f + 224.0f) * 0.5f),
                          label);
}

/* Draws a line from the origin to vector, transformed by matrix, with the active camera's view. */
void x1_drawVector4(const Vector3 *vector, Matrix4 *matrix, int color_index) {
    TransformParams transform;

    debugCameraTransform(&transform, x1_xglStudioGetActiveCamera(), matrix);
    drawVectorWith(vector, &transform, color_index);
}

/* Returns the distance between the two positions when it is below radius, otherwise -1. */
float x1_ball2point(const Vector4 *cursor_position, const Vector4 *actor_position, float radius) {
    Vector4 difference;
    float distance;

    difference.x = cursor_position->x - actor_position->x;
    difference.y = cursor_position->y - actor_position->y;
    difference.z = cursor_position->z - actor_position->z;
    x1_xglVectorLength(&distance, &difference);
    if (distance < radius)
        return distance;
    return -1.0f;
}

/* Returns the first actor in use and not flagged 8 at or below startIndex, or 0. */
Actor *x1_prevActor(int startIndex) {
    int i;

    for (i = startIndex; i >= 0; i--) {
        if (x1_actor[i].inUseId != 0 && !(x1_actor[i].flags & 8)) {
            return &x1_actor[i];
        }
    }
    return 0;
}

/* Returns the first actor in use and not flagged 8 at or above startIndex, or 0. */
Actor *x1_nextActor(int startIndex) {
    Actor *entry;
    int i;

    for (i = startIndex; i < ACTOR_COUNT; i++) {
        entry = &x1_actor[i];
        if (entry->inUseId != 0 && !(entry->flags & 8)) {
            return entry;
        }
    }
    return 0;
}

/*
 * Moves the cursor along the pad direction, taken in the camera's frame. R2
 * cycles the stick submode (0 to 2). The cursor moves only when the stick is
 * past 40 units.
 */
void x1_updateCursorMode1(void) {
    const struct CursorPadKeyResult *keys = &keyData;
    StudioCamera *camera;
    Vector4 *cursor_position;
    Vector4 direction;
    Vector4 transformed;
    Matrix4 camera_matrix;
    float direction_length;
    int submode;

    x1_xglStudioGetCamera(&camera, 0);
    cursor_position = &x1_cursor.position;
    if (keys->pressed & PAD_R2) {
        CursorState *cursor_base = &x1_cursor;
        cursor_base->follow++;
        if (cursor_base->follow >= 3)
            cursor_base->follow = 0;
    }

    direction_length = 0.0f;
    submode = x1_cursor.follow;
    switch (submode) {
    case 0:
        direction.x = (float)keys->flags[0];
        direction.y = (float)-keys->flags[1];
        direction.z = 0.0f;
        direction.w = 1.0f;
        break;
    case 1:
        direction.x = (float)keys->flags[0];
        direction.y = 0.0f;
        direction.z = 0.0f;
        direction.w = 1.0f;
        break;
    case 2:
        direction.x = 0.0f;
        direction.y = (float)-keys->flags[1];
        direction.z = 0.0f;
        direction.w = 1.0f;
        break;
    }

    x1_xglVectorLength(&direction_length, &direction);
    if (direction_length > 40.0f) {
        QuadwordCopyMatrix(camera_matrix, camera->cameraToWorldMatrix);
        camera_matrix[3][0] = 0.0f;
        camera_matrix[3][1] = 0.0f;
        camera_matrix[3][2] = 0.0f;
        x1_xglVectorMulMat(&transformed, camera_matrix, &direction);
        x1_xglVectorNormal(&transformed, &transformed);
        direction_length = x1_cursorDirectionLength;
        cursor_position->x += transformed.x * direction_length;
        cursor_position->y += transformed.y * direction_length;
        cursor_position->z += transformed.z * direction_length;
    }
}

/*
 * Actor picking: R1 and R2 step the selection through actors, the cursor follows
 * the selected actor, and the attached actor follows the cursor. Triangle
 * attaches an actor within 0.5 units of the cursor, or releases the attached one.
 */
void x1_updateCursorMode2(void) {
    XglPadRecord *pad;
    unsigned short keys;
    CursorState *state;
    StudioCamera *camera;
    Vector4 *cursor_position;
    Actor *selected_actor;
    Actor *candidate;
    Vector4 *actor_position;
    int count;

    selected_actor = 0;
    pad = &x1_PadData[1];
    x1_xglStudioGetCamera(&camera, 0);
    cursor_position = &x1_cursor.position;

    /* R1 selects the next actor and R2 the previous one, wrapping at the ends. */
    if (pad->pressed & PAD_R1) {
        state = &x1_cursor;
        selected_actor = x1_nextActor(state->actor_index);
        if (selected_actor == 0) {
            state->actor_index = 0;
        } else {
            state->actor_index = selected_actor->number + 1;
        }
    }
    if (pad->pressed & PAD_R2) {
        state = &x1_cursor;
        selected_actor = x1_prevActor(state->actor_index);
        if (selected_actor == 0) {
            state->actor_index = 63;
        } else {
            state->actor_index = selected_actor->number - 1;
        }
    }
    if (selected_actor != 0) {
        actor_position = &selected_actor->position;
        cursor_position->x = actor_position->x;
        cursor_position->y = actor_position->y;
        cursor_position->z = actor_position->z;
    }

    if (x1_cursor.attached_actor != 0) {
        if (x1_cursor.attach_state == 0) {
            keys = pad->buttons;
            actor_position = &x1_cursor.attached_actor->rotation;
            if (keys & PAD_UP) {
                x1_cursor.attach_offset.y += 1.0f / 30.0f;
            }
            if (keys & PAD_DOWN) {
                x1_cursor.attach_offset.y -= 1.0f / 30.0f;
            }
            if (keys & PAD_RIGHT) {
                actor_position->y += 3.14159265f / 120.0f;
            }
            if (keys & PAD_LEFT) {
                actor_position->y -= 3.14159265f / 120.0f;
            }
        }
    }

    pad = &x1_PadData[0];
    candidate = x1_cursor.attached_actor;
    if (candidate != 0) {
        if (pad->pressed & PAD_TRIANGLE) {
            selected_actor = candidate;
            x1_cursor.attached_actor = 0;
            selected_actor->velocity.x = 0.0f;
            selected_actor->velocity.y = 0.0f;
            selected_actor->velocity.z = 0.0f;
        } else if (x1_cursor.attach_state == 0) {
            selected_actor = candidate;
            actor_position = &selected_actor->position;
            actor_position->x = cursor_position->x + x1_cursor.attach_offset.x;
            actor_position->y = cursor_position->y + x1_cursor.attach_offset.y;
            actor_position->z = cursor_position->z + x1_cursor.attach_offset.z;
            if (mode_004DC5A8 == 0) {
                x1_ACT_updateSequence(selected_actor);
            }
        }
    } else if (pad->pressed & PAD_TRIANGLE) {
        float threshold;

        x1_cursor.attach_offset.x = 0.0f;
        x1_cursor.attach_offset.y = 0.0f;
        x1_cursor.attach_offset.z = 0.0f;
        threshold = x1_cursor.attach_offset.x;
        selected_actor = x1_actor;
        for (count = 63; count >= 0; selected_actor++, count--) {
            if (selected_actor->inUseId == 0) {
                continue;
            }
            if (selected_actor->flags & 8) {
                continue;
            }
            actor_position = &selected_actor->position;
            if (threshold <= x1_ball2point(cursor_position, actor_position, 0.5f)) {
                x1_cursor.attached_actor = selected_actor;
            }
        }
    }
}

/*
 * Plane cursor mode: both sticks move the cursor in the camera's plane, and the
 * camera or the tcamera translation follows depending on flag_04 and mode. Held
 * buttons turn the camera or change the height, and while Cross is held the
 * cursor snaps to the ground height from UnduGet when there is one.
 */
void x1_updateCursorModePlane(void) {
    const struct CursorPadKeyResult *keys;
    Vector4 stick;
    Vector4 direction;
    Matrix rotation;
    StudioCamera *active_camera;
    StudioCamera *camera;
    float length;
    float zero;
    float height;
    const char *height_format;
    const char *missing_format;
    Vector4 *position;

    keys = &keyData;
    x1_xglStudioGetCamera(&camera, 0);
    position = &x1_cursor.position;
    stick.x = (float)keys->flags[0];
    zero = 0.0f;
    stick.z = (float)keys->flags[1];
    stick.w = 1.0f;
    length = zero;
    stick.y = zero;
    x1_xglVectorLength(&length, &stick);
    if (length > 40.0f) {
        /* Copy the camera-to-world matrix and clear its translation, so it transforms a direction. */
        QuadwordCopyMatrix(&rotation, camera->cameraToWorldMatrix);
        rotation.elements[12] = zero;
        rotation.elements[13] = zero;
        rotation.elements[14] = zero;
        x1_xglVectorMulMat(&direction, rotation.rows, &stick);
        x1_xglVectorNormal(&stick, &stick);
        x1_xglVectorLength(&length, &stick);
        length *= cursorSpeed[x1_cursor.step];
        x1_xglVectorNormal(&direction, &direction);
        switch (x1_cursor.follow) {
        case 0:
            position->x += direction.x * length;
            position->y += direction.y * length;
            position->z += direction.z * length;
            active_camera = camera;
            (&active_camera->position.vector)->x += direction.x * length;
            (&active_camera->position.vector)->y += direction.y * length;
            (&active_camera->position.vector)->z += direction.z * length;
            break;
        case 1:
            position->x += direction.x * length;
            position->y += direction.y * length;
            position->z += direction.z * length;
            break;
        case 2:
            if (x1_cursor.mode == 0) {
                active_camera = camera;
                (&active_camera->position.vector)->x += direction.x * length;
                (&active_camera->position.vector)->y += direction.y * length;
                (&active_camera->position.vector)->z += direction.z * length;
            } else {
                *cameraTranslationAxis(x1_cursor.mode - 1) += direction.y * length;
            }
            break;
        }
    }
    stick.x = (float)keys->flags[2];
    stick.y = (float)-keys->flags[3];
    stick.w = 1.0f;
    length = 0.0f;
    stick.z = 0.0f;
    x1_xglVectorLength(&length, &stick);
    if (length > 40.0f) {
        /* Copy the camera-to-world matrix and clear its translation, so it transforms a direction. */
        QuadwordCopyMatrix(&rotation, camera->cameraToWorldMatrix);
        rotation.elements[12] = 0.0f;
        rotation.elements[13] = 0.0f;
        rotation.elements[14] = 0.0f;
        x1_xglVectorMulMat(&direction, rotation.rows, &stick);
        x1_xglVectorNormal(&stick, &stick);
        x1_xglVectorLength(&length, &stick);
        length *= cursorSpeed[x1_cursor.step];
        x1_xglVectorNormal(&direction, &direction);
        switch (x1_cursor.follow) {
        case 0:
            position->x += direction.x * length;
            position->y += direction.y * length;
            position->z += direction.z * length;
            break;
        case 1:
            position->x += direction.x * length;
            position->y += direction.y * length;
            position->z += direction.z * length;
            active_camera = camera;
            (&active_camera->position.vector)->x += direction.x * length;
            (&active_camera->position.vector)->y += direction.y * length;
            (&active_camera->position.vector)->z += direction.z * length;
            break;
        case 2:
            if (x1_cursor.mode == 0) {
                active_camera = camera;
                (&active_camera->position.vector)->x += direction.x * length;
                (&active_camera->position.vector)->y += direction.y * length;
                (&active_camera->position.vector)->z += direction.z * length;
            } else {
                *cameraTranslationAxis(x1_cursor.mode - 1) += direction.y * length;
            }
            break;
        }
    }
    if (keys->held & PAD_RIGHT) {
        (&camera->rotation.vector)->z -= x1_cursorPlaneRotateDecrement;
    }
    if (keys->held & PAD_LEFT) {
        (&camera->rotation.vector)->z += x1_cursorPlaneRotateIncrement;
    }
    length = cursorSpeed[x1_cursor.step];
    if (keys->held & PAD_L1) {
        position->y += length;
        (&camera->position.vector)->y += length;
    }
    if ((unsigned short)(keys->held & PAD_L2)) {
        position->y -= length;
        (&camera->position.vector)->y -= length;
    }
    if (keys->held & PAD_CROSS) {
        height = x1_UnduGet(position->x, position->z);
        if (height != GROUND_HEIGHT_NONE) {
            height_format = x1_mapHeightFormat;
            position->y = height;
            x1_xglFontDebugPrintf(4, 0xC4, height_format, (double)(height));
        } else {
            missing_format = x1_mapHoleHeightText;
            x1_xglFontDebugPrintf(4, 0xC4, missing_format, (double)(height));
        }
        if (x1_cursor.attached_actor != 0) {
            position->y -= x1_cursor.attach_offset.y;
        }
    }
}

/*
 * Cursor mode 0: moves the cursor and camera from both sticks, like
 * updateCursorModePlane with the stick pairs swapped. Left and Right turn the camera.
 */
void x1_updateCursorMode0(void) {
    const struct CursorPadKeyResult *keys;
    Vector4 stick;
    Vector4 direction;
    Matrix rotation;
    StudioCamera *active_camera;
    StudioCamera *camera;
    float length;
    float zero;
    float height;
    const char *height_format;
    const char *missing_format;
    Vector4 *position;

    keys = &keyData;
    x1_xglStudioGetCamera(&camera, 0);
    position = &x1_cursor.position;
    stick.x = (float)keys->flags[2];
    zero = 0.0f;
    stick.z = (float)keys->flags[3];
    stick.w = 1.0f;
    length = zero;
    stick.y = zero;
    x1_xglVectorLength(&length, &stick);
    if (length > 40.0f) {
        /* Copy the camera-to-world matrix and clear its translation, so it transforms a direction. */
        QuadwordCopyMatrix(&rotation, camera->cameraToWorldMatrix);
        rotation.elements[12] = zero;
        rotation.elements[13] = zero;
        rotation.elements[14] = zero;
        x1_xglVectorMulMat(&direction, rotation.rows, &stick);
        x1_xglVectorNormal(&stick, &stick);
        x1_xglVectorLength(&length, &stick);
        length *= cursorSpeed[x1_cursor.step];
        x1_xglVectorNormal(&direction, &direction);
        switch (x1_cursor.follow) {
        case 0:
            position->x += direction.x * length;
            position->y += direction.y * length;
            position->z += direction.z * length;
            active_camera = camera;
            (&active_camera->position.vector)->x += direction.x * length;
            (&active_camera->position.vector)->y += direction.y * length;
            (&active_camera->position.vector)->z += direction.z * length;
            break;
        case 1:
            position->x += direction.x * length;
            position->y += direction.y * length;
            position->z += direction.z * length;
            break;
        case 2:
            if (x1_cursor.mode == 0) {
                active_camera = camera;
                (&active_camera->position.vector)->x += direction.x * length;
                (&active_camera->position.vector)->y += direction.y * length;
                (&active_camera->position.vector)->z += direction.z * length;
            } else {
                *cameraTranslationAxis(x1_cursor.mode - 1) += direction.y * length;
            }
            break;
        }
    }
    stick.x = (float)keys->flags[0];
    stick.y = (float)-keys->flags[1];
    stick.w = 1.0f;
    length = 0.0f;
    stick.z = 0.0f;
    x1_xglVectorLength(&length, &stick);
    if (length > 40.0f) {
        /* Copy the camera-to-world matrix and clear its translation, so it transforms a direction. */
        QuadwordCopyMatrix(&rotation, camera->cameraToWorldMatrix);
        rotation.elements[12] = 0.0f;
        rotation.elements[13] = 0.0f;
        rotation.elements[14] = 0.0f;
        x1_xglVectorMulMat(&direction, rotation.rows, &stick);
        x1_xglVectorNormal(&stick, &stick);
        x1_xglVectorLength(&length, &stick);
        length *= cursorSpeed[x1_cursor.step];
        x1_xglVectorNormal(&direction, &direction);
        switch (x1_cursor.follow) {
        case 0:
            position->x += direction.x * length;
            position->y += direction.y * length;
            position->z += direction.z * length;
            break;
        case 1:
            if (x1_cursor.mode == 0) {
                position->x += direction.x * length;
                position->y += direction.y * length;
                position->z += direction.z * length;
                break;
            }
            position->x += direction.x * length;
            position->y += direction.y * length;
            position->z += direction.z * length;
            active_camera = camera;
            (&active_camera->position.vector)->x += direction.x * length;
            (&active_camera->position.vector)->y += direction.y * length;
            (&active_camera->position.vector)->z += direction.z * length;
            break;
        case 2:
            if (x1_cursor.mode == 0) {
                active_camera = camera;
                (&active_camera->position.vector)->x += direction.x * length;
                (&active_camera->position.vector)->y += direction.y * length;
                (&active_camera->position.vector)->z += direction.z * length;
            } else {
                *cameraTranslationAxis(x1_cursor.mode - 1) += direction.y * length;
            }
            break;
        }
    }
    if (keys->held & PAD_RIGHT) {
        (&camera->rotation.vector)->z -= x1_cursorMode0RotateDecrement;
    }
    if (keys->held & PAD_LEFT) {
        (&camera->rotation.vector)->z += x1_cursorMode0RotateIncrement;
    }
    length = cursorSpeed[x1_cursor.step];
    if (keys->held & PAD_L1) {
        position->y += length;
        (&camera->position.vector)->y += length;
    }
    if ((unsigned short)(keys->held & PAD_L2)) {
        position->y -= length;
        (&camera->position.vector)->y -= length;
    }
    if (keys->held & PAD_CROSS) {
        height = x1_UnduGet(position->x, position->z);
        if (height != GROUND_HEIGHT_NONE) {
            height_format = x1_mapHeightFormat;
            position->y = height;
            x1_xglFontDebugPrintf(4, 0xC4, height_format, (double)(height));
        } else {
            missing_format = x1_mapHoleHeightText;
            x1_xglFontDebugPrintf(4, 0xC4, missing_format, (double)(height));
        }
        if (x1_cursor.attached_actor != 0) {
            position->y -= x1_cursor.attach_offset.y;
        }
    }
}

/*
 * Sets up the camera for the current cursor mode: its view is locked to the
 * cursor, and the tcamera translation is set for modes 1 to 3.
 */
void x1_changeCameraMode(void) {
    StudioCamera *camera;
    Vector4 difference;
    Vector4 *camera_position;
    float distance;
    CursorState *state;
    int mode;

    x1_xglStudioGetCamera(&camera, 0);
    state = &x1_cursor;
    camera_position = &camera->position.vector;
    difference.x = state->position.x - camera_position->x;
    difference.y = state->position.y - camera_position->y;
    difference.z = state->position.z - camera_position->z;
    x1_xglVectorLength(&distance, &difference);
    if (distance < 1.0f) {
        distance = 1.0f;
    }
    mode = state->mode;
    (&camera->rotation.vector)->z = 0.0f;
    state->follow = 0;
    if (mode != 4) {
        x1_tcamera[0].mode[CAMERA_CHANNEL_VIEW] = CAMERA_MODE_CONSTANT;
        x1_tcamera[0].view.constant.reference_mode = 1;
        x1_tcamera[0].view.constant.reference_position = &state->position;
        x1_tcamera[0].view.constant.offset.y = 0.0f;
        x1_tcamera[0].view.constant.offset.z = 0.0f;
        x1_tcamera[0].view.constant.offset.x = 0.0f;
    }
    switch (mode) {
    case 0:
        x1_cursor.follow = 2;
        x1_tcamera[0].mode[CAMERA_CHANNEL_TRANSLATE] = CAMERA_MODE_IDLE;
        break;
    case 2: {
        float translationDistance = distance;
        x1_tcamera[0].mode[CAMERA_CHANNEL_TRANSLATE] = CAMERA_MODE_CONSTANT;
        x1_tcamera[0].translate.constant.reference_mode = 1;
        x1_tcamera[0].translate.constant.reference_position = &x1_cursor.position;
        x1_tcamera[0].translate.constant.offset.y = translationDistance;
        x1_tcamera[0].translate.constant.offset.z = 0.0f;
        x1_tcamera[0].translate.constant.offset.x = 0.0f;
        break;
    }
    case 3:
        x1_tcamera[0].mode[CAMERA_CHANNEL_TRANSLATE] = CAMERA_MODE_CONSTANT;
        x1_tcamera[0].translate.constant.reference_position = &x1_cursor.position;
        x1_tcamera[0].translate.constant.offset.z = -distance;
        x1_tcamera[0].translate.constant.offset.x = 0.0f;
        x1_tcamera[0].translate.constant.offset.y = 0.0f;
        x1_tcamera[0].translate.constant.reference_mode = 1;
        break;
    case 1:
        x1_tcamera[0].mode[CAMERA_CHANNEL_TRANSLATE] = CAMERA_MODE_CONSTANT;
        x1_tcamera[0].translate.constant.reference_position = &x1_cursor.position;
        x1_tcamera[0].translate.constant.offset.x = -distance;
        x1_tcamera[0].translate.constant.offset.y = 0.0f;
        x1_tcamera[0].translate.constant.offset.z = 0.0f;
        x1_tcamera[0].translate.constant.reference_mode = 1;
        /* fall through */
    case 4:
        if (x1_cursor.callback != 0) {
            x1_tcamera[0].mode[CAMERA_CHANNEL_TRANSLATE] = CAMERA_MODE_IDLE;
            x1_tcamera[0].mode[CAMERA_CHANNEL_VIEW] = CAMERA_MODE_IDLE;
        } else {
            x1_cursor.mode = 0;
            x1_changeCameraMode();
        }
        break;
    }
}

/*
 * Reads the pad for tool mode 0 to 3 and updates the cursor. Circle or Square
 * with Up and Down cycles the cursor mode; otherwise Up and Down change the step.
 * L3 zeroes the cursor, R3 resets the camera, and R1 and R2 cycle the camera follow mode.
 */
void x1_updateCursor(int mode) {
    struct CursorPadKeyResult *keys;
    int plane;
    int selected;
    StudioCamera *camera;
    Vector4 *position;
    Vector4 *camera_position;
    StudioCamera *reset_camera;
    char text[0x100];
    const char *position_format;
    const char *camera_format;

    keys = &keyData;
    switch (mode) {
    case 0:
        toolFlags = 0;
        x1_PAD_getKey(keys, 0, 0xF7FF);
        break;
    case 1:
        toolFlags = 1;
        x1_PAD_getKey(keys, 0, 0x600);
        break;
    case 2:
        toolFlags = 1;
        x1_PAD_getKey(keys, 0, 0x400);
        break;
    case 3:
        toolFlags = 0;
        x1_PAD_getKey(keys, 0, 0x57BF);
        break;
    }
    if ((keys->held & (PAD_CIRCLE | PAD_SQUARE)) != 0) {
        if (x1_cursorMode < 0) {
            x1_cursorMode = x1_cursor.mode;
        }
        if (keys->pressed & PAD_UP) {
            x1_cursorMode += 1;
        }
        if (keys->pressed & PAD_DOWN) {
            x1_cursorMode -= 1;
        }
        if (x1_cursorMode < 0) {
            x1_cursorMode = 4;
        }
        if (x1_cursorMode >= 5) {
            x1_cursorMode = 0;
        }
    } else {
        if (x1_cursorMode >= 0) {
            x1_cursor.mode = x1_cursorMode;
            x1_changeCameraMode();
            x1_cursorMode = -1;
        }
        if (keys->pressed & PAD_UP) {
            x1_cursor.step += 1;
        }
        if (keys->pressed & PAD_DOWN) {
            x1_cursor.step -= 1;
        }
        x1_cursor.step = x1_cursor.step & 7;
    }
    position = &x1_cursor.position;
    x1_xglStudioGetCamera(&camera, 0);
    if ((keys->pressed & PAD_L3) != 0) {
        position->x = 0.0f;
        position->y = 0.0f;
        position->z = 0.0f;
    }
    if (keys->pressed & PAD_R3) {
        reset_camera = camera;
        (&reset_camera->position.vector)->y = 0.0f;
        (&reset_camera->position.vector)->z = 4.0f;
        (&reset_camera->position.vector)->x = 0.0f;
    }
    if (keys->pressed & PAD_R1) {
        x1_cursor.follow -= 1;
    }
    if (keys->pressed & PAD_R2) {
        x1_cursor.follow += 1;
    }
    plane = x1_cursor.follow;
    if (plane < 0) {
        x1_cursor.follow = 2;
        plane = 2;
    }
    if (!(plane < 3)) {
        x1_cursor.follow = 0;
    }
    if (x1_cursor.mode != 4) {
        switch (x1_cursor.mode) {
        case 0:
        case 1:
        case 3: x1_updateCursorMode0(); break;
        case 2: x1_updateCursorModePlane(); break;
        }
        x1_updateCursorMode2();
        if (toolFlags == 0) {
            camera_position = &camera->position.vector;
            position_format = x1_cursorPositionFormat;
            sprintf(text, position_format, (double)(position->x), (double)(position->y), (double)(position->z));
            x1_xglFontDebugPrintf(0xAA, 0xAA, text);
            camera_format = x1_cameraPositionFormat;
            sprintf(text, camera_format, (double)(camera_position->x), (double)(camera_position->y),
                    (double)(camera_position->z));
            x1_xglFontDebugPrintf(0xAA, 0xC6, text);
        }
    } else {
        if (x1_cursor.callback != 0) {
            x1_cursor.callback(x1_cursor.callback_argument);
        }
    }
    selected = x1_cursorMode;
    if (selected < 0) {
        selected = x1_cursor.mode;
    }
    if (toolFlags == 0) {
        x1_xglFontDebugPrintf(4, 0xB4, x1_cursorModeSpeedFormat, cursorModeName[selected], x1_cursor.follow, x1_cursor.step + 1);
    }
}

void x1_drawCursor(void) {
    Matrix4 matrix;
    Vector4 *position;

    position = &x1_cursor.position;
    position->w = 1.0f;
    x1_xglMatrixStackUnit();
    x1_xglMatrixStackTrans(&position->x);
    x1_xglMatrixStackSave(matrix);
    x1_drawAxis(matrix, 1.0f);
}

/*
 * Resets the cameras (camera 0 active), points the tcamera view at the cursor and
 * puts the cursor at the origin in mode 0.
 */
void x1_initCursor(void) {
    int camera_index;
    StudioCamera *camera;
    StudioCamera *current;
    Vector4 *cursor_position;
    CursorState *state;

    for (camera_index = 0; camera_index < 8; camera_index++) {
        x1_xglStudioGetCamera(&camera, camera_index);
        current = camera;
        if (camera_index == 0) {
            current->active = 1;
            current->state = 1;
        } else {
            current->active = 0;
        }
    }

    cursor_position = &x1_cursor.position;
    x1_tcamera[0].mode[CAMERA_CHANNEL_VIEW] = CAMERA_MODE_CONSTANT;
    x1_tcamera[0].view.constant.reference_position = cursor_position;
    state = &x1_cursor;
    x1_tcamera[0].view.constant.offset.x = 0.0f;
    x1_tcamera[0].view.constant.offset.y = 0.0f;
    x1_tcamera[0].view.constant.offset.z = 0.0f;
    x1_tcamera[0].view.constant.reference_mode = 1;
    state->step = 3;
    x1_cursorMode = -1;
    state->position.x = 0.0f;
    state->position.y = 0.0f;
    state->position.z = 0.0f;
    state->mode = CURSOR_MODE_0;
    state->follow = 2;
    x1_changeCameraMode();
}

/* Prints a 4x4 matrix as four text rows starting at (x, y), 8 pixels apart. */
static void printM(int x, int y, const Matrix4 matrix) {
    char buffer[256];
    int row;

    for (row = 0; row < 4; row++) {
        sprintf(buffer, x1_matrixRowFormat, matrix[row][0], matrix[row][1], matrix[row][2], matrix[row][3]);
        x1_xglFontDebugPrintf(x, y, buffer);
        y += 8;
    }
}

/*
 * Debug view of the map model's parts. Up and Down step the selected part index,
 * which is shown with its matrix; the selected part's visibility toggles every 16 calls.
 */
void x1_MAP_serach(void) {
    SubMapLoadState *map;
    NmlModel *model;
    XglPadRecord *mapPad;
    const Matrix4 *matrices;
    char buffer[256];

    map = x1_GameLoopState.map;
    mapPad = &x1_PadData[1];
    visible_0++;
    if (map != 0) {
        model = map->lex_file;
        if (model != 0) {
            matrices = nmlModelDataAt(model, model->weightedMatrixOffset);
            if (mapPad->repeated & PAD_DOWN) {
                x1_nmlModelSetPartsVisible(model, partsIndex, 1);
                visible_0 = 0;
                partsIndex--;
            }

            if (mapPad->repeated & PAD_UP) {
                x1_nmlModelSetPartsVisible(model, partsIndex, 1);
                visible_0 = 0;
                partsIndex++;
            }

            if (partsIndex < 0)
                partsIndex = 0;
            /* The original printed the matrix at any index Up reached, past the last part too,
             * and so read beyond the model's matrices. The port prints it only for a part of
             * the model. */
            if (partsIndex < model->partCount)
                printM(0x20, 0x40, matrices[partsIndex]);
            sprintf(buffer, x1_partsIndexFormat, partsIndex);
            x1_xglFontDebugPrintf(8, 0x20, buffer);
            x1_nmlModelSetPartsVisible(model, partsIndex, (visible_0 >> 4) & 1);
        }
    }
}

/*
 * Per-frame debug update. Triangle with Select toggles mode_004DC5A8; in mode 1
 * the game update runs too. The cursor is then updated and drawn.
 */
void x1_EvtTools(void) {
    if ((x1_PadData[0].pressed & PAD_TRIANGLE) && (x1_PadData[0].buttons & PAD_SELECT)) {
        mode_004DC5A8 = (mode_004DC5A8 + 1) & 1;
    }
    x1_MAP_serach();
    if (mode_004DC5A8 == 1) {
        x1_JTHREAD_cntl();
        x1_PLAY_ctrl();
    }
    x1_TCAMERA_update();
    if (mode_004DC5A8 == 1) {
        x1_ACT_update();
        x1_MAP_updateUnit();
    }
    x1_updateCursor(0);
    x1_drawCursor();
}

/*
 * Loads the light table from the studio light: entries 0 to 2 from the colours of
 * light 0, entry 3 from the ambient colour and entry 4 from the clear colour.
 * Directions in lightDir come from light 0.
 */
void x1_initLight3(void) {
    StudioLight *light;
    StudioLight *l;
    StudioLight *source;
    Vector4 *slot;
    Vector4 *colour;
    Vector4 *direction;
    float sum;
    int i;
    int filled;

    x1_xglStudioGetLight(&light);
    l = light;
    slot = &lightCol[3].vector;
    slot->x = l->ambient_color.x;
    slot->y = l->ambient_color.y;
    slot->z = l->ambient_color.z;
    sum = slot->x + slot->y + slot->z;
    slot->w = sum / 3.0f;
    colour = &lightCol[0].vector;
    i = 0;
    do {
        filled = i + 1;
        source = l;
        colour->x = source->lights[0].color.x;
        colour->y = source->lights[0].color.y;
        colour->z = source->lights[0].color.z;
        colour->w = (colour->x + colour->y + colour->z) / 3.0f;
        colour++;
        i = filled;
    } while (filled < 3);
    slot = &lightCol[4].vector;
    slot->x = (float)x1_ClearEnv.value.color_r / 255.0f;
    slot->y = (float)x1_ClearEnv.value.color_g / 255.0f;
    slot->z = (float)x1_ClearEnv.value.color_b / 255.0f;
    slot->w = (slot->x + slot->y + slot->z) / 3.0f;
    slot = &lightCol[5].vector;
    slot->w = (slot->x + slot->y + slot->z) / 3.0f;
    source = l;
    i = 0;
    do {
        direction = &lightDir[i];
        direction->x = source->lights[0].direction.x;
        direction->y = source->lights[0].direction.y;
        if (direction->y >= 0.0f) {
            direction->y = 1.0f;
        } else {
            direction->y = -1.0f;
        }
        l = source;
        direction->z = source->lights[0].direction.z;
    } while (++i < 3);
}

/*
 * Loads the same light table as initLight3, reading the colours and directions
 * of lights 0 to 2 in turn.
 */
void x1_initLight2(void) {
    StudioLight *light;
    StudioLight *source;
    Vector4 *destination;
    Vector4 *direction;
    float *walk;
    int i;

    x1_xglStudioGetLight(&light);
    source = light;
    destination = &lightCol[3].vector;
    destination->x = source->ambient_color.x;
    destination->y = source->ambient_color.y;
    destination->z = source->ambient_color.z;
    destination->w = (destination->x + destination->y + destination->z) / 3.0f;

    for (i = 0; i < 3; i++) {
        float lred;
        float lgreen;
        float lblue;

        float *walk;

        destination = &lightCol[i].vector;
        walk = &source->lights[i].color.z;
        lred = walk[-2];
        destination->x = lred;
        lgreen = walk[-1];
        destination->y = lgreen;
        lblue = walk[0];
        destination->w = (lred + lgreen + lblue) / 3.0f;
        destination->z = lblue;
    }

    destination = &lightCol[4].vector;
    destination->x = (float)x1_ClearEnv.value.color_r / 255.0f;
    destination->y = (float)x1_ClearEnv.value.color_g / 255.0f;
    destination->z = (float)x1_ClearEnv.value.color_b / 255.0f;
    destination->w = (destination->x + destination->y + destination->z) / 3.0f;

    destination = &lightCol[5].vector;
    destination->w = (destination->x + destination->y + destination->z) / 3.0f;

    walk = &source->lights[0].direction.z;
    i = 0;
    do {
        float dgreen;

        direction = &lightDir[i];
        direction->x = walk[-2];
        dgreen = walk[-1];
        direction->y = dgreen;
        if (dgreen >= 0.0f)
            direction->y = 1.0f;
        else
            direction->y = -1.0f;
        direction->z = walk[0];
        walk += 8;
    } while (++i < 3);
}

/*
 * Normalises the three directions in lightDir, derives their z from the unit
 * length, and sends the light colours and directions to the studio light.
 */
void x1_initLight(void) {
    StudioLight *light;
    Vector4 direction;
    int lightIndex;

    x1_xglStudioGetLight(&light);
    lightIndex = 0;
    do {
        Vector4 *source = &lightDir[lightIndex];

        if (__builtin_sqrtf((source->x * source->x) + (source->y * source->y)) > 1.0f) {
            float angle = atan2f(source->x, source->y);
            source->x = x1_xglSin(angle);
            source->y = x1_xglCos(angle);
        }

        direction.x = source->x;
        direction.y = source->y;
        direction.z = zgs_console_sqrt(1.0f - ((direction.x * direction.x) + (direction.y * direction.y)));
        if (source->z < 0.0f)
            direction.z = -direction.z;

        x1_xglLightIntensityParallel(light, lightIndex, &lightCol[lightIndex].light.quadword);
        x1_xglLightDirection(light, lightIndex, &direction);
    } while (++lightIndex < 3);

    x1_xglLightIntensityAmbient(light, &lightCol[3].light.quadword);
}

/*
 * Light editor for the debug view. Selects one of six lights or colour entries
 * (lightIndex 0 to 5) and a colour channel, edits the colour, and aims the
 * selected light's direction. The result goes to the studio light, the clear
 * colour or the stage colour. The light table and direction widget are drawn
 * every call.
 */
void x1_updateLight(int mode) {
    const struct CursorPadKeyResult *keys = &keyData;
    Matrix4 matrix;
    Matrix4 cameraMatrix;
    Vector4 stick;
    AlignedVector4 direction;
    Vector4 barScale;
    AlignedVector4 barPosition;
    Vector4 translation;
    char text[256];
    Vector3 flat;
    Vector3 shown;
    XglLightVector intensity;
    char dumpText[128];
    float stickLength;
    StudioLight *light;
    StudioLight *dumpLight;
    float horizontal;
    float level;
    StudioCamera *camera;
    Vector4 *source;
    float *component;
    int baseX;
    int i;
    int j;
    int k;

    switch (mode) {
    case 0: x1_PAD_getKey(&keyData, 0, 0xf7ff); break;
    case 1: x1_PAD_getKey(&keyData, 0, 0xf6ff); break;
    }

    /* Without Circle or Square, the pad selects a light and edits its colour. */
    if ((keys->held & (PAD_CIRCLE | PAD_SQUARE)) == 0) {
        float limit;

        limit = 1.0f;

        if ((keys->pressed & PAD_R2) != 0) {
            lightColIndex = 3;
            lightIndex++;
        }
        if ((keys->pressed & PAD_R1) != 0) {
            lightColIndex = 3;
            lightIndex--;
        }
        if (lightIndex < 0)
            lightIndex = 5;
        lightIndex = lightIndex >= 6 ? 0 : lightIndex;
        if (keys->pressed & PAD_UP)
            lightColIndex -= 1;
        if (keys->pressed & PAD_DOWN)
            lightColIndex++;
        if (lightColIndex < 0)
            lightColIndex = 3;
        if (lightColIndex >= 4)
            lightColIndex = 0;
        /*
         * Right and Left add or subtract 0.01 to the selected channel, clamped to
         * 0 to limit. Channel 3 edits red, green and blue together. Component 3
         * always holds their average.
         */
        component = lightCol[lightIndex].components + lightColIndex;
        if (lightIndex == 5)
            limit = 10.0f;
        if (lightColIndex == 3) {
            float total = 0.0f;

            for (i = 0; i < 3; i++) {
                float *value = lightCol[lightIndex].components + i;

                if (keys->held & PAD_RIGHT)
                    *value += 0.01f;
                if (keys->held & PAD_LEFT)
                    *value -= 0.01f;
                level = *value;
                if (level < 0.0f) {
                    *value = 0.0f;
                    level = *value;
                }
                if (limit < level) {
                    *value = limit;
                    level = limit;
                }
                total += level;
            }
            lightCol[lightIndex].components[3] = total / 3.0f;
        } else {
            float total;

            if (keys->held & PAD_RIGHT)
                *component += 0.01f;
            if (keys->held & PAD_LEFT)
                *component -= 0.01f;
            level = *component;
            if (level < 0.0f) {
                *component = 0.0f;
                level = *component;
            }
            if (limit < level) {
                *component = limit;
                level = limit;
            }
            for (total = 0.0f, i = 0; i < 3; i++)
                total += lightCol[lightIndex].components[i];
            lightCol[lightIndex].components[3] = total / 3.0f;
        }
    } else if (keys->held & PAD_CIRCLE) {
        /* Circle: R1 toggles the panel offset, Up and Down change the light speed. */
        if (keys->pressed & PAD_R1)
            if (lightStateOffset != 0)
                lightStateOffset = 0;
            else
                lightStateOffset = -380;
        if (keys->pressed & PAD_DOWN)
            lightSpeed -= 1;
        if (keys->pressed & PAD_UP)
            lightSpeed += 1;
        lightSpeed &= 3;
    }

    /* keys->flags[2] and flags[3] turn the selected light direction; L3 flips its y sign. */
    source = &lightDir[lightIndex];
    if ((keys->pressed & PAD_L3) != 0)
        source->y = -source->y;

    stick.x = (float)keys->flags[2];
    stick.y = 0.0f;
    stick.z = (float)keys->flags[3];
    stick.w = 1.0f;
    x1_xglVectorLength(&stickLength, &stick);
    x1_xglVectorNormal(&stick, &stick);
    if (stickLength > 40.0f && source->w != 0.0f) {
        source->x += stick.x * x1_lightSpeedTbl[lightSpeed];
        source->z += stick.z * x1_lightSpeedTbl[lightSpeed];
        if (__builtin_sqrtf(source->x * source->x + source->z * source->z) > 1.0f) {
            float angle = atan2f(source->x, source->z);
            source->x = x1_xglSin(angle);
            source->z = x1_xglCos(angle);
        }
    }

    horizontal = 1.0f - (source->x * source->x + source->z * source->z);
    direction.x = source->x;
    direction.y = zgs_console_sqrt(horizontal);
    direction.z = source->z;
    if (source->y < 0.0f)
        direction.y = -direction.y;
    x1_xglVectorLength(&stickLength, &direction);

    /* Draws the light direction through the camera matrix translated 5 units along z, with its rotation reset to
     * identity. */
    x1_xglStudioFlushActiveCamera();
    camera = x1_xglStudioGetActiveCamera();
    translation.x = 0.0f;
    translation.y = 0.0f;
    translation.z = 5.0f;
    translation.w = 1.0f;
    QuadwordCopyMatrix(cameraMatrix, camera->cameraToWorldMatrix);
    x1_xglMatrixStackUnit();
    x1_xglMatrixStackMul(cameraMatrix);
    x1_xglMatrixStackTrans(&translation.x);
    x1_xglMatrixStackSave(cameraMatrix);
    cameraMatrix[0][0] = 1.0f;
    cameraMatrix[0][1] = 0.0f;
    cameraMatrix[0][2] = 0.0f;
    cameraMatrix[0][3] = 0.0f;
    cameraMatrix[1][0] = 0.0f;
    cameraMatrix[1][1] = 1.0f;
    cameraMatrix[1][2] = 0.0f;
    cameraMatrix[1][3] = 0.0f;
    cameraMatrix[2][0] = 0.0f;
    cameraMatrix[2][1] = 0.0f;
    cameraMatrix[2][2] = 1.0f;
    cameraMatrix[2][3] = 0.0f;
    shown.x = direction.x;
    shown.y = direction.y;
    shown.z = direction.z;
    x1_drawVector4(&shown, &cameraMatrix, 0);

    stick.x = lightCol[lightIndex].components[0];
    stick.y = lightCol[lightIndex].components[1];
    stick.z = lightCol[lightIndex].components[2];
    stick.w = 1.0f;
    /* Lights 0 to 2 and ambient go to the studio light; 4 and 5 are the clear and stage colours. */
    switch (lightIndex) {
    case 0:
    case 1:
    case 2:
        x1_xglStudioGetLight(&light);
        intensity.value = stick;
        x1_xglLightIntensityParallel(light, lightIndex, &intensity.quadword);
        x1_xglLightDirection(light, lightIndex, &direction);
        break;
    case 3:
        x1_xglStudioGetLight(&light);
        intensity.value = stick;
        x1_xglLightIntensityAmbient(light, &intensity.quadword);
        break;
    case 4:
        x1_ClearEnv.value.color_r = (unsigned int)zgs_console_to_uint(stick.x * 255.0f);
        x1_ClearEnv.value.color_g = (unsigned int)zgs_console_to_uint(stick.y * 255.0f);
        x1_ClearEnv.value.color_b = (unsigned int)zgs_console_to_uint(stick.z * 255.0f);
        break;
    case 5:
        x1_GameLoopState.map_color.x = lightCol[5].components[0];
        x1_GameLoopState.map_color.y = lightCol[5].components[1];
        x1_GameLoopState.map_color.z = lightCol[5].components[2];
        break;
    }

    baseX = 192 + lightStateOffset / 2;
    sprintf(text, x1_lightSpeedFormat, 1 + lightSpeed);
    x1_xglFontDebugPrintf(baseX, 160, text);
    sprintf(text, x1_rgbColorFormat, stick.x, stick.y, stick.z);
    x1_xglFontDebugPrintf(baseX, 170, text);
    sprintf(text, x1_directionVectorFormat, direction.x, direction.y, direction.z);
    x1_xglFontDebugPrintf(baseX, 198, text);

    baseX = 200 + lightStateOffset / 2;
    x1_xglFontDebugPrintf(baseX, 88, x1_ambientText);
    x1_xglFontDebugPrintf(baseX + 4, 114, x1_backgroundText);
    x1_xglFontDebugPrintf(baseX, 140, x1_mapText);
    stick.x = 116.0f;
    stick.y = 56.0f;
    stick.z = 1.0f;
    stick.w = 1.0f;
    direction.x = (float)lightStateOffset + 196.0f;
    direction.y = 192.0f - (float)lightIndex * 51.0f;
    direction.z = 0.0f;
    direction.w = 1.0f;
    x1_xglMatrixStackUnit();
    x1_xglMatrixStackTrans(&direction.x);
    x1_xglMatrixStackScale(&stick.x);
    x1_xglMatrixStackSave(matrix);
    x1_drawBox2(&matrix, 6);

    stick.x = 6.0f;
    stick.y = 6.0f;
    stick.z = 1.0f;
    stick.w = 1.0f;
    direction.x = (float)lightStateOffset + 196.0f;
    direction.y = 192.0f - (float)lightIndex * 51.0f + 12.0f - (float)lightColIndex * 12.0f;
    direction.z = 0.0f;
    direction.w = 1.0f;
    x1_xglMatrixStackUnit();
    x1_xglMatrixStackTrans(&direction.x);
    x1_xglMatrixStackRotZ(3.14159265f / 4.0f);
    x1_xglMatrixStackScale(&stick.x);
    x1_xglMatrixStackSave(matrix);
    x1_drawBox2(&matrix, 6);

    stick.x = 24.0f;
    stick.y = 24.0f;
    stick.z = 1.0f;
    stick.w = 1.0f;
    direction.y = 192.0f;
    direction.x = (float)lightStateOffset + 166.0f;
    direction.z = 0.0f;
    direction.w = 1.0f;
    /* Draws the light table: a circle and direction arrow per light, and a bar per channel. */
    for (k = 0; k < 6; k++) {
        float scale;

        source = &lightDir[k];
        x1_xglMatrixStackUnit();
        x1_xglMatrixStackTrans(&direction.x);
        x1_xglMatrixStackScale(&stick.x);
        x1_xglMatrixStackSave(matrix);
        x1_drawCircle2(&matrix, 24.0f, 1);
        if (0.0f != source->w) {
            flat.x = source->x;
            flat.y = -source->z;
            flat.z = 0.0f;
            if (source->y > 0.0f)
                x1_drawVector2(&flat, &matrix, 0);
            else
                x1_drawVector2(&flat, &matrix, 2);
        }
        barPosition = direction;
        barPosition.x += 36.0f;
        barPosition.y += 16.0f;
        barScale.z = 1.0f;
        barScale.w = 1.0f;
        barScale.y = 8.0f;
        scale = 1.0f;
        for (j = 0; j < 4; j++) {
            barScale.x = lightCol[k].components[j] * 48.0f * scale;
            x1_xglMatrixStackUnit();
            x1_xglMatrixStackTrans(&barPosition.x);
            x1_xglMatrixStackScale(&barScale.x);
            x1_xglMatrixStackSave(matrix);
            if (j < 3)
                x1_drawRect2(&matrix, j);
            else
                x1_drawRect2(&matrix, 6);
            barPosition.y -= 12.0f;
        }
        direction.y -= 51.0f;
    }

    /* Formats the light setup into dumpText; the text is not output here. */
    if (keys->pressed & PAD_SELECT) {
        GameLoopState *state;

        i = 0;
        x1_xglStudioGetLight(&dumpLight);
        sprintf(dumpText, x1_lightSetColorFormat, i, dumpLight->ambient_color_row[0], dumpLight->ambient_color_row[1],
                dumpLight->ambient_color_row[2]);
        state = &x1_GameLoopState;
        do {
            sprintf(dumpText, x1_lightSetColorFormat, i + 1, dumpLight->lights[i].color_row[0],
                    dumpLight->lights[i].color_row[1], dumpLight->lights[i].color_row[2]);
            sprintf(dumpText, x1_lightSetDirection2Format, i + 1, dumpLight->lights[i].direction_row[0],
                    dumpLight->lights[i].direction_row[1], dumpLight->lights[i].direction_row[2]);
            sprintf(dumpText, x1_stageSetColorFormat, state->map_color.x, state->map_color.y, state->map_color.z);
        } while (++i < 3);
    }
}

/*
 * Wind debug editor. Up and Down move the selection through the wind rows.
 * Circle applies the mode on rows 0 to 2, rows 3 and 4 adjust the shake offsets,
 * and the pad stick moves the wind's x and z. Triangle resets the wind and keeps
 * its mode. The settings text is drawn every call.
 */
void x1_updateWind(EXM_WindState *wind) {
    StudioCamera *camera;
    XglPadRecord *pad;
    char text[256];
    char text_line[256];
    char text_wide[128];
    char *wide_text;
    unsigned short buttons;
    int stick;
    int selection;
    int mode;
    float step;
    float angle;
    float cos_angle;
    float sin_angle;
    float stick_x;
    float stick_y;
    const char *format1, *format2, *format3, *format4, *format5, *format6, *format7, *format8, *format9, *format10;
    char *line;

    pad = &x1_PadData[1];
    camera = x1_xglStudioGetActiveCamera();
    buttons = pad->repeated;
    if (buttons & PAD_UP) {
        selection = csr_1;
        selection += 4;
        selection %= 5;
        csr_1 = selection;
    }
    if (buttons & PAD_DOWN) {
        selection = csr_1;
        selection += 1;
        selection %= 5;
        csr_1 = selection;
    }
    selection = csr_1;
    if ((pad->pressed & PAD_CIRCLE) && selection < 3) {
        wind->mode = csr_1;
        selection = csr_1;
    }
    stick = pad->buttons;
    buttons = stick;
    step = (buttons & PAD_SQUARE) ? 0.001f : 0.01f;

    if (selection == 3) {
        if (buttons & PAD_LEFT) {
            wind->shake_power -= step;
        }
        if (buttons & PAD_RIGHT) {
            wind->shake_power += step;
        }
    }
    if (selection == 4) {
        float offset_clamp;

        if (buttons & PAD_LEFT) {
            wind->shake_time -= step;
        }
        if (buttons & PAD_RIGHT) {
            wind->shake_time += step;
        }
        offset_clamp = wind->shake_time;
        if (offset_clamp > (3.14159265f * 2.0f)) {
            wind->shake_time = (3.14159265f * 2.0f);
            offset_clamp = (3.14159265f * 2.0f);
        }
        if (offset_clamp < (-3.14159265f * 2.0f)) {
            wind->shake_time = (-3.14159265f * 2.0f);
        }
    }
    if (buttons & 0x4) {
        wind->direction.w = wind->direction.w + step * 0.1f;
    }
    if (buttons & 0x1) {
        wind->direction.w -= step * 0.1f;
    }
    if (wind->mode == 1) {
        step *= 0.1f;
    }
    if (buttons & 0x8) {
        wind->direction.y += step * 5.0f;
    }
    if (buttons & 0x2) {
        wind->direction.y -= step * 5.0f;
    }

    angle = camera->angleVelocity.y;
    cos_angle = x1_xglCos(angle);
    sin_angle = x1_xglSin(angle);

    stick_x = (float)pad->axis[2] * step * 0.1f;
    stick_y = (float)pad->axis[3] * step * 0.1f;
    wind->direction.x = wind->direction.x + (cos_angle * stick_x - sin_angle * stick_y);
    wind->direction.z = wind->direction.z + (cos_angle * stick_y + sin_angle * stick_x);

    if (pad->pressed & PAD_TRIANGLE) {
        mode = wind->mode;
        x1_EXM_ResetWind();
        wind->mode = mode;
        if (mode == 1) {
            wind->direction.w = 1.0f;
        }
    }

    x1_xglFontDebugPrintf(0, 0, x1_windSettingsText);
    x1_xglFontDebugPrintf(150, dispy_2 - 12, x1_windTypeText);
    mode = wind->mode;
    if (mode == 0) {
        x1_xglFontDebugPrintf(162, dispy_2, x1_windOffSelectedText);
    } else {
        x1_xglFontDebugPrintf(162, dispy_2, x1_windOffText);
    }
    if (mode == 1) {
        x1_xglFontDebugPrintf(162, dispy_2 + 12, x1_windDirectionalSelectedText);
    } else {
        x1_xglFontDebugPrintf(162, dispy_2 + 12, x1_windDirectionalText);
    }
    if (mode == 2) {
        x1_xglFontDebugPrintf(162, dispy_2 + 24, x1_windPointSelectedText);
    } else {
        x1_xglFontDebugPrintf(162, dispy_2 + 24, x1_windPointText);
    }
    x1_xglFontDebugPrintf(150, dispy_2 + 36, x1_windShakeText);
    format1 = x1_windPowerFormat;
    sprintf(text, format1, (double)(wind->shake_power));
    x1_xglFontDebugPrintf(162, dispy_2 + 48, text);
    format2 = x1_windSpeedFormat;
    sprintf(text, format2, (double)(wind->shake_time));
    x1_xglFontDebugPrintf(162, dispy_2 + 60, text);
    x1_xglFontDebugPrintf(170, dispy_2 + 72, x1_windVectorText);
    format3 = x1_windXFormat;
    line = text_line;
    sprintf(line, format3, (double)(wind->direction.x));
    x1_xglFontDebugPrintf(182, dispy_2 + 80, line);
    format4 = x1_windYFormat;
    sprintf(line, format4, (double)(wind->direction.y));
    x1_xglFontDebugPrintf(182, dispy_2 + 88, line);
    format5 = x1_windZFormat;
    sprintf(line, format5, (double)(wind->direction.z));
    x1_xglFontDebugPrintf(182, dispy_2 + 96, line);
    format6 = x1_windWFormat;
    sprintf(line, format6, (double)(wind->direction.w));
    x1_xglFontDebugPrintf(182, dispy_2 + 104, line);
    /* The original filled a marker for a directional wind here (from the camera's chase
     * position along the wind) and neither drew nor kept it. It has no effect and is left out. */
    if (csr_1 < 3) {
        x1_xglFontDebugPrintf(150, dispy_2 + csr_1 * 12, x1_cursorMarkerText);
    } else {
        x1_xglFontDebugPrintf(150, dispy_2 + csr_1 * 12 + 12, x1_cursorMarkerText);
    }
    /* Formats the wind command into text_wide; the text is not output here. */
    if (pad->pressed & PAD_SELECT) {
        wide_text = text_wide;
        format7 = x1_windShakeCommandFormat;
        sprintf(wide_text, format7, (double)(wind->shake_power), (double)(wind->shake_time));
        switch (wind->mode) {
        case 1:
            format8 = x1_directionalWindCommandFormat;
            sprintf(wide_text, format8, (double)(wind->direction.x), (double)(wind->direction.y), (double)(wind->direction.z), (double)(wind->direction.w));
            break;
        case 2:
            format9 = x1_pointWindCommandFormat;
            sprintf(wide_text, format9, (double)(wind->direction.x), (double)(wind->direction.y), (double)(wind->direction.z), (double)(wind->direction.w));
            break;
        case 0:
            format10 = x1_stopWindCommandFormat;
            sprintf(wide_text, format10);
            break;
        }
    }
}

void x1_VW_setCursorMode(int mode) {
    CursorState *state = &x1_cursor;

    state->mode = mode;
    x1_changeCameraMode();
}

void x1_VW_setCursorFunc(CursorCallback callback, void *argument) {
    CursorState *state = &x1_cursor;

    state->callback = callback;
    state->callback_argument = argument;
}

void x1_VW_setCursor(const Vector4 *position) {
    x1_cursor.position.x = position->x;
    x1_cursor.position.y = position->y;
    x1_cursor.position.z = position->z;
}

void x1_VW_getCursor(HomogeneousVector *destination) {
    destination->x = x1_cursor.position.x;
    destination->y = x1_cursor.position.y;
    destination->z = x1_cursor.position.z;
    destination->w = 1.0f;
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
const char x1_lightSetColorFormat[48] = "light.setColor(%2d, %7.3ff, %7.3ff, %7.3ff);\n";

const char x1_lightSetDirection2Format[56] = "light.setDirection2(%2d, %7.3ff, %7.3ff, %7.3ff);\n";

const char x1_stageSetColorFormat[48] = "Stage.setColor(%1.3ff, %1.3ff, %1.3ff);\n";

const char x1_mapHeightFormat[16] = "MAP-HEIGHT: %f";

/* Text: MAP-HEIGHT:{color #800000}HOLE_HEIGHT{color #808080} */
const char x1_mapHoleHeightText[40] = "MAP-HEIGHT:\014\200\000\000HOLE_HEIGHT\014\200\200\200 ";

const char x1_cursorPositionFormat[32] = "IX:%7.3f\nIY:%7.3f\nIZ:%7.3f";

const char x1_cameraPositionFormat[32] = "PX:%7.3f\nPY:%7.3f\nPZ:%7.3f";

const char x1_cursorModeSpeedFormat[16] = "%s %1d SPD:%1d";

const char x1_matrixRowFormat[24] = "%6.2f %6.2f %6.2f %6.2f";

const char x1_rgbColorFormat[32] = "R: %4.3f\nG: %4.3f\nB: %4.3f";

const char x1_directionVectorFormat[32] = "X:%6.3f\nY:%6.3f\nZ:%6.3f";

/* Text: {reset}{color #800000}OFF */
const char x1_windOffSelectedText[16] = "\013\014\200\000\000OFF";

/* Text: {reset}{color #800000}DIRECTIONAL */
const char x1_windDirectionalSelectedText[24] = "\013\014\200\000\000DIRECTIONAL";

/* Text: {reset}DIRECTIONAL */
const char x1_windDirectionalText[16] = "\013DIRECTIONAL";

/* Text: {reset}{color #800000}POINT */
const char x1_windPointSelectedText[16] = "\013\014\200\000\000POINT";

/* Text: {reset}POW:%+2.3f */
const char x1_windPowerFormat[16] = "\013POW:%+2.3f";

/* Text: {reset}SPD:%+2.3f */
const char x1_windSpeedFormat[16] = "\013SPD:%+2.3f";

/* Text: {reset}X: %4.4f */
const char x1_windXFormat[16] = "\013X: %4.4f";

/* Text: {reset}Y: %4.4f */
const char x1_windYFormat[16] = "\013Y: %4.4f";

/* Text: {reset}Z: %4.4f */
const char x1_windZFormat[16] = "\013Z: %4.4f";

/* Text: {reset}W: %4.4f */
const char x1_windWFormat[16] = "\013W: %4.4f";

const char x1_windShakeCommandFormat[32] = "setWindShake(%3.4ff, %3.4ff);\n";

const char x1_directionalWindCommandFormat[56] = "setDirectionalWind(%3.4ff, %3.4ff, %3.4ff, %3.4ff);\n";

const char x1_pointWindCommandFormat[48] = "setPointWind(%3.4ff, %3.4ff, %3.4ff, %3.4ff);\n";

const char x1_stopWindCommandFormat[16] = "stopWind();\n";

const float x1_cursorDirectionLength = 0.13333334028720856f;

const float x1_cursorPlaneRotateDecrement = 0.01163552887737751f;

const float x1_cursorPlaneRotateIncrement = 0.01163552887737751f;

const float x1_cursorMode0RotateDecrement = 0.01163552887737751f;

const float x1_cursorMode0RotateIncrement = 0.01163552887737751f;

static int visible_0 = 0;

const char x1_partsIndexFormat[4] = "%3d";

static int lightColIndex = 3;

static int lightSpeed = 1;

static int lightStateOffset = 0;

const char x1_lightSpeedFormat[8] = "SPD: %d";

const char x1_ambientText[8] = "AMB";

const char x1_backgroundText[8] = "BG";

const char x1_mapText[4] = "MAP";

static int csr_1 = 0;

static int dispy_2 = 32;

/* JP: 風設定
 * EN: Wind settings */
const char x1_windSettingsText[8] = "\311\367\300\337\304\352";

/* Text: {reset}TYPE */
const char x1_windTypeText[8] = "\013TYPE";

/* Text: {reset}OFF */
const char x1_windOffText[8] = "\013OFF";

/* Text: {reset}POINT */
const char x1_windPointText[8] = "\013POINT";

/* Text: {reset}SHAKE */
const char x1_windShakeText[8] = "\013SHAKE";

/* Text: {reset}VECTOR */
const char x1_windVectorText[8] = "\013VECTOR";

/* Text: {reset}> */
const char x1_cursorMarkerText[8] = "\013>";
