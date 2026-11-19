#include "common.h"
#include "shared.h"
#include "main/jni.h"
#include "camera.h"
#include "act_2.h"
#include "main/string_utf_get_hash.h"
#include "main/xgl_2.h"
#include "quadword.h"
#include "main/exm_2.h"
#include "x1_script_peers.h"
#include "x1_script_mem.h"
#include "main/game_loop_state.h"
#include "x1_frame.h"

typedef struct TCamera TCamera;

/* Native argument records use the four-byte VM slots described by camera.h.
 * Each field below has the Java descriptor's type and the original load offset. An object
 * argument is a script reference. */
typedef struct CameraConstantArgs {
    zref camera;
    zref peer;
    float x, y, z;
} CameraConstantArgs;

typedef struct CameraVector3Args {
    zref camera;
    float x, y, z;
} CameraVector3Args;

typedef struct CameraScalarArgs {
    zref camera;
    float value;
} CameraScalarArgs;

typedef struct CameraCFAngleArgs {
    unsigned char unmodeled_00[4];
    int camera_index;
    float degrees[3];
    float angle_w;
} CameraCFAngleArgs;

typedef struct CameraCFAnglePersArgs {
    unsigned char unmodeled_00[4];
    int camera_index;
    float degrees[3];
    float angle_w;
    float perspective;
} CameraCFAnglePersArgs;

typedef struct CameraCFHokanArgs {
    unsigned char unmodeled_00[4];
    int camera_index;
    float interpolation[2];
} CameraCFHokanArgs;

typedef struct CameraCFLockArgs {
    unsigned char unmodeled_00[4];
    int camera_index;
    int lock_mode;
    float lock_position[3];
} CameraCFLockArgs;

typedef struct CameraSetModeArgs {
    zref camera;
    unsigned char mode;
    unsigned char unmodeled_05[3];
} CameraSetModeArgs;

typedef struct CameraCFPedestalArgs {
    unsigned char unmodeled_00[4];
    unsigned int selector;
    float offset[3];
    float perspective;
    float angles[3];
    float scale;
} CameraCFPedestalArgs;

typedef struct CameraCFPedestalHokanArgs {
    unsigned char unmodeled_00[4];
    int camera_index;
    int interpolate;
} CameraCFPedestalHokanArgs;

/* Runtime Java fields occupy one VM value word. The descriptor
 * supplies its byte offset. Its declared Java/native kind selects
 * the integer, floating or reference representation below. No fixed
 * Java-object field positions are assumed. */
typedef union CameraFieldValue {
    zref peer; /* the peer handle of an actor or of a map unit */
    float floating;
    u32 bits;
} CameraFieldValue;

/* The value cell of an instance field of a script object. */
#define JNI_CAMERA_FIELD(object, field) ((CameraFieldValue *)((unsigned char *)(object) + (field)->offset))


/* The engine's camera table: eight CameraWork records of 0x12c0 bytes each.
 * TCAMERA_get in src/main/tcamera.c indexes it the same way. */
extern CameraWork x1_tcamera[];

const char x1_cameraPeerFieldName[];

/* TCAMERA setters are defined in tcamera.c. Each takes the studio camera
 * first, then its scalar or xyz float values. */
extern void x1_TCAMERA_setRotate(TCamera *camera, float x, float y, float z);
extern void x1_TCAMERA_setRoll(TCamera *camera, float roll);
extern void x1_TCAMERA_setTranslate(TCamera *camera, float x, float y, float z);
extern void x1_TCAMERA_setFov(TCamera *camera, float fov);
extern void x1_TCAMERA_setView(TCamera *camera, float x, float y, float z);
extern void x1_TCAMERA_fogWritten(int index);
extern JavaField *x1_lookupClassField(void *class_object, void *name, int flags);

/*
 * The event camera behind a xeno.Camera reference. The original took the reference for the
 * address of the camera record. Null after a report when the reference is not a camera
 * object, and the native that asked does nothing then.
 */
static CameraWork *cameraWork(zref reference) {
    int camera_id = x1_script_camera_id(reference);

    if (camera_id < 0) {
        return 0;
    }
    return &x1_tcamera[camera_id];
}

/*
 * The floats of a Java float[] argument and their count. Null after a report when the
 * reference or the array's data is bad. The spline keeps the pointer, as the original did:
 * the array lives in the script heap for as long as the scene does.
 */
static const float *cameraSamples(zref reference, unsigned int *length) {
    const JavaFloatArray *array = x1_script_ref(reference, sizeof(JavaFloatArray));
    const float *elements;

    *length = 0;
    if (array == 0) {
        return 0;
    }
    elements = x1_script_ref(array->elements, (size_t)array->length * sizeof(float));
    if (elements != 0) {
        *length = array->length;
    }
    return elements;
}

/*
 * The position that a constant channel follows: the position of the actor behind a Chr
 * object, or of the map unit behind a Unit object. Both records start with the same words
 * up to the position, and the original read the position of either through the actor's
 * layout. Null when the object is neither or has no peer.
 */
static Vector4 *cameraReferencePosition(zref reference) {
    SceneObject object = x1_JNI_objectFromRef(reference, sizeof(ObjectHeader));
    JavaField *peer_field;

    if (object == 0) {
        return 0;
    }
    if (x1_JNI_isInstanceOf(object, x1_classJava_xeno_Chr) == 1) {
        Actor *actor;

        peer_field = x1_lookupClassField(x1_classJava_xeno_Chr, x1_loadConstString(x1_cameraPeerFieldName, -1), 0);
        actor = x1_script_actor(JNI_CAMERA_FIELD(object, peer_field)->peer);
        return actor != 0 ? &actor->position : 0;
    }
    if (x1_JNI_isInstanceOf(object, x1_classJava_xeno_Unit) == 1) {
        MapUnitRecord *unit;

        peer_field = x1_lookupClassField(x1_classJava_xeno_Unit, x1_loadConstString(x1_cameraPeerFieldName, -1), 0);
        unit = x1_script_unit(JNI_CAMERA_FIELD(object, peer_field)->peer);
        return unit != 0 ? &unit->position : 0;
    }
    return 0;
}
/*
 * Rotation getters: return one axis of the studio camera rotation, converted
 * from radians to degrees.
 */
void x1_Java_xeno_Camera_getRotateX__(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraGetterArgs *arguments = (CameraGetterArgs *)x1_slots;
    float *result = (float *)x1_slotResult;
    CameraWork *camera = cameraWork(arguments->camera);

    (void)environment;
    if (camera == 0) {
        return;
    }
    *result = x1_xglStudioGetCamera2(camera->camera_id)->rotation.vector.x / 3.1415927f * 180.0f;
}

void x1_Java_xeno_Camera_getRotateY__(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraGetterArgs *arguments = (CameraGetterArgs *)x1_slots;
    float *result = (float *)x1_slotResult;
    CameraWork *camera = cameraWork(arguments->camera);

    (void)environment;
    if (camera == 0) {
        return;
    }
    *result = x1_xglStudioGetCamera2(camera->camera_id)->rotation.vector.y / 3.1415927f * 180.0f;
}

void x1_Java_xeno_Camera_getRotateZ__(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraGetterArgs *arguments = (CameraGetterArgs *)x1_slots;
    float *result = (float *)x1_slotResult;
    CameraWork *camera = cameraWork(arguments->camera);

    (void)environment;
    if (camera == 0) {
        return;
    }
    *result = x1_xglStudioGetCamera2(camera->camera_id)->rotation.vector.z / 3.1415927f * 180.0f;
}

void x1_Java_xeno_Camera_getTranslateX__(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraGetterArgs *arguments = (CameraGetterArgs *)x1_slots;
    float *result = (float *)x1_slotResult;
    CameraWork *camera = cameraWork(arguments->camera);

    (void)environment;
    if (camera == 0) {
        return;
    }
    *result = x1_xglStudioGetCamera2(camera->camera_id)->position.vector.x;
}

void x1_Java_xeno_Camera_getTranslateY__(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraGetterArgs *arguments = (CameraGetterArgs *)x1_slots;
    float *result = (float *)x1_slotResult;
    CameraWork *camera = cameraWork(arguments->camera);

    (void)environment;
    if (camera == 0) {
        return;
    }
    *result = x1_xglStudioGetCamera2(camera->camera_id)->position.vector.y;
}

void x1_Java_xeno_Camera_getTranslateZ__(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraGetterArgs *arguments = (CameraGetterArgs *)x1_slots;
    float *result = (float *)x1_slotResult;
    CameraWork *camera = cameraWork(arguments->camera);

    (void)environment;
    if (camera == 0) {
        return;
    }
    *result = x1_xglStudioGetCamera2(camera->camera_id)->position.vector.z;
}

/* Java native: starts a spline on the field-of-view channel from the float sample array. */
void x1_Java_xeno_Camera_fovSPL__aFI(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraSplineRequest *request = (CameraSplineRequest *)x1_slots;
    void *result = (void *)x1_slotResult;
    CameraWork *camera = cameraWork(request->camera);
    unsigned int weight_mode = request->weight_mode;
    unsigned int sample_count;
    const float *samples = cameraSamples(request->samples, &sample_count);

    (void)environment;
    (void)result;
    if (camera == 0 || samples == 0) {
        return;
    }
    (void)x1_xglStudioGetCamera2(camera->camera_id);
    camera->mode[CAMERA_CHANNEL_FOV] = CAMERA_MODE_SPLINE;
    camera->frame[CAMERA_CHANNEL_FOV] = 0;
    x1_SPL_init(&camera->fov.spline, weight_mode, samples, sample_count >> 1, 1);
    camera->fov.spline.first_key = -1;
}

/* Makes studio camera camera_id the only active one and records its index in the game loop state. */
static void camera_change(int camera_id) {
    StudioCamera *studio_camera;
    int index;

    /* Another camera shows the scene from now on: a cut. */
    if (camera_id != x1_GameLoopState.active_camera) {
        x1_frame_camera_cut();
    }
    for (index = 0; index < STUDIO_CAMERA_COUNT; index++) {
        studio_camera = x1_xglStudioGetCamera2(index);
        if (camera_id == index) {
            studio_camera->active = 1;
            x1_GameLoopState.active_camera = (short)index;
        } else {
            studio_camera->active = 0;
        }
    }
}

void x1_Java_xeno_Camera_change__(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraGetterArgs *arguments = (CameraGetterArgs *)x1_slots;
    CameraWork *camera = cameraWork(arguments->camera);

    (void)environment;
    if (camera == 0) {
        return;
    }
    camera_change(camera->camera_id);
}

/*
 * Starts a spline on the view channel. selection 0 sets only the spline; 1 also
 * stores the key range from the request.
 */
static void CAMERA_rotateSPL(int selection, JavaEnvironment *environment, CameraSplineRequest *request, void *result) {
    CameraWork *camera = cameraWork(request->camera);
    unsigned int weight_mode = request->weight_mode;
    unsigned int sample_count;
    const float *samples;

    (void)environment;
    (void)result;
    samples = cameraSamples(request->samples, &sample_count);
    if (camera == 0 || samples == 0) {
        return;
    }
    (void)x1_xglStudioGetCamera2(camera->camera_id);
    camera->mode[CAMERA_CHANNEL_VIEW] = CAMERA_MODE_ROTATE_SPLINE;
    camera->frame[CAMERA_CHANNEL_VIEW] = 0;

    /* The spline is the spline member of the view channel payload (CameraWork.view,
     * +0x4d0). A rotation key is four floats (weight, x, y, z; see SplinePoint in
     * src/main/spl.h), so the float count >> 2 gives the key count. */
    switch (selection) {
    case 0:
        x1_SPL_init(&camera->view.spline, weight_mode, samples, sample_count >> 2, 3);
        camera->view.spline.first_key = -1;
        break;
    case 1:
        x1_SPL_init(&camera->view.spline, weight_mode, samples, sample_count >> 2, 3);
        camera->view.spline.first_key = request->first_key;
        camera->view.spline.last_key = request->last_key;
        break;
    }
}

void x1_Java_xeno_Camera_rotateSPL__aFI(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraSplineRequest *arguments = (CameraSplineRequest *)x1_slots;
    void *result = (void *)x1_slotResult;
    /* The VM supplies a result slot as the helper's fourth ABI argument, even
     * though CAMERA_rotateSPL does not read it. */
    CAMERA_rotateSPL(0, environment, arguments, result);
}

void x1_Java_xeno_Camera_rotateSPL__aFIII(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraSplineRequest *arguments = (CameraSplineRequest *)x1_slots;
    void *result = (void *)x1_slotResult;
    /* Keep forwarding the VM's unused result slot in the original ABI slot. */
    CAMERA_rotateSPL(1, environment, arguments, result);
}

void x1_Java_xeno_Camera_setActive__Z(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraSetActiveArgs *arguments = (CameraSetActiveArgs *)x1_slots;
    void *result = (void *)x1_slotResult;
    CameraWork *camera = cameraWork(arguments->camera);

    (void)environment;
    (void)result;
    if (camera == 0) {
        return;
    }
    x1_xglStudioGetCamera2(camera->camera_id)->active = arguments->active;
}

/*
 * Java native: gives the xeno.Camera object of event camera camera_id. The original
 * returned the address of the camera record as the object. The port returns the camera's
 * object of x1_script_peers.h, and a number outside the eight cameras gives null after a
 * report where the original indexed past the table.
 */
void x1_Java_xeno_Camera_create__I(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraCreateArgs *arguments = (CameraCreateArgs *)x1_slots;
    VMSlot *result = (VMSlot *)x1_slotResult;
    int camera_id = arguments->camera_id;
    CameraWork *camera;
    JavaClass *camera_class = x1_classJava_xeno_Camera;
    zref object = x1_script_camera_ref(camera_id, camera_class);

    (void)environment;
    if (object == 0) {
        result->ref = 0;
        return;
    }
    camera = &x1_tcamera[camera_id];
    /* Seed the native camera's field-of-view scale and Java class reference. */
    camera->fov_scale = 1.2f;
    camera->object_header.classPointer = zref_from_ptr(camera_class->classPointer);
    camera->camera_id = camera_id;
    x1_xglStudioGetCamera2(camera_id);
    result->ref = object;
}

/*
 * Java native: sets a constant translation channel from x, y and z. A Chr or Unit
 * peer supplies the reference position from its actor.
 */
void x1_Java_xeno_Camera_transCNS__Ljava_lang_Object_FFF(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    VMSlot *arguments = (VMSlot *)x1_slots;
    void *result = (void *)x1_slotResult;
    CameraWork *camera;
    int camera_id;
    float value[3];
    Vector4 *reference_position;

    (void)environment;
    (void)result;
    camera = cameraWork(arguments[0].ref);
    if (camera == 0) {
        return;
    }
    camera_id = camera->camera_id;
    value[0] = arguments[2].f;
    value[1] = arguments[3].f;
    value[2] = arguments[4].f;
    x1_xglStudioGetCamera2(camera_id);
    /* The object is a Chr or a Unit, and the channel follows the position of its peer. For
     * any other object the original kept the position that the channel followed before. The
     * port also keeps it when the object has no peer, and it does not switch the channel to
     * the constant mode while the channel has no position to follow, because the camera
     * update would read through the null pointer. */
    reference_position = cameraReferencePosition(arguments[1].ref);
    if (reference_position != 0) {
        camera->translate.constant.reference_position = reference_position;
    }
    if (camera->translate.constant.reference_position == 0) {
        x1_script_fault("Camera constant channel without an actor or a unit to follow");
        return;
    }
    camera->mode[CAMERA_CHANNEL_TRANSLATE] = CAMERA_MODE_CONSTANT;
    camera->translate.constant.reference_mode = 1;
    {
        float component;
        component = value[0];
        camera->translate.constant.offset.x = component;
    }
    {
        float component;
        component = value[1];
        camera->translate.constant.offset.y = component;
    }
    {
        float component;
        component = value[2];
        camera->translate.constant.offset.z = component;
    }
}

/*
 * Starts a spline on the translation channel. selection 1 offsets the weight
 * mode by 2 and stores the key range from the request.
 */
static void CAMERA_transSPL(int selection, JavaEnvironment *environment, CameraSplineRequest *request, void *result) {
    CameraWork *camera = cameraWork(request->camera);
    unsigned int weight_mode = request->weight_mode;
    unsigned int sample_count;
    const float *samples;

    (void)environment;
    (void)result;
    samples = cameraSamples(request->samples, &sample_count);
    if (camera == 0 || samples == 0) {
        return;
    }
    (void)x1_xglStudioGetCamera2(camera->camera_id);
    camera->mode[CAMERA_CHANNEL_TRANSLATE] = CAMERA_MODE_SPLINE;
    camera->frame[CAMERA_CHANNEL_TRANSLATE] = 0;
    switch (selection) {
    case 0:
        x1_SPL_init(&camera->translate.spline, weight_mode, samples, sample_count >> 2, 3);
        camera->translate.spline.first_key = -1;
        break;
    case 1:
        x1_SPL_init(&camera->translate.spline, weight_mode + 2, samples, sample_count >> 2, 3);
        camera->translate.spline.first_key = request->first_key;
        camera->translate.spline.last_key = request->last_key;
        break;
    }
}

void x1_Java_xeno_Camera_transSPL__aFI(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraSplineRequest *request = (CameraSplineRequest *)x1_slots;
    void *result = (void *)x1_slotResult;
    CAMERA_transSPL(0, environment, request, result);
}

void x1_Java_xeno_Camera_transSPL__aFIII(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraSplineRequest *request = (CameraSplineRequest *)x1_slots;
    void *result = (void *)x1_slotResult;
    CAMERA_transSPL(1, environment, request, result);
}

/*
 * Java native: sets a constant view channel (look-at point) from x, y and z. A Chr
 * or Unit peer supplies the reference position from its actor.
 */
void x1_Java_xeno_Camera_viewCNS__Ljava_lang_Object_FFF(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    VMSlot *arguments = (VMSlot *)x1_slots;
    void *result = (void *)x1_slotResult;
    CameraWork *camera;
    int camera_id;
    float value[3];
    Vector4 *reference_position;

    (void)environment;
    (void)result;
    camera = cameraWork(arguments[0].ref);
    if (camera == 0) {
        return;
    }
    camera_id = camera->camera_id;
    value[0] = arguments[2].f;
    value[1] = arguments[3].f;
    value[2] = arguments[4].f;
    x1_xglStudioGetCamera2(camera_id);
    /* The object is a Chr or a Unit, and the channel follows the position of its peer. For
     * any other object the original kept the position that the channel followed before. The
     * port also keeps it when the object has no peer, and it does not switch the channel to
     * the constant mode while the channel has no position to follow, because the camera
     * update would read through the null pointer. */
    reference_position = cameraReferencePosition(arguments[1].ref);
    if (reference_position != 0) {
        camera->view.constant.reference_position = reference_position;
    }
    if (camera->view.constant.reference_position == 0) {
        x1_script_fault("Camera constant channel without an actor or a unit to follow");
        return;
    }
    camera->mode[CAMERA_CHANNEL_VIEW] = CAMERA_MODE_CONSTANT;
    camera->view.constant.reference_mode = 1;
    {
        float component;
        component = value[0];
        camera->view.constant.offset.x = component;
    }
    {
        float component;
        component = value[1];
        camera->view.constant.offset.y = component;
    }
    {
        float component;
        component = value[2];
        camera->view.constant.offset.z = component;
    }
}

/* Starts a spline on the view channel. Selection 1 also stores the key range. */
static void CAMERA_viewSPL(int selection, JavaEnvironment *environment, CameraSplineRequest *request, void *result) {
    CameraWork *camera = cameraWork(request->camera);
    unsigned int weight_mode = request->weight_mode;
    unsigned int sample_count;
    const float *samples;

    (void)environment;
    (void)result;
    samples = cameraSamples(request->samples, &sample_count);
    if (camera == 0 || samples == 0) {
        return;
    }
    (void)x1_xglStudioGetCamera2(camera->camera_id);
    camera->mode[CAMERA_CHANNEL_VIEW] = CAMERA_MODE_SPLINE;
    camera->frame[CAMERA_CHANNEL_VIEW] = 0;
    switch (selection) {
    case 0:
        x1_SPL_init(&camera->view.spline, weight_mode, samples, sample_count >> 2, 3);
        camera->view.spline.first_key = -1;
        break;
    case 1:
        x1_SPL_init(&camera->view.spline, weight_mode, samples, sample_count >> 2, 3);
        camera->view.spline.first_key = request->first_key;
        camera->view.spline.last_key = request->last_key;
        break;
    }
}

void x1_Java_xeno_Camera_viewSPL__aFI(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraSplineRequest *request = (CameraSplineRequest *)x1_slots;
    void *result = (void *)x1_slotResult;
    CAMERA_viewSPL(0, environment, request, result);
}

void x1_Java_xeno_Camera_viewSPL__aFIII(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraSplineRequest *request = (CameraSplineRequest *)x1_slots;
    void *result = (void *)x1_slotResult;
    CAMERA_viewSPL(1, environment, request, result);
}

/* Java native: starts a spline on the roll channel from the float sample array. */
void x1_Java_xeno_Camera_rollSPL__aFI(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraSplineRequest *request = (CameraSplineRequest *)x1_slots;
    void *result = (void *)x1_slotResult;
    CameraWork *camera = cameraWork(request->camera);
    unsigned int weight_mode = request->weight_mode;
    unsigned int sample_count;
    const float *samples = cameraSamples(request->samples, &sample_count);

    (void)environment;
    (void)result;
    if (camera == 0 || samples == 0) {
        return;
    }
    (void)x1_xglStudioGetCamera2(camera->camera_id);
    camera->mode[CAMERA_CHANNEL_ROLL] = CAMERA_MODE_SPLINE;
    camera->frame[CAMERA_CHANNEL_ROLL] = 0;
    x1_SPL_init(&camera->roll.spline, weight_mode, samples, sample_count >> 1, 1);
    camera->roll.spline.first_key = -1;
}

void x1_Java_xeno_Camera_setRotate__FFF(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    VMSlot *arguments = (VMSlot *)x1_slots;
    CameraWork *camera = cameraWork(arguments[0].ref);
    StudioCamera *studio_camera;

    (void)environment;
    if (camera == 0) {
        return;
    }
    studio_camera = x1_xglStudioGetCamera2(camera->camera_id);
    camera->mode[CAMERA_CHANNEL_VIEW] = CAMERA_MODE_IDLE;
    {
        float x;
        float y;
        float z;
        x = arguments[1].f;
        y = arguments[2].f;
        z = arguments[3].f;
        x1_TCAMERA_setRotate((void *)studio_camera, x, y, z);
    }
}

void x1_Java_xeno_Camera_setRoll__F(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    VMSlot *arguments = (VMSlot *)x1_slots;
    CameraWork *camera = cameraWork(arguments[0].ref);
    StudioCamera *studio_camera;

    (void)environment;
    if (camera == 0) {
        return;
    }
    studio_camera = x1_xglStudioGetCamera2(camera->camera_id);
    camera->mode[CAMERA_CHANNEL_ROLL] = CAMERA_MODE_IDLE;
    {
        float value;
        value = arguments[1].f;
        x1_TCAMERA_setRoll((void *)studio_camera, value);
    }
}

void x1_Java_xeno_Camera_setTranslate__FFF(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    VMSlot *arguments = (VMSlot *)x1_slots;
    CameraWork *camera = cameraWork(arguments[0].ref);
    StudioCamera *studio_camera;

    (void)environment;
    if (camera == 0) {
        return;
    }
    studio_camera = x1_xglStudioGetCamera2(camera->camera_id);
    camera->mode[CAMERA_CHANNEL_TRANSLATE] = CAMERA_MODE_IDLE;
    {
        float x;
        float y;
        float z;
        x = arguments[1].f;
        y = arguments[2].f;
        z = arguments[3].f;
        x1_TCAMERA_setTranslate((void *)studio_camera, x, y, z);
    }
}

void x1_Java_xeno_Camera_setFov__F(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    VMSlot *arguments = (VMSlot *)x1_slots;
    CameraWork *camera = cameraWork(arguments[0].ref);
    StudioCamera *studio_camera;

    (void)environment;
    if (camera == 0) {
        return;
    }
    studio_camera = x1_xglStudioGetCamera2(camera->camera_id);
    camera->mode[CAMERA_CHANNEL_FOV] = CAMERA_MODE_IDLE;
    {
        float value;
        value = arguments[1].f;
        x1_TCAMERA_setFov((void *)studio_camera, value);
    }
}

void x1_Java_xeno_Camera_getFov__(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraGetterArgs *arguments = (CameraGetterArgs *)x1_slots;
    float *result = (float *)x1_slotResult;
    CameraWork *camera = cameraWork(arguments->camera);

    (void)environment;
    if (camera == 0) {
        return;
    }
    *result = x1_xglStudioGetCamera2(camera->camera_id)->fov / 3.1415927f * 180.0f;
}

void x1_Java_xeno_Camera_setView__FFF(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    VMSlot *arguments = (VMSlot *)x1_slots;
    CameraWork *camera = cameraWork(arguments[0].ref);
    StudioCamera *studio_camera;

    (void)environment;
    if (camera == 0) {
        return;
    }
    studio_camera = x1_xglStudioGetCamera2(camera->camera_id);
    camera->mode[CAMERA_CHANNEL_VIEW] = CAMERA_MODE_IDLE;
    {
        float x;
        float y;
        float z;
        x = arguments[1].f;
        y = arguments[2].f;
        z = arguments[3].f;
        x1_TCAMERA_setView((void *)studio_camera, x, y, z);
    }
}

/*
 * Java native: sets the studio camera state. In the peer state the Chr peer's
 * actor is stored in camera->peer, or NULL when no peer is given.
 */
void x1_Java_xeno_Camera_start__ILjava_lang_Object_(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraStartArgs *arguments = (CameraStartArgs *)x1_slots;
    void *result = (void *)x1_slotResult;
    CameraFieldValue *field_value;
    CameraWork *camera = cameraWork(arguments->camera);
    int state = arguments->state;
    SceneObject peer;
    JavaField *peer_field;

    (void)environment;
    (void)result;
    if (camera == 0) {
        return;
    }
    peer = x1_JNI_objectFromRef(arguments->peer, sizeof(ObjectHeader));
    x1_xglStudioGetCamera2(camera->camera_id)->state = state;
    if (state == STUDIO_CAMERA_STATE_PEER) {
        if (peer != 0) {
            if (x1_JNI_isInstanceOf(peer, x1_classJava_xeno_Chr) != 0) {
                peer_field =
                    x1_lookupClassField(x1_classJava_xeno_Chr, x1_loadConstString(x1_cameraPeerFieldName, -1), 0);
                /* The offset of the Chr peer field is only known at run time, from
                 * lookupClassField. The field holds the actor's peer handle. */
                field_value = JNI_CAMERA_FIELD(peer, peer_field);
                camera->peer = x1_script_actor(field_value->peer);
            }
        } else {
            camera->peer = 0;
        }
    }
}

/*
 * Java native: sets the first three angles (degrees, converted to radians and
 * wrapped to one turn) and angle_w of one CF camera definition, or of all of them
 * when camera_index is negative.
 */
void x1_Java_xeno_Camera_setCFAngle__IFFFF(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraCFAngleArgs *arguments = (CameraCFAngleArgs *)x1_slots;
    CfCameraDefinition *definition;
    float angles[4];
    float full_turn;
    int index;
    int last;

    (void)environment;
    if (arguments->camera_index < 0) {
        index = 0;
        last = CF_CAMERA_COUNT;
    } else {
        index = arguments->camera_index;
        last = index + 1;
    }
    definition = &x1_CfCameraDefine[index];
    full_turn = 6.2831855f;
    angles[0] = arguments->degrees[0] / 180.0f * 3.1415927f;
    angles[1] = arguments->degrees[1] / 180.0f * 3.1415927f;
    angles[2] = arguments->degrees[2] / 180.0f * 3.1415927f;
    angles[3] = arguments->angle_w;
    while (angles[0] < 0.0f) {
        angles[0] += full_turn;
    }
    while (angles[0] > full_turn) {
        angles[0] -= full_turn;
    }
    while (angles[1] < 0.0f) {
        angles[1] += full_turn;
    }
    while (angles[1] > full_turn) {
        angles[1] -= full_turn;
    }
    while (angles[2] < 0.0f) {
        angles[2] += full_turn;
    }
    while (angles[2] > full_turn) {
        angles[2] -= full_turn;
    }
    for (; index < last; index++) {
        float *source = angles;

        definition->pedestal_mode = 0;
        QuadwordCopy(definition->angles.values, source);
        definition->current_yaw = definition->angles.values[1];
        definition++;
    }
    x1_GameLoopState.camera_flags |= GAME_CAMERA_FLAG_MODE_CHANGED;
}

/* Java native: as setCFAngle, and also stores the perspective converted to radians. */
void x1_Java_xeno_Camera_setCFAnglePers__IFFFFF(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraCFAnglePersArgs *arguments = (CameraCFAnglePersArgs *)x1_slots;
    CfCameraDefinition *definition;
    float angles[4];
    float perspective;
    float full_turn;
    int index;
    int last;

    (void)environment;
    if (arguments->camera_index < 0) {
        index = 0;
        last = CF_CAMERA_COUNT;
    } else {
        index = arguments->camera_index;
        last = index + 1;
    }
    definition = &x1_CfCameraDefine[index];
    full_turn = 6.2831855f;
    angles[0] = arguments->degrees[0] / 180.0f * 3.1415927f;
    angles[1] = arguments->degrees[1] / 180.0f * 3.1415927f;
    angles[2] = arguments->degrees[2] / 180.0f * 3.1415927f;
    angles[3] = arguments->angle_w;
    perspective = arguments->perspective / 180.0f * 3.1415927f;
    while (angles[0] < 0.0f) {
        angles[0] += full_turn;
    }
    while (angles[0] > full_turn) {
        angles[0] -= full_turn;
    }
    while (angles[1] < 0.0f) {
        angles[1] += full_turn;
    }
    while (angles[1] > full_turn) {
        angles[1] -= full_turn;
    }
    while (angles[2] < 0.0f) {
        angles[2] += full_turn;
    }
    while (angles[2] > full_turn) {
        angles[2] -= full_turn;
    }
    for (; index < last; index++) {
        float *source = angles;

        definition->pedestal_mode = 0;
        QuadwordCopy(definition->angles.values, source);
        definition->perspective = perspective;
        definition->current_yaw = definition->angles.values[1];
        definition++;
    }
    x1_GameLoopState.camera_flags |= GAME_CAMERA_FLAG_MODE_CHANGED;
}

/*
 * Java native: sets the yaw and pitch interpolation frames of one CF camera
 * definition, or of all of them when camera_index is negative.
 */
void x1_Java_xeno_Camera_setCFHokan__IFF(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraCFHokanArgs *arguments = (CameraCFHokanArgs *)x1_slots;
    CfCameraDefinition *definition;
    float yaw_frames;
    float pitch_frames;
    int index;
    int last;

    (void)environment;
    if (arguments->camera_index < 0) {
        index = 0;
        last = CF_CAMERA_COUNT;
    } else {
        index = arguments->camera_index;
        last = index + 1;
    }
    yaw_frames = arguments->interpolation[0];
    pitch_frames = arguments->interpolation[1];
    definition = &x1_CfCameraDefine[index];
    for (; index < last; index++) {
        definition->interpolation[0] = yaw_frames;
        definition->interpolation[1] = pitch_frames;
        definition++;
    }
    x1_GameLoopState.camera_flags |= GAME_CAMERA_FLAG_MODE_CHANGED;
}

/*
 * Java native: sets the lock mode and lock position of one CF camera definition,
 * or of all of them when camera_index is negative.
 */
void x1_Java_xeno_Camera_setCFLock__IIFFF(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraCFLockArgs *arguments = (CameraCFLockArgs *)x1_slots;
    CfCameraDefinition *definition;
    int lock_mode;
    float x;
    float y;
    float z;
    int index;
    int last;

    (void)environment;
    if (arguments->camera_index < 0) {
        index = 0;
        last = CF_CAMERA_COUNT;
    } else {
        index = arguments->camera_index;
        last = index + 1;
    }
    lock_mode = arguments->lock_mode;
    x = arguments->lock_position[0];
    y = arguments->lock_position[1];
    z = arguments->lock_position[2];
    definition = &x1_CfCameraDefine[index];
    for (; index < last; index++) {
        definition->lock_mode = lock_mode;
        definition->lock_position[0] = x;
        definition->lock_position[1] = y;
        definition->lock_position[2] = z;
        definition++;
    }
    x1_GameLoopState.camera_flags |= GAME_CAMERA_FLAG_MODE_CHANGED;
}

/*
 * Java native: sets the offset and the two offset parameter mode/value pairs of one
 * CF camera definition, or of all of them when the index is negative.
 */
void x1_Java_xeno_Camera_setCFOffset__IFFFIFIF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    CfCameraDefinition *definition;
    CameraVector3 offset;
    short first_mode;
    float first_value;
    short second_mode;
    float second_value;
    int index;
    int last;

    (void)thread;
    (void)result;
    if (arguments[1].i < 0) {
        index = 0;
        last = CF_CAMERA_COUNT;
    } else {
        index = arguments[1].i;
        last = index + 1;
    }
    offset.x = arguments[2].f;
    offset.y = arguments[3].f;
    offset.z = arguments[4].f;
    first_mode = arguments[5].i;
    first_value = arguments[6].f;
    second_mode = arguments[7].i;
    second_value = arguments[8].f;
    definition = &x1_CfCameraDefine[index];
    for (; index < last; index++) {
        definition->pedestal_mode = 0;
        definition->offset[0] = offset.x;
        definition->offset[1] = offset.y;
        definition->offset[2] = offset.z;
        definition->parameters.offset.first_mode = first_mode;
        definition->parameters.offset.first_value = first_value;
        definition->parameters.offset.second_mode = second_mode;
        definition->parameters.offset.second_value = second_value;
        definition++;
    }
    x1_GameLoopState.camera_flags |= GAME_CAMERA_FLAG_MODE_CHANGED;
}

/* Java native: sets the camera mode, flags it as changed and makes studio camera 0 active. */
void x1_Java_xeno_Camera_setMode__I(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraSetModeArgs *arguments = (CameraSetModeArgs *)x1_slots;
    (void)environment;
    x1_GameLoopState.camera_mode = arguments->mode;
    x1_GameLoopState.camera_flags |= GAME_CAMERA_FLAG_MODE_CHANGED;
    camera_change(0);
}

void x1_Java_xeno_Camera_getMode__(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    void *arguments = (void *)x1_slots;
    int *result = (int *)x1_slotResult;
    (void)environment;
    (void)arguments;
    *result = x1_GameLoopState.camera_mode;
}

/*
 * Java native: sets the pedestal parameters of one CF camera definition. A selector
 * whose low byte is 0xff applies to all of them. Its top nibble selects the mode.
 */
void x1_Java_xeno_Camera_setCFPedestal__IFFFFFFFF(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraCFPedestalArgs *arguments = (CameraCFPedestalArgs *)x1_slots;
    CfCameraDefinition *definition;
    unsigned int selector = arguments->selector;
    int mode;
    float scale;
    int index;
    int last;

    (void)environment;
    if ((selector & 0xff) == 0xff) {
        index = 0;
        last = CF_CAMERA_COUNT;
        mode = (selector + 1) >> 28;
    } else {
        mode = selector >> 28;
        index = selector;
        last = index + 1;
    }
    definition = &x1_CfCameraDefine[index];
    for (; index < last; index++) {
        definition->pedestal_mode = 1;
        if (mode < 3) {
            if (mode >= 0) {
                definition->offset[0] = arguments->offset[0];
                definition->offset[1] = arguments->offset[1];
                definition->offset[2] = arguments->offset[2];
            }
        }
        if (mode == 0 || mode == 4) {
            definition->perspective = arguments->perspective / 180.0f * 3.1415927f;
        }
        scale = arguments->scale;
        definition->parameters.pedestal[3] = scale;
        /* The angles are converted from degrees only when scale is 2.0. */
        if (scale == 2.0f) {
            definition->parameters.pedestal[0] = arguments->angles[0] / 180.0f * 3.1415927f;
            definition->parameters.pedestal[1] = arguments->angles[1] / 180.0f * 3.1415927f;
            definition->parameters.pedestal[2] = arguments->angles[2] / 180.0f * 3.1415927f;
        } else {
            definition->parameters.pedestal[0] = arguments->angles[0];
            definition->parameters.pedestal[1] = arguments->angles[1];
            definition->parameters.pedestal[2] = arguments->angles[2];
        }
        definition++;
    }
    x1_GameLoopState.camera_flags |= GAME_CAMERA_FLAG_MODE_CHANGED;
}

/* Java native: sets or clears the pedestal interpolation flag of one CF camera definition, or of all of them. */
void x1_Java_xeno_Camera_setCFPedestalHokan__II(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraCFPedestalHokanArgs *arguments = (CameraCFPedestalHokanArgs *)x1_slots;
    CfCameraDefinition *definition;
    int index;
    int last;
    int interpolate;

    (void)environment;
    if (arguments->camera_index < 0) {
        index = 0;
        last = CF_CAMERA_COUNT;
    } else {
        index = arguments->camera_index;
        last = index + 1;
    }
    interpolate = arguments->interpolate;
    definition = &x1_CfCameraDefine[index];
    for (; index < last; index++) {
        if (interpolate != 0) {
            definition->pedestal_interpolation |= 1;
        } else {
            definition->pedestal_interpolation &= 0xfe;
        }
        definition++;
    }
}

void x1_Java_xeno_Camera_changeID__III(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraChangeIDArgs *arguments = (CameraChangeIDArgs *)x1_slots;
    (void)environment;
    x1_GameCameraChangeID(arguments->id, arguments->id2, arguments->id3);
}

/*
 * Java native: sets the fog parameters and colour of one CF camera definition, or of
 * all of them when the index is negative. Colour components are converted from ints.
 */
void x1_Java_xeno_Camera_setFog__IFFFFIIII(JThread *thread, VMSlot *arguments, VMSlot *result) {
    CfCameraDefinition *definition;
    float fog_parameters[4];
    float fog_color[4];
    int index;
    int last;

    (void)thread;
    (void)result;
    if (arguments[1].i < 0) {
        index = 0;
        last = CF_CAMERA_COUNT;
    } else {
        index = arguments[1].i;
        last = index + 1;
    }
    fog_parameters[0] = arguments[2].f;
    fog_parameters[1] = arguments[3].f;
    fog_parameters[2] = arguments[4].f;
    fog_parameters[3] = arguments[5].f;
    fog_color[0] = x1_I2F(arguments[6].i);
    fog_color[1] = x1_I2F(arguments[7].i);
    fog_color[2] = x1_I2F(arguments[8].i);
    fog_color[3] = x1_I2F(arguments[9].i);
    definition = &x1_CfCameraDefine[index];
    for (; index < last; index++) {
        float *source_parameters = fog_parameters;
        float *source_color = fog_color;

        QuadwordCopy(definition->fog_parameters, source_parameters);
        QuadwordCopy(&definition->fog_color, source_color);
        definition++;
    }
    x1_TCAMERA_fogWritten(arguments[1].i);
}

/* Java native: clears the fog parameters and colour of one CF camera definition, or of all of them. */
void x1_Java_xeno_Camera_resetFog__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    CfCameraDefinition *definition;
    int index;
    int last;

    (void)thread;
    (void)result;
    if (arguments[1].i < 0) {
        index = 0;
        last = CF_CAMERA_COUNT;
    } else {
        index = arguments[1].i;
        last = index + 1;
    }
    for (definition = &x1_CfCameraDefine[index]; index < last; index++, definition++) {
        QuadwordZero(definition->fog_parameters);
        QuadwordZero(&definition->fog_color);
    }
}

void x1_Java_xeno_Camera_setClipRange__FF(JThread *thread, VMSlot *x1_slots, VMSlot *x1_slotResult) {
    JavaEnvironment *environment = (JavaEnvironment *)thread;
    CameraSetClipRangeArgs *arguments = (CameraSetClipRangeArgs *)x1_slots;
    void *result = (void *)x1_slotResult;
    CameraWork *camera = cameraWork(arguments->camera);
    StudioCamera *studio_camera;

    (void)environment;
    (void)result;
    if (camera == 0) {
        return;
    }
    studio_camera = x1_xglStudioGetCamera2(camera->camera_id);
    studio_camera->nearClip = arguments->nearClip;
    studio_camera->farClip = arguments->farClip;
}

/* Keep the field name data after Java_xeno_Camera_start's external use. */
/* Defined here, not with the data above: moving it before the functions that use it changes the original code or data
 * order. */
const char x1_cameraPeerFieldName[8] = "peer";
