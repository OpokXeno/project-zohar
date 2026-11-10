#ifndef INCLUDE_MAIN_SCENE_1_H
#define INCLUDE_MAIN_SCENE_1_H

#include "shared.h"
#include "main/find_native_method.h"
#include "main/jni.h"

/* JThread.flags bit 4: there is a method to run. */
#define SCENE_THREAD_HAS_METHOD 0x10u

/* Functions and data used by other translation units. */
void x1_SCENE_instance(SceneVm *vm, SceneObject scene_object);
void x1_SCENE_cleanup(SceneVm *vm, SceneObject scene_object);
void x1_SCENE_start(SceneVm *vm, SceneObject scene_object, int mode, void *method_name);

#endif /* INCLUDE_MAIN_SCENE_1_H */
