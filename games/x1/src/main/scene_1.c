#include "common.h"
#include "shared.h"
#include "main/scene_1.h"
#include "scene_1.h"
#include "main/jni.h"

/* JThread.flags set when start is called on the running thread itself. */
#define SCENE_THREAD_START_SELF 0x21
#define SCENE_SIGNATURE_SIZE 256

const char x1_scene_window_class_name[24] = "xeno/util/Window";

const char x1_scene_constructor_format[8] = "(L%s;)V";

const char x1_scene_message_field_name[8] = "msg";

const char x1_scene_init_name[8] = "init";

const char x1_scene_void_signature[8] = "()V";

const char x1_scene_cleanup_name[8] = "cleanup";

/* Calls a method with one or two object arguments on the vm from the start. */
static void callOnObjects(SceneVm *vm, JavaMethod *method, SceneObject first, SceneObject second) {
    VMSlot arguments[2];

    memset(arguments, 0, sizeof(arguments));
    x1_slotSetPtr(&arguments[0], first);
    x1_slotSetPtr(&arguments[1], second);
    x1_JNI_initThread(vm);
    /* NULL result: no VM result word is requested for these void calls. */
    x1_JNI_callMethod(vm, method, arguments, 0);
}

/*
 * Creates the member object of the parent's field: the object, its constructor with the
 * parent as argument, its init(), then the field of the parent and every field of the
 * member whose type is the scene's own class, which is pointed back at the parent.
 */
static void createMember(SceneVm *vm, JavaClass *scene_class, SceneObject parent_object, SceneField *field,
                         SceneString *constructor_signature_object) {
    SceneString *method_name;
    JavaMethod *init_method;
    JavaMethod *ctor_method;
    SceneObject field_object;
    JavaClass *component_class;
    SceneField *nested;
    int nested_remaining;

    method_name = x1_loadConstString(x1_scene_init_name, -1);
    init_method = x1_findMethod(field->type.resolved, method_name, x1_loadConstString(x1_scene_void_signature, -1));
    if (init_method == 0) {
        return;
    }
    field_object = x1_newObject(field->type.resolved);
    /* The original went on with a null object when the heap was full. */
    if (field_object == 0) {
        return;
    }
    ctor_method = x1_findMethod(field->type.resolved, x1_NAME_Constructor, constructor_signature_object);
    if (ctor_method != 0) {
        callOnObjects(vm, ctor_method, field_object, parent_object);
    }
    callOnObjects(vm, init_method, field_object, 0);

    component_class = field->type.resolved;
    JNI_FIELD_REF(parent_object, field->location.offset) = zref_from_ptr(field_object);
    nested_remaining = component_class->fieldCount - component_class->staticFieldCount;
    nested_remaining--;
    nested = component_class->fields + component_class->staticFieldCount;
    while (nested_remaining >= 0) {
        if (nested->flags & JAVA_FIELD_UNRESOLVED) {
            /* The original stored a null class for a type that cannot be loaded and cleared
             * the flag. The port leaves such a field unresolved. */
            JavaClass *resolved = x1_getClassFromSignature(nested->type.descriptor->bytes, scene_class->classLoader);

            if (resolved != 0) {
                nested->type.resolved = resolved;
                nested->flags &= JAVA_FIELD_FLAGS_MASK;
            }
        }
        if (!(nested->flags & JAVA_FIELD_UNRESOLVED) && nested->type.resolved == scene_class) {
            JNI_FIELD_REF(field_object, nested->location.offset) = zref_from_ptr(parent_object);
        }
        nested++;
        nested_remaining--;
    }
}

/*
 * Sets up a scene instance: runs its constructor, creates the window stored in
 * the "msg" field, creates each Chr or Unit field (running its constructor and
 * init, and pointing its fields of the scene's own type back at the scene),
 * then calls init().
 */
void x1_SCENE_instance(SceneVm *vm, SceneObject scene_object) {
    SceneObject primary_object;
    SceneObject parent_object;
    char constructor_signature[SCENE_SIGNATURE_SIZE];
    JavaClass *scene_class;
    JavaClass *window_class;
    JavaMethod *constructor;
    SceneString *constructor_signature_object;
    SceneString *method_name;
    TComponent *window;
    int remaining;
    SceneField *field;

    primary_object = scene_object;
    /* The original read the class through the object's first word without a test. */
    scene_class = x1_JNI_getObjectClass(primary_object);
    if (scene_class == 0) {
        return;
    }
    constructor = x1_findMethod(scene_class, x1_NAME_Constructor, x1_TYPE_Void);
    snprintf(constructor_signature, sizeof(constructor_signature), x1_scene_constructor_format,
             scene_class->name->bytes);
    constructor_signature_object = x1_loadConstString2(constructor_signature, -1);

    parent_object = scene_object;
    if (constructor != 0) {
        callOnObjects(vm, constructor, primary_object, 0);
    }

    /*
     * Turns the native window into a xeno/util/Window instance by setting its
     * class reference, then stores it in the scene's "msg" field. The window is
     * an engine record: scripts can refer to it only when the window pool lies
     * in the game's range, else the field stays null after a report.
     */
    field = (SceneField *)x1_lookupClassField(x1_classJava_xeno_Scene, x1_loadConstString(x1_scene_message_field_name, -1), 0);
    window_class = x1_loadClass(x1_loadConstString(x1_scene_window_class_name, -1), 0);
    window = x1_TWIN_create2(-1);
    if (window != 0) {
        zref window_ref = x1_JNI_bindRecord(window, window_class);

        x1_TWIN_initScene(window);
        if (field != 0) {
            JNI_FIELD_REF(primary_object, field->location.offset) = window_ref;
        }
    }

    /* Create each instance field of the scene class that is a Chr or a Unit. */
    remaining = scene_class->fieldCount - scene_class->staticFieldCount;
    remaining--;
    field = scene_class->fields + scene_class->staticFieldCount;
    while (remaining >= 0) {
        if (field->flags & JAVA_FIELD_UNRESOLVED) {
            JavaClass *resolved = x1_getClassFromSignature(field->type.descriptor->bytes, scene_class->classLoader);
            if (resolved == 0) {
                field++;
                remaining--;
                continue;
            }
            field->type.resolved = resolved;
            field->flags &= JAVA_FIELD_FLAGS_MASK;
        }

        if (x1_instanceOf(field->type.resolved, x1_classJava_xeno_Chr)) {
            createMember(vm, scene_class, parent_object, field, constructor_signature_object);
        } else if (x1_instanceOf(field->type.resolved, x1_classJava_xeno_Unit)) {
            createMember(vm, scene_class, parent_object, field, constructor_signature_object);
        }
        field++;
        remaining--;
    }

    /* Call init() on the parent object. */
    method_name = x1_loadConstString(x1_scene_init_name, -1);
    constructor = x1_findMethod(scene_class, method_name, x1_loadConstString(x1_scene_void_signature, -1));
    if (constructor != 0) {
        callOnObjects(vm, constructor, primary_object, 0);
    }
}

/*
 * Returns 1 when scene_object is a xeno.Scene instance, else 0. The return type
 * is long because that matches the original's call form; int and long agree for
 * these 0/1 values.
 */
x1_s64 x1_SCENE_dispose(SceneObject scene_object) {
    return x1_JNI_isInstanceOf(scene_object, x1_classJava_xeno_Scene);
}

/* Calls the scene object's cleanup() method, if its class has one. */
void x1_SCENE_cleanup(SceneVm *vm, SceneObject scene_object) {
    JavaClass *scene_class = x1_JNI_getObjectClass(scene_object);
    JavaMethod *cleanup_method;

    if (scene_class == 0) {
        return;
    }
    cleanup_method =
        x1_findMethod(scene_class, x1_loadConstString(x1_scene_cleanup_name, -1), x1_loadConstString(x1_scene_void_signature, -1));
    if (cleanup_method != 0) {
        callOnObjects(vm, cleanup_method, scene_object, 0);
    }
}

/*
 * Attaches the scene's default script method to its thread. Mode 1 takes the
 * method name from a java.lang.String object and mode 8 from a C string. Other
 * modes do nothing. The thread is flagged as started on itself when it is the
 * calling VM thread.
 */
void x1_SCENE_start(SceneVm *vm, SceneObject scene_object, int mode, const void *method_name) {
    JavaClass *scene_class;
    SceneString *name;
    JavaMethod *method;
    JThread *thread;

    if (!x1_JNI_isInstanceOf(scene_object, x1_classJava_xeno_Scene))
        return;
    if (mode != 1 && mode != 8)
        return;

    scene_class = x1_JNI_getObjectClass(scene_object);
    if (mode == 8) {
        name = x1_loadConstString((const char *)method_name, -1);
    } else {
        /* The text record of the String gives the bytes and their count. */
        int length;
        const char *bytes =
            x1_script_in_range(method_name) ? x1_JNI_getStringBytes(zref_from_ptr(method_name), &length) : 0;

        if (bytes == 0) {
            x1_script_fault("SCENE_start: the method name is not a string");
            return;
        }
        name = x1_loadConstString2(bytes, length);
    }
    method = x1_findMethod(scene_class, name, x1_TYPE_Void);
    thread = x1_JTHREAD_get(scene_object);
    /* In mode 1 the original set the flags of a null thread when the scene had no thread and
     * the call came without one. */
    if (thread != 0) {
        thread->method = method;
        thread->reset = x1_JTHREAD_defaultScene;
        thread->flags |= SCENE_THREAD_HAS_METHOD;
        if (thread == vm)
            thread->flags |= SCENE_THREAD_START_SELF;
    }
}
