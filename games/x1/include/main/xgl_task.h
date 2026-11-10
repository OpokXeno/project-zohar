#ifndef INCLUDE_MAIN_XGL_TASK_H
#define INCLUDE_MAIN_XGL_TASK_H

#include "shared.h"

XglTaskPrefix *x1_xglTaskEntryNext(XglTaskScheduler *scheduler, int (*callback)(XglTaskPrefix *task),
                                XglTaskPrefix *entry);

/*
 * Only replace the callback.  xglTaskExecute has already saved the successor
 * before invoking a callback, so self-marking normally takes effect when the
 * task is visited on the next execution pass.  A different task that has not
 * yet been visited can be removed later in the same pass.
 */
int x1_xglTaskWaitRemove(XglTaskPrefix *task);

/* Returns the address just past the caller-allocated task pool. */
void *x1_xglTaskInitial(void *manager, int capacity, int flags);

/*
 * next_to_visit is the cursor the scheduler advances during callbacks, rather
 * than the task whose callback is currently running.
 */
void x1_xglTaskExecute(XglTaskScheduler *scheduler);

/* Functions and data used by other translation units. */
int x1_xglTaskRemove(XglTaskPrefix *task);

#endif /* INCLUDE_MAIN_XGL_TASK_H */
