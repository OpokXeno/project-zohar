/*
 * Declarations of src/main/thread_2.c: the natives of xeno/vm/Thread.
 */

#ifndef SRC_MAIN_THREAD_2_H
#define SRC_MAIN_THREAD_2_H

#include "shared.h"
#include "main/get_method_signature_class.h"
#include "main/init_vm.h"
#include "main/jni.h"
#include "main/jthread.h"
#include "main/string_utf_get_hash.h"

/*
 * Every native receives the calling script thread, the argument slots and the result slot
 * (include/main/jni.h). A xeno/vm/Thread object is the record of a script thread itself:
 * the thread records lie in the script heap, so a slot holds the record's reference.
 */

/* Defined in src/main/jni.c: kind, call frames and stack slots of the new thread. */
extern JThread *x1_JNI_createThread(int kind, int frame_count, int slot_count);
extern void x1_JNI_initThread(SceneVm *vm);

#endif /* SRC_MAIN_THREAD_2_H */
