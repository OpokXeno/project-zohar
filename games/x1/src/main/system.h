#ifndef SRC_MAIN_SYSTEM_H
#define SRC_MAIN_SYSTEM_H

#include "shared.h"
#include "main/find_native_method.h"
#include "main/init_vm.h"
#include "main/jni.h"
#include "main/jthread.h"
#include "main/scene_1.h"
#include "main/twsys_init.h"
#include "x1_script_mem.h"

extern const char x1_systemFloatFormat[];

extern int x1_JNI_getRegister(int register_index);
extern void x1_SCRIPT_methodClearSet(void);

#endif
