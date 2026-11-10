#ifndef INCLUDE_MAIN_SCRIPT_H
#define INCLUDE_MAIN_SCRIPT_H

#include "main/jni.h"

/*
 * Queue a funcObserver task that invokes the no-argument script method
 * `method_name` ("()V") on the current Stage object, then run it once.
 * Every caller ignores $v0, so the entry point returns nothing.
 */
extern void x1_CallMethod(const char *method_name);

/*
 * Queue a funcObserver task that invokes the one-int-argument script method
 * `method_name` ("(I)V") on the current Stage object, then run it once.
 * Every caller ignores $v0, so the entry point returns nothing.
 */
extern void x1_CallMethod_I(const char *method_name, int arg1);

int x1_SCRIPT_getCfTime(void);
void x1_SCRIPT_execTalkto(void *x1_actor);
int x1_SCRIPT_load2(const char *path);

/* Functions and data used by other translation units. */
ScriptDbEntry *x1_SCRIPT_exec(void);
void x1_XTK_setWindowOwner(void *owner);
void *x1_XTK_getWindowOwner(void);
void x1_SCRIPT_fade(int time);
void x1_SCRIPT_load_DBG(const char *path);

#endif /* INCLUDE_MAIN_SCRIPT_H */
