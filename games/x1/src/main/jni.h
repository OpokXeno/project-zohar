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
 * The allocation header of src/main/xheap.c's free-block heap
 * (main/tu225). This TU never reads or writes a block itself -- it only
 * forwards the heap base JNI_initSystem's own caller supplies -- so the
 * type stays the incomplete tag xheap.c defines, exactly as
 * src/main/unit.c forwards chr.h's JThread without completing it.
 */
typedef struct xheap_block xheap_block;

/*
 * One 16-byte entry of a PdbClassGroup: the byte range DataBuffer_init scans
 * for a class definition (main 0x002f0a90 lw $5/$6,8/0xc($16)).
 */
typedef struct PdbClassEntry {
    unsigned char unmodeled_00[8];
    void *data; /* +0x8 */
    int length; /* +0xC */
} PdbClassEntry;

/*
 * A loaded PDB class-search group: entry_count many PdbClassEntry records
 * follow immediately after this header, at +0x8 (main 0x002f0a90
 * lhu $17,6($3) / addiu $16,$3,8).
 */
typedef struct PdbClassGroup {
    unsigned char unmodeled_00[6];
    unsigned short entry_count; /* +0x6 */
    PdbClassEntry entries[0];   /* +0x8 */
} PdbClassGroup;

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

extern void x1_xheap_init(int keep_heap, xheap_block *heap, int size);
extern void *x1_xheap_push(void);
extern void *x1_xheap_pop(void);
extern void x1_xheap_current_clear(void);
extern void *x1_xmalloc(int size, int type);
extern void x1_JTHREAD_waitFor(void);

extern void x1_virtualMachine(SceneVm *vm, JavaMethod *method, SceneObject *arguments, int *output);

/*
 * Looks up the bounded set of PdbClassGroup entries registered for class_id.
 * Defined at main 0x002f5d10.
 */
extern void x1_PDB_getEntry(int class_id, void **groups, int *group_count);

#endif /* SRC_MAIN_JNI_H */
