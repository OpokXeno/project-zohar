#ifndef INCLUDE_MAIN_GET_METHOD_SIGNATURE_CLASS_H
#define INCLUDE_MAIN_GET_METHOD_SIGNATURE_CLASS_H

#include "shared.h"

/* What getField resolves a field reference to: the class that declares the field and the field. */
typedef struct VMResolvedFieldRef {
    JavaClass *class_obj;
    SceneField *field;
    unsigned char unmodeled_08[8];
} VMResolvedFieldRef;

/* Functions and data used by other translation units. */
extern JavaField *x1_lookupClassField(void *class_object, void *name, int flags);
JavaMethod *x1_findMethod(JavaClass *class_obj, SceneString *name, SceneString *type);
JavaClass *x1_getClass(int index, JavaClass *owner);
extern JavaMethod *x1_findMethodLocal(JavaClass *class_obj, SceneString *name, SceneString *type);
int x1_getField(int index, JavaClass *owner, int is_static, VMResolvedFieldRef *ref);
JavaMethod *x1_getMethodSignatureClass(int index, JavaClass *owner);

#endif /* INCLUDE_MAIN_GET_METHOD_SIGNATURE_CLASS_H */
