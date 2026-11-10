#include "common.h"
#include "shared.h"
#include "main/jni.h"
#include "main/nml_model_set.h"
#include "main/string_utf_get_hash.h"
#include "main/toolkit.h"
#include "main/xgl_light.h"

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
        x1_xglLightIntensityAmbient(light, &intensity);
    } else {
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
        x1_xglLightDirection(light, parallel_index, &direction);
    }
}

/* Sets the colour of global point light `arguments[1]` from the three float arguments. */
void x1_Java_xeno_Light_setGlobalPointLightCol__IFFF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    _Alignas(16) Vector4 color;

    color.x = arguments[2].f;
    color.y = arguments[3].f;
    color.z = arguments[4].f;
    x1_nmlModelSetGlobalPointLightCol(arguments[1].i, &color);
}

/* Sets the position of global point light `arguments[1]` from the three float arguments. */
void x1_Java_xeno_Light_setGlobalPointLightPos__IFFF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    _Alignas(16) Vector4 position;

    position.x = arguments[2].f;
    position.y = arguments[3].f;
    position.z = arguments[4].f;
    x1_nmlModelSetGlobalPointLightPos(arguments[1].i, &position);
}

void x1_Java_xeno_Light_setGlobalPointLightReset__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_nmlModelSetGlobalPointLightReset();
}

const char x1_lightIdFieldName[8] = "id";

const char x1_lightPeerFieldName[8] = "peer";
