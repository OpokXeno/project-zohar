#ifndef INCLUDE_MAIN_INIT_VM_H
#define INCLUDE_MAIN_INIT_VM_H

#include "shared.h"
#include "main/find_native_method.h"
#include "main/jni.h"

extern JavaClass *x1_classClass;
extern JavaClass *x1_classObject;
extern JavaClass *x1_classString;

/* Functions and data used by other translation units. */
extern SceneString *x1_TYPE_Void;
extern JavaClass *x1_classBoolean;
extern JavaClass *x1_classChar;
extern JavaClass *x1_classShort;
extern JavaClass *x1_classInt;
extern JavaClass *x1_classLong;
extern JavaClass *x1_classFloat;
extern JavaClass *x1_classDouble;
extern SceneString *x1_NAME_Constructor;
extern SceneString *x1_NAME_Init;
extern void *x1_initVMThread;
extern SceneString *x1_ATTR_Code;
extern SceneString *x1_ATTR_Exceptions;
extern SceneString *x1_ATTR_LineNumberTable;
extern SceneString *x1_ATTR_ConstantValue;
extern void (*x1_jthreadResetFunc)(void);
/* Never dereferenced here: initVM only clears the list head. */
extern void *x1_jthreadTop;
/* The whole 8-byte record (config/symbols/main.txt), cleared a halfword at
 * a time; no instruction in initVM reads any of it back. */
#define XTK_PEER_GROUP_COUNT 4
extern unsigned short x1_XTK_peerGroup[XTK_PEER_GROUP_COUNT];

#endif /* INCLUDE_MAIN_INIT_VM_H */
