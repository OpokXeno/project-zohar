#ifndef INCLUDE_MAIN_FIND_NATIVE_METHOD_H
#define INCLUDE_MAIN_FIND_NATIVE_METHOD_H

#include "shared.h"
#include "main/string_utf_get_hash.h"
#include "zohar/zmem.h"

typedef signed char s8;

/* Class-file magic number (JVM specification, 4.1). */
#define JVM_CLASS_MAGIC 0xCAFEBABE

/* Constant pool tags (JVM specification, 4.4) and the two the VM writes over
 * an entry once it has resolved it (the entry then holds the object itself). */
enum {
    JVM_CONSTANT_UTF8 = 1,
    JVM_CONSTANT_INTEGER = 3,
    JVM_CONSTANT_FLOAT = 4,
    JVM_CONSTANT_LONG = 5,
    JVM_CONSTANT_DOUBLE = 6,
    JVM_CONSTANT_CLASS = 7,
    JVM_CONSTANT_STRING = 8,
    JVM_CONSTANT_FIELDREF = 9,
    JVM_CONSTANT_METHODREF = 10,
    JVM_CONSTANT_INTERFACE_METHODREF = 11,
    JVM_CONSTANT_NAME_AND_TYPE = 12,
    VM_CONSTANT_RESOLVED_CLASS = 23,
    VM_CONSTANT_RESOLVED_STRING = 24
};

/* Access flags (JVM specification, 4.5 and 4.6). */
enum {
    JVM_ACC_PUBLIC = 0x0001,
    JVM_ACC_STATIC = 0x0008,
    JVM_ACC_FINAL = 0x0010,
    JVM_ACC_NATIVE = 0x0100,
    JVM_ACC_INTERFACE = 0x0200,
    JVM_ACC_ABSTRACT = 0x0400,
    /* addMethod marks constructors with the ACC_STRICT bit. */
    VM_ACC_CONSTRUCTOR = 0x0800
};

/* JavaClass.flags */
#define VM_CLASS_FLAG_PRIMITIVE 0x100

/* SceneField.flags (above the class-file access flags). */
#define VM_FIELD_FLAG_HAS_CONSTANT_VALUE 0x4000
#define VM_FIELD_FLAG_UNRESOLVED_TYPE 0x8000 /* type.descriptor not yet a class */

/* JavaClass.state, in the order processClass reaches them. */
enum {
    CLASS_STATE_MEMBERS_RESOLVED = 4,
    CLASS_STATE_BEFORE_CONSTANTS = 5,
    CLASS_STATE_CONSTANTS_RESOLVED = 6,
    CLASS_STATE_PREPARED = 8,
    CLASS_STATE_INITIALIZED = 11
};

/*
 * What the bytecode can see keeps the original 32-bit layout, with references as zref values
 * (offsets from the base of the game's memory range, 0 is null):
 *   - an object: the reference of its class's dispatch table, then its fields from offset 4,
 *     each in a 4-byte cell
 *   - an array: the 12-byte header below, then the elements
 *   - a java.lang.String: an object whose first field refers to a value record
 *   - static fields: 4-byte cells in one block per class
 *   - operand stack slots and local variables (VMSlot, main/jni.h)
 *
 * The records that only the machine and the natives read (JavaClass, JavaMethod, SceneField,
 * DispatchTable, constant pools, interned names, the class cache) hold real pointers. They
 * are allocated in the script heap, so each of them has a reference too.
 */

/* The word every object starts with. */
typedef struct VMObjectHeader {
    zref classPointer; /* +0x0: the DispatchTable of the object's class */
} VMObjectHeader;

/* Header every heap array newArray creates begins with. */
typedef struct VMArrayHeader {
    zref classPointer; /* +0x0 */
    int length;        /* +0x4 */
    zref data;         /* +0x8: the elements, which follow the header */
} VMArrayHeader;

/*
 * The value record that the String instance of a constant refers to: a byte count and the
 * bytes, which lie in the class image of the constant or in the script heap. The String class
 * of the library declares the field as a byte array (chars), and its bytecode reads the record
 * with arraylength and baload, so the record has the layout of an array header whose class
 * word is null. A String that bytecode builds refers to a real byte array.
 */
typedef struct VMStringValue {
    u8 unmodeled_00[4];
    int length; /* +0x4 */
    zref bytes; /* +0x8 */
} VMStringValue;

/* The java.lang.String instance itself. */
typedef struct VMStringObject {
    VMObjectHeader header;
    zref value; /* +0x4: a VMStringValue */
} VMStringObject;

_Static_assert(sizeof(VMArrayHeader) == 12, "layout visible to scripts and natives");
_Static_assert(offsetof(VMStringValue, length) == offsetof(VMArrayHeader, length),
               "a value record is read as an array");
_Static_assert(offsetof(VMStringValue, bytes) == offsetof(VMArrayHeader, data), "a value record is read as an array");
_Static_assert(sizeof(VMStringValue) == 12, "layout visible to scripts and natives");
_Static_assert(sizeof(VMStringObject) == 8, "layout visible to scripts and natives");

/*
 * Native methods. A native function receives the script thread, the argument slots (the
 * receiver first for an instance method) and the slot for its result.
 *
 * The original wrote the function's address into the method record on the first call. The
 * port keeps the functions in a table on the host side and stores the table index in the
 * method record (VM_METHOD_NATIVE_SLOT): 0 before the first call, VM_NATIVE_MISSING when no
 * registered table names the method, else the index plus 1.
 */
typedef void (*VMNativeFunction)(struct JThread *thread, union VMSlot *arguments, union VMSlot *result);

/* One row of a native table: the name resolveNativeMethod builds and the function. A row
 * with a null name ends the table. The layout is that of default_native[] in main/runtime.c. */
typedef struct VMNativeBinding {
    const char *name;
    void (*function)();
} VMNativeBinding;

#define VM_METHOD_NATIVE_SLOT(method) ((method)->unmodeled_1e)
#define VM_NATIVE_MISSING 0xFFFF

/* Adds a table to the tables that native methods are looked up in, in the order of the calls.
 * The table has to stay valid. Adding a table twice has no effect. */
void x1_registerNativeTable(const VMNativeBinding *table);
/* Forgets every table. Methods that are already bound keep their function. */
void x1_clearNativeTables(void);

/*
 * A hook that sees every call of a native method before it runs, for traces and tools.
 * bound is 0 when no table names the method. A hook that returns non-zero has done the call
 * itself, and the function is not called. Returns the hook that was set before.
 */
typedef int (*VMNativeHook)(struct JThread *thread, JavaMethod *method, union VMSlot *arguments, union VMSlot *result,
                            int bound);
VMNativeHook x1_setNativeHook(VMNativeHook hook);
/* The native method whose function is running, the innermost one when a native calls script
 * code that calls another. Null outside native calls. A native that runs a whole screen
 * itself (a movie) stays the running one for the frames of that screen. For the reports of
 * tools. */
JavaMethod *x1_currentNativeMethod(void);

/* The name that binds a native method to its function. Returns 0 when it does not fit. */
int x1_nativeMethodName(JavaMethod *method, char *name, int size);
VMNativeFunction x1_findNativeMethod(const char *name);
void x1_resolveNativeMethod(JavaMethod *method);
/* Calls a native method: binds it on the first call, runs the hook and the function. A
 * method without a function is reported once by name and gives a zero result. */
void x1_callNativeMethod(struct JThread *thread, JavaMethod *method, union VMSlot *arguments, union VMSlot *result);

void *x1_newObject(JavaClass *clazz);
void *x1_newClass(void);
void x1_loadStaticClass(void *class_slot, const char *name);
/* The class of the object at this address, or 0 when its header does not refer to a class. */
JavaClass *x1_objectClass(const void *object);

/*
 * Unlinks the class cache entries that were made after a heap mark. heap_boundary is the
 * payload of the last heap block that stays, or 0 when none stays.
 */
void x1_reloadClassEntry(void *heap_boundary);

/* Functions and data used by other translation units. */
int x1_instanceOf(JavaClass *fromClass, JavaClass *toClass);
void x1_methodDescripter(u8 *descriptor, s16 *paramSize, s16 *returnSize, s8 *returnType);

#endif /* INCLUDE_MAIN_FIND_NATIVE_METHOD_H */
