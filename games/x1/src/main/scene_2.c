#include "common.h"
#include "shared.h"
#include "main/init_vm.h"
#include "main/jni.h"
#include "main/scene_1.h"

/*
 * Scene.start(int, Object): runs the named method of the scene object on the scene's thread.
 * The slots hold the scene, the mode and the name. With mode 1 the name is a
 * java.lang.String, and SCENE_start reads it as a script object.
 */
void x1_Java_xeno_Scene_start__ILjava_lang_Object_(JThread *thread, VMSlot *arguments, VMSlot *result) {
    SceneObject scene_object = x1_JNI_objectFromRef(x1_slotRef(&arguments[0]), sizeof(ObjectHeader));
    SceneObject method_name = x1_JNI_objectFromRef(x1_slotRef(&arguments[2]), sizeof(ObjectHeader));

    /* The original followed a null scene. */
    if (scene_object == 0) {
        return;
    }
    x1_SCENE_start(thread, scene_object, arguments[1].i, method_name);
}

/* Empty native. */
void x1_Java_xeno_Scene_stop__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    (void)thread;
    (void)arguments;
    (void)result;
}
