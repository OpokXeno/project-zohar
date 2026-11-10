#include "common.h"
#include "shared.h"
#include "stage_1.h"

#include "main/jni.h"
#include "main/stage_1.h"
#include "x1_script_peers.h"

const char x1_cameraClassName[12] = "xeno/Camera";

const char x1_cameraInstanceName[8] = "cam0";

const char x1_initMethodName[8] = "init";

const char x1_initMethodSignature[8] = "()V";

/*
 * The stage peer block returned by STAGE_create. It was a static array of twenty-four
 * halfwords. Scripts hold its reference in the "peer" field of the Stage object, so the port
 * keeps it in the game's range and makes it on first use.
 */
static StagePeerRecord *defaultStage;

/* Stores stage_id in the peer block's id halfword and returns that block. */
void *x1_STAGE_create(u16 stage_id) {
    if (defaultStage == 0 || !x1_script_ptr_ok(defaultStage, sizeof(StagePeerRecord))) {
        defaultStage = x1_script_record_alloc(sizeof(StagePeerRecord), "x1 stage peer");
        if (defaultStage == 0) {
            return 0;
        }
    }
    defaultStage->words[STAGE_PEER_ID_INDEX] = stage_id;
    return defaultStage;
}

/* Calls a method with the object as its receiver on the vm from the start. */
static void callOnObject(SceneVm *vm, JavaMethod *method, SceneObject object) {
    VMSlot arguments[1];

    x1_slotSetPtr(&arguments[0], object);
    x1_JNI_initThread(vm);
    x1_JNI_callMethod(vm, method, arguments, 0);
}

/*
 * Initializes a stage object: runs its constructor, links the camera, creates the Chr objects held
 * in its fields and runs their init methods, then runs the init method of the parent's class.
 */
void x1_STAGE_instance(SceneVm *vm, SceneObject stage_object) {
    SceneObject parent_object;
    SceneObject primary_object;
    JavaClass *stage_class;
    JavaClass *camera_class;
    JavaMethod *method;
    SceneField *field;
    SceneField *nested;
    SceneString *method_name;
    int remaining;
    int nested_remaining;

    primary_object = stage_object;
    parent_object = stage_object;
    /* The original read the class through the object's first word without a test. */
    stage_class = x1_JNI_getObjectClass(primary_object);
    if (stage_class == 0) {
        return;
    }
    /* Run the constructor, when the class declares one. */
    method = x1_findMethod(stage_class, x1_NAME_Constructor, x1_TYPE_Void);
    if (method != 0) {
        callOnObject(vm, method, primary_object);
    }

    /*
     * The first event camera becomes a xeno/Camera instance and is stored in the stage's
     * "cam0" field. The original gave the camera record itself the class word. The camera is
     * an engine record outside the range that scripts can name, so the field holds the
     * camera's object in the range, which carries its number, as the Camera natives make it
     * (x1_script_peers.h).
     */
    field = (SceneField *)x1_lookupClassField(x1_classJava_xeno_Stage, x1_loadConstString(x1_cameraInstanceName, -1), 0);
    if (field != 0) {
        camera_class = x1_loadClass(x1_loadConstString(x1_cameraClassName, -1), 0);
        JNI_FIELD_REF(stage_object, field->location.offset) = x1_script_camera_ref(0, camera_class);
    }

    /* Walk the instance fields, resolving unresolved field types and creating a Chr object for each
     * Chr-typed field. */
    remaining = stage_class->fieldCount - stage_class->staticFieldCount;
    remaining--;
    field = stage_class->fields + stage_class->staticFieldCount;
    for (; remaining >= 0; remaining--, field++) {
        if (field->flags & JAVA_FIELD_UNRESOLVED) {
            JavaClass *resolved = x1_getClassFromSignature(field->type.descriptor->bytes, stage_class->classLoader);
            if (resolved == 0)
                continue;
            field->type.resolved = resolved;
            field->flags &= JAVA_FIELD_FLAGS_MASK;
        }
        if (x1_instanceOf(field->type.resolved, x1_classJava_xeno_Chr)) {
            JavaMethod *init_method;
            SceneObject child;

            method_name = x1_loadConstString(x1_initMethodName, -1);
            init_method = x1_findMethod(field->type.resolved, method_name, x1_loadConstString(x1_initMethodSignature, -1));
            if (init_method != 0) {
                JavaClass *child_class;

                child = x1_newObject(field->type.resolved);
                /* The original went on with a null object when the heap was full. */
                if (child == 0) {
                    continue;
                }
                callOnObject(vm, init_method, child);
                child_class = field->type.resolved;
                JNI_FIELD_REF(parent_object, field->location.offset) = zref_from_ptr(child);
                nested_remaining = child_class->fieldCount - child_class->staticFieldCount;
                nested_remaining--;
                nested = child_class->fields + child_class->staticFieldCount;
                for (; nested_remaining >= 0; nested_remaining--, nested++) {
                    if (nested->flags & JAVA_FIELD_UNRESOLVED) {
                        /* The original stored a null class for a type that cannot be loaded
                         * and cleared the flag. The port leaves such a field unresolved. */
                        JavaClass *resolved =
                            x1_getClassFromSignature(nested->type.descriptor->bytes, stage_class->classLoader);

                        if (resolved == 0)
                            continue;
                        nested->type.resolved = resolved;
                        nested->flags &= JAVA_FIELD_FLAGS_MASK;
                    }
                    if (nested->type.resolved == stage_class) {
                        JNI_FIELD_REF(child, nested->location.offset) = zref_from_ptr(parent_object);
                    }
                }
            }
        }
    }

    /* Run the init method of the parent object's class. */
    method_name = x1_loadConstString(x1_initMethodName, -1);
    method = x1_findMethod(stage_class, method_name, x1_loadConstString(x1_initMethodSignature, -1));
    if (method != 0) {
        callOnObject(vm, method, stage_object);
    }
}
