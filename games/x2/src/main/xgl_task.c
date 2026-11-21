#include "common.h"
#include "shared.h"
#include "main/xgl_task.h"

/*
 * manager is a caller-allocated block: an XglTaskScheduler header followed
 * immediately by a capacity-element task pool, each element reserving
 * 0x80 bytes although only the leading XglTaskPrefix of it is modeled
 * (include/shared.h). This links every element into the scheduler's free
 * list and returns the address right after the pool. The original reset the
 * picture hardware first when reset_gs was nonzero, which no caller asks for.
 */
void *x2_xglTaskInitial(void *manager, int capacity, int reset_gs) {
    XglTaskManager *taskManager = manager;
    XglTaskScheduler *scheduler;
    XglTaskSlot *task;
    XglTaskSlot *next;
    void *afterPool;
    int remaining;

    afterPool = 0;
    /* The only caller passes no manager and no tasks (the original computed the two addresses from the null manager
     * all the same), so they are taken once there are tasks to link. */
    if (capacity != 0) {
        scheduler = &taskManager->scheduler;
        task = taskManager->pool;
        (void)reset_gs;
        remaining = capacity - 1;
        scheduler->free_tasks = &task->prefix;
        if (remaining > 0) {
            do {
                next = task + 1;
                remaining -= 1;
                task->prefix.next = &next->prefix;
                task = next;
            } while (remaining != 0);
        }
        task->prefix.next = 0;
        afterPool = task + 1;
        scheduler->active_head = 0;
        scheduler->active_tail = 0;
    }
    return afterPool;
}

XglTaskPrefix *x2_xglTaskEntryPrev(XglTaskScheduler *scheduler, int (*callback)(XglTaskPrefix *task),
                                XglTaskPrefix *entry) {
    XglTaskPrefix *task;
    XglTaskPrefix *previous;

    if (scheduler == 0 || (task = scheduler->free_tasks) == 0)
        return 0;

    task->callback = callback;
    scheduler->free_tasks = task->next;
    task->scheduler = scheduler;

    task->next = entry;
    if (entry == 0) {
        task->previous = 0;
        scheduler->active_tail = task;
        scheduler->active_head = task;
    } else {
        previous = entry->previous;
        task->previous = previous;
        if (previous == 0) {
            scheduler->active_head = task;
        } else {
            entry->previous->next = task;
        }
        entry->previous = task;
    }
    return task;
}

XglTaskPrefix *x2_xglTaskEntryNext(XglTaskScheduler *scheduler, int (*callback)(XglTaskPrefix *task),
                                XglTaskPrefix *entry) {
    XglTaskPrefix *task;
    XglTaskPrefix *next;

    if (scheduler == 0 || (task = scheduler->free_tasks) == 0)
        return 0;

    task->callback = callback;
    scheduler->free_tasks = task->next;
    task->scheduler = scheduler;

    task->previous = entry;
    if (entry == 0) {
        task->next = 0;
        scheduler->active_tail = task;
        scheduler->active_head = task;
    } else {
        next = entry->next;
        task->next = next;
        if (next == 0) {
            scheduler->active_tail = task;
        } else {
            entry->next->previous = task;
        }
        entry->next = task;
    }
    return task;
}

int x2_xglTaskRemove(XglTaskPrefix *task) {
    XglTaskScheduler *scheduler = task->scheduler;
    XglTaskPrefix *free_task;

    if (task == scheduler->next_to_visit)
        scheduler->next_to_visit = task->next;

    if (task->next != 0)
        task->next->previous = task->previous;
    else
        scheduler->active_tail = task->previous;

    if (task->previous != 0)
        task->previous->next = task->next;
    else
        scheduler->active_head = task->next;

    free_task = scheduler->free_tasks;
    task->callback = 0;
    task->next = free_task;
    scheduler->free_tasks = task;
    return 0;
}

/*
 * Only replace the callback.  xglTaskExecute has already saved the successor
 * before invoking a callback, so self-marking normally takes effect when the
 * task is visited on the next execution pass.  A different task that has not
 * yet been visited can be removed later in the same pass.
 */
int x2_xglTaskWaitRemove(XglTaskPrefix *task) {
    task->callback = x2_xglTaskRemove;
    return 0;
}

/*
 * next_to_visit is the cursor the scheduler advances during callbacks, rather
 * than the task whose callback is currently running.
 */
void x2_xglTaskExecute(XglTaskScheduler *scheduler) {
    XglTaskPrefix *task;

    if (scheduler != 0) {
        task = scheduler->active_head;
        while (task != 0) {
            scheduler->next_to_visit = task->next;
            if (task->callback != 0)
                task->callback(task);
            task = scheduler->next_to_visit;
        }
    }
}
