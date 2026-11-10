#include "common.h"
#include "get_method_signature_class.h"
#include "main/get_method_signature_class.h"

/*
 * True when the member reference at `index` names its class, its name-and-type entry and the
 * two entries of that inside the pool. The original followed the indices unchecked.
 */
static int memberRefInPool(JavaClass *owner, int index) {
    ConstantPoolEntry *entries = owner->constants;
    unsigned int count = owner->constantCount;
    unsigned int name_and_type = entries[index].memberRef.nameAndTypeIndex;

    return entries[index].memberRef.classIndex < count && name_and_type < count &&
           entries[name_and_type].nameAndType.nameIndex < count && entries[name_and_type].nameAndType.typeIndex < count;
}

/*
 * Resolves the method reference at constant-pool `index` of `owner`, searching its
 * class and then the superclasses.  Returns 0 when the entry is not a method
 * reference or cannot be resolved.
 */
JavaMethod *x1_getMethodSignatureClass(int index, JavaClass *owner) {
    ConstantPoolEntry *constant_pool;
    ConstantPoolEntry *entries;
    JavaClass *class_obj;
    SceneString *name;
    SceneString *type;
    JavaMethod *method;

    constant_pool = owner->constants;
    /* The original trusted the index of the bytecode. */
    if (constant_pool == 0 || index <= 0 || index >= owner->constantCount) {
        return 0;
    }
    if ((unsigned int)(constant_pool[0].tags[index] - JVM_CONSTANT_METHODREF) >= 2) {
        return 0;
    }
    if (!memberRefInPool(owner, index)) {
        return 0;
    }

    entries = constant_pool;
    name = entries[entries[entries[index].memberRef.nameAndTypeIndex].nameAndType.nameIndex].object;
    type = entries[entries[entries[index].memberRef.nameAndTypeIndex].nameAndType.typeIndex].object;
    class_obj = x1_getClass(entries[index].memberRef.classIndex, owner);
    if (class_obj == 0) {
        return 0;
    }

    method = 0;
    while (class_obj != 0) {
        method = x1_findMethodLocal(class_obj, name, type);
        if (method != 0) {
            break;
        }
        class_obj = class_obj->superClass;
    }
    return method;
}

/* Resolves the field reference at `index` of `owner` into `ref`. Returns 1 on success, 0 otherwise. */
int x1_getField(int index, JavaClass *owner, int is_static, VMResolvedFieldRef *ref) {
    ConstantPoolEntry *constant_pool;
    ConstantPoolEntry *entries;
    JavaClass *class_obj;
    SceneString *name;
    JavaField *field;

    constant_pool = owner->constants;
    entries = constant_pool;
    is_static &= 0xff;
    if (constant_pool == 0 || index <= 0 || index >= owner->constantCount) {
        return 0;
    }
    if (constant_pool[0].tags[index] != JVM_CONSTANT_FIELDREF) {
        return 0;
    }
    if (!memberRefInPool(owner, index)) {
        return 0;
    }

    class_obj = x1_getClass(entries[index].memberRef.classIndex, owner);
    if (class_obj == 0) {
        return 0;
    }

    name = entries[entries[entries[index].memberRef.nameAndTypeIndex].nameAndType.nameIndex].object;
    field = x1_lookupClassField(class_obj, name, is_static);
    if (field == 0) {
        return 0;
    }

    ref->class_obj = class_obj;
    ref->field = (SceneField *)field;
    return 1;
}

/*
 * Returns the class named by the class constant at `index` of `owner`, loading it
 * on first use and caching it in the constant pool.  Returns 0 on failure.
 */
JavaClass *x1_getClass(int index, JavaClass *owner) {
    ConstantPoolEntry *constant_pool;
    ConstantPoolEntry *entries;
    SceneString *class_name;
    JavaClass *class_obj;
    unsigned char tag;

    constant_pool = owner->constants;
    entries = constant_pool;
    if (constant_pool == 0 || index <= 0 || index >= owner->constantCount) {
        return 0;
    }
    tag = constant_pool[0].tags[index];
    if (tag == VM_CONSTANT_RESOLVED_CLASS) {
        return entries[index].object;
    }
    if (tag != JVM_CONSTANT_CLASS) {
        return 0;
    }

    class_name = entries[index].object;
    if (class_name == 0) {
        return 0;
    }
    if (class_name->bytes[0] == '[') {
        class_obj = x1_loadArray(class_name, owner->classLoader);
    } else {
        class_obj = x1_loadClass(entries[index].object, owner->classLoader);
    }
    if (class_obj == 0) {
        return 0;
    }

    entries[index].object = class_obj;
    constant_pool[0].tags[index] = VM_CONSTANT_RESOLVED_CLASS;
    return class_obj;
}

/* Returns the field named `name` of the class. A nonzero `flags` (low byte) searches the static fields. */
JavaField *x1_lookupClassField(void *class_object, void *name, int flags) {
    JavaClass *class_link;
    SceneField *field;
    SceneString *field_name;
    int remaining;

    class_link = class_object;
    field_name = name;
    flags &= 0xff;
    if (class_link == 0 || class_link->fields == 0) {
        return 0;
    }
    if (flags != 0) {
        remaining = class_link->staticFieldCount;
        field = class_link->fields;
    } else {
        unsigned short static_count = class_link->staticFieldCount;
        unsigned short field_count = class_link->fieldCount;
        field = &class_link->fields[static_count];
        remaining = field_count - static_count;
    }

    remaining--;
    while (remaining >= 0) {
        if (field->name == field_name) {
            return (JavaField *)field;
        }
        field++;
        remaining--;
    }
    return 0;
}

/* Returns the method of `class_obj` itself with the given name and descriptor, or 0 when it has none. */
JavaMethod *x1_findMethodLocal(JavaClass *class_obj, SceneString *name, SceneString *type) {
    JavaMethod *method_entry;
    int remaining;

    if (class_obj == 0) {
        return 0;
    }
    method_entry = class_obj->methods;
    remaining = class_obj->methodCount;
    remaining--;
    while (remaining >= 0) {
        if (method_entry->name == name && method_entry->descriptor == type) {
            return method_entry;
        }
        method_entry++;
        remaining--;
    }

    return 0;
}

/*
 * Searches class_obj and each superclass in turn (JavaClass.superClass,
 * +0x10) for a local method matching name/type, returning the first hit
 * from findMethodLocal or 0 once the superclass chain is exhausted.
 */
JavaMethod *x1_findMethod(JavaClass *class_obj, SceneString *name, SceneString *type) {
    JavaMethod *method;

    if (class_obj != 0) {
        do {
            method = x1_findMethodLocal(class_obj, name, type);
            if (method != 0) {
                return method;
            }
            class_obj = class_obj->superClass;
        } while (class_obj != 0);
    }

    return 0;
}
