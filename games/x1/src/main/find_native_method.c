#include "common.h"
#include "main/init_vm.h"
#include "main/scene_1.h"
#include "find_native_method.h"
#include "main/find_native_method.h"
#include "main/jni.h"
#include "main/string_utf_get_hash.h"

typedef struct ClassCacheEntry ClassCacheEntry;

/* One row of the default_native[] table: a native method's exported name
 * and the address of its native implementation. */
typedef struct NativeMethodEntry {
    const char *name;
    void *function;
} NativeMethodEntry;

/*
 * A string constant of a class file's constant pool, as this function reads
 * one: resolveConstants walks the pool's tag bytes, hands every entry tagged
 * 8 to this function and retags it 0x18 once the slot holds the instance
 * built here.
 */
typedef struct StringConstant {
    u8 unmodeled_00[6];
    u16 length;  /* +0x6: the constant's UTF-8 byte count */
    char *bytes; /* +0x8: interned UTF-8 character buffer */
} StringConstant;

/*
 * The value record a java.lang.String instance refers to.  Only the two
 * words written here are modeled: SCENE_start reads the length and text
 * buffer from +0x4 and +0x8 and passes them to loadConstString. The source
 * constant has the same interned UTF-8 layout as ConstString.
 */
typedef struct StringValue {
    u8 unmodeled_00[4];
    int length;  /* +0x4: the constant's length, widened to a word */
    char *bytes; /* +0x8: the constant's UTF-8 character buffer */
} StringValue;

/*
 * The java.lang.String instance itself: the object header newObject seeds,
 * then the value record at +0x4 SCENE_start reads.
 */
typedef struct StringInstance {
    ObjectHeader header;
    StringValue *value; /* +0x4 */
} StringInstance;

struct ClassCacheEntry {
    SceneString *name;
    void *classLoader;
    JavaClass *resolvedClass;
    struct ClassCacheEntry *next;
};

extern ClassCacheEntry **x1_classEntryPool;
extern NativeMethodEntry x1_default_native[];
extern JavaClass *x1_classByte;
extern JavaClass *x1_classVoid;
int strcmp(const char *, const char *);
JavaClass *x1_findClass(ClassCacheEntry *entry);
ClassCacheEntry *x1_lookupClassEntry(SceneString *name, void *classLoader);
int x1_processClass(JavaClass *clazz, int targetState);
void *x1_classFromSig(const char **x1_cursor, void *classLoader);
static int sizeofDescripter(u8 **x1_cursor);
char *strcpy(char *, const char *);
static struct JavaMethod *findSuperMethod(struct JavaMethod *method, JavaClass *classEntry);
static void buildDispatchMethodTable(JavaClass *clazz);
static void allocStaticField(JavaClass *classEntry);
static void resolveInstanceField(JavaClass *classEntry);
static void resolveStaticField(JavaClass *clazz);
static int resolveConstants(JavaClass *classEntry);
extern JavaClass *x1_getClass(JavaClass *classRef, JavaClass *owner);
extern JavaMethod *x1_findMethodLocal(JavaClass *clazz, SceneString *name, SceneString *type);
extern void x1_JNI_initThread(SceneVm *thread);
static int sizeofDescripterType(u8 **x1_cursor);
static JavaClass _dummyClass;

/*
 * Looks up name in the default_native[] table, which a NULL name terminates,
 * and returns the matching native implementation, or NULL if the table is
 * empty or no entry's name matches.
 */
void *x1_findNativeMethod(const char *name) {
    NativeMethodEntry *entry = x1_default_native;

    if (entry->name != 0) {
        do {
            if (strcmp(entry->name, name) == 0) {
                return entry->function;
            }
            entry++;
        } while (entry->name != 0);
    }
    return 0;
}

/*
 * Builds the JNI name Java_<class>_<method>_<descriptor> for method and looks it up
 * in default_native[]. When that fails and the descriptor has array arguments, it
 * retries with the array marks replaced by '_'. Sets method->native when found.
 */
void x1_resolveNativeMethod(JavaMethod *method) {
    char name[512];
    char *arrays[8];
    char *x1_cursor;
    int arrayCount;
    void *function;
    char letter;
    int i;

    arrayCount = 0;
    __builtin_strcpy(name, "Java_");
    x1_cursor = name + 5;
    strcpy(x1_cursor, method->owner->name->bytes);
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
    strcpy(x1_cursor, method->name->bytes);
    letter = *x1_cursor;
    while (letter != 0) {
        if (letter == '/' || letter == '(' || letter == ')' || letter == ';') {
            *x1_cursor = '_';
        }
        x1_cursor++;
        letter = *x1_cursor;
    }
    *x1_cursor++ = '_';
    strcpy(x1_cursor, method->descriptor->bytes);
    letter = *x1_cursor;
    if (letter != 0) {
        do {
            if (letter == '[') {
                arrays[arrayCount++] = x1_cursor;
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
    function = x1_findNativeMethod(name);
    if (function == 0 && arrayCount > 0) {
        for (i = 0; i < arrayCount; i++) {
            x1_cursor = arrays[i];
            *x1_cursor = '_';
        }
        function = x1_findNativeMethod(name);
    }
    if (function != 0) {
        method->native = function;
    }
}

/* Returns a java.lang.String instance that refers to the constant's length and UTF-8 buffer. */
StringInstance *x1_Const2JavaString(StringConstant *constant) {
    StringInstance *string;
    StringValue *value;
    int length;
    char *bytes;

    value = x1_xmalloc(sizeof(StringValue), VM_HEAP_OBJECT);
    length = constant->length;
    bytes = constant->bytes;
    value->length = length;
    value->bytes = bytes;
    string = x1_newObject(x1_classString);
    string->value = value;
    return string;
}

/* Allocates an instance of clazz's instance size and sets its class pointer. */
void *x1_newObject(JavaClass *clazz) {
    ObjectHeader *instance = x1_xmalloc(clazz->instanceSize, VM_HEAP_OBJECT);

    instance->classPointer = clazz->classPointer;
    return instance;
}

/* Allocates an empty JavaClass record. */
void *x1_newClass(void) {
    JavaClass *clazz;

    clazz = x1_xmalloc(sizeof(JavaClass), VM_HEAP_OBJECT);
    clazz->instanceSize = 0;
    clazz->staticFieldCount = 0;
    clazz->classPointer = (void *)*(int *)&x1_classClass->classPointer;
    return clazz;
}

/* Allocates an array of length elements: primitive elements use their size, references 4 bytes. */
void *x1_newArray(JavaClass *elementType, int length) {
    ArrayHeader *array;
    void *classPointer;

    if (elementType->flags & VM_CLASS_FLAG_PRIMITIVE) {
        array = x1_xmalloc(elementType->elementSize * length + sizeof(ArrayHeader), VM_HEAP_OBJECT);
    } else {
        array = x1_xmalloc(length * 4 + sizeof(ArrayHeader), VM_HEAP_OBJECT);
    }
    classPointer = x1_lookupArray(elementType)->classPointer;
    array->length = length;
    array->classPointer = classPointer;
    array->data = array + 1;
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
        if (clazz->superClass != 0) {
            clazz->superClass = x1_getClass(clazz->superClass, clazz);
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
            JavaClass *interface = x1_getClass(clazz->interfaces[i], clazz);

            clazz->interfaces[i] = interface;
            if (interface != 0) {
                interfaceCount += interface->interfaceCount;
            }
        }
        clazz->interfaceCount = interfaceCount;
        clazz->header.classPointer = x1_classClass->classPointer;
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
    table = x1_xmalloc(clazz->dispatchSize * 4 + 8, VM_HEAP_DISPATCH_TABLE);
    table->clazz = clazz;
    slots = table->methods;
    clazz->classPointer = table;
    if (clazz->superClass != 0) {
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

/* Stores the constant values of static fields into their storage; string constants are interned first. */
static void resolveStaticField(JavaClass *clazz) {
    SceneField *field;
    ConstantPoolEntry *address;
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
        switch (constants[0].tags[index]) {
        case JVM_CONSTANT_INTEGER:
            if (field->type.resolved == x1_classBoolean || field->type.resolved == x1_classByte) {
                address->byteValue = constants[index].byteValue;
                field->payload.constant_index = x1_classByte->elementSize;
            } else {
                JavaClass *shortType = x1_classShort;

                if (field->type.resolved == x1_classChar || field->type.resolved == shortType) {
                    address->halfValue = constants[index].halfValue;
                    field->payload.constant_index = shortType->elementSize;
                } else {
                    address->intValue = constants[index].intValue;
                    field->payload.constant_index = x1_classInt->elementSize;
                }
            }
            break;
        case JVM_CONSTANT_FLOAT:
            address->floatValue = constants[index].floatValue;
            field->payload.constant_index = x1_classFloat->elementSize;
            break;
        case JVM_CONSTANT_LONG:
        case JVM_CONSTANT_DOUBLE:
            address[0].intValue = constants[index].intValue;
            address[1].intValue = constants[index + 1].intValue;
            field->payload.constant_index = x1_classLong->elementSize;
            break;
        case JVM_CONSTANT_STRING:
            constants[0].tags[index] = VM_CONSTANT_RESOLVED_STRING;
            constants[index].object = x1_Const2JavaString(constants[index].object);
            /* fall through: the slot now holds the String instance */
        case VM_CONSTANT_RESOLVED_STRING:
            address->object = constants[index].object;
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
                StringInstance *string;

                *tag = resolvedStringTag;
                string = x1_Const2JavaString(constant->stringConstant);
                constant->stringObject = string;
                constantCount = classEntry->constantCount;
            }
            constant++;
        } while (index < constantCount);
    }
    return 1;
}

/* Returns the array class whose element type is named by name, a descriptor without its leading '['. */
JavaClass *x1_loadArray(SceneString *name, void *classLoader) {
    void *elementClass = x1_getClassFromSignature(name->bytes + 1, classLoader);

    if (elementClass != 0) {
        return x1_lookupArray(elementClass);
    }
    return 0;
}

/* Returns the class for classKey, loading it through the class cache when needed, or 0 when it cannot be found. */
JavaClass *x1_loadClass(SceneString *classKey, void *classLoader) {
    ClassCacheEntry *entry;
    void *resolved;
    JavaClass *result;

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

/* Loads the class named name into *class_slot and initializes it; the slot is set to 0 when the class is not found. */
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

/* Unlinks the leading cache entries of each bucket that lie at or above heapBoundary. */
void x1_reloadClassEntry(void *heapBoundary) {
    ClassCacheEntry **bucket = x1_classEntryPool;
    int bucketsRemaining = VM_HASH_LAST_BUCKET;

    do {
        ClassCacheEntry *entry = *bucket;

        if (entry != 0) {
            ClassCacheEntry *current = entry;

            if ((unsigned int)current >= (unsigned int)heapBoundary) {
                do {
                    current = current->next;
                } while (current != 0 && (unsigned int)current >= (unsigned int)heapBoundary);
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
            } while ((char)*descriptorByte != ';');
        }
        break;
    case 'L':
        size = 1;
        while ((char)*descriptorByte != ';') {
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
    *x1_cursor = descriptorByte + 1;
    return size;
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
const char x1_primitiveArrayDescriptorFormat[8] = "[%c";

const char x1_nestedArrayDescriptorFormat[8] = "[%s";

const char x1_objectArrayDescriptorFormat[8] = "[L%s;";
