/*
 * TU-local declarations of main/tu090 (src/main/xgl_task.c).

 */

#ifndef SRC_MAIN_XGL_TASK_H
#define SRC_MAIN_XGL_TASK_H

#include "shared.h"
#include "main/xgl_task.h"

XglTaskPrefix *x1_xglTaskEntryPrev(XglTaskScheduler *scheduler, int (*callback)(XglTaskPrefix *task),
                                XglTaskPrefix *entry);

XglTaskPrefix *x1_xglTaskEntryNext(XglTaskScheduler *scheduler, int (*callback)(XglTaskPrefix *task),
                                XglTaskPrefix *entry);

extern void *x1_xglTaskInitial(void *manager, int capacity, int flags);

#endif /* SRC_MAIN_XGL_TASK_H */
