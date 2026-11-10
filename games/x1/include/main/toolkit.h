#ifndef INCLUDE_MAIN_TOOLKIT_H
#define INCLUDE_MAIN_TOOLKIT_H

#include "main/find_native_method.h"
#include "main/init_vm.h"
#include "main/jni.h"
#include "main/string_utf_get_hash.h"
#include "x1_script_mem.h"

/* Declared as main/get_method_signature_class.h does. */
extern JavaField *x1_lookupClassField(void *class_object, void *name, int flags);

/*
 * The fields of a script object, as the natives reach them: the field is looked up by name
 * in a library class (xeno/Chr, xeno/Unit ...), and its offset is that of the field in every
 * object of the class and of its subclasses. A field is one 4-byte cell that holds an int, a
 * float or a reference.
 *
 * The original used the result of the lookup without a test. A class without the field is
 * reported here, and the access goes to a spare cell.
 */
static inline VMSlot *x1_XTK_field(SceneObject object, JavaClass *clazz, const char *name) {
    static VMSlot spare;
    JavaField *field = x1_lookupClassField(clazz, x1_loadConstString(name, -1), 0);

    if (field == 0 || object == 0) {
        x1_script_fault("field %s of a script object cannot be reached", name);
        spare.i = 0;
        return &spare;
    }
    return (VMSlot *)((char *)object + field->offset);
}

/*
 * The engine record that a "peer" field or an argument slot refers to. The reference is the
 * record's own when the record lies in the game's range and a peer handle when it does not
 * (x1_script_mem.h). Null for a null reference.
 */
static inline void *x1_XTK_peer(SceneObject object, JavaClass *clazz, const char *name) {
    return x1_script_peer(x1_slotRef(x1_XTK_field(object, clazz, name)));
}

static inline void x1_XTK_setPeer(SceneObject object, JavaClass *clazz, const char *name, void *record) {
    x1_slotSetRef(x1_XTK_field(object, clazz, name), x1_script_peer_ref(record));
}

/* The script object in an argument slot, as its address. Null for a null reference, and null
 * after a report for a reference that names no object. */
static inline SceneObject x1_XTK_argObject(const VMSlot *slot) {
    return x1_JNI_objectFromRef(x1_slotRef(slot), sizeof(ObjectHeader));
}

/* Functions and data used by other translation units. */
extern void *x1_getPeer_Chr(SceneObject java_character);

#endif /* INCLUDE_MAIN_TOOLKIT_H */
