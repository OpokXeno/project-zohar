#ifndef SRC_MAIN_INIT_VM_H
#define SRC_MAIN_INIT_VM_H

#include "shared.h"
#include "main/find_native_method.h"
#include "main/init_class_db.h"
#include "main/init_vm.h"
#include "main/string_utf_get_hash.h"
#include "main/xheap.h"

/*
 * Primitive classes are JavaClass records that newClass allocates. initWrapperClass sets the
 * name, the flag VM_CLASS_FLAG_PRIMITIVE, the descriptor character (typeCode) and the byte
 * size (elementSize). initPrimitiveTypes calls it once per primitive type: 'Z'/1 boolean,
 * 'B'/1 byte, 'C'/2 char, 'S'/2 short, 'I'/4 int, 'J'/8 long, 'F'/4 float, 'D'/8 double.
 */

extern JavaClass *x1_classStringBuffer;
extern SceneString *x1_TYPE_Chr_talk;
extern SceneString *x1_TYPE_Stage_entered;
extern SceneString *x1_ATTR_SourceFile;
extern SceneString *x1_ATTR_InnerClasses;
extern SceneString *x1_ATTR_LocalVariableTable;

extern const char x1_clinitName[];                 /* "<clinit>" */
extern const char x1_sourceFileAttrName[];         /* "SourceFile" */
extern const char x1_innerClassesAttrName[];       /* "InnerClasses" */
extern const char x1_exceptionsAttrName[];         /* "Exceotions" */
extern const char x1_lineNumberTableAttrName[];    /* "LineNumberTable" */
extern const char x1_constantValueAttrName[];      /* "ConstantValue" */
extern const char x1_localVariableTableAttrName[]; /* "LocalVariableTable" */
extern const char x1_initVmConstructorName[];      /* "<init>" */
extern const char x1_voidMethodDescriptor[];       /* "()V" */
extern const char x1_intVoidMethodDescriptor[];    /* "(I)V" */
extern const char x1_codeAttrName[];               /* "Code" */
extern const char x1_objectClassName[];            /* "java/lang/Object" */
extern const char x1_stringBufferClassName[];      /* "java/lang/StringBuffer" */
extern const char x1_stringClassName[];            /* "java/lang/String" */

/*
 * JNI_createThread is defined in src/main/jni.c. This file only stores its result into
 * initVMThread, so the thread is an opaque pointer here.
 */
extern void *x1_JNI_createThread(int kind, int stack_words, int frame_words);

#endif /* SRC_MAIN_INIT_VM_H */
