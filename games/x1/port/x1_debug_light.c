/* The tester panel "Lighting" and its actions: the values that shape the look of a scene, shown
 * readably and changed live (x1_debug_actions.h).
 *
 * What the panel edits, and how the game itself writes each value:
 *   scene lights   the light set of the current studio: an ambient colour and three parallel
 *                  lights with a colour and a direction each. The map and every character
 *                  without a light of its own are lit by it (MapDraw, ACT_modelDrawSub).
 *                  Written as the original's light editor (updateLight) and the scripts'
 *                  xeno/Light natives write it: xglLightIntensityAmbient,
 *                  xglLightIntensityParallel and xglLightDirection.
 *   map colour     GameLoopState.map_color, the colour MapDraw multiplies the map with
 *                  (Stage.setColor, the light editor's entry 5).
 *   background     the clear colour (Stage.setBgColor, the light editor's entry 4), written
 *                  through xglRenderClearColor.
 *   fog            the fog of a field camera definition (CfCameraDefine): near, far, the fog
 *                  amounts at both ends and the colour, as Camera.setFog writes them. The field
 *                  camera hands the definition of the camera in use to the model renderer every
 *                  frame (GameCamera, TCAMERA_update).
 *   floor lights   the sixteen light sets of GameIdLight that a character takes while it stands
 *                  on a floor-light area of the map (GameIdLightSet), written as
 *                  Runtime.setIdLightCol and setIdLightVec write them.
 *   hair wind      the wind state of the hair and cloth motion (exm_2.c), written as
 *                  Runtime.setWindParam writes it and as the original's wind editor shows it.
 *
 * Each change is an action, so it can be given from the console and the command line too. The
 * actions run at the program's turn, while every thread of the game waits: these values are
 * plain records read when the scene is drawn, as the original's editors write them from their
 * own task at any point of a frame, so they need not wait for the field's gate (which an event
 * or a battle never reaches).
 *
 * Before the first change of a kind in a scene the panel keeps a copy of that kind's values;
 * "restore" writes the copies back. x1_debug_light_frame, called by the game before it draws a
 * frame, notes when the scene's own code writes a value again after the tester's change, and
 * for a held kind writes the tester's values again. While nothing was changed it does nothing,
 * so a session that does not use the panel runs exactly as before. */
#include "x1_debug_actions.h"

#include "x1_overlay.h"
#include "main/act_1.h"
#include "main/exm_2.h"
#include "main/game.h"
#include "main/game_loop_state.h"
#include "main/maptbl.h"
#include "main/nml_model_set.h"
#include "main/xgl_light.h"
#include "main/xgl_render.h"

#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zlog.h"
#include "zohar/zstr.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef printf

/* main/xgl_studio.c, main/xgl_light.c, main/game_bg_draw_type.c, main/exm_2.c */
StudioLight *x1_xglStudioGetLight2(void);
void x1_xglLightIntensityAmbient(StudioLight *lightSet, const XglLightQuadword *intensity);
void x1_xglLightIntensityParallel(StudioLight *lightSet, unsigned int index, const XglLightQuadword *intensity);
void x1_xglLightDirection(StudioLight *lightSet, unsigned int index, const Vector4 *source);
extern StudioLight x1_GameIdLight[16];
extern Actor x1_actor[ACTOR_COUNT];
void x1_EXM_GetWindPara(EXM_WindState *para);
void x1_EXM_SetWindPara(EXM_WindState *para);
void x1_EXM_StopWind(void);

#define OVERLAY_FIELD 1
#define FLOOR_LIGHTS 16
#define CAMERAS 33
#define PARALLEL 3
/* The map colour's ceiling in the light editor (updateLight, entry 5). */
#define MAP_COLOUR_MAX 10.0f
/* Characters lit by a light set of their own (ACT_modelDrawSub, act_3.c). */
#define ACTOR_FLAG_OWN_LIGHT 0x8000
#define PI_F 3.14159265f
/* EXM_WindState.mode (exm_2.c) */
#define EXM_WIND_OFF 0
#define EXM_WIND_DIRECTIONAL 1
#define EXM_WIND_POINT 2

#define COLOR_DIM 0xFFA0A0A0u
#define COLOR_WARN 0xFF40C0FFu

static const char *text(const char *key) {
    return zstr_get(key);
}

/* ---- The values, as one record ---- */

enum {
    KIND_SCENE = 1u << 0,
    KIND_MAP = 1u << 1,
    KIND_CLEAR = 1u << 2,
    KIND_FOG = 1u << 3,
    KIND_FLOOR = 1u << 4,
    KIND_WIND = 1u << 5,
    KIND_COUNT = 6
};

typedef struct LightSet {
    Vector4 ambient;
    Vector4 color[PARALLEL];
    Vector4 direction[PARALLEL];
} LightSet;

typedef struct Fog {
    float parameters[4]; /* near, far, the fog amount at near and at far */
    Vector4 color;       /* 0 to 255 */
} Fog;

typedef struct Wind {
    int mode;
    Vector4 vector;
    float power, time;
} Wind;

typedef struct Look {
    LightSet scene;
    Vector4 map_color;
    unsigned int clear;
    Fog fog[CAMERAS];
    LightSet floor[FLOOR_LIGHTS];
    Wind wind;
} Look;

static const char *const kKindKeys[KIND_COUNT] = {"x1.light.kind.scene", "x1.light.kind.map", "x1.light.kind.clear",
                                                  "x1.light.kind.fog",   "x1.light.kind.floor", "x1.light.kind.wind"};

static Look sSaved;   /* the scene's own values, kind by kind, before the first change */
static Look sTester;  /* the values as the tester's last change left them */
static unsigned sSavedKinds, sEditedKinds, sHeldKinds;
static unsigned sOverwritten[KIND_COUNT]; /* frames the scene wrote a kind again since the change */
static long long sSceneKey = -1;

static void read_set(const StudioLight *light, LightSet *out) {
    int i;
    out->ambient = light->ambient_color;
    for (i = 0; i < PARALLEL; i++) {
        out->color[i] = light->lights[i].color;
        out->direction[i] = light->lights[i].direction;
    }
}

static void write_set(StudioLight *light, const LightSet *in) {
    int i;
    light->ambient_color = in->ambient;
    for (i = 0; i < PARALLEL; i++) {
        light->lights[i].color = in->color[i];
        light->lights[i].direction = in->direction[i];
    }
}

static void read_wind(Wind *out) {
    EXM_WindState state;
    x1_EXM_GetWindPara(&state);
    out->mode = state.mode;
    out->vector.x = state.direction.x;
    out->vector.y = state.direction.y;
    out->vector.z = state.direction.z;
    out->vector.w = state.direction.w;
    out->power = state.shake_power;
    out->time = state.shake_time;
}

static void read_kind(unsigned kind, Look *out) {
    int i;
    if (kind & KIND_SCENE)
        read_set(x1_xglStudioGetLight2(), &out->scene);
    if (kind & KIND_MAP)
        out->map_color = x1_GameLoopState.map_color;
    if (kind & KIND_CLEAR)
        out->clear = x1_xglRenderClearColorGet();
    if (kind & KIND_FOG) {
        for (i = 0; i < CAMERAS; i++) {
            memcpy(out->fog[i].parameters, x1_CfCameraDefine[i].fog_parameters, sizeof(out->fog[i].parameters));
            out->fog[i].color = x1_CfCameraDefine[i].fog_color;
        }
    }
    if (kind & KIND_FLOOR) {
        for (i = 0; i < FLOOR_LIGHTS; i++)
            read_set(&x1_GameIdLight[i], &out->floor[i]);
    }
    if (kind & KIND_WIND)
        read_wind(&out->wind);
}

/* Writes a kind back as it was kept: restore and hold. The wind keeps its running shake angle. */
static void write_kind(unsigned kind, const Look *in) {
    int i;
    if (kind & KIND_SCENE)
        write_set(x1_xglStudioGetLight2(), &in->scene);
    if (kind & KIND_MAP)
        x1_GameLoopState.map_color = in->map_color;
    if (kind & KIND_CLEAR)
        x1_xglRenderClearColor(in->clear);
    if (kind & KIND_FOG) {
        for (i = 0; i < CAMERAS; i++) {
            memcpy(x1_CfCameraDefine[i].fog_parameters, in->fog[i].parameters, sizeof(in->fog[i].parameters));
            x1_CfCameraDefine[i].fog_color = in->fog[i].color;
        }
    }
    if (kind & KIND_FLOOR) {
        for (i = 0; i < FLOOR_LIGHTS; i++)
            write_set(&x1_GameIdLight[i], &in->floor[i]);
    }
    if (kind & KIND_WIND) {
        EXM_WindState state;
        x1_EXM_GetWindPara(&state);
        state.mode = (char)in->wind.mode;
        state.direction.x = in->wind.vector.x;
        state.direction.y = in->wind.vector.y;
        state.direction.z = in->wind.vector.z;
        state.direction.w = in->wind.vector.w;
        state.shake_power = in->wind.power;
        state.shake_time = in->wind.time;
        x1_EXM_SetWindPara(&state);
    }
}

static int same_kind(unsigned kind, const Look *a, const Look *b) {
    switch (kind) {
    case KIND_SCENE: return memcmp(&a->scene, &b->scene, sizeof(a->scene)) == 0;
    case KIND_MAP: return memcmp(&a->map_color, &b->map_color, sizeof(a->map_color)) == 0;
    case KIND_CLEAR: return a->clear == b->clear;
    case KIND_FOG: return memcmp(a->fog, b->fog, sizeof(a->fog)) == 0;
    case KIND_FLOOR: return memcmp(a->floor, b->floor, sizeof(a->floor)) == 0;
    case KIND_WIND: return memcmp(&a->wind, &b->wind, sizeof(a->wind)) == 0;
    default: return 1;
    }
}

static int kind_index(unsigned kind) {
    int i;
    for (i = 0; i < KIND_COUNT; i++) {
        if (kind == 1u << i)
            return i;
    }
    return 0;
}

/* The scene the kept values belong to: the scene id, and whether a battle runs. */
static long long scene_key(void) {
    return (long long)(unsigned int)x1_GameLoopState.current_event_id |
           (long long)(x1_GameLoopState.kind == GAME_MODE_BATTLE) << 32;
}

/* Another scene set its own values: the copies and the holds of the last one mean nothing now. */
static void forget(void) {
    sSavedKinds = sEditedKinds = sHeldKinds = 0;
    memset(sOverwritten, 0, sizeof(sOverwritten));
    sSceneKey = scene_key();
}

static void before_change(unsigned kind) {
    if (sSceneKey != scene_key())
        forget();
    if (!(sSavedKinds & kind)) {
        read_kind(kind, &sSaved);
        sSavedKinds |= kind;
    }
}

static void after_change(unsigned kind) {
    read_kind(kind, &sTester);
    sEditedKinds |= kind;
    sOverwritten[kind_index(kind)] = 0;
}

void x1_debug_light_frame(void) {
    Look *now;
    static Look sNow;
    int i;

    if (sEditedKinds == 0)
        return;
    if (sSceneKey != scene_key()) {
        forget();
        return;
    }
    now = &sNow;
    for (i = 0; i < KIND_COUNT; i++) {
        unsigned kind = 1u << i;
        if (!(sEditedKinds & kind))
            continue;
        read_kind(kind, now);
        if (!same_kind(kind, now, &sTester)) {
            sOverwritten[i]++;
            if (sHeldKinds & kind)
                write_kind(kind, &sTester);
        }
    }
}

/* ---- Numbers in requests ---- */

/* Reads up to max numbers separated by commas. Returns how many, or -1 for a bad text. */
static int parse_numbers(const char *s, float *out, int max) {
    int count = 0;
    while (s && *s) {
        char *end;
        double value;
        while (*s == ' ')
            s++;
        value = strtod(s, &end);
        if (end == s || count >= max || !isfinite(value))
            return -1;
        out[count++] = (float)value;
        s = end;
        while (*s == ' ')
            s++;
        if (*s == ',')
            s++;
        else if (*s)
            return -1;
    }
    return count;
}

static int one_number(const char *s, float *out) {
    return s && s[0] ? parse_numbers(s, out, 1) == 1 : 0;
}

/* The direction a light comes from, out of the angles the panel shows: yaw around the vertical
 * axis (0 from +z, 90 from +x) and height above the horizon, in degrees. */
static void direction_of(float yaw, float pitch, Vector4 *out) {
    float y = yaw * PI_F / 180.0f, p = pitch * PI_F / 180.0f;
    out->x = cosf(p) * sinf(y);
    out->y = sinf(p);
    out->z = cosf(p) * cosf(y);
    out->w = 1.0f;
}

static void angles_of(const Vector4 *d, float *yaw, float *pitch) {
    float length = sqrtf(d->x * d->x + d->y * d->y + d->z * d->z);
    float y = length > 0.0f ? d->y / length : 0.0f;
    if (y > 1.0f)
        y = 1.0f;
    if (y < -1.0f)
        y = -1.0f;
    *pitch = asinf(y) * 180.0f / PI_F;
    *yaw = (d->x == 0.0f && d->z == 0.0f) ? 0.0f : atan2f(d->x, d->z) * 180.0f / PI_F;
}

static void fail(char *result, size_t size, const char *key, const char *what) {
    const char *args[1] = {what};
    x1_debug_result(result, size, key, args, 1);
}

/* ---- Light sets: the scene's and the floor lights ---- */

/* Parameters: index, color, dir, yaw, pitch (texts[1] to texts[4]). Writes one light of the set
 * as the light editor and the Light natives do. */
static int change_set(StudioLight *light, int index, const char *const *texts, char *result, size_t size) {
    float color[3], dir[3], yaw = 0.0f, pitch = 0.0f;
    int has_color = texts[1][0] != 0, has_dir = texts[2][0] != 0;
    int has_angles = texts[3][0] != 0 || texts[4][0] != 0;

    if (has_color && parse_numbers(texts[1], color, 3) != 3) {
        fail(result, size, "x1.light.bad_numbers", "color");
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (has_dir && parse_numbers(texts[2], dir, 3) != 3) {
        fail(result, size, "x1.light.bad_numbers", "dir");
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (has_angles) {
        float now_yaw, now_pitch;
        if (index == 0) {
            fail(result, size, "x1.light.ambient_no_direction", "");
            return Z_ERROR_INVALID_ARGUMENT;
        }
        angles_of(&light->lights[index - 1].direction, &now_yaw, &now_pitch);
        yaw = now_yaw;
        pitch = now_pitch;
        if ((texts[3][0] && !one_number(texts[3], &yaw)) || (texts[4][0] && !one_number(texts[4], &pitch))) {
            fail(result, size, "x1.light.bad_numbers", "yaw, pitch");
            return Z_ERROR_INVALID_ARGUMENT;
        }
    }
    if (!has_color && !has_dir && !has_angles) {
        fail(result, size, "x1.light.nothing", "color, dir, yaw, pitch");
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (has_dir && index == 0) {
        fail(result, size, "x1.light.ambient_no_direction", "");
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (has_color) {
        XglLightVector intensity;
        intensity.value = index == 0 ? light->ambient_color : light->lights[index - 1].color;
        intensity.value.x = color[0];
        intensity.value.y = color[1];
        intensity.value.z = color[2];
        if (index == 0)
            x1_xglLightIntensityAmbient(light, &intensity.quadword);
        else
            x1_xglLightIntensityParallel(light, (unsigned int)(index - 1), &intensity.quadword);
    }
    if (has_dir || has_angles) {
        Vector4 direction;
        if (has_dir) {
            direction.x = dir[0];
            direction.y = dir[1];
            direction.z = dir[2];
            direction.w = 1.0f;
        } else {
            direction_of(yaw, pitch, &direction);
        }
        if (direction.x == 0.0f && direction.y == 0.0f && direction.z == 0.0f) {
            fail(result, size, "x1.light.bad_numbers", "dir");
            return Z_ERROR_INVALID_ARGUMENT;
        }
        x1_xglLightDirection(light, (unsigned int)(index - 1), &direction);
    }
    return Z_OK;
}

static void set_text(const StudioLight *light, int index, char *out, size_t size) {
    if (index == 0) {
        snprintf(out, size, "%.3f, %.3f, %.3f", light->ambient_color.x, light->ambient_color.y, light->ambient_color.z);
    } else {
        const StudioLightEntry *e = &light->lights[index - 1];
        snprintf(out, size, "%.3f, %.3f, %.3f / %.3f, %.3f, %.3f", e->color.x, e->color.y, e->color.z, e->direction.x,
                 e->direction.y, e->direction.z);
    }
}

static int run_light(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    StudioLight *light = x1_xglStudioGetLight2();
    char number[8], values_text[96];
    const char *args[2] = {number, values_text};
    int status;
    (void)user;

    before_change(KIND_SCENE);
    status = change_set(light, values[0], texts, result, size);
    if (status != Z_OK)
        return status;
    after_change(KIND_SCENE);
    snprintf(number, sizeof(number), "%d", values[0]);
    set_text(light, values[0], values_text, sizeof(values_text));
    x1_debug_result(result, size, "x1.light.done.light", args, 2);
    return Z_OK;
}

static int run_floor_light(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    StudioLight *light = &x1_GameIdLight[values[0] - 1];
    char number[8], index[8], values_text[96];
    const char *args[3] = {number, index, values_text};
    const char *shifted[5] = {"", texts[2], texts[3], texts[4], texts[5]};
    int status;
    (void)user;

    before_change(KIND_FLOOR);
    status = change_set(light, values[1], shifted, result, size);
    if (status != Z_OK)
        return status;
    after_change(KIND_FLOOR);
    snprintf(number, sizeof(number), "%d", values[0]);
    snprintf(index, sizeof(index), "%d", values[1]);
    set_text(light, values[1], values_text, sizeof(values_text));
    x1_debug_result(result, size, "x1.light.done.floor", args, 3);
    return Z_OK;
}

/* ---- Map colour, background, fog, wind ---- */

static int run_map_color(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    float c[3];
    char values_text[64];
    const char *args[1] = {values_text};
    (void)user;
    (void)values;

    if (parse_numbers(texts[0], c, 3) != 3) {
        fail(result, size, "x1.light.bad_numbers", "color");
        return Z_ERROR_INVALID_ARGUMENT;
    }
    before_change(KIND_MAP);
    /* Stage.setColor */
    x1_GameLoopState.map_color.x = c[0];
    x1_GameLoopState.map_color.y = c[1];
    x1_GameLoopState.map_color.z = c[2];
    after_change(KIND_MAP);
    snprintf(values_text, sizeof(values_text), "%.3f, %.3f, %.3f", c[0], c[1], c[2]);
    x1_debug_result(result, size, "x1.light.done.map", args, 1);
    return Z_OK;
}

static int run_clear_color(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    float c[3];
    unsigned int rgb[3], now;
    char values_text[64];
    const char *args[1] = {values_text};
    int i;
    (void)user;
    (void)values;

    if (parse_numbers(texts[0], c, 3) != 3) {
        fail(result, size, "x1.light.bad_numbers", "color");
        return Z_ERROR_INVALID_ARGUMENT;
    }
    for (i = 0; i < 3; i++)
        rgb[i] = c[i] <= 0.0f ? 0u : c[i] >= 255.0f ? 255u : (unsigned int)(c[i] + 0.5f);
    before_change(KIND_CLEAR);
    now = x1_xglRenderClearColorGet();
    x1_xglRenderClearColor((now & 0xff000000u) | rgb[0] | rgb[1] << 8 | rgb[2] << 16);
    after_change(KIND_CLEAR);
    snprintf(values_text, sizeof(values_text), "%u, %u, %u", rgb[0], rgb[1], rgb[2]);
    x1_debug_result(result, size, "x1.light.done.clear", args, 1);
    return Z_OK;
}

static int fog_camera(int asked) {
    if (asked >= 0)
        return asked;
    return x1_GameLoopState.camera_index < CAMERAS ? x1_GameLoopState.camera_index : 0;
}

static int run_fog(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int camera = fog_camera(values[0]), all = values[1];
    int first = all ? 0 : camera, last = all ? CAMERAS - 1 : camera, i, k;
    float numbers[4], color[3];
    int given[4];
    char values_text[128], which[16];
    const char *args[2] = {which, values_text};
    CfCameraDefinition *d;
    (void)user;

    for (k = 0; k < 4; k++) {
        given[k] = texts[2 + k][0] != 0;
        if (given[k] && !one_number(texts[2 + k], &numbers[k])) {
            fail(result, size, "x1.light.bad_numbers", k == 0 ? "near" : k == 1 ? "far" : k == 2 ? "min" : "max");
            return Z_ERROR_INVALID_ARGUMENT;
        }
    }
    if (texts[6][0] && parse_numbers(texts[6], color, 3) != 3) {
        fail(result, size, "x1.light.bad_numbers", "color");
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (!given[0] && !given[1] && !given[2] && !given[3] && !texts[6][0]) {
        fail(result, size, "x1.light.nothing", "near, far, min, max, color");
        return Z_ERROR_INVALID_ARGUMENT;
    }
    before_change(KIND_FOG);
    /* Camera.setFog: the parameters and the colour of one definition or of all of them. */
    for (i = first; i <= last; i++) {
        d = &x1_CfCameraDefine[i];
        for (k = 0; k < 4; k++) {
            if (given[k])
                d->fog_parameters[k] = numbers[k];
        }
        if (texts[6][0]) {
            d->fog_color.x = color[0];
            d->fog_color.y = color[1];
            d->fog_color.z = color[2];
        }
    }
    after_change(KIND_FOG);
    d = &x1_CfCameraDefine[camera];
    if (all)
        snprintf(which, sizeof(which), "%s", "*");
    else
        snprintf(which, sizeof(which), "%d", camera);
    snprintf(values_text, sizeof(values_text), "%.2f, %.2f, %.3f, %.3f / %.0f, %.0f, %.0f", d->fog_parameters[0],
             d->fog_parameters[1], d->fog_parameters[2], d->fog_parameters[3], d->fog_color.x, d->fog_color.y,
             d->fog_color.z);
    x1_debug_result(result, size, "x1.light.done.fog", args, 2);
    return Z_OK;
}

enum { WIND_KEEP = -1 };

static int wind_choices(void *user, ZdbgChoice *out, int max) {
    static const ZdbgChoice choices[4] = {
        {WIND_KEEP, "keep", 0}, {EXM_WIND_OFF, "off", 0}, {EXM_WIND_DIRECTIONAL, "directional", 0},
        {EXM_WIND_POINT, "point", 0}};
    static const char *const keys[4] = {"x1.light.wind.keep", "x1.light.wind.off", "x1.light.wind.directional",
                                        "x1.light.wind.point"};
    int i;
    (void)user;
    for (i = 0; i < 4 && i < max; i++) {
        out[i] = choices[i];
        out[i].label = text(keys[i]);
    }
    return 4;
}

static int run_wind(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    float vector[4], power = 0.0f, time = 0.0f;
    int has_vector = texts[1][0] != 0, mode = values[0];
    EXM_WindState state;
    char values_text[128];
    const char *args[1] = {values_text};
    (void)user;

    if (has_vector && parse_numbers(texts[1], vector, 4) != 4) {
        fail(result, size, "x1.light.bad_numbers", "vector");
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if ((texts[2][0] && !one_number(texts[2], &power)) || (texts[3][0] && !one_number(texts[3], &time))) {
        fail(result, size, "x1.light.bad_numbers", "power, time");
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (mode == WIND_KEEP && !has_vector && !texts[2][0] && !texts[3][0]) {
        fail(result, size, "x1.light.nothing", "mode, vector, power, time");
        return Z_ERROR_INVALID_ARGUMENT;
    }
    before_change(KIND_WIND);
    x1_EXM_GetWindPara(&state);
    if (mode == WIND_KEEP)
        mode = state.mode;
    /* Runtime.setWindParam: 1 sets the shake, 2 a directional wind, 3 a wind from a point, 0 stops it. */
    if (texts[2][0])
        x1_EXM_SetShakePower(power);
    if (texts[3][0])
        x1_EXM_SetShakeTime(time);
    if (mode == EXM_WIND_OFF) {
        x1_EXM_StopWind();
    } else {
        Vector4 v;
        v.x = has_vector ? vector[0] : state.direction.x;
        v.y = has_vector ? vector[1] : state.direction.y;
        v.z = has_vector ? vector[2] : state.direction.z;
        v.w = has_vector ? vector[3] : state.direction.w;
        if (mode == EXM_WIND_POINT)
            x1_EXM_SetPointWind(&v);
        else
            x1_EXM_SetDirectionalWind(&v);
    }
    after_change(KIND_WIND);
    snprintf(values_text, sizeof(values_text), "%s, %.3f, %.3f, %.3f, %.3f / %.3f, %.3f",
             sTester.wind.mode == EXM_WIND_POINT ? "point" : sTester.wind.mode == EXM_WIND_DIRECTIONAL ? "directional" : "off",
             sTester.wind.vector.x, sTester.wind.vector.y, sTester.wind.vector.z, sTester.wind.vector.w,
             sTester.wind.power, sTester.wind.time);
    x1_debug_result(result, size, "x1.light.done.wind", args, 1);
    return Z_OK;
}

/* ---- Restore, hold, text ---- */

static int run_restore(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)values;
    (void)texts;
    if (sSceneKey != scene_key() || sSavedKinds == 0) {
        forget();
        x1_debug_result(result, size, "x1.light.restore.nothing", 0, 0);
        return Z_OK;
    }
    write_kind(sSavedKinds, &sSaved);
    forget();
    x1_debug_result(result, size, "x1.light.restore.done", 0, 0);
    return Z_OK;
}

static int run_hold(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)texts;
    if (sSceneKey != scene_key())
        forget();
    sHeldKinds = values[0] ? sEditedKinds : 0;
    if (values[0] && sHeldKinds == 0) {
        x1_debug_result(result, size, "x1.light.hold.nothing", 0, 0);
        return Z_OK;
    }
    x1_debug_result(result, size, values[0] ? "x1.light.hold.on" : "x1.light.hold.off", 0, 0);
    return Z_OK;
}

static size_t append(char *out, size_t size, size_t used, const char *format, ...) ZOHAR_PRINTF(4, 5);
static size_t append(char *out, size_t size, size_t used, const char *format, ...) {
    va_list arguments;
    int n;
    if (used >= size)
        return used;
    va_start(arguments, format);
    n = vsnprintf(out + used, size - used, format, arguments);
    va_end(arguments);
    if (n < 0)
        return used;
    return used + (size_t)n < size ? used + (size_t)n : size - 1;
}

/* The current values as action lines (script 0), or as the lines the original's light editor
 * and wind editor wrote for a script (script 1: DB_lightWrite, updateWind). */
static void look_text(int script, char *out, size_t size) {
    const StudioLight *light = x1_xglStudioGetLight2();
    const Vector4 *m = &x1_GameLoopState.map_color;
    unsigned int clear = x1_xglRenderClearColorGet();
    int camera = fog_camera(-1), i;
    const CfCameraDefinition *d = &x1_CfCameraDefine[camera];
    Wind wind;
    size_t used = 0;

    read_wind(&wind);
    out[0] = 0;
    if (!script) {
        used = append(out, size, used, "x1.light index=0 color=%.4f,%.4f,%.4f\n", light->ambient_color.x,
                      light->ambient_color.y, light->ambient_color.z);
        for (i = 0; i < PARALLEL; i++) {
            const StudioLightEntry *e = &light->lights[i];
            used = append(out, size, used, "x1.light index=%d color=%.4f,%.4f,%.4f dir=%.5f,%.5f,%.5f\n", i + 1,
                          e->color.x, e->color.y, e->color.z, e->direction.x, e->direction.y, e->direction.z);
        }
        used = append(out, size, used, "x1.map_color color=%.4f,%.4f,%.4f\n", m->x, m->y, m->z);
        used = append(out, size, used, "x1.clear_color color=%u,%u,%u\n", clear & 0xff, (clear >> 8) & 0xff,
                      (clear >> 16) & 0xff);
        if (x1_overlay_current() == OVERLAY_FIELD && x1_GameLoopState.kind != GAME_MODE_BATTLE)
            used = append(out, size, used, "x1.fog camera=%d near=%.3f far=%.3f min=%.4f max=%.4f color=%.0f,%.0f,%.0f\n",
                          camera, d->fog_parameters[0], d->fog_parameters[1], d->fog_parameters[2],
                          d->fog_parameters[3], d->fog_color.x, d->fog_color.y, d->fog_color.z);
        used = append(out, size, used, "x1.wind mode=%s vector=%.4f,%.4f,%.4f,%.4f power=%.4f time=%.4f\n",
                      wind.mode == EXM_WIND_POINT ? "point" : wind.mode == EXM_WIND_DIRECTIONAL ? "directional" : "off",
                      wind.vector.x, wind.vector.y, wind.vector.z, wind.vector.w, wind.power, wind.time);
    } else {
        /* The editors' own formats (x1_lightSetColorFormat and the others of db_light_write.c). */
        used = append(out, size, used, "light.setColor(%2d, %7.3ff, %7.3ff, %7.3ff);\n", 0, light->ambient_color.x,
                      light->ambient_color.y, light->ambient_color.z);
        for (i = 0; i < PARALLEL; i++) {
            const StudioLightEntry *e = &light->lights[i];
            used = append(out, size, used, "light.setColor(%2d, %7.3ff, %7.3ff, %7.3ff);\n", i + 1, e->color.x,
                          e->color.y, e->color.z);
            used = append(out, size, used, "light.setDirection2(%2d, %7.3ff, %7.3ff, %7.3ff);\n", i + 1,
                          e->direction.x, e->direction.y, e->direction.z);
        }
        used = append(out, size, used, "Stage.setColor(%1.3ff, %1.3ff, %1.3ff);\n", m->x, m->y, m->z);
        used = append(out, size, used, "setWindShake(%3.4ff, %3.4ff);\n", wind.power, wind.time);
        if (wind.mode == EXM_WIND_DIRECTIONAL)
            used = append(out, size, used, "setDirectionalWind(%3.4ff, %3.4ff, %3.4ff, %3.4ff);\n", wind.vector.x,
                          wind.vector.y, wind.vector.z, wind.vector.w);
        else if (wind.mode == EXM_WIND_POINT)
            used = append(out, size, used, "setPointWind(%3.4ff, %3.4ff, %3.4ff, %3.4ff);\n", wind.vector.x,
                          wind.vector.y, wind.vector.z, wind.vector.w);
        else
            used = append(out, size, used, "stopWind();\n");
    }
    (void)used;
}

static int run_text(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    static char lines[2048];
    int channel = zlog_channel("x1");
    char *line, *next;
    (void)user;
    (void)texts;
    look_text(values[0], lines, sizeof(lines));
    for (line = lines; line && *line; line = next) {
        next = strchr(line, '\n');
        if (next)
            *next++ = 0;
        zlog_write(channel, ZLOG_INFO, "lighting: %s", line);
    }
    x1_debug_result(result, size, "x1.light.text.done", 0, 0);
    return Z_OK;
}

/* For tests: the kinds changed and held, and the frames the scene wrote them again. */
unsigned x1_debug_light_state(unsigned *held, unsigned overwritten[6]) {
    if (held)
        *held = sHeldKinds;
    if (overwritten)
        memcpy(overwritten, sOverwritten, sizeof(sOverwritten));
    return sEditedKinds;
}

/* ---- The panel ---- */

static int in_field(void) {
    return x1_overlay_current() == OVERLAY_FIELD && x1_GameLoopState.kind != GAME_MODE_BATTLE;
}

static void request(const char *format, ...) ZOHAR_PRINTF(1, 2);
static void request(const char *format, ...) {
    char line[256];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(line, sizeof(line), format, arguments);
    va_end(arguments);
    zdbg_action_request(line);
}

static void overwritten_note(unsigned kind) {
    int i = kind_index(kind);
    if (!(sEditedKinds & kind) || sSceneKey != scene_key())
        return;
    if (sOverwritten[i] == 0) {
        zdbg_text_colored(COLOR_DIM, "%s", text("x1.light.note.edited"));
        return;
    }
    {
        char count[16];
        char line[256];
        const char *args[1] = {count};
        snprintf(count, sizeof(count), "%u", sOverwritten[i]);
        x1_debug_format(line, sizeof(line), 0, (sHeldKinds & kind) ? "x1.light.note.held" : "x1.light.note.overwritten",
                        args, 1);
        zdbg_text_colored(COLOR_WARN, "%s", line);
    }
}

/* The editor of one light of a set: its colour, and for a parallel light the angles it comes
 * from. prefix is the start of the request ("x1.light" or "x1.floor_light slot=3"). */
static void draw_set_light(const StudioLight *light, int index, const char *prefix, const char *name) {
    float color[3];
    const Vector4 *c = index == 0 ? &light->ambient_color : &light->lights[index - 1].color;
    char label[96];

    zdbg_push_id(index);
    color[0] = c->x;
    color[1] = c->y;
    color[2] = c->z;
    snprintf(label, sizeof(label), "%s##color", name);
    if (zdbg_color_edit3(label, color))
        request("%s index=%d color=%.4f,%.4f,%.4f", prefix, index, color[0], color[1], color[2]);
    if (index > 0) {
        const Vector4 *d = &light->lights[index - 1].direction;
        float yaw, pitch;
        angles_of(d, &yaw, &pitch);
        if (zdbg_slider_float(text("x1.light.yaw"), &yaw, -180.0f, 180.0f, "%.1f"))
            request("%s index=%d yaw=%.2f pitch=%.2f", prefix, index, yaw, pitch);
        zdbg_tooltip(text("x1.light.yaw.help"));
        if (zdbg_slider_float(text("x1.light.pitch"), &pitch, -90.0f, 90.0f, "%.1f"))
            request("%s index=%d yaw=%.2f pitch=%.2f", prefix, index, yaw, pitch);
        zdbg_tooltip(text("x1.light.pitch.help"));
        zdbg_text_colored(COLOR_DIM, "%s %.3f, %.3f, %.3f", text("x1.light.vector"), d->x, d->y, d->z);
    }
    zdbg_pop_id();
}

static void draw_scene_lights(void) {
    const StudioLight *light = x1_xglStudioGetLight2();
    int i;
    char name[64];

    zdbg_text_wrapped("%s", text("x1.light.scene.help"));
    overwritten_note(KIND_SCENE);
    draw_set_light(light, 0, "x1.light", text("x1.light.ambient"));
    for (i = 1; i <= PARALLEL; i++) {
        snprintf(name, sizeof(name), "%s %d", text("x1.light.parallel"), i);
        zdbg_separator();
        draw_set_light(light, i, "x1.light", name);
    }
}

static void draw_colours(void) {
    float map[3], clear[3];
    unsigned int c = x1_xglRenderClearColorGet();
    int i;

    overwritten_note(KIND_MAP);
    map[0] = x1_GameLoopState.map_color.x;
    map[1] = x1_GameLoopState.map_color.y;
    map[2] = x1_GameLoopState.map_color.z;
    if (zdbg_color_edit3(text("x1.light.map_color"), map)) {
        for (i = 0; i < 3; i++)
            map[i] = map[i] < 0.0f ? 0.0f : map[i] > MAP_COLOUR_MAX ? MAP_COLOUR_MAX : map[i];
        request("x1.map_color color=%.4f,%.4f,%.4f", map[0], map[1], map[2]);
    }
    zdbg_tooltip(text("x1.light.map_color.help"));
    overwritten_note(KIND_CLEAR);
    clear[0] = (float)(c & 0xff) / 255.0f;
    clear[1] = (float)((c >> 8) & 0xff) / 255.0f;
    clear[2] = (float)((c >> 16) & 0xff) / 255.0f;
    if (zdbg_color_edit3(text("x1.light.clear_color"), clear))
        request("x1.clear_color color=%.0f,%.0f,%.0f", clear[0] * 255.0f, clear[1] * 255.0f, clear[2] * 255.0f);
    zdbg_tooltip(text("x1.light.clear_color.help"));
}

static void draw_fog(void) {
    int camera = fog_camera(-1);
    CfCameraDefinition *d = &x1_CfCameraDefine[camera];
    float p[4], color[3];
    char line[160];
    char number[16];
    const char *args[1] = {number};

    if (!in_field()) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x1.light.fog.need_field"));
        return;
    }
    snprintf(number, sizeof(number), "%d", camera);
    x1_debug_format(line, sizeof(line), 0, "x1.light.fog.camera", args, 1);
    zdbg_text("%s", line);
    overwritten_note(KIND_FOG);
    memcpy(p, d->fog_parameters, sizeof(p));
    if (p[0] == 0.0f || p[1] == 0.0f) {
        zdbg_text_colored(COLOR_DIM, "%s", text("x1.light.fog.none"));
        if (zdbg_button(text("x1.light.fog.add")))
            request("x1.fog camera=%d near=50 far=250 min=0 max=0.8 color=128,128,128", camera);
        return;
    }
    if (zdbg_slider_float(text("x1.light.fog.near"), &p[0], 0.1f, 500.0f, "%.1f"))
        request("x1.fog camera=%d near=%.3f", camera, p[0]);
    if (zdbg_slider_float(text("x1.light.fog.far"), &p[1], 0.1f, 2000.0f, "%.1f"))
        request("x1.fog camera=%d far=%.3f", camera, p[1]);
    if (zdbg_slider_float(text("x1.light.fog.min"), &p[2], 0.0f, 1.0f, "%.3f"))
        request("x1.fog camera=%d min=%.4f", camera, p[2]);
    zdbg_tooltip(text("x1.light.fog.amount.help"));
    if (zdbg_slider_float(text("x1.light.fog.max"), &p[3], 0.0f, 1.0f, "%.3f"))
        request("x1.fog camera=%d max=%.4f", camera, p[3]);
    zdbg_tooltip(text("x1.light.fog.amount.help"));
    color[0] = d->fog_color.x / 255.0f;
    color[1] = d->fog_color.y / 255.0f;
    color[2] = d->fog_color.z / 255.0f;
    if (zdbg_color_edit3(text("x1.light.fog.color"), color))
        request("x1.fog camera=%d color=%.0f,%.0f,%.0f", camera, color[0] * 255.0f, color[1] * 255.0f,
                color[2] * 255.0f);
}

static void draw_floor_lights(void) {
    static int sSlot = 1;
    char prefix[48], name[64], line[200];
    int i, users = 0;

    zdbg_text_wrapped("%s", text("x1.light.floor.help"));
    overwritten_note(KIND_FLOOR);
    /* The characters that use a floor light now. */
    for (i = 0; i < ACTOR_COUNT; i++) {
        const Actor *a = &x1_actor[i];
        int id = a->unmodeled_92[0];
        if (a->inUseId == 0 || !(a->flags & ACTOR_FLAG_OWN_LIGHT) || id == 0)
            continue;
        if (users++ == 0)
            zdbg_text("%s", text("x1.light.floor.users"));
        snprintf(line, sizeof(line), "  %s %d (%04x): %s %d", text("x1.light.actor"), i,
                 (unsigned int)(unsigned short)a->inUseId, text("x1.light.floor.slot"), id);
        zdbg_text("%s", line);
    }
    if (users == 0)
        zdbg_text_colored(COLOR_DIM, "%s", text("x1.light.floor.no_users"));
    if (zdbg_input_int(text("x1.light.floor.slot"), &sSlot)) {
        if (sSlot < 1)
            sSlot = 1;
        if (sSlot > FLOOR_LIGHTS)
            sSlot = FLOOR_LIGHTS;
    }
    snprintf(prefix, sizeof(prefix), "x1.floor_light slot=%d", sSlot);
    draw_set_light(&x1_GameIdLight[sSlot - 1], 0, prefix, text("x1.light.ambient"));
    for (i = 1; i <= PARALLEL; i++) {
        snprintf(name, sizeof(name), "%s %d", text("x1.light.parallel"), i);
        draw_set_light(&x1_GameIdLight[sSlot - 1], i, prefix, name);
    }
}

static void draw_point_lights(void) {
    int i, shown = 0;
    for (i = 0; i < 3; i++) {
        Vector4 position, color;
        int on = x1_nmlModelGetGlobalPointLight((unsigned int)i, &position, &color);
        if (!on && color.x == 0.0f && color.y == 0.0f && color.z == 0.0f)
            continue;
        zdbg_text("%s %d: %.2f, %.2f, %.2f / %.3f, %.3f, %.3f", text("x1.light.point"), i, position.x, position.y,
                  position.z, color.x, color.y, color.z);
        shown++;
    }
    for (i = 0; i < ACTOR_COUNT; i++) {
        const Actor *a = &x1_actor[i];
        int k;
        if (a->inUseId == 0 || !(a->drawEnv.flags & 0x20))
            continue;
        for (k = 0; k < 3; k++) {
            const float *c = a->drawEnv.lightColor[k];
            if (c[0] == 0.0f && c[1] == 0.0f && c[2] == 0.0f)
                continue;
            zdbg_text("%s %d, %s %d: %.2f, %.2f, %.2f / %.3f, %.3f, %.3f", text("x1.light.actor"), i,
                      text("x1.light.point"), k, a->drawEnv.lightPosition[k][0], a->drawEnv.lightPosition[k][1],
                      a->drawEnv.lightPosition[k][2], c[0], c[1], c[2]);
            shown++;
        }
    }
    if (shown == 0)
        zdbg_text_colored(COLOR_DIM, "%s", text("x1.light.point.none"));
    zdbg_text_colored(COLOR_DIM, "%s", text("x1.light.point.help"));
}

static void draw_wind(void) {
    Wind w;
    static const char *const modes[3] = {"off", "directional", "point"};
    ZdbgChoice choices[4];
    int mode, count = wind_choices(0, choices, 4);
    float v[4], power, time;

    read_wind(&w);
    overwritten_note(KIND_WIND);
    mode = w.mode >= 0 && w.mode <= 2 ? w.mode : 0;
    if (zdbg_combo(text("x1.light.wind.mode"), choices + 1, count - 1, &mode))
        request("x1.wind mode=%s", modes[mode]);
    v[0] = w.vector.x;
    v[1] = w.vector.y;
    v[2] = w.vector.z;
    v[3] = w.vector.w;
    if (zdbg_slider_float("x##wind", &v[0], -2.0f, 2.0f, "%.3f") || zdbg_slider_float("y##wind", &v[1], -2.0f, 2.0f, "%.3f") ||
        zdbg_slider_float("z##wind", &v[2], -2.0f, 2.0f, "%.3f") || zdbg_slider_float("w##wind", &v[3], 0.0f, 2.0f, "%.3f"))
        request("x1.wind vector=%.4f,%.4f,%.4f,%.4f", v[0], v[1], v[2], v[3]);
    zdbg_tooltip(text("x1.light.wind.vector.help"));
    power = w.power;
    time = w.time;
    if (zdbg_slider_float(text("x1.light.wind.power"), &power, 0.0f, 1.0f, "%.3f"))
        request("x1.wind power=%.4f", power);
    if (zdbg_slider_float(text("x1.light.wind.time"), &time, -6.283f, 6.283f, "%.3f"))
        request("x1.wind time=%.4f", time);
    zdbg_tooltip(text("x1.light.wind.time.help"));
}

static void draw_lighting(void *user) {
    static char lines[2048];
    static int sScript;
    bool hold;
    int edited = sSceneKey == scene_key() ? (int)sEditedKinds : 0;
    (void)user;

    if (edited) {
        char kinds[160];
        size_t used = 0;
        int i;
        kinds[0] = 0;
        for (i = 0; i < KIND_COUNT; i++) {
            if (sEditedKinds & (1u << i))
                used = append(kinds, sizeof(kinds), used, "%s%s", used ? ", " : "", text(kKindKeys[i]));
        }
        zdbg_text_state(ZDBG_STATE_WARNING, "%s %s", text("x1.light.changed"), kinds);
    } else {
        zdbg_text_state(ZDBG_STATE_GOOD, "%s", text("x1.light.unchanged"));
    }
    zdbg_begin_disabled(edited ? 0 : text("x1.light.unchanged"));
    if (zdbg_button(text("x1.light.restore")))
        zdbg_action_request("x1.light_restore");
    zdbg_tooltip(text("x1.light.restore.help"));
    zdbg_same_line();
    hold = edited && sHeldKinds != 0;
    if (zdbg_checkbox(text("x1.light.hold"), &hold))
        request("x1.light_hold on=%d", hold ? 1 : 0);
    zdbg_tooltip(text("x1.light.hold.help"));
    zdbg_end_disabled();
    if (zdbg_button(text("x1.light.copy_actions"))) {
        look_text(0, lines, sizeof(lines));
        zdbg_copy_text(lines);
        sScript = 0;
    }
    zdbg_tooltip(text("x1.light.copy_actions.help"));
    zdbg_same_line();
    if (zdbg_button(text("x1.light.copy_script"))) {
        look_text(1, lines, sizeof(lines));
        zdbg_copy_text(lines);
        sScript = 1;
    }
    zdbg_tooltip(text("x1.light.copy_script.help"));
    if (zdbg_collapsing_header(text("x1.light.section.scene"), true))
        draw_scene_lights();
    if (zdbg_collapsing_header(text("x1.light.section.colours"), true))
        draw_colours();
    if (zdbg_collapsing_header(text("x1.light.section.fog"), true))
        draw_fog();
    if (zdbg_collapsing_header(text("x1.light.section.floor"), false))
        draw_floor_lights();
    if (zdbg_collapsing_header(text("x1.light.section.points"), false))
        draw_point_lights();
    if (zdbg_collapsing_header(text("x1.light.section.wind"), false))
        draw_wind();
    if (zdbg_collapsing_header(text("x1.light.section.other"), false))
        zdbg_text_wrapped("%s", text("x1.light.other"));
    if (zdbg_collapsing_header(text("x1.light.section.text"), false)) {
        look_text(sScript, lines, sizeof(lines));
        zdbg_text_wrapped("%s", lines);
    }
}

/* ---- Registration ---- */

static const char *always(void *user) {
    (void)user;
    return 0;
}

static const char *fog_available(void *user) {
    (void)user;
    return in_field() ? 0 : "x1.light.fog.need_field";
}

static void add(const char *id, const char *key, const ZdbgParam *params, int count,
                int (*run)(void *, const int *, const char *const *, char *, size_t), ZdbgUnavailable unavailable,
                unsigned flags) {
    ZdbgActionDesc a;
    char label[96], help[96];

    memset(&a, 0, sizeof(a));
    snprintf(label, sizeof(label), "x1.light.action.%s", key);
    snprintf(help, sizeof(help), "x1.light.action.%s.help", key);
    a.id = id;
    a.label_key = label;
    a.help_key = help;
    a.audience = ZDBG_FOR_TESTER;
    a.params = params;
    a.param_count = count;
    a.safe_point = ZDBG_AT_ANY_FRAME;
    a.unavailable = unavailable;
    a.run = run;
    a.flags = flags;
    zdbg_add_action(&a);
}

static int text_choices(void *user, ZdbgChoice *out, int max) {
    (void)user;
    if (max >= 2) {
        out[0] = (ZdbgChoice){0, "actions", text("x1.light.text.actions")};
        out[1] = (ZdbgChoice){1, "script", text("x1.light.text.script")};
    }
    return 2;
}

void x1_debug_light_register(void) {
    static const ZdbgParam light[] = {
        {"index", ZDBG_PARAM_INT, 0, PARALLEL, 1, 0}, {"color", ZDBG_PARAM_TEXT, 0, 0, 0, 0},
        {"dir", ZDBG_PARAM_TEXT, 0, 0, 0, 0},           {"yaw", ZDBG_PARAM_TEXT, 0, 0, 0, 0},
        {"pitch", ZDBG_PARAM_TEXT, 0, 0, 0, 0},
    };
    static const ZdbgParam floor[] = {
        {"slot", ZDBG_PARAM_INT, 1, FLOOR_LIGHTS, 1, 0}, {"index", ZDBG_PARAM_INT, 0, PARALLEL, 1, 0},
        {"color", ZDBG_PARAM_TEXT, 0, 0, 0, 0},           {"dir", ZDBG_PARAM_TEXT, 0, 0, 0, 0},
        {"yaw", ZDBG_PARAM_TEXT, 0, 0, 0, 0},             {"pitch", ZDBG_PARAM_TEXT, 0, 0, 0, 0},
    };
    static const ZdbgParam color[] = {
        {"color", ZDBG_PARAM_TEXT, 0, 0, 0, 0},
    };
    static const ZdbgParam fog[] = {
        {"camera", ZDBG_PARAM_INT, -1, CAMERAS - 1, -1, 0}, {"all", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
        {"near", ZDBG_PARAM_TEXT, 0, 0, 0, 0},              {"far", ZDBG_PARAM_TEXT, 0, 0, 0, 0},
        {"min", ZDBG_PARAM_TEXT, 0, 0, 0, 0},               {"max", ZDBG_PARAM_TEXT, 0, 0, 0, 0},
        {"color", ZDBG_PARAM_TEXT, 0, 0, 0, 0},
    };
    static const ZdbgParam wind[] = {
        {"mode", ZDBG_PARAM_CHOICE, 0, 0, WIND_KEEP, wind_choices}, {"vector", ZDBG_PARAM_TEXT, 0, 0, 0, 0},
        {"power", ZDBG_PARAM_TEXT, 0, 0, 0, 0},                     {"time", ZDBG_PARAM_TEXT, 0, 0, 0, 0},
    };
    static const ZdbgParam hold[] = {
        {"on", ZDBG_PARAM_BOOL, 0, 0, 1, 0},
    };
    static const ZdbgParam text_kind[] = {
        {"form", ZDBG_PARAM_CHOICE, 0, 0, 0, text_choices},
    };
    ZdbgPanelDesc p;

#define COUNT(table) ((int)(sizeof(table) / sizeof((table)[0])))
    add("x1.light", "light", light, COUNT(light), run_light, always, ZDBG_CHANGES_GAME);
    add("x1.floor_light", "floor_light", floor, COUNT(floor), run_floor_light, always, ZDBG_CHANGES_GAME);
    add("x1.map_color", "map_color", color, COUNT(color), run_map_color, always, ZDBG_CHANGES_GAME);
    add("x1.clear_color", "clear_color", color, COUNT(color), run_clear_color, always, ZDBG_CHANGES_GAME);
    add("x1.fog", "fog", fog, COUNT(fog), run_fog, fog_available, ZDBG_CHANGES_GAME);
    add("x1.wind", "wind", wind, COUNT(wind), run_wind, always, ZDBG_CHANGES_GAME);
    add("x1.light_restore", "restore", 0, 0, run_restore, always, ZDBG_CHANGES_GAME);
    add("x1.light_hold", "hold", hold, COUNT(hold), run_hold, always, ZDBG_CHANGES_GAME);
    add("x1.light_text", "text", text_kind, COUNT(text_kind), run_text, always, 0);
#undef COUNT

    memset(&p, 0, sizeof(p));
    p.id = "x1.lighting";
    p.title_key = "x1.light.title";
    p.group = ZDBG_GROUP_TEST;
    p.audience = ZDBG_FOR_TESTER;
    p.help_key = "x1.light.help";
    p.draw = draw_lighting;
    p.flags = ZDBG_CHANGES_GAME;
    zdbg_add_panel(&p);
}
