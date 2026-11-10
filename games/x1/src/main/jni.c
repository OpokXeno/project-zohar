#include "common.h"
#include "shared.h"
#include "main/jni.h"
#include "jni.h"
#include "main/data_buffer.h"

static const char *checkClass(void *buffer, const char *name, int target, int *class_name_length);
static const char *getStrIndex(const char *name, int delimiter);
extern int x1_DataBuffer_getPos(DataBuffer *buffer);
extern void x1_DataBuffer_setPos(DataBuffer *buffer, int offset);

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

/*
 * Returns non-zero when object is an instance of target_class. The object is the address of
 * a script object or of an engine record that carries a class word. An address that has no
 * class word of a loaded class is an instance of nothing.
 */
int x1_JNI_isInstanceOf(SceneObject object, JavaClass *target_class) {
    int result = 0;

    if (object != 0 && x1_script_ptr_ok(object, sizeof(ObjectHeader))) {
        JavaClass *clazz = x1_objectClass(object);

        if (clazz != 0) {
            result = x1_instanceOf(clazz, target_class);
        }
    }
    return result;
}

/* The same test for a reference out of a slot or a field. */
int x1_JNI_isInstanceOfRef(zref reference, JavaClass *target_class) {
    void *object;

    if (x1_script_ref_check(reference, sizeof(ObjectHeader), &object) != X1_SCRIPT_REF_OK) {
        return 0;
    }
    return x1_JNI_isInstanceOf(object, target_class);
}

/*
 * The class of the object at this address, with a report when it has none. The callers of
 * the original read the class through the object's first word without a test.
 */
JavaClass *x1_JNI_getObjectClass(SceneObject object) {
    JavaClass *clazz = 0;

    if (object != 0 && x1_script_ptr_ok(object, sizeof(ObjectHeader))) {
        clazz = x1_objectClass(object);
    }
    if (clazz == 0) {
        x1_script_fault("script object %p has no class", object);
    }
    return clazz;
}

/* The object that a slot or a field refers to, checked for size bytes. Null for a null
 * reference, and null after a report for a bad one. */
SceneObject x1_JNI_objectFromRef(zref reference, unsigned int size) {
    if (reference == 0) {
        return 0;
    }
    return x1_script_ref(reference, size);
}

/*
 * Makes an engine record an instance of a script class, the way the original wrote the
 * class's table address into the record's first word, and gives the record's reference for a
 * slot or a field. The record has to lie in the game's range (x1_script_record_alloc): one
 * that does not is reported and gives a null reference.
 */
zref x1_JNI_bindRecord(void *record, JavaClass *clazz) {
    zref reference = x1_script_record_ref(record, clazz != 0 && clazz->name != 0 ? clazz->name->bytes : 0);

    if (reference != 0 && clazz != 0) {
        ((ObjectHeader *)record)->classPointer = zref_from_ptr(clazz->classPointer);
    }
    return reference;
}

/*
 * The bytes and the length of a java.lang.String, through the guards. The bytes are not
 * always followed by a NUL. Null after a report when a reference of the string is bad.
 */
const char *x1_JNI_getStringBytes(zref string, int *length) {
    VMStringObject *object = x1_script_ref(string, sizeof(VMStringObject));
    VMStringValue *value;

    *length = 0;
    if (object == 0) {
        return 0;
    }
    value = x1_script_ref(object->value, sizeof(VMStringValue));
    if (value == 0) {
        return 0;
    }
    if (value->length < 0) {
        x1_script_fault("script string 0x%08x has length %d", (unsigned int)string, value->length);
        return 0;
    }
    if (value->length == 0) {
        return "";
    }
    *length = value->length;
    return x1_script_ref(value->bytes, (unsigned int)value->length);
}

/* Copies a java.lang.String into a C string of size bytes, cut when it does not fit. Returns
 * the number of bytes copied, or -1 when the string cannot be read. */
int x1_JNI_getStringUTF(zref string, char *text, int size) {
    int length;
    const char *bytes = x1_JNI_getStringBytes(string, &length);

    if (size > 0) {
        text[0] = 0;
    }
    if (bytes == 0 || size <= 0) {
        return -1;
    }
    if (length > size - 1) {
        length = size - 1;
    }
    memcpy(text, bytes, length);
    text[length] = 0;
    return length;
}

/* A new java.lang.String with a copy of length bytes (-1: up to the NUL) in the script heap.
 * It lives until the heap mark below it is popped. */
SceneObject x1_JNI_newStringUTF(const char *bytes, int length) {
    VMStringObject *string;
    VMStringValue *value;
    char *copy;

    if (bytes == 0 || x1_classString == 0) {
        return 0;
    }
    if (length < 0) {
        length = strlen(bytes);
    }
    value = x1_xmalloc(sizeof(VMStringValue), VM_HEAP_OBJECT);
    copy = x1_xmalloc(length + 1, VM_HEAP_STRING);
    string = x1_newObject(x1_classString);
    if (value == 0 || copy == 0 || string == 0) {
        return 0;
    }
    memcpy(copy, bytes, length);
    value->length = length;
    value->bytes = zref_from_ptr(copy);
    string->value = zref_from_ptr(value);
    return string;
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
        value = x1_classDB[class_id & VM_CLASS_DB_SLOT_MASK & (VM_CLASS_DB_SLOTS - 1)];
    } else if (class_id < VM_CLASS_DB_SLOTS) {
        x1_classDB[class_id] = value;
    } else {
        /* The original wrote behind its table of eight slots here. */
        x1_script_fault("class database: slot %d of %d", class_id, VM_CLASS_DB_SLOTS);
        value = 0;
    }

    return value;
}

/*
 * Runs method on the thread unless the thread is still busy. A stale call
 * is reset first, and a call already in progress is waited for.
 */
void x1_JNI_callMethod(SceneVm *vm, JavaMethod *method, VMSlot *arguments, VMSlot *result) {
    JThread *thread = vm;
    u32 flags;

    /* The original went through a null thread here, for a thread that could not be made. */
    if (thread == 0) {
        x1_script_fault("call of a script method without a thread");
        return;
    }
    flags = thread->flags;
    if (flags & JTHREAD_FLAG_STALE_CALL) {
        thread->frame_depth = 0;
        thread->stack_offset = 0;
        thread->flags &= ~(JTHREAD_FLAG_STALE_CALL | JTHREAD_FLAG_WOKEN | JTHREAD_FLAG_WAITING);
        flags = thread->flags;
    }
    if (flags & JTHREAD_FLAG_CALL_RUNNING) {
        x1_JTHREAD_waitFor(thread);
        flags = thread->flags;
        if (flags & JTHREAD_FLAG_CALL_RUNNING)
            return;
    }
    if (flags & JTHREAD_FLAGS_BUSY)
        return;
    x1_virtualMachine(vm, method, arguments, result);
}

void x1_JNI_catchException(void) {
    if (x1_jthreadResetFunc != 0) {
        /* The function is taken out first, because it may reset the machine and with it this
         * variable, and may set a new function for a later frame. */
        void (*reset)(void) = x1_jthreadResetFunc;

        x1_jthreadResetFunc = 0;
        reset();
    }
}

/*
 * Allocates a thread with its frame array and its slots as one heap block, and appends it to
 * the thread list.
 *
 * The slots start six slots behind the frames. The original block did not count those six
 * slots, so a thread whose stack was nearly full wrote behind its block. The port allocates
 * them.
 */
JThread *x1_JNI_createThread(int kind, int frame_count, int slot_count) {
    JThread *thread;
    VMFrame *frames;

    if (frame_count < 0 || slot_count < 0 || frame_count > 0x7FFF || slot_count > 0x7FFF) {
        x1_script_fault("script thread with %d frames and %d slots", frame_count, slot_count);
        return 0;
    }
    thread = x1_xmalloc(sizeof(JThread) + frame_count * sizeof(VMFrame) +
                            (slot_count + JTHREAD_SLOT_GAP) * sizeof(VMSlot),
                        VM_HEAP_THREAD);
    if (thread == 0) {
        return 0;
    }
    thread->flags = 0;
    thread->frame_limit = frame_count;
    thread->stack_limit = slot_count;
    thread->kind = kind;
    thread->frame_depth = 0;
    frames = (VMFrame *)(thread + 1);
    thread->frames = frames;
    thread->stack_offset = 0;
    thread->stack = (VMSlot *)(frames + frame_count) + JTHREAD_SLOT_GAP;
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

    if (thread == 0) {
        return;
    }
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

/* True when the name_length bytes at the buffer's position lie inside the buffer. */
static int nameInBuffer(DataBuffer *data, int name_length) {
    return DATA_BUFFER_LEFT(data) >= name_length;
}

/*
 * Reads the class name from a class file. target 0 returns the name;
 * target 1 returns it only when it equals name; target 2 returns it only
 * when the superclass name equals name. Returns 0 otherwise.
 *
 * The name is the text of a constant of the class file, which the entry that follows it
 * ends: it is not followed by a NUL. *class_name_length receives its length.
 */
static const char *checkClass(void *buffer, const char *name, int target, int *class_name_length) {
    DataBuffer *data = buffer;
    int class_start;
    unsigned int index;
    unsigned int super_class;
    const char *class_name;
    int name_length;

    *class_name_length = 0;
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
                if (nameInBuffer(data, name_length)) {
                    class_name = (const char *)data->position;
                    *class_name_length = name_length;
                }
            }
        }
    }

    /* Class name lookup (targets 0 and 1). The original compared one byte less than the
     * name has, and compared a class without a name through a null address. */
    if (target != 2) {
        if (target == 0)
            return class_name;
        if (class_name == 0 || name == 0 || (int)strnlen(name, name_length) < name_length - 1 ||
            memcmp(class_name, name, name_length - 1) != 0)
            class_name = 0;
        return class_name;
    }

    /* Superclass name lookup (target 2). */
    if (super_class != 0 && name != 0) {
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
                int super_length = x1_DataBuffer_getUShortAt(data);

                /* One byte less than the super class name has is compared, as in the original.
                 * The candidate may end before that: it then does not match. */
                if (nameInBuffer(data, super_length) && (int)strnlen(name, super_length) >= super_length - 1 &&
                    memcmp(data->position, name, super_length - 1) == 0)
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
 *
 * class_id is the reference of a volume's image. The original returned the address of the
 * class name inside the volume, where the bytes of the next constant follow it, and its
 * callers interned it up to the first NUL they met. The port returns the interned name
 * (loadConstString2 copies the bytes and ends them), so the result stays valid when the
 * volume's image is released, until the heap mark below it is popped.
 */
const char *x1_JNI_searchClasses(int class_id, const char *names, int target, int *skip_count) {
    const PDBGroup *group;
    const PDBEntryRecord *entry;
    void *groups;
    int group_count;
    int group_index;
    int remaining;
    int name_length;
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
                        unsigned char *data = x1_PDB_entryData(class_id, entry);

                        if (data != 0) {
                            x1_DataBuffer_init(&buffer, data, entry->data_length, 1);
                            result = checkClass(&buffer, current_name, target, &name_length);
                            if (result != 0) {
                                return x1_loadConstString2(result, name_length)->bytes;
                            }
                        }
                        entry++;
                        remaining--;
                    } while (remaining > 0);
                }
                group_index++;
                group = x1_PDB_nextGroup(group);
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

/*
 * Loads every class found in the entries of class_id as a static class.
 *
 * The original never advanced to the next entry or the next group: it loaded the first class
 * of the first group once per entry. No caller of it was found. The port walks the entries.
 */
void x1_JNI_loadClassLibrary(int class_id) {
    DataBuffer buffer;
    void *groups;
    int group_count;
    int group_index;
    const PDBGroup *group;
    const PDBEntryRecord *entry;
    int entry_count;
    const char *class_name;
    int name_length;
    JavaClass *class_slot;

    x1_PDB_getEntry(class_id, &groups, &group_count);
    group = groups;
    for (group_index = 0; group_index < group_count; group_index++) {
        entry_count = group->entry_count;
        entry = group->entries;
        for (; entry_count > 0; entry_count--, entry++) {
            unsigned char *data = x1_PDB_entryData(class_id, entry);

            if (data == 0)
                continue;
            x1_DataBuffer_init(&buffer, data, entry->data_length, 1);
            class_name = checkClass(&buffer, 0, 0, &name_length);
            if (class_name != 0)
                x1_loadStaticClass(&class_slot, x1_loadConstString2(class_name, name_length)->bytes);
        }
        group = x1_PDB_nextGroup(group);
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
