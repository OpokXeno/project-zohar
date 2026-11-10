#ifndef SRC_MAIN_STAGE_1_H
#define SRC_MAIN_STAGE_1_H

#include "shared.h"
#include "main/jni.h"
#include "main/find_native_method.h"
#include "main/init_vm.h"
#include "main/stage_1.h"
#include "main/string_utf_get_hash.h"

#include "jni.h"

/* The event cameras of src/main/tcamera.c: an array of CameraWork records. */
extern unsigned char x1_tcamera[];
extern const char x1_cameraClassName[];
extern const char x1_cameraInstanceName[];
extern const char x1_initMethodName[];
extern const char x1_initMethodSignature[];

#endif
