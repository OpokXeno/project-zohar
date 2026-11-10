#ifndef INCLUDE_MAIN_JTHREAD_H
#define INCLUDE_MAIN_JTHREAD_H

#include "main/jni.h"

/* The actual JNI thread owns object+0x10, method+0x18 and flags+0x24.
 * This owner uses that same record through its historical handle name. */
typedef JThread JThreadHandle;

void x1_JTHREAD_defaultUnit(JThreadHandle *thread);

/* Functions and data used by other translation units. */
JThread *x1_JTHREAD_get(SceneObject object);
void x1_JTHREAD_defaultChr(JThreadHandle *thread);
void x1_JTHREAD_cntl(void);
void x1_JTHREAD_default(JThreadHandle *thread);
void x1_JTHREAD_defaultScene(JThreadHandle *thread);
void x1_JTHREAD_defaultStage(JThreadHandle *thread);

#endif /* INCLUDE_MAIN_JTHREAD_H */
