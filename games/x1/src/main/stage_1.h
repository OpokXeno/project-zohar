#ifndef SRC_MAIN_STAGE_1_H
#define SRC_MAIN_STAGE_1_H

#include "shared.h"
#include "main/jni.h"
#include "main/find_native_method.h"
#include "main/init_vm.h"
#include "main/stage_1.h"
#include "main/string_utf_get_hash.h"

static u16 defaultStage[STAGE_PEER_HALFWORDS];
extern unsigned char x1_tcamera[];
extern const char x1_cameraClassName[];
extern const char x1_cameraInstanceName[];
extern const char x1_initMethodName[];
extern const char x1_initMethodSignature[];

extern JavaMethod *x1_findMethod(JavaClass *clazz, SceneString *name, void *signature_or_type);

extern void x1_JNI_initThread(SceneVm *vm);

extern JavaField *x1_lookupClassField(void *class_object, void *name, int flags);
extern JavaClass *x1_loadClass(SceneString *name, int initialize);

extern JavaClass *x1_getClassFromSignature(const char *signature, void *class_loader);

#endif
