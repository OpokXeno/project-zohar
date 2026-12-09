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
void x1_JTHREAD_init(void);
void x1_JTHREAD_waitFor(JThread *thread);
void x1_JTHREAD_info(void);

/*
 * Stops a script thread for good after a guard of the port caught a defect in what the
 * thread was doing, with a report. The thread is left the way the interpreter's own guards
 * leave it (JTHREAD_FLAG_FAULTED of main/init_vm.h): JTHREAD_cntl passes it over and every
 * other thread goes on. JNI_initThread makes it usable again.
 */
void x1_JTHREAD_fault(JThread *thread, const char *format, ...) __attribute__((format(__printf__, 2, 3)));

/* The number of threads in the list, and how many of them a guard has stopped. */
int x1_JTHREAD_count(int *faulted);

#endif /* INCLUDE_MAIN_JTHREAD_H */
