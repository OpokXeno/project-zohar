/* The engine records behind xeno/Chr, xeno/Unit and xeno/Camera. See x1_script_peers.h. */
#include "x1_script_peers.h"

#include "main/act_1.h"
#include "main/exm_2.h"
#include "main/jni.h"
#include "x1_script_mem.h"

#include <stdint.h>

/* The arrays of the engine. main/unit.c defines the actors, main/exm_2.c the map units. */
extern Actor x1_actor[ACTOR_COUNT];
extern MapUnitRecord x1_MapUnit[MAP_UNIT_COUNT];

/* Calls on objects without a peer that are reported before the reports stop. */
#define MISSING_REPORT_LIMIT 8

/* The record of a xeno/Camera object. Bytecode sees the class word only. */
typedef struct CameraObject {
    ObjectHeader header;
    int camera_id;
} CameraObject;

static CameraObject *sCameraObjects;
static unsigned int sMissingReports;

/* The index of the element that a pointer names, or -1 when it is not the address of an
 * element of the array. */
static int element_index(const void *pointer, const void *first, size_t size, int count) {
    const unsigned char *address = pointer;
    const unsigned char *base = first;
    size_t offset;

    if (address < base || address >= base + size * (size_t)count)
        return -1;
    offset = (size_t)(address - base);
    if (offset % size != 0)
        return -1;
    return (int)(offset / size);
}

zref x1_script_actor_ref(Actor *actor) {
    if (actor == 0)
        return 0;
    if (element_index(actor, x1_actor, sizeof(Actor), ACTOR_COUNT) < 0) {
        x1_script_fault("%p is not an element of the actor array, so it gets no peer handle", (void *)actor);
        return 0;
    }
    return x1_script_peer_register(actor);
}

Actor *x1_script_actor(zref reference) {
    void *record;

    if (reference == 0)
        return 0;
    record = x1_script_peer(reference);
    if (record == 0)
        return 0;
    if (element_index(record, x1_actor, sizeof(Actor), ACTOR_COUNT) < 0) {
        x1_script_fault("peer reference 0x%08x does not name an actor", (unsigned int)reference);
        return 0;
    }
    return record;
}

zref x1_script_unit_ref(MapUnitRecord *unit) {
    if (unit == 0)
        return 0;
    if (element_index(unit, x1_MapUnit, sizeof(MapUnitRecord), MAP_UNIT_COUNT) < 0) {
        x1_script_fault("%p is not an element of the map unit array, so it gets no peer handle", (void *)unit);
        return 0;
    }
    return x1_script_peer_register(unit);
}

MapUnitRecord *x1_script_unit(zref reference) {
    void *record;

    if (reference == 0)
        return 0;
    record = x1_script_peer(reference);
    if (record == 0)
        return 0;
    if (element_index(record, x1_MapUnit, sizeof(MapUnitRecord), MAP_UNIT_COUNT) < 0) {
        x1_script_fault("peer reference 0x%08x does not name a map unit", (unsigned int)reference);
        return 0;
    }
    return record;
}

void x1_script_peer_missing(const char *class_name) {
    if (sMissingReports < MISSING_REPORT_LIMIT) {
        sMissingReports++;
        x1_script_fault("a native of %s was called on an object without a peer", class_name);
    }
}

/* The camera objects, allocated on first use and again after the script memory was closed. */
static CameraObject *camera_objects(void) {
    if (sCameraObjects == 0 || !x1_script_ptr_ok(sCameraObjects, X1_SCRIPT_CAMERA_COUNT * sizeof(CameraObject))) {
        sCameraObjects =
            x1_script_record_alloc(X1_SCRIPT_CAMERA_COUNT * sizeof(CameraObject), "x1 event camera objects");
        if (sCameraObjects != 0) {
            for (int i = 0; i < X1_SCRIPT_CAMERA_COUNT; i++)
                sCameraObjects[i].camera_id = i;
        }
    }
    return sCameraObjects;
}

zref x1_script_camera_ref(int camera_id, JavaClass *camera_class) {
    CameraObject *objects;

    if (camera_id < 0 || camera_id >= X1_SCRIPT_CAMERA_COUNT) {
        x1_script_fault("there is no event camera %d", camera_id);
        return 0;
    }
    objects = camera_objects();
    if (objects == 0)
        return 0;
    return x1_JNI_bindRecord(&objects[camera_id], camera_class);
}

int x1_script_camera_id(zref reference) {
    void *pointer;
    int index = -1;

    if (sCameraObjects != 0 && x1_script_ref_check(reference, sizeof(CameraObject), &pointer) == X1_SCRIPT_REF_OK)
        index = element_index(pointer, sCameraObjects, sizeof(CameraObject), X1_SCRIPT_CAMERA_COUNT);
    if (index < 0) {
        x1_script_fault("script reference 0x%08x does not name an event camera", (unsigned int)reference);
        return -1;
    }
    return sCameraObjects[index].camera_id;
}

void *x1_script_shared_record(void **holder, size_t size, const char *tag) {
    if (*holder == 0 || !x1_script_ptr_ok(*holder, size))
        *holder = x1_script_record_alloc(size, tag);
    return *holder;
}

SceneObject x1_script_instance(zref reference, JavaClass *clazz) {
    SceneObject object = x1_JNI_objectFromRef(reference, sizeof(ObjectHeader));

    if (object == 0)
        return 0;
    if (!x1_JNI_isInstanceOf(object, clazz)) {
        x1_script_fault("script reference 0x%08x does not name an object of %s", (unsigned int)reference,
                        clazz != 0 && clazz->name != 0 ? clazz->name->bytes : "the expected class");
        return 0;
    }
    return object;
}
