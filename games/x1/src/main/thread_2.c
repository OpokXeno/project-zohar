#include "common.h"
#include "thread_2.h"

/* The thread record that a Thread object is. Null after a report for a bad reference. */
static JThread *threadOf(const VMSlot *slot) {
    return x1_JNI_objectFromRef(x1_slotRef(slot), sizeof(JThread));
}

/*
 * Thread.create(): allocates a script thread (kind 4, 4 call frames, 0x40 stack slots) and
 * returns its record as the Thread object. Null when the script heap is full.
 */
void x1_Java_xeno_vm_Thread_create__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_slotSetPtr(&result[0], x1_JNI_createThread(JTHREAD_KIND_DEFAULT, 4, 0x40));
}

/*
 * Thread.setTarget(Object, String): stores the target object, the named void-returning
 * method looked up on its class, and the default hook (JTHREAD_default) in the thread.
 *
 * The original read through a null thread, target or name. Here such a call does nothing.
 */
void x1_Java_xeno_vm_Thread_setTarget__Ljava_lang_Object_Ljava_lang_String_(JThread *thread, VMSlot *arguments,
                                                                            VMSlot *result) {
    JThread *handle = threadOf(&arguments[0]);
    SceneObject target = x1_JNI_objectFromRef(x1_slotRef(&arguments[1]), sizeof(ObjectHeader));
    int length;
    const char *name = x1_JNI_getStringBytes(x1_slotRef(&arguments[2]), &length);
    JavaClass *target_class;
    JavaMethod *method;

    if (handle == 0 || target == 0 || name == 0) {
        return;
    }
    target_class = x1_JNI_getObjectClass(target);
    if (target_class == 0) {
        return;
    }
    method = x1_findMethod(target_class, x1_loadConstString(name, length), x1_TYPE_Void);
    handle->object = target;
    handle->method = method;
    handle->reset = x1_JTHREAD_default;
}

/* Thread.start(): resets the thread and sets its runnable flag (0x10). */
void x1_Java_xeno_vm_Thread_start__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    JThread *handle = threadOf(&arguments[0]);

    if (handle == 0) {
        return;
    }
    x1_JNI_initThread(handle);
    handle->flags |= JTHREAD_FLAG_RUNNABLE;
}

/* Thread.stop(): clears the thread's runnable flag (0x10). */
void x1_Java_xeno_vm_Thread_stop__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    JThread *handle = threadOf(&arguments[0]);

    if (handle == 0) {
        return;
    }
    handle->flags &= ~JTHREAD_FLAG_RUNNABLE;
}
