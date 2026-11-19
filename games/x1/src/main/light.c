#include "common.h"
#include "shared.h"
#include "main/jni.h"
#include "main/nml_model_set.h"
#include "main/string_utf_get_hash.h"
#include "main/toolkit.h"
#include "main/xgl_light.h"
#include "main/field_step.h"

/*
 * The natives of xeno/Light. Every native receives the calling script thread, the argument
 * slots and the result slot (include/main/jni.h). arguments[0] is the Light object and the
 * declared parameters follow.
 *
 * A Light object stands for one light of a light set: id 0 is the ambient light and ids 1
 * to 3 are the parallel lights. Its "peer" field refers to the light set: the light record
 * of a character, which is part of the actor and is named by a peer handle, or null for
 * the current light set of the studio.
 *
 * The vectors are aligned to 16 bytes because the light functions copy them as quadwords.
 */

/* Single-precision pi (IEEE-754 bits 0x40490fdb). */
#define PI_F (3.141592741f)

#define HALF_TURN_RADIANS PI_F

extern const char x1_lightIdFieldName[];
extern const char x1_lightPeerFieldName[];

extern void *x1_xglStudioGetLight2(void);
extern void x1_xglLightIntensityAmbient(void *light, void *intensity);
extern void x1_xglLightIntensityParallel(void *light, int index, void *intensity);
extern void x1_xglLightDirection(void *light, unsigned int index, const Vector4 *direction);

/*
 * The id and the light set of the Light object in a slot. The set is the object's peer, or
 * the current studio light set when the object has none. Returns 0 for a null object, which
 * the original followed.
 */
static int lightOf(const VMSlot *slot, int *light_id, void **light) {
    SceneObject object = x1_XTK_argObject(slot);

    if (object == 0) {
        return 0;
    }
    *light_id = x1_XTK_field(object, x1_classJava_xeno_Light, x1_lightIdFieldName)->i;
    *light = x1_XTK_peer(object, x1_classJava_xeno_Light, x1_lightPeerFieldName);
    if (*light == 0) {
        *light = x1_xglStudioGetLight2();
    }
    return 1;
}

/*
 * A script that sets the colour or the direction of the studio light on every logic frame moves
 * it: the picture shows the move along the logic frame (x1_FieldStepScript), and the logical
 * value is given back at the start of the next logic frame, before anything reads it. The light
 * record of an actor is left out, its blend is the actor's own (game_id_light_set.c). A step
 * longer than these limits is a cut: a colour in intensity units, a direction as the length of
 * the change of the unit vector.
 */
#define LIGHT_MOVE_COLOR 0.3f
#define LIGHT_MOVE_DIRECTION 0.3f

static void lightWillWrite(void *light, float *value, float limit) {
    if (light == x1_xglStudioGetLight2()) {
        x1_FieldStepScript(value, 3, 0, limit);
    }
}

/*
 * Sets the intensity of the Light object's light from (x, y, z): the ambient light for
 * id 0, otherwise parallel light id - 1.  Uses the current studio light when the
 * object has no peer light.
 */
void x1_Java_xeno_Light_setColor__FFF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    int light_id;
    void *light;
    _Alignas(16) Vector4 intensity;

    if (!lightOf(&arguments[0], &light_id, &light)) {
        return;
    }
    intensity.x = arguments[1].f;
    intensity.y = arguments[2].f;
    intensity.z = arguments[3].f;
    intensity.w = 1.0f;
    if (light_id == 0) {
        lightWillWrite(light, &((StudioLight *)light)->ambient_color.x, LIGHT_MOVE_COLOR);
        x1_xglLightIntensityAmbient(light, &intensity);
    } else {
        if ((unsigned int)(light_id - 1) < 3U) {
            lightWillWrite(light, &((StudioLight *)light)->lights[light_id - 1].color.x, LIGHT_MOVE_COLOR);
        }
        x1_xglLightIntensityParallel(light, light_id - 1, &intensity);
    }
}

/* Sets the direction of parallel light id - 1 from (x, y, z) given in degrees. */
void x1_Java_xeno_Light_setDirection__FFF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    int light_id;
    void *light;
    _Alignas(16) Vector4 angles;

    if (!lightOf(&arguments[0], &light_id, &light)) {
        return;
    }
    angles.x = (arguments[1].f / 180.0f) * HALF_TURN_RADIANS;
    angles.y = (arguments[2].f / 180.0f) * HALF_TURN_RADIANS;
    angles.z = (arguments[3].f / 180.0f) * HALF_TURN_RADIANS;
    angles.w = 1.0f;
    if ((unsigned int)(light_id - 1) < 3U) {
        lightWillWrite(light, &((StudioLight *)light)->lights[light_id - 1].direction.x, LIGHT_MOVE_DIRECTION);
    }
    x1_xglLightAngle(light, light_id - 1, &angles);
}

/* Sets the direction of parallel light id - 1 to (x, y, z). Ignored unless the index is 0 to 2. */
void x1_Java_xeno_Light_setDirection2__FFF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    int light_id;
    unsigned int parallel_index;
    void *light;
    _Alignas(16) Vector4 direction;

    if (!lightOf(&arguments[0], &light_id, &light)) {
        return;
    }
    parallel_index = light_id - 1;
    direction.x = arguments[1].f;
    direction.y = arguments[2].f;
    direction.z = arguments[3].f;
    direction.w = 1.0f;
    if (parallel_index < 3U) {
        lightWillWrite(light, &((StudioLight *)light)->lights[parallel_index].direction.x, LIGHT_MOVE_DIRECTION);
        x1_xglLightDirection(light, parallel_index, &direction);
    }
}

/*
 * The global point lights are kept inside the renderer. A script that sets the colour or the
 * position of one on every logic frame moves it: the picture shows the move along the logic frame
 * (x1_FieldStepScriptApply). The shadow holds the logical value, and the shown value is pushed to
 * the renderer only while the renderer still holds what was pushed last, so a reset of the lights
 * or another writer is left as it is. The logic does not read these values, only the draw and the
 * debug panel do. A light that is off is not tracked, so its first write is a cut.
 */
#define GLOBAL_LIGHT_COUNT 3
#define GLOBAL_LIGHT_MOVE_COLOR 0.3f
#define GLOBAL_LIGHT_MOVE_POSITION 2.0f

typedef struct {
    float shadow[GLOBAL_LIGHT_COUNT][4]; /* the logical value */
    float seen[GLOBAL_LIGHT_COUNT][4];   /* what the renderer held after the last push */
} GlobalLightValues;

static GlobalLightValues sGlobalPosition;
static GlobalLightValues sGlobalColor;

static int globalLightRead(unsigned int index, Vector4 *position, Vector4 *color) {
    return x1_nmlModelGetGlobalPointLight(index, position, color);
}

static int globalLightSame(const float *a, const float *b) {
    return __builtin_memcmp(a, b, 3 * sizeof(float)) == 0;
}

static void globalPositionApply(float *value, int count) {
    unsigned int index = (unsigned int)((value - &sGlobalPosition.shadow[0][0]) / 4);
    Vector4 position;
    Vector4 color;

    if (index >= GLOBAL_LIGHT_COUNT || !globalLightRead(index, &position, &color) ||
        !globalLightSame(&position.x, sGlobalPosition.seen[index]))
        return;
    position.x = value[0];
    position.y = value[1];
    position.z = value[2];
    x1_nmlModelSetGlobalPointLightPos(index, &position);
    globalLightRead(index, &position, &color);
    __builtin_memcpy(sGlobalPosition.seen[index], &position.x, 3 * sizeof(float));
}

static void globalColorApply(float *value, int count) {
    unsigned int index = (unsigned int)((value - &sGlobalColor.shadow[0][0]) / 4);
    Vector4 position;
    Vector4 color;

    if (index >= GLOBAL_LIGHT_COUNT || !globalLightRead(index, &position, &color) ||
        !globalLightSame(&color.x, sGlobalColor.seen[index]))
        return;
    color.x = value[0];
    color.y = value[1];
    color.z = value[2];
    x1_nmlModelSetGlobalPointLightCol(index, &color);
    globalLightRead(index, &position, &color);
    __builtin_memcpy(sGlobalColor.seen[index], &color.x, 3 * sizeof(float));
}

/* Loads the shadow with what the renderer holds and names the write to the step service. */
static void globalLightWillWrite(int index, int colour) {
    GlobalLightValues *values = colour ? &sGlobalColor : &sGlobalPosition;
    Vector4 position;
    Vector4 color;
    const Vector4 *held = colour ? &color : &position;

    if ((unsigned int)index >= GLOBAL_LIGHT_COUNT || !globalLightRead(index, &position, &color))
        return;
    __builtin_memcpy(values->shadow[index], &held->x, 3 * sizeof(float));
    x1_FieldStepScriptApply(values->shadow[index], 3, 0, colour ? GLOBAL_LIGHT_MOVE_COLOR : GLOBAL_LIGHT_MOVE_POSITION,
                            colour ? globalColorApply : globalPositionApply);
}

/* Records the value the script wrote as the logical value and what the renderer holds for it. */
static void globalLightWritten(int index, int colour, const Vector4 *written) {
    GlobalLightValues *values = colour ? &sGlobalColor : &sGlobalPosition;
    Vector4 position;
    Vector4 color;
    const Vector4 *held = colour ? &color : &position;

    if ((unsigned int)index >= GLOBAL_LIGHT_COUNT)
        return;
    values->shadow[index][0] = written->x;
    values->shadow[index][1] = written->y;
    values->shadow[index][2] = written->z;
    globalLightRead(index, &position, &color);
    __builtin_memcpy(values->seen[index], &held->x, 3 * sizeof(float));
}

/* Sets the colour of global point light `arguments[1]` from the three float arguments. */
void x1_Java_xeno_Light_setGlobalPointLightCol__IFFF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    _Alignas(16) Vector4 color;

    color.x = arguments[2].f;
    color.y = arguments[3].f;
    color.z = arguments[4].f;
    globalLightWillWrite(arguments[1].i, 1);
    x1_nmlModelSetGlobalPointLightCol(arguments[1].i, &color);
    globalLightWritten(arguments[1].i, 1, &color);
}

/* Sets the position of global point light `arguments[1]` from the three float arguments. */
void x1_Java_xeno_Light_setGlobalPointLightPos__IFFF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    _Alignas(16) Vector4 position;

    position.x = arguments[2].f;
    position.y = arguments[3].f;
    position.z = arguments[4].f;
    globalLightWillWrite(arguments[1].i, 0);
    x1_nmlModelSetGlobalPointLightPos(arguments[1].i, &position);
    globalLightWritten(arguments[1].i, 0, &position);
}

void x1_Java_xeno_Light_setGlobalPointLightReset__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_nmlModelSetGlobalPointLightReset();
}

const char x1_lightIdFieldName[8] = "id";

const char x1_lightPeerFieldName[8] = "peer";
