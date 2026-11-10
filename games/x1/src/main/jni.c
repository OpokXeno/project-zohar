#include "common.h"
#include "shared.h"
#include "main/jni.h"
#include "jni.h"
#include "main/data_buffer.h"

static const char *checkClass(void *buffer, const char *name, int target);
static const char *getStrIndex(const char *name, int delimiter);
extern int x1_DataBuffer_getPos(DataBuffer *buffer);
extern void x1_DataBuffer_setPos(DataBuffer *buffer, int offset);
extern int memcmp(const void *a, const void *b, unsigned int size);

const char x1_xenoVmSystemClassName[16] = "xeno/vm/System";

const char x1_xenoUtilFormatClassName[24] = "xeno/util/Format";

const char x1_xenoUtilMenuClassName[16] = "xeno/util/Menu";

const char x1_xenoUtilWindowClassName[24] = "xeno/util/Window";

const char x1_xenoUtilInputClassName[16] = "xeno/util/Input";

const char x1_xenoUtilLayoutClassName[24] = "xeno/util/Layout";

const char x1_xenoUtilRuntimeClassName[24] = "xeno/util/Runtime";

const char x1_xenoUtilToolkitClassName[24] = "xeno/util/Toolkit";

const char x1_xenoUtilTchParamsClassName[24] = "xeno/util/TCHParams";

const char x1_xenoUtilSplineClassName[24] = "xeno/util/Spline";

const char x1_xenoUtilVector4fClassName[24] = "xeno/util/Vector4f";

const char x1_xenoCameraClassName[16] = "xeno/Camera";

const char x1_xenoEffectClassName[16] = "xeno/Effect";

const char x1_xenoLightClassName[16] = "xeno/Light";

const char x1_xenoChrClassName[16] = "xeno/Chr";

const char x1_xenoEnepcClassName[16] = "xeno/Enepc";

const char x1_xenoUnitClassName[16] = "xeno/Unit";

const char x1_xenoUwamonoClassName[16] = "xeno/Uwamono";

const char x1_xenoStageClassName[16] = "xeno/Stage";

const char x1_xenoSceneClassName[16] = "xeno/Scene";

const char x1_xenoPlayControlClassName[24] = "xeno/PlayControl";

const char x1_xenoMovieClassName[24] = "xeno/Movie";

/* Cached native Java class handles populated by JNI_loadNativeClass. */
JavaClass *x1_classJava_xeno_Enepc;

JavaClass *x1_classJava_xeno_Scene;

JavaClass *x1_classJava_xeno_util_Window;

JavaClass *x1_classJava_xeno_Uwamono;

JavaClass *x1_classJava_xeno_Chr;

JavaClass *x1_classJava_xeno_util_Format;

JavaClass *x1_classJava_xeno_Unit;

JavaClass *x1_classJava_xeno_vm_System;

JavaClass *x1_classJava_xeno_util_Vector4f;

JavaClass *x1_classJava_xeno_util_Runtime;

JavaClass *x1_classJava_xeno_util_Layout;

JavaClass *x1_classJava_xeno_Effect;

JavaClass *x1_classJava_xeno_Light;

JavaClass *x1_classJava_xeno_util_Menu;

JavaClass *x1_classJava_xeno_util_Toolkit;

JavaClass *x1_classJava_xeno_Stage;

JavaClass *x1_classJava_xeno_PlayControl;

JavaClass *x1_classJava_xeno_util_TCHParams;

JavaClass *x1_classJava_xeno_util_Spline;

JavaClass *x1_classJava_xeno_util_Input;

JavaClass *x1_classJava_xeno_Camera;

JavaClass *x1_classJava_xeno_Movie;

void x1_JNI_initSystem(xheap_block *heap, int size) {
    x1_initClassDB();
    x1_xheap_init(0, heap, size);
}

/* Loads every native Java class into its classJava_* handle. */
void x1_JNI_loadNativeClass(void) {
    x1_loadStaticClass(&x1_classJava_xeno_vm_System, x1_xenoVmSystemClassName);
    x1_loadStaticClass(&x1_classJava_xeno_util_Format, x1_xenoUtilFormatClassName);
    x1_loadStaticClass(&x1_classJava_xeno_util_Menu, x1_xenoUtilMenuClassName);
    x1_loadStaticClass(&x1_classJava_xeno_util_Window, x1_xenoUtilWindowClassName);
    x1_loadStaticClass(&x1_classJava_xeno_util_Input, x1_xenoUtilInputClassName);
    x1_loadStaticClass(&x1_classJava_xeno_util_Layout, x1_xenoUtilLayoutClassName);
    x1_loadStaticClass(&x1_classJava_xeno_util_Runtime, x1_xenoUtilRuntimeClassName);
    x1_loadStaticClass(&x1_classJava_xeno_util_Toolkit, x1_xenoUtilToolkitClassName);
    x1_loadStaticClass(&x1_classJava_xeno_util_TCHParams, x1_xenoUtilTchParamsClassName);
    x1_loadStaticClass(&x1_classJava_xeno_util_Spline, x1_xenoUtilSplineClassName);
    x1_loadStaticClass(&x1_classJava_xeno_util_Vector4f, x1_xenoUtilVector4fClassName);
    x1_loadStaticClass(&x1_classJava_xeno_Camera, x1_xenoCameraClassName);
    x1_loadStaticClass(&x1_classJava_xeno_Effect, x1_xenoEffectClassName);
    x1_loadStaticClass(&x1_classJava_xeno_Light, x1_xenoLightClassName);
    x1_loadStaticClass(&x1_classJava_xeno_Chr, x1_xenoChrClassName);
    x1_loadStaticClass(&x1_classJava_xeno_Enepc, x1_xenoEnepcClassName);
    x1_loadStaticClass(&x1_classJava_xeno_Unit, x1_xenoUnitClassName);
    x1_loadStaticClass(&x1_classJava_xeno_Uwamono, x1_xenoUwamonoClassName);
    x1_loadStaticClass(&x1_classJava_xeno_Stage, x1_xenoStageClassName);
    x1_loadStaticClass(&x1_classJava_xeno_Scene, x1_xenoSceneClassName);
    x1_loadStaticClass(&x1_classJava_xeno_PlayControl, x1_xenoPlayControlClassName);
    x1_loadStaticClass(&x1_classJava_xeno_Movie, x1_xenoMovieClassName);
}

void x1_JNI_pushFrame(void) {
    x1_xheap_push();
}

void x1_JNI_popFrame(void) {
    x1_xheap_pop();
    x1_xheap_current_clear();
}

/* Returns non-zero when object is an instance of target_class. */
int x1_JNI_isInstanceOf(SceneObject object, JavaClass *target_class) {
    int result = 0;

    if (object != 0) {
        result = x1_instanceOf(((ObjectHeader *)object)->classPointer->clazz, target_class);
    }
    return result;
}

/*
 * Reads or writes one class DB slot. A class_id at or above
 * VM_CLASS_DB_READ reads the slot; a negative class_id claims the first
 * empty slot and returns 0 when none is free. Returns the slot value.
 */
int x1_JNI_loadClassDB(int class_id, int value) {
    int slot;

    if (class_id < 0) {
        for (slot = 0; slot < VM_CLASS_DB_SLOTS; slot++) {
            if (x1_classDB[slot] == 0) {
                class_id = slot;
                break;
            }
        }
        if (class_id < 0) {
            return 0;
        }
    }

    if (class_id >= VM_CLASS_DB_READ) {
        value = x1_classDB[class_id & VM_CLASS_DB_SLOT_MASK];
    } else {
        x1_classDB[class_id] = value;
    }

    return value;
}

/*
 * Runs method on the thread unless the thread is still busy. A stale call
 * is reset first, and a call already in progress is waited for.
 */
void x1_JNI_callMethod(SceneVm *vm, JavaMethod *method, SceneObject *arguments, int *output) {
    JThread *thread = vm;
    u32 flags = thread->flags;

    if (flags & JTHREAD_FLAG_STALE_CALL) {
        thread->frame_depth = 0;
        thread->stack_offset = 0;
        thread->flags &= ~(JTHREAD_FLAG_STALE_CALL | JTHREAD_FLAG_WOKEN | JTHREAD_FLAG_WAITING);
        flags = thread->flags;
    }
    if (flags & JTHREAD_FLAG_CALL_RUNNING) {
        x1_JTHREAD_waitFor();
        flags = thread->flags;
        if (flags & JTHREAD_FLAG_CALL_RUNNING)
            return;
    }
    if (flags & JTHREAD_FLAGS_BUSY)
        return;
    x1_virtualMachine(vm, method, arguments, output);
}

void x1_JNI_catchException(void) {
    if (x1_jthreadResetFunc != 0) {
        x1_jthreadResetFunc();
        x1_jthreadResetFunc = 0;
    }
}

/* Allocates a thread with its frame array and VM stack, and appends it to the thread list. */
JThread *x1_JNI_createThread(int kind, int stack_words, int frame_words) {
    JThread *thread;
    VMFrame *frames;
    VMFrame *stack_end;
    int frames_size = stack_words * sizeof(VMFrame);

    thread = x1_xmalloc(frame_words * 4 + frames_size + sizeof(JThread), 8);
    thread->flags = 0;
    thread->frame_limit = stack_words;
    thread->stack_limit = frame_words;
    thread->kind = kind;
    thread->frame_depth = 0;
    frames = (VMFrame *)(thread + 1);
    thread->frames = frames;
    thread->stack_offset = 0;
    stack_end = frames + stack_words;
    thread->stack = (VMSlot *)stack_end + 6;
    if (x1_jthreadTop == 0) {
        x1_jthreadTop = thread;
        x1_jthreadCurrent = thread;
        thread->previous = 0;
        return thread;
    }
    x1_jthreadCurrent->next = thread;
    thread->previous = x1_jthreadCurrent;
    thread->next = 0;
    x1_jthreadCurrent = thread;
    return thread;
}

void x1_JNI_threadException(void) {}

void x1_JNI_initThread(SceneVm *vm) {
    JThread *thread = vm;

    thread->resume_frames = 0;
    thread->flags = 0;
    thread->frame_depth = 0;
    thread->stack_offset = 0;
}

/*
 * Advances the buffer past a class file constant pool. A non-zero bound
 * caps the number of entries read. Returns the tag of the last entry.
 */
static int skipConstantPool(DataBuffer *buffer, int bound) {
    unsigned int pool_count;
    unsigned short index;
    int tag;

    pool_count = x1_DataBuffer_getUShortAt(buffer);
    if (bound > 0)
        pool_count = (bound < (int)pool_count) ? (unsigned short)bound : pool_count;

    index = 1;
    tag = 0;
    while (index < pool_count) {
        tag = x1_DataBuffer_getUByteAt(buffer);
        switch (tag) {
        case JVM_CONSTANT_UTF8: x1_DataBuffer_seek(buffer, x1_DataBuffer_getUShortAt(buffer)); break;
        case JVM_CONSTANT_CLASS:
        case JVM_CONSTANT_STRING: x1_DataBuffer_getUShortAt(buffer); break;
        case JVM_CONSTANT_FIELDREF:
        case JVM_CONSTANT_METHODREF:
        case JVM_CONSTANT_INTERFACE_METHODREF:
        case JVM_CONSTANT_NAME_AND_TYPE:
            x1_DataBuffer_getUShortAt(buffer);
            x1_DataBuffer_getUShortAt(buffer);
            break;
        case JVM_CONSTANT_INTEGER:
        case JVM_CONSTANT_FLOAT: x1_DataBuffer_getUIntAt(buffer); break;
        case JVM_CONSTANT_LONG:
        case JVM_CONSTANT_DOUBLE:
            x1_DataBuffer_getUIntAt(buffer);
            x1_DataBuffer_getUIntAt(buffer);
            index++;
            break;
        }
        index++;
    }
    return tag;
}

/*
 * Reads the class name from a class file. target 0 returns the name;
 * target 1 returns it only when it equals name; target 2 returns it only
 * when the superclass name equals name. Returns 0 otherwise.
 */
static const char *checkClass(void *buffer, const char *name, int target) {
    DataBuffer *data = buffer;
    int class_start;
    unsigned int index;
    unsigned int super_class;
    const char *class_name;
    int name_length;

    if (x1_DataBuffer_getUIntAt(data) != JVM_CLASS_MAGIC)
        return 0;
    name_length = 0;
    x1_DataBuffer_getUShortAt(data);
    x1_DataBuffer_getUShortAt(data);
    class_start = x1_DataBuffer_getPos(data);
    skipConstantPool(data, 0);
    x1_DataBuffer_getUShortAt(data);
    index = x1_DataBuffer_getUShortAt(data);
    super_class = x1_DataBuffer_getUShortAt(data);

    class_name = 0;
    if (index != 0) {
        x1_DataBuffer_setPos(data, class_start);
        skipConstantPool(data, index);
        if (x1_DataBuffer_getUByteAt(data) == JVM_CONSTANT_CLASS)
            index = x1_DataBuffer_getUShortAt(data);
        else
            index = 0xFFFF;
        x1_DataBuffer_setPos(data, class_start);
        if (index != 0) {
            skipConstantPool(data, index);
            if (x1_DataBuffer_getUByteAt(data) == JVM_CONSTANT_UTF8) {
                name_length = x1_DataBuffer_getUShortAt(data);
                class_name = (const char *)data->position;
            }
        }
    }

    /* Class name lookup (targets 0 and 1). */
    if (target != 2) {
        if (target == 0)
            return class_name;
        if (memcmp(class_name, name, name_length - 1) != 0)
            class_name = 0;
        return class_name;
    }

    /* Superclass name lookup (target 2). */
    if (super_class != 0) {
        x1_DataBuffer_setPos(data, class_start);
        skipConstantPool(data, super_class);
        if (x1_DataBuffer_getUByteAt(data) == JVM_CONSTANT_CLASS)
            index = x1_DataBuffer_getUShortAt(data);
        else
            index = 0xFFFF;
        x1_DataBuffer_setPos(data, class_start);
        if (index != 0) {
            skipConstantPool(data, index);
            if (x1_DataBuffer_getUByteAt(data) == JVM_CONSTANT_UTF8) {
                if (memcmp(data->position, name, x1_DataBuffer_getUShortAt(data) - 1) == 0)
                    return class_name;
            }
        }
    }
    return 0;
}

/* Returns the position after the first delimiter in name, or 0 if there is none. */
static const char *getStrIndex(const char *name, int delimiter) {
    char value;

    while ((value = *name++) != '\0') {
        if (value == delimiter)
            return name;
    }
    return 0;
}

/*
 * Searches the classes of class_id for the first name in the ':'-separated
 * list names that checkClass accepts for target. *skip_count receives the
 * number of names passed over before the match.
 */
const char *x1_JNI_searchClasses(int class_id, const char *names, int target, int *skip_count) {
    PdbClassGroup *group;
    PdbClassEntry *entry;
    void *groups;
    void *data;
    int group_count;
    int group_index;
    int length;
    int remaining;
    DataBuffer buffer;
    const char *result;
    const char *current_name;

    current_name = names;
    x1_PDB_getEntry(class_id, &groups, &group_count);
    *skip_count = 0;

    for (;;) {
        group_index = 0;
        group = groups;
        if (group_count > 0) {
            do {
                remaining = group->entry_count;
                entry = group->entries;
                if (remaining > 0) {
                    do {
                        data = entry->data;
                        length = entry->length;
                        entry++;
                        x1_DataBuffer_init(&buffer, data, length, 1);
                        result = checkClass(&buffer, current_name, target);
                        if (result != 0) {
                            return result;
                        }
                        remaining--;
                    } while (remaining > 0);
                }
                group_index++;
                group = (PdbClassGroup *)entry;
            } while (group_index < group_count);
        }
        current_name = getStrIndex(current_name, ':');
        result = 0;
        if (current_name != 0) {
            (*skip_count)++;
            continue;
        }
        break;
    }

    return result;
}

/* Loads every class found in the entries of class_id as a static class. */
void x1_JNI_loadClassLibrary(int class_id) {
    DataBuffer buffer;
    void *groups;
    int group_count;
    int group_index;
    PdbClassGroup *group;
    PdbClassEntry *entry;
    int entry_count;
    const char *class_name;
    void *class_slot;

    x1_PDB_getEntry(class_id, &groups, &group_count);
    group_index = 0;
    if (group_count > 0) {
        do {
            group = groups;
            entry_count = group->entry_count;
            entry = group->entries;
            if (entry_count > 0) {
                do {
                    x1_DataBuffer_init(&buffer, entry->data, entry->length, 1);
                    class_name = checkClass(&buffer, 0, 0);
                    if (class_name != 0)
                        x1_loadStaticClass(&class_slot, class_name);
                    entry_count--;
                } while (entry_count > 0);
            }
            group_index++;
        } while (group_index < group_count);
    }
}

int x1_JNI_getRegister(int register_index) {
    return x1_VMRegister[register_index & VM_REGISTER_MASK];
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
const char x1_SdvOpcodeNameInstanceofFast[16] = "instanceof_fast";

const char x1_SdvOpcodeNameCheckcastFast[16] = "checkcast_fast";

const char x1_SdvOpcodeNameBreakpoint[16] = "breakpoint";

const char x1_SdvOpcodeNameIfnonnull[16] = "ifnonnull";

const char x1_SdvOpcodeNameMultianewarray[16] = "multianewarray";

const char x1_SdvOpcodeNameMonitorexit[16] = "monitorexit";

const char x1_SdvOpcodeNameMonitorenter[16] = "monitorenter";

const char x1_SdvOpcodeNameInstanceof[16] = "instanceof";

const char x1_SdvOpcodeNameCheckcast[16] = "checkcast";

const char x1_SdvOpcodeNameArraylength[16] = "arraylength";

const char x1_SdvOpcodeNameAnewarray[16] = "anewarray";

const char x1_SdvOpcodeNameNewarray[16] = "newarray";

const char x1_SdvOpcodeNameInvokeinterface[16] = "invokeinterface";

const char x1_SdvOpcodeNameInvokestatic[16] = "invokestatic";

const char x1_SdvOpcodeNameInvokespecial[16] = "invokespecial";

const char x1_SdvOpcodeNameInvokevirtual[16] = "invokevirtual";

const char x1_SdvOpcodeNamePutfield[16] = "putfield";

const char x1_SdvOpcodeNameGetfield[16] = "getfield";

const char x1_SdvOpcodeNamePutstatic[16] = "putstatic";

const char x1_SdvOpcodeNameGetstatic[16] = "getstatic";

const char x1_SdvOpcodeNameLookupswitch[16] = "lookupswitch";

const char x1_SdvOpcodeNameTableswitch[16] = "tableswitch";

const char x1_SdvOpcodeNameIfAcmpne[16] = "if_acmpne";

const char x1_SdvOpcodeNameIfAcmpeq[16] = "if_acmpeq";

const char x1_SdvOpcodeNameIfIcmple[16] = "if_icmple";

const char x1_SdvOpcodeNameIfIcmpgt[16] = "if_icmpgt";

const char x1_SdvOpcodeNameIfIcmpge[16] = "if_icmpge";

const char x1_SdvOpcodeNameIfIcmplt[16] = "if_icmplt";

const char x1_SdvOpcodeNameIfIcmpne[16] = "if_icmpne";

const char x1_SdvOpcodeNameIfIcmpeq[16] = "if_icmpeq";

const char x1_SdvOpcodeNameInt2short[16] = "int2short";

const char x1_SdvOpcodeNameInt2char[16] = "int2char";

const char x1_SdvOpcodeNameInt2byte[16] = "int2byte";

const char x1_SdvOpcodeNameAstore3[16] = "astore_3";

const char x1_SdvOpcodeNameAstore2[16] = "astore_2";

const char x1_SdvOpcodeNameAstore1[16] = "astore_1";

const char x1_SdvOpcodeNameAstore0[16] = "astore_0";

const char x1_SdvOpcodeNameDstore3[16] = "dstore_3";

const char x1_SdvOpcodeNameDstore2[16] = "dstore_2";

const char x1_SdvOpcodeNameDstore1[16] = "dstore_1";

const char x1_SdvOpcodeNameDstore0[16] = "dstore_0";

const char x1_SdvOpcodeNameFstore3[16] = "fstore_3";

const char x1_SdvOpcodeNameFstore2[16] = "fstore_2";

const char x1_SdvOpcodeNameFstore1[16] = "fstore_1";

const char x1_SdvOpcodeNameFstore0[16] = "fstore_0";

const char x1_SdvOpcodeNameLstore3[16] = "lstore_3";

const char x1_SdvOpcodeNameLstore2[16] = "lstore_2";

const char x1_SdvOpcodeNameLstore1[16] = "lstore_1";

const char x1_SdvOpcodeNameLstore0[16] = "lstore_0";

const char x1_SdvOpcodeNameIstore3[16] = "istore_3";

const char x1_SdvOpcodeNameIstore2[16] = "istore_2";

const char x1_SdvOpcodeNameIstore1[16] = "istore_1";

const char x1_SdvOpcodeNameIstore0[16] = "istore_0";

const char x1_SdvOpcodeNameDconst1[16] = "dconst_1";

const char x1_SdvOpcodeNameDconst0[16] = "dconst_0";

const char x1_SdvOpcodeNameFconst2[16] = "fconst_2";

const char x1_SdvOpcodeNameFconst1[16] = "fconst_1";

const char x1_SdvOpcodeNameFconst0[16] = "fconst_0";

const char x1_SdvOpcodeNameLconst1[16] = "lconst_1";

const char x1_SdvOpcodeNameLconst0[16] = "lconst_0";

const char x1_SdvOpcodeNameIconst5[16] = "iconst_5";

const char x1_SdvOpcodeNameIconst4[16] = "iconst_4";

const char x1_SdvOpcodeNameIconst3[16] = "iconst_3";

const char x1_SdvOpcodeNameIconst2[16] = "iconst_2";

const char x1_SdvOpcodeNameIconst1[16] = "iconst_1";

const char x1_SdvOpcodeNameIconst0[16] = "iconst_0";

const char x1_SdvOpcodeNameIconstM1[16] = "iconst_m1";

const char x1_SdvOpcodeNameAconstNull[16] = "aconst_null";
