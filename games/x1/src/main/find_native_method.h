/*
 * Declarations shared by the class loader's files (src/main/find_native_method.c and
 * src/main/init_class_db.c).
 */

#ifndef SRC_MAIN_FIND_NATIVE_METHOD_H
#define SRC_MAIN_FIND_NATIVE_METHOD_H

#include "shared.h"
#include "main/find_native_method.h"

/* One entry of the class cache: a class name and loader, and the class once it is found. */
typedef struct ClassCacheEntry {
    SceneString *name;
    void *classLoader;
    JavaClass *resolvedClass;
    struct ClassCacheEntry *next;
} ClassCacheEntry;

extern ClassCacheEntry **x1_classEntryPool;

/*
 * The loader's entry points that have no declaration in a shared header, because files that
 * are not ported yet declare them with types of their own.
 */
void *x1_newArray(JavaClass *elementType, int length);
JavaClass *x1_loadClass(SceneString *name, void *classLoader);
JavaClass *x1_loadArray(SceneString *name, void *classLoader);
JavaClass *x1_lookupArray(JavaClass *elementType);
JavaClass *x1_getClassFromSignature(const char *signature, void *classLoader);
int x1_processClass(JavaClass *clazz, int targetState);
/* A java.lang.String instance for an interned name. */
void *x1_Const2JavaString(ConstString *constant);

JavaClass *x1_findClass(ClassCacheEntry *entry);
ClassCacheEntry *x1_lookupClassEntry(SceneString *name, void *classLoader);
void *x1_classFromSig(const char **x1_cursor, void *classLoader);

#endif /* SRC_MAIN_FIND_NATIVE_METHOD_H */
