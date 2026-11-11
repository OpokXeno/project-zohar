#ifndef INCLUDE_OV02_TSK_UMN_OBJECT_TASK_MAIN_H
#define INCLUDE_OV02_TSK_UMN_OBJECT_TASK_MAIN_H

#include "shared.h"

typedef struct UmnObjectTask UmnObjectTask;
typedef void (*UmnObjectTaskWorker)(UmnObjectTask *task, void *data);

/* UmnObjectTask.state: the worker runs once as INIT, then every frame as RUN until END. */
#define UMN_TASK_INIT 0
#define UMN_TASK_RUN 2
#define UMN_TASK_END (-1)

/* Bytes of one task slot of the schedulers (xglTaskEntryNext). */
#define UMN_TASK_SLOT_SIZE 0x80
/* Words UmnObjectTaskCreate clears behind the task's worker and data: the rest of the slot.
 * The original had 0x19 of them. With the host's pointers the prefix is larger and fewer
 * words remain. */
#define UMN_TASK_CLEAR_COUNT \
    ((UMN_TASK_SLOT_SIZE - sizeof(XglTaskPrefix) - 2 * sizeof(int) - 2 * sizeof(void *)) / sizeof(int))

/* A task of the umn scheduler in its 0x80-byte slot. Some workers keep a small work record
 * in zeroedOnCreate. */
struct UmnObjectTask {
    XglTaskPrefix base;
    int state;
    UmnObjectTaskWorker worker;
    void *data;
    int zeroedOnCreate[UMN_TASK_CLEAR_COUNT];
};
_Static_assert(sizeof(struct UmnObjectTask) <= UMN_TASK_SLOT_SIZE, "a umn task fits its slot");

/* Functions and data used by other translation units. */
int x1_tskUmnObjectTaskMain(XglTaskPrefix *base);
void x1_UmnObjectTaskCreate(UmnObjectTaskWorker worker, void *data);
void x1_UmnChangeTopLevel(int level);
void x1_UmnMain(void);
void x1_UmnMain2(int menuId);

#endif /* INCLUDE_OV02_TSK_UMN_OBJECT_TASK_MAIN_H */
