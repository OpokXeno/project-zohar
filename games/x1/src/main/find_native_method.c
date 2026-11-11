#include "common.h"
#include "main/init_vm.h"
#include "find_native_method.h"
#include "main/find_native_method.h"
#include "main/get_method_signature_class.h"
#include "main/jni.h"
#include "main/string_utf_get_hash.h"
#include "main/xheap.h"
#include "x1_script_mem.h"
#include "zohar/zlog.h"

/* Limits of the host-side native tables. The game has one table of 401 rows. */
#define VM_NATIVE_TABLE_MAX 8
#define VM_NATIVE_SLOT_MAX 1024
#define VM_NATIVE_REPORT_MAX 512

/* Longest array that newArray makes. The original had no limit and no test for a negative length. */
#define VM_ARRAY_LENGTH_MAX 0x100000

extern JavaClass *x1_classByte;
extern JavaClass *x1_classVoid;
static int sizeofDescripter(u8 **x1_cursor);
static struct JavaMethod *findSuperMethod(struct JavaMethod *method, JavaClass *classEntry);
static void buildDispatchMethodTable(JavaClass *clazz);
static void allocStaticField(JavaClass *classEntry);
static void resolveInstanceField(JavaClass *classEntry);
static void resolveStaticField(JavaClass *clazz);
static int resolveConstants(JavaClass *classEntry);
extern void x1_JNI_initThread(SceneVm *thread);
static int sizeofDescripterType(u8 **x1_cursor);

/* The class cache: VM_HASH_BUCKETS chains of entries, created on first use. */
ClassCacheEntry **x1_classEntryPool;

/* The native tables that were registered, in the order of their registration. */
static const VMNativeBinding *nativeTables[VM_NATIVE_TABLE_MAX];
static int nativeTableCount;

/* The functions that methods are bound to. A method record holds an index into this table. */
static VMNativeFunction nativeSlots[VM_NATIVE_SLOT_MAX];
static int nativeSlotCount;

static VMNativeHook nativeHook;

/* The native whose function is running, for the reports of tools (x1_currentNativeMethod). */
static JavaMethod *runningNative;

/* Hashes of the names of the missing natives that were reported already. */
static unsigned int reportedNatives[VM_NATIVE_REPORT_MAX];
static int reportedNativeCount;

void x1_registerNativeTable(const VMNativeBinding *table) {
    int i;

    for (i = 0; i < nativeTableCount; i++) {
        if (nativeTables[i] == table) {
            return;
        }
    }
    if (table == 0 || nativeTableCount >= VM_NATIVE_TABLE_MAX) {
        return;
    }
    nativeTables[nativeTableCount++] = table;
}

void x1_clearNativeTables(void) {
    nativeTableCount = 0;
}

JavaMethod *x1_currentNativeMethod(void) {
    return runningNative;
}

VMNativeHook x1_setNativeHook(VMNativeHook hook) {
    VMNativeHook previous = nativeHook;

    nativeHook = hook;
    return previous;
}

/*
 * Looks up name in the registered native tables, each of which a NULL name terminates,
 * and returns the matching native implementation, or NULL if no entry's name matches.
 * The original searched the one table default_native[].
 */
VMNativeFunction x1_findNativeMethod(const char *name) {
    int table;

    for (table = 0; table < nativeTableCount; table++) {
        const VMNativeBinding *entry = nativeTables[table];

        if (entry->name != 0) {
            do {
                if (strcmp(entry->name, name) == 0) {
                    return (VMNativeFunction)entry->function;
                }
                entry++;
            } while (entry->name != 0);
        }
    }
    return 0;
}

/*
 * Builds the JNI name Java_<class>_<method>_<descriptor> for method into name. The array
 * marks of the descriptor become 'a', and arrays receives their positions (up to 8).
 * Returns the number of array marks, or -1 when the name does not fit into size bytes.
 */
static int buildNativeName(JavaMethod *method, char *name, int size, char **arrays) {
    const char *className = method->owner->name->bytes;
    const char *methodName = method->name->bytes;
    const char *descriptor = method->descriptor->bytes;
    char *x1_cursor;
    int arrayCount;
    char letter;

    if ((int)(strlen(className) + strlen(methodName) + strlen(descriptor)) + 8 > size) {
        return -1;
    }
    arrayCount = 0;
    __builtin_strcpy(name, "Java_");
    x1_cursor = name + 5;
    strcpy(x1_cursor, className);
    letter = *x1_cursor;
    if (letter != 0 && letter != ';') {
        do {
            if (letter == '/') {
                *x1_cursor = '_';
            }
            x1_cursor++;
            letter = *x1_cursor;
        } while (letter != 0 && letter != ';');
    }
    *x1_cursor++ = '_';
    strcpy(x1_cursor, methodName);
    letter = *x1_cursor;
    while (letter != 0) {
        if (letter == '/' || letter == '(' || letter == ')' || letter == ';') {
            *x1_cursor = '_';
        }
        x1_cursor++;
        letter = *x1_cursor;
    }
    *x1_cursor++ = '_';
    strcpy(x1_cursor, descriptor);
    letter = *x1_cursor;
    if (letter != 0) {
        do {
            if (letter == '[') {
                /* The original recorded every array mark in a table of 8. */
                if (arrayCount < 8) {
                    arrays[arrayCount++] = x1_cursor;
                }
                *x1_cursor++ = 'a';
            } else {
                if (letter == '/' || letter == '(' || letter == ';') {
                    *x1_cursor = '_';
                } else if (letter == ')') {
                    *x1_cursor = 0;
                    break;
                }
                x1_cursor++;
            }
            letter = *x1_cursor;
        } while (letter != 0);
    }
    return arrayCount;
}

int x1_nativeMethodName(JavaMethod *method, char *name, int size) {
    char *arrays[8];

    return buildNativeName(method, name, size, arrays) >= 0;
}

/* The index plus 1 of function in the table of bound functions, adding it when it is new. */
static int nativeSlot(VMNativeFunction function) {
    int i;

    for (i = 0; i < nativeSlotCount; i++) {
        if (nativeSlots[i] == function) {
            return i + 1;
        }
    }
    if (nativeSlotCount >= VM_NATIVE_SLOT_MAX) {
        return VM_NATIVE_MISSING;
    }
    nativeSlots[nativeSlotCount++] = function;
    return nativeSlotCount;
}

/*
 * Builds the JNI name Java_<class>_<method>_<descriptor> for method and looks it up
 * in the native tables. When that fails and the descriptor has array arguments, it
 * retries with the array marks replaced by '_'. Binds the method when found.
 *
 * The original stored the function's address in the method record and left a null address
 * for a method without a function, which the next call jumped to. The port stores a table
 * index, and marks a method without a function so that the search is not repeated.
 */
void x1_resolveNativeMethod(JavaMethod *method) {
    char name[512];
    char *arrays[8];
    char *x1_cursor;
    int arrayCount;
    VMNativeFunction function;
    int i;

    VM_METHOD_NATIVE_SLOT(method) = VM_NATIVE_MISSING;
    arrayCount = buildNativeName(method, name, sizeof(name), arrays);
    if (arrayCount < 0) {
        return;
    }
    function = x1_findNativeMethod(name);
    if (function == 0 && arrayCount > 0) {
        for (i = 0; i < arrayCount; i++) {
            x1_cursor = arrays[i];
            *x1_cursor = '_';
        }
        function = x1_findNativeMethod(name);
    }
    if (function != 0) {
        VM_METHOD_NATIVE_SLOT(method) = nativeSlot(function);
    }
}

/* Reports a native method without a function, once for each name. */
static void reportMissingNative(JavaMethod *method) {
    char name[512];
    unsigned int hash;
    int i;

    if (!x1_nativeMethodName(method, name, sizeof(name))) {
        __builtin_strcpy(name, "(a name that is too long)");
    }
    hash = (unsigned int)x1_StringUtf_getHash(name, strlen(name)) | 1;
    for (i = 0; i < reportedNativeCount; i++) {
        if (reportedNatives[i] == hash) {
            return;
        }
    }
    if (reportedNativeCount < VM_NATIVE_REPORT_MAX) {
        reportedNatives[reportedNativeCount++] = hash;
    }
    zlog_write(zlog_channel("x1.script"), ZLOG_WARN, "native method %s has no function, its calls return zero", name);
}

void x1_callNativeMethod(struct JThread *thread, JavaMethod *method, union VMSlot *arguments, union VMSlot *result) {
    VMNativeFunction function = 0;
    unsigned int slot;

    if (VM_METHOD_NATIVE_SLOT(method) == 0) {
        x1_resolveNativeMethod(method);
    }
    slot = VM_METHOD_NATIVE_SLOT(method);
    if (slot != VM_NATIVE_MISSING && slot <= (unsigned int)nativeSlotCount) {
        function = nativeSlots[slot - 1];
    }
    if (nativeHook != 0 && nativeHook(thread, method, arguments, result, function != 0)) {
        return;
    }
    if (function != 0) {
        JavaMethod *outer = runningNative;

        runningNative = method;
        function(thread, arguments, result);
        runningNative = outer;
        return;
    }
    reportMissingNative(method);
    if (result != 0) {
        result->i = 0;
    }
}

/*
 * Returns a java.lang.String instance that refers to the constant's length and UTF-8 buffer.
 * The value record holds the bytes as a reference, so bytes outside the game's range (a name
 * from the program's own constant data) are copied into the heap first.
 */
void *x1_Const2JavaString(ConstString *constant) {
    VMStringObject *string;
    VMStringValue *value;
    int length;
    char *bytes;

    if (constant == 0) {
        return 0;
    }
    value = x1_xmalloc(sizeof(VMStringValue), VM_HEAP_OBJECT);
    string = x1_newObject(x1_classString);
    if (value == 0 || string == 0) {
        return 0;
    }
    length = constant->length;
    bytes = constant->bytes;
    if (!x1_script_in_range(bytes)) {
        char *copy = x1_xmalloc(length + 1, VM_HEAP_STRING);

        if (copy == 0) {
            return 0;
        }
        memcpy(copy, bytes, length);
        bytes = copy;
    }
    value->length = length;
    value->bytes = zref_from_ptr(bytes);
    string->value = zref_from_ptr(value);
    return string;
}

/* Allocates an instance of clazz's instance size and sets its class pointer. */
void *x1_newObject(JavaClass *clazz) {
    VMObjectHeader *instance;

    /* The original wrote through a null class or a null instance here. */
    if (clazz == 0) {
        return 0;
    }
    instance = x1_xmalloc(clazz->instanceSize, VM_HEAP_OBJECT);
    if (instance == 0) {
        return 0;
    }

    instance->classPointer = zref_from_ptr(clazz->classPointer);
    return instance;
}

JavaClass *x1_objectClass(const void *object) {
    const VMObjectHeader *header = object;
    void *table;

    if (x1_script_ref_check(header->classPointer, sizeof(DispatchTable), &table) != X1_SCRIPT_REF_OK) {
        return 0;
    }
    return ((DispatchTable *)table)->clazz;
}

/* Allocates an empty JavaClass record. */
void *x1_newClass(void) {
    JavaClass *clazz;

    clazz = x1_xmalloc(sizeof(JavaClass), VM_HEAP_OBJECT);
    clazz->instanceSize = 0;
    clazz->staticFieldCount = 0;
    clazz->classPointer = x1_classClass->classPointer;
    return clazz;
}

/* Allocates an array of length elements: primitive elements use their size, references 4 bytes. */
void *x1_newArray(JavaClass *elementType, int length) {
    VMArrayHeader *array;
    JavaClass *arrayClass;

    if (elementType == 0 || length < 0 || length > VM_ARRAY_LENGTH_MAX) {
        return 0;
    }
    if (elementType->flags & VM_CLASS_FLAG_PRIMITIVE) {
        array = x1_xmalloc(elementType->elementSize * length + sizeof(VMArrayHeader), VM_HEAP_OBJECT);
    } else {
        array = x1_xmalloc(length * 4 + sizeof(VMArrayHeader), VM_HEAP_OBJECT);
    }
    arrayClass = x1_lookupArray(elementType);
    if (array == 0 || arrayClass == 0) {
        return 0;
    }
    array->length = length;
    array->classPointer = zref_from_ptr(arrayClass->classPointer);
    array->data = zref_from_ptr(array + 1);
    return array;
}

/*
 * Advances clazz through the loading states up to targetState: members, constants,
 * prepared, and finally initialized, which runs the class's <init> method.
 */
int x1_processClass(JavaClass *clazz, int targetState) {
    JavaClass *super;
    u16 interfaceCount;
    int i;
    JavaMethod *init;
    int initializedState;
    int preparedState;

    preparedState = CLASS_STATE_PREPARED;
    if (clazz->state >= targetState) {
        return 1;
    }
    /* Members: resolve the superclass, interfaces, fields and dispatch table. */
    if (clazz->state < CLASS_STATE_MEMBERS_RESOLVED && targetState >= CLASS_STATE_MEMBERS_RESOLVED) {
        allocStaticField(clazz);
        /* Until now the word held the class file's constant index of the super class. */
        if (clazz->superClassIndex != 0) {
            clazz->superClass = x1_getClass(clazz->superClassIndex, clazz);
            if (clazz->superClass != 0) {
                clazz->instanceSize = clazz->superClass->instanceSize;
            }
        }
        super = clazz->superClass;
        interfaceCount = clazz->declaredInterfaceCount;
        if (super != 0 && super != x1_classObject) {
            if (clazz->accessFlags & JVM_ACC_INTERFACE) {
                interfaceCount++;
            }
            interfaceCount += super->interfaceCount;
        }
        for (i = 0; i < clazz->declaredInterfaceCount; i++) {
            /* The constant indices of the interfaces follow the class slots (readInterfaces). */
            u16 *interfaceIndices = (u16 *)&clazz->interfaces[clazz->declaredInterfaceCount];
            JavaClass *interface = x1_getClass(interfaceIndices[i], clazz);

            clazz->interfaces[i] = interface;
            if (interface != 0) {
                interfaceCount += interface->interfaceCount;
            }
        }
        clazz->interfaceCount = interfaceCount;
        clazz->header.classPointer = x1_classClass != 0 ? zref_from_ptr(x1_classClass->classPointer) : 0;
        resolveInstanceField(clazz);
        resolveStaticField(clazz);
        if (!(clazz->accessFlags & JVM_ACC_INTERFACE)) {
            buildDispatchMethodTable(clazz);
        }
        clazz->state = CLASS_STATE_MEMBERS_RESOLVED;
    }
    /* Constants: move through the pre-constants state, then resolve the pool. */
    if (clazz->state < CLASS_STATE_BEFORE_CONSTANTS && targetState >= CLASS_STATE_BEFORE_CONSTANTS) {
        clazz->state = CLASS_STATE_BEFORE_CONSTANTS;
    }
    if (clazz->state < CLASS_STATE_CONSTANTS_RESOLVED && targetState >= CLASS_STATE_CONSTANTS_RESOLVED) {
        resolveConstants(clazz);
        clazz->state = CLASS_STATE_CONSTANTS_RESOLVED;
    }
    initializedState = CLASS_STATE_INITIALIZED;
    if (clazz->state < preparedState && targetState >= CLASS_STATE_PREPARED) {
        clazz->state = CLASS_STATE_PREPARED;
    }
    /* Initialization: run the <init> method with no arguments once. */
    if (clazz->state < initializedState && targetState >= CLASS_STATE_INITIALIZED) {
        clazz->state = initializedState;
        init = x1_findMethodLocal(clazz, x1_NAME_Init, x1_TYPE_Void);
        if (init != 0) {
            x1_JNI_initThread(x1_initVMThread);
            x1_JNI_callMethod(x1_initVMThread, init, 0, 0);
        }
    }
    return 1;
}

/* Returns the superclass method with the same name and descriptor as method, searching up the chain, or 0. */
static JavaMethod *findSuperMethod(JavaMethod *method, JavaClass *classEntry) {
    JavaClass *superClass = classEntry->superClass;

    if (superClass != 0) {
        do {
            int remaining = superClass->methodCount;
            JavaMethod *candidate = superClass->methods;

            remaining--;
            if (remaining >= 0) {
                do {
                    if (candidate->name == method->name && candidate->descriptor == method->descriptor) {
                        return candidate;
                    }
                    remaining--;
                } while (remaining >= 0);
            }
            superClass = superClass->superClass;
        } while (superClass != 0);
    }
    return 0;
}

/*
 * Assigns dispatch indices to clazz's methods: an override reuses the superclass
 * index, static methods and constructors get -1. Then builds the dispatch table.
 */
static void buildDispatchMethodTable(JavaClass *clazz) {
    int i;
    JavaMethod *method;
    JavaMethod *overridden;
    DispatchTable *table;
    JavaMethod **slots;
    JavaMethod **inherited;
    int inheritedCount;
    int slot;
    SceneString **constructorName = &x1_NAME_Constructor;

    if (clazz->superClass != 0) {
        clazz->dispatchSize = clazz->superClass->dispatchSize;
    } else {
        clazz->dispatchSize = 0;
    }
    method = clazz->methods;
    for (i = clazz->methodCount; --i >= 0;) {
        if ((method->accessFlags & JVM_ACC_STATIC) || method->name == *constructorName) {
            method->dispatchIndex = -1;
        } else {
            overridden = findSuperMethod(method, clazz);
            if (overridden != 0) {
                method->dispatchIndex = overridden->dispatchIndex;
            } else {
                method->dispatchIndex = clazz->dispatchSize++;
            }
        }
    }
    table = x1_xmalloc(clazz->dispatchSize * sizeof(JavaMethod *) + sizeof(DispatchTable), VM_HEAP_DISPATCH_TABLE);
    if (table == 0) {
        return;
    }
    table->clazz = clazz;
    slots = table->methods;
    clazz->classPointer = table;
    /* A super class without a table (an interface or a primitive class) has nothing to inherit. */
    if (clazz->superClass != 0 && clazz->superClass->classPointer != 0) {
        inherited = clazz->superClass->classPointer->methods;
        inheritedCount = clazz->superClass->dispatchSize;
        for (slot = 0; slot < inheritedCount; slot++) {
            slots[slot] = inherited[slot];
        }
    }
    method = clazz->methods;
    for (i = clazz->methodCount; --i >= 0;) {
        if (method->dispatchIndex >= 0) {
            slots[method->dispatchIndex] = method;
        }
    }
}

/*
 * Stores the constant values of static fields into their storage. String constants become
 * java.lang.String instances first. The storage is made of 4-byte cells, and a string's cell
 * holds the reference of the instance.
 */
static void resolveStaticField(JavaClass *clazz) {
    SceneField *field;
    void *address;
    ConstantPoolEntry *constants;
    int i;

    i = clazz->staticFieldCount;
    field = clazz->fields;
    constants = clazz->constants;
    for (; --i >= 0; field++) {
        int index;

        if (!(field->flags & VM_FIELD_FLAG_HAS_CONSTANT_VALUE)) {
            continue;
        }
        index = field->payload.constant_index;
        address = field->location.address;
        if (index <= 0 || index >= clazz->constantCount) {
            continue;
        }
        switch (constants[0].tags[index]) {
        case JVM_CONSTANT_INTEGER:
            if (field->type.resolved == x1_classBoolean || field->type.resolved == x1_classByte) {
                *(u8 *)address = constants[index].byteValue;
                field->payload.constant_index = x1_classByte->elementSize;
            } else {
                JavaClass *shortType = x1_classShort;

                if (field->type.resolved == x1_classChar || field->type.resolved == shortType) {
                    *(u16 *)address = constants[index].halfValue;
                    field->payload.constant_index = shortType->elementSize;
                } else {
                    *(int *)address = constants[index].intValue;
                    field->payload.constant_index = x1_classInt->elementSize;
                }
            }
            break;
        case JVM_CONSTANT_FLOAT:
            *(float *)address = constants[index].floatValue;
            field->payload.constant_index = x1_classFloat->elementSize;
            break;
        case JVM_CONSTANT_LONG:
        case JVM_CONSTANT_DOUBLE:
            ((int *)address)[0] = constants[index].intValue;
            ((int *)address)[1] = constants[index + 1].intValue;
            field->payload.constant_index = x1_classLong->elementSize;
            break;
        case JVM_CONSTANT_STRING:
            constants[0].tags[index] = VM_CONSTANT_RESOLVED_STRING;
            constants[index].object = x1_Const2JavaString(constants[index].object);
            /* fall through: the slot now holds the String instance */
        case VM_CONSTANT_RESOLVED_STRING:
            *(zref *)address = zref_from_ptr(constants[index].object);
            field->payload.constant_index = 4;
            break;
        }
    }
}

/* Lays out the instance fields after the superclass's size, each aligned to its rounded size. */
static void resolveInstanceField(JavaClass *classEntry) {
    int instanceSize = classEntry->instanceSize;
    int remaining = classEntry->fieldCount - classEntry->staticFieldCount;
    SceneField *field = classEntry->fields + classEntry->staticFieldCount;

    if (instanceSize == 0) {
        instanceSize = 4;
    }
    while (--remaining >= 0) {
        int alignedSize = (field->payload.size + 3U) / 4U * 4U;

        instanceSize = ((instanceSize + alignedSize - 1) / alignedSize) * alignedSize;
        field->location.offset = instanceSize;
        instanceSize += alignedSize;
        field++;
    }
    classEntry->instanceSize = instanceSize;
}

/* Replaces each string constant of the pool with a java.lang.String instance and retags it as resolved. */
static int resolveConstants(JavaClass *classEntry) {
    int index = 0;
    int constantCount = classEntry->constantCount;
    ConstantPoolEntry *constantPool = classEntry->constants;

    if (constantCount != 0) {
        u8 stringConstantTag = JVM_CONSTANT_STRING;
        u8 resolvedStringTag = VM_CONSTANT_RESOLVED_STRING;
        ConstantPoolEntry *constant = constantPool;

        do {
            u8 *tags = constantPool[0].tags;
            u8 *tag = &tags[index];

            index++;
            if (*tag == stringConstantTag) {
                *tag = resolvedStringTag;
                constant->object = x1_Const2JavaString(constant->object);
                constantCount = classEntry->constantCount;
            }
            constant++;
        } while (index < constantCount);
    }
    return 1;
}

/* Returns the array class whose element type is named by name, a descriptor without its leading '['. */
JavaClass *x1_loadArray(SceneString *name, void *classLoader) {
    JavaClass *elementClass = x1_getClassFromSignature(name->bytes + 1, classLoader);

    if (elementClass != 0) {
        return x1_lookupArray(elementClass);
    }
    return 0;
}

/* Returns the class for classKey, loading it through the class cache when needed, or 0 when it cannot be found. */
JavaClass *x1_loadClass(SceneString *classKey, void *classLoader) {
    ClassCacheEntry *entry;
    JavaClass *resolved;
    JavaClass *result;

    /* A class constant without a name. The original read the name's hash through null. */
    if (classKey == 0) {
        return 0;
    }
    entry = x1_lookupClassEntry(classKey, classLoader);
    resolved = entry->resolvedClass;
    if (resolved == 0) {
        if (classLoader == 0) {
            resolved = x1_findClass(entry);
        }
        if (resolved != 0) {
            entry->resolvedClass = resolved;
        }
    }
    if (resolved == 0) {
        result = 0;
    } else {
        result = (x1_processClass(resolved, CLASS_STATE_INITIALIZED) == 0) ? 0 : resolved;
    }
    return result;
}

/*
 * Loads the class named name into *class_slot and initializes it. The slot is set to 0 when the class is not found.
 * A class that is in the class cache already is initialized but not stored into the slot, as in the original.
 */
void x1_loadStaticClass(void *class_slot, const char *name) {
    JavaClass **slot = class_slot;
    ClassCacheEntry *entry = x1_lookupClassEntry(x1_loadConstString(name, -1), 0);

    if (entry->resolvedClass == 0) {
        JavaClass *resolved = x1_findClass(entry);

        if (resolved == 0) {
            *slot = 0;
            return;
        }
        entry->resolvedClass = resolved;
        *slot = resolved;
    }
    x1_processClass(entry->resolvedClass, CLASS_STATE_INITIALIZED);
}

/*
 * Unlinks the leading cache entries of each bucket that were made after a heap mark.
 * heapBoundary is the payload of the last heap block that stays, or 0 when none stays. The
 * original compared addresses, the port compares positions in allocation order.
 */
void x1_reloadClassEntry(void *heapBoundary) {
    ClassCacheEntry **bucket = x1_classEntryPool;
    int bucketsRemaining = VM_HASH_LAST_BUCKET;
    size_t boundary = heapBoundary != 0 ? x1_xheap_position(heapBoundary) : 0;

    if (bucket == 0) {
        return;
    }
    if (heapBoundary == 0 || x1_xheap_position(bucket) > boundary) {
        /* The table itself lies above the mark. */
        x1_classEntryPool = 0;
        return;
    }

    do {
        ClassCacheEntry *entry = *bucket;

        if (entry != 0) {
            ClassCacheEntry *current = entry;

            if (x1_xheap_position(current) > boundary) {
                do {
                    current = current->next;
                } while (current != 0 && x1_xheap_position(current) > boundary);
            }
            *bucket = current;
        }
        bucket++;
        bucketsRemaining--;
    } while (bucketsRemaining >= 0);
}

/* Returns the cache entry for name and classLoader, creating the lookup table and the entry when missing. */
ClassCacheEntry *x1_lookupClassEntry(SceneString *name, void *classLoader) {
    ClassCacheEntry **pool = x1_classEntryPool;
    ClassCacheEntry **slot;
    ClassCacheEntry *entry;
    unsigned int bucket;

    if (pool == 0) {
        int remaining = VM_HASH_LAST_BUCKET;

        pool = x1_xmalloc(VM_HASH_BUCKETS * sizeof(ClassCacheEntry *), VM_HEAP_LOOKUP_TABLE);
        x1_classEntryPool = pool;
        slot = pool + VM_HASH_LAST_BUCKET;
        do {
            remaining--;
            *slot = 0;
            slot--;
        } while (remaining >= 0);
    }
    bucket = name->hash & VM_HASH_MASK;
    entry = pool[bucket];
    while (entry != 0 && (name != entry->name || classLoader != entry->classLoader)) {
        entry = entry->next;
    }
    if (entry != 0) {
        return entry;
    }
    entry = x1_xmalloc(sizeof(ClassCacheEntry), VM_HEAP_LOOKUP_TABLE);
    entry->name = name;
    entry->classLoader = classLoader;
    entry->next = x1_classEntryPool[bucket];
    entry->resolvedClass = 0;
    x1_classEntryPool[bucket] = entry;
    return entry;
}

/* Returns the array class for elementType, creating and caching it on first use. */
JavaClass *x1_lookupArray(JavaClass *elementType) {
    extern const char x1_primitiveArrayDescriptorFormat[];
    extern const char x1_nestedArrayDescriptorFormat[];
    extern const char x1_objectArrayDescriptorFormat[];
    char name[1024];
    ClassCacheEntry *entry;
    SceneString *key;

    if (elementType == 0 || (!(elementType->flags & VM_CLASS_FLAG_PRIMITIVE) && elementType->name == 0)) {
        return 0;
    }
    if (elementType->flags & VM_CLASS_FLAG_PRIMITIVE) {
        sprintf(name, x1_primitiveArrayDescriptorFormat, elementType->typeCode);
    } else {
        const char *typeName = elementType->name->bytes;

        if (typeName[0] == '[') {
            sprintf(name, x1_nestedArrayDescriptorFormat, typeName);
        } else {
            sprintf(name, x1_objectArrayDescriptorFormat, typeName);
        }
    }
    key = x1_loadConstString2(name, -1);
    entry = x1_lookupClassEntry(key, elementType->classLoader);
    if (entry->resolvedClass == 0) {
        JavaClass *clazz = x1_newClass();
        void *classLoader = elementType->classLoader;
        JavaClass *parentClass = x1_classObject;

        clazz->accessFlags = JVM_ACC_PUBLIC | JVM_ACC_FINAL | JVM_ACC_ABSTRACT;
        entry->resolvedClass = clazz;
        clazz->name = key;
        clazz->classLoader = classLoader;
        clazz->state = 1;
        clazz->superClass = parentClass;
        buildDispatchMethodTable(clazz);
        clazz->elementClass = elementType;
    }
    return entry->resolvedClass;
}

/* Reads one type from *cursor, advances past it and returns its class. */
void *x1_classFromSig(const char **x1_cursor, void *classLoader) {
    const char *x1_start;
    const char *end;

    switch (*(*x1_cursor)++) {
    case 'V': return x1_classVoid;
    case 'Z': return x1_classBoolean;
    case 'B': return x1_classByte;
    case 'C': return x1_classChar;
    case 'S': return x1_classShort;
    case 'I': return x1_classInt;
    case 'J': return x1_classLong;
    case 'F': return x1_classFloat;
    case 'D': return x1_classDouble;
    case '[': return x1_lookupArray(x1_classFromSig(x1_cursor, classLoader));
    case 'L':
        x1_start = *x1_cursor;
        end = x1_start;
        while (*end != 0 && *end != ';') {
            end++;
        }
        *x1_cursor = end;
        if (*end != 0) {
            *x1_cursor = end + 1;
        }
        return x1_loadClass(x1_loadConstString(x1_start, end - x1_start), classLoader);
    }
    return 0;
}

JavaClass *x1_getClassFromSignature(const char *signature, void *classLoader) {
    const char *x1_cursor = signature;

    return x1_classFromSig(&x1_cursor, classLoader);
}

/* Lays out the static fields in one allocated block and copies each field's initial value into it. */
static void allocStaticField(JavaClass *classEntry) {
    int remaining = classEntry->staticFieldCount;

    if (remaining != 0) {
        SceneField *field = classEntry->fields;
        int storageOffset = 0;

        while (--remaining >= 0) {
            int alignedSize = (field->payload.size + 3U) / 4U * 4U;

            storageOffset += alignedSize;
            field->payload.size = ((storageOffset - 1) / alignedSize) * alignedSize;
            field++;
        }
        {
            unsigned char *storage = x1_xmalloc(storageOffset, VM_HEAP_FIELDS);

            field = classEntry->fields;
            remaining = classEntry->staticFieldCount;
            while (--remaining >= 0) {
                int initialValue = field->location.initial_value;

                storageOffset = field->payload.size;
                field->payload.value = initialValue;
                field->location.address = storage + storageOffset;
                field++;
            }
        }
    }
}

/* Computes the parameter size, return type and return size of a method descriptor. */
void x1_methodDescripter(u8 *descriptor, s16 *paramSize, s16 *returnSize, s8 *returnType) {
    u8 *x1_cursor = descriptor;

    *paramSize = sizeofDescripter(&x1_cursor);
    *returnType = (s8)*x1_cursor;
    *returnSize = sizeofDescripter(&x1_cursor);
}

/* Sums the slot sizes of consecutive types from cursor, stopping at ')' or the end of the descriptor. */
static int sizeofDescripter(u8 **x1_cursor) {
    int size = 0;
    int typeSize;

    while (1) {
        typeSize = sizeofDescripterType(x1_cursor);
        if (typeSize < 0) {
            return size;
        }
        size += typeSize;
    }
}

/*
 * Array assignability: strips matching array dimensions, then compares the
 * element types. The recursive instanceOf call handles object element types.
 */
static inline u8 arrayInstanceOf(JavaClass *source, JavaClass *target) {
    while (source->name->bytes[0] == '[' && target->name->bytes[0] == '[') {
        source = source->elementClass;
        target = target->elementClass;
    }
    if (source->name->bytes[0] == '[') {
        return 0;
    }
    if (source->flags & VM_CLASS_FLAG_PRIMITIVE) {
        return source == target;
    }
    if (target->name->bytes[0] == '[') {
        return source == x1_classObject;
    }
    if (target->flags & VM_CLASS_FLAG_PRIMITIVE) {
        return 0;
    }
    return x1_instanceOf(source, target);
}

static inline int implementsInterface(JavaClass *from, JavaClass *to) {
    int i;
    int interfaceCount = from->interfaceCount;

    /* interfaceCount also counts the interfaces of the super class and of the interfaces, but
       the table holds the declared ones only. The original read past the table. */
    if (interfaceCount > from->declaredInterfaceCount) {
        interfaceCount = from->declaredInterfaceCount;
    }
    for (i = 0; i < interfaceCount; i++) {
        if (from->interfaces[i] == to) {
            return 1;
        }
    }
    return 0;
}

static inline int inheritsFrom(JavaClass *from, JavaClass *to) {
    JavaClass *superClass;

    for (superClass = from->superClass; superClass != 0; superClass = superClass->superClass) {
        if (superClass == to) {
            return 1;
        }
    }
    return 0;
}

/* Returns 1 when an instance of from can be used as to: same class, array assignable, interface or superclass. */
int x1_instanceOf(JavaClass *from, JavaClass *to) {
    if (from == to) {
        return 1;
    }
    if (to->name->bytes[0] == '[') {
        return arrayInstanceOf(from, to);
    }
    if (to->accessFlags & JVM_ACC_INTERFACE) {
        return implementsInterface(from, to);
    }
    return inheritsFrom(from, to);
}

/*
 * Returns the slot size of the type at *cursor: 0 for '(' and void, 2 for J and D,
 * 1 for other types, or -1 at the end of the descriptor. Advances past the type.
 */
static int sizeofDescripterType(u8 **x1_cursor) {
    u8 *descriptorByte = *x1_cursor;
    int size;

    switch ((char)*descriptorByte) {
    case '(':
    case 'V': size = 0; break;
    case '[':
        size = 1;
        if ((char)*descriptorByte == '[') {
            do {
                descriptorByte++;
            } while ((char)*descriptorByte == '[');
        }
        if ((char)*descriptorByte == 'L') {
            do {
                descriptorByte++;
            } while ((char)*descriptorByte != ';' && *descriptorByte != 0);
        }
        break;
    case 'L':
        size = 1;
        while ((char)*descriptorByte != ';' && *descriptorByte != 0) {
            descriptorByte++;
        }
        break;
    case 'D':
    case 'J': size = 2; break;
    case 'B':
    case 'C':
    case 'F':
    case 'I':
    case 'S':
    case 'Z': size = 1; break;
    case 0:
    default: size = -1; break;
    }
    /* A descriptor that ends inside a class name ends the scan. The original ran on. */
    if (*descriptorByte == 0) {
        *x1_cursor = descriptorByte;
        return size < 0 ? size : -1;
    }
    *x1_cursor = descriptorByte + 1;
    return size;
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
const char x1_primitiveArrayDescriptorFormat[8] = "[%c";

const char x1_nestedArrayDescriptorFormat[8] = "[%s";

const char x1_objectArrayDescriptorFormat[8] = "[L%s;";
