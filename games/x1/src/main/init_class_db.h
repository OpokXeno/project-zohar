/*
 * Declarations local to src/main/init_class_db.c.
 */

#ifndef SRC_MAIN_INIT_CLASS_DB_H
#define SRC_MAIN_INIT_CLASS_DB_H

#include "shared.h"
#include "main/data_buffer.h"
#include "main/init_class_db.h"

void x1_setupClass(JavaClass *class_info, u32 this_class_index, u32 super_class_index, u32 access_flags,
                   void *class_loader);

void x1_addCode(DataBuffer *buffer, JavaClass *class_info, JavaMethod *method, u32 attribute_length);

/*
 * readConstantPool, readInterfaces, readFields, readMethods and readAttributes have local
 * binding in the original symbol table. Each keeps its DataBuffer cursor and the class record
 * being built. readAttributes receives a field or method record from readFields/readMethods,
 * and readClass passes a null target for class-level attributes.
 */
static void readConstantPool(DataBuffer *buffer, JavaClass *class_info);

static void readInterfaces(DataBuffer *buffer, JavaClass *class_info);
static void readFields(DataBuffer *buffer, JavaClass *class_info);
static void readMethods(DataBuffer *buffer, JavaClass *class_info);

static void readAttributes(DataBuffer *buffer, JavaClass *class_info, void *attribute_target);

JavaClass *x1_readClass(DataBuffer *buffer, JavaClass *class_info, void *class_loader);

#endif /* SRC_MAIN_INIT_CLASS_DB_H */
