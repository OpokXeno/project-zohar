/*
 * TU-local declarations of main/tu221 (src/main/jni.c).
 */

#ifndef SRC_MAIN_JNI_H
#define SRC_MAIN_JNI_H

#include "shared.h"
#include "main/data_buffer.h"
#include "main/find_native_method.h"
#include "main/init_class_db.h"
#include "main/init_vm.h"
#include "main/jni.h"

/*
 * The allocation header of src/main/xheap.c's heap. JNI_initSystem forwards the heap base
 * its caller supplies, which the port does not use: the heap's memory comes from the game's
 * range.
 */
typedef struct xheap_block xheap_block;

/* The category of a script thread's heap block (xheap_info totals). */
#define VM_HEAP_THREAD 8

/* The slots of a thread start this many slots behind its frames. */
#define JTHREAD_SLOT_GAP 6

/* Bytes between a buffer's position and its end, negative when the position is outside. */
#define DATA_BUFFER_LEFT(buffer)                                                                                       \
    ((buffer)->position >= (buffer)->base && (buffer)->position <= (buffer)->limit                                     \
         ? (int)((buffer)->limit - (buffer)->position)                                                                 \
         : -1)

extern JavaClass *x1_classJava_xeno_util_Format;
extern JavaClass *x1_classJava_xeno_vm_System;
extern JavaClass *x1_classJava_xeno_util_Runtime;
extern JavaClass *x1_classJava_xeno_util_Toolkit;
extern JavaClass *x1_classJava_xeno_PlayControl;
extern struct JThread *x1_jthreadCurrent;
/* The fully-qualified class names JNI_loadNativeClass resolves. */
extern const char x1_xenoVmSystemClassName[16]; /* "xeno/vm/System" */

extern const char x1_xenoUtilFormatClassName[24];    /* "xeno/util/Format" */
extern const char x1_xenoUtilMenuClassName[16];      /* "xeno/util/Menu" */
extern const char x1_xenoUtilWindowClassName[24];    /* "xeno/util/Window" */
extern const char x1_xenoUtilInputClassName[16];     /* "xeno/util/Input" */
extern const char x1_xenoUtilLayoutClassName[24];    /* "xeno/util/Layout" */
extern const char x1_xenoUtilRuntimeClassName[24];   /* "xeno/util/Runtime" */
extern const char x1_xenoUtilToolkitClassName[24];   /* "xeno/util/Toolkit" */
extern const char x1_xenoUtilTchParamsClassName[24]; /* "xeno/util/TCHParams" */
extern const char x1_xenoUtilSplineClassName[24];    /* "xeno/util/Spline" */
extern const char x1_xenoUtilVector4fClassName[24];  /* "xeno/util/Vector4f" */
extern const char x1_xenoCameraClassName[16];        /* "xeno/Camera" */
extern const char x1_xenoEffectClassName[16];        /* "xeno/Effect" */
extern const char x1_xenoLightClassName[16];         /* "xeno/Light" */
extern const char x1_xenoChrClassName[16];           /* "xeno/Chr" */
extern const char x1_xenoEnepcClassName[16];         /* "xeno/Enepc" */
extern const char x1_xenoUnitClassName[16];          /* "xeno/Unit" */
extern const char x1_xenoUwamonoClassName[16];       /* "xeno/Uwamono" */
extern const char x1_xenoStageClassName[16];         /* "xeno/Stage" */
extern const char x1_xenoSceneClassName[16];         /* "xeno/Scene" */
extern const char x1_xenoPlayControlClassName[24];   /* "xeno/PlayControl" */
extern const char x1_xenoMovieClassName[24];         /* "xeno/Movie" */

/*
 * The 32-entry virtual-machine register bank JNI_getRegister reads by
 * (index & 0x1f).
 */
extern int x1_VMRegister[VM_REGISTER_COUNT];

#include "main/xheap.h"
#include "main/pdb.h"
#include "main/jthread.h"
#include "x1_script_mem.h"

/*
 * The functions of src/main/jni.c. Files that are not ported yet declare some of them with
 * types of their own, so the declarations live here and not in include/main/jni.h.
 */
void x1_JNI_initSystem(xheap_block *heap, int size);
void x1_JNI_loadNativeClass(void);
void x1_JNI_pushFrame(void);
/* Reads or writes a class database slot. A value is the reference of a volume's image in the
 * game's range, carried as int, or 0. */
int x1_JNI_loadClassDB(int class_id, int value);
void x1_JNI_catchException(void);
/* A thread with frame_count call frames and slot_count slots, appended to the thread list.
 * Null when the heap cannot give the memory. */
JThread *x1_JNI_createThread(int kind, int frame_count, int slot_count);
void x1_JNI_threadException(void);
void x1_JNI_initThread(SceneVm *vm);
/* class_id is the reference of a volume's image, carried as int. */
const char *x1_JNI_searchClasses(int class_id, const char *names, int target, int *skip_count);
void x1_JNI_loadClassLibrary(int class_id);
int x1_JNI_getRegister(int register_index);

extern void x1_virtualMachine(SceneVm *vm, JavaMethod *method, VMSlot *arguments, VMSlot *result);

/* The loader's entry points, see src/main/find_native_method.h. */
JavaClass *x1_loadClass(SceneString *name, void *classLoader);
void *x1_newArray(JavaClass *elementType, int length);
JavaClass *x1_getClassFromSignature(const char *signature, void *classLoader);
JavaMethod *x1_findMethod(JavaClass *class_obj, SceneString *name, SceneString *type);
JavaField *x1_lookupClassField(void *class_object, void *name, int flags);

/* The 4-byte cell of an instance field, for a reference, an integer or a float. */
#define JNI_FIELD_REF(object, offset) (*(zref *)((unsigned char *)(object) + (offset)))
#define JNI_FIELD_INT(object, offset) (*(int *)((unsigned char *)(object) + (offset)))

#endif /* SRC_MAIN_JNI_H */
