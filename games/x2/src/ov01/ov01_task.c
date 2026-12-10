#include "common.h"
#include "ov01/ov01_slot.h"
#include "ov01/ov01_task.h"
#include "ov01/think_dispatch.h"
#include <stddef.h>

/* Entries in the 32-record task table ov01TaskTable. */
#define OV01_TASK_COUNT 32

/*
 * One task record of the 32-entry table ov01TaskTable (0x1C bytes on 32-bit PS2; sized to hold
 * FadeTask on 64-bit). The table holds the tasks that ov01TaskClaim claims for the fades
 * (monsSlotFadeInStart, unitFadeIn), the screen flash and fill and the message object
 * (msgPutObject). Bit 0x1 of flags is the claim bit (ov01SlotClaim); update runs unless flags & 2
 * (update sweep ov01TaskRunUpdate), draw runs unless flags & 4 (draw sweep ov01TaskRunDraw).
 * A finished task is ended by ov01TaskRelease.
 */
typedef struct TaskRecord {
    int flags;
    void (*update)(struct TaskRecord *);
    void (*draw)(struct TaskRecord *);
    unsigned char unmodeled_0C[sizeof(FadeTask) - offsetof(FadeTask, payload)];
} TaskRecord;

_Static_assert(sizeof(FadeTask) <= sizeof(TaskRecord),
               "TaskRecord must be large enough to hold FadeTask");
_Static_assert(sizeof(ScreenTask) <= sizeof(TaskRecord),
               "TaskRecord must be large enough to hold ScreenTask");
_Static_assert(offsetof(FadeTask, update) == offsetof(TaskRecord, update),
               "FadeTask.update must align with TaskRecord.update");
_Static_assert(offsetof(FadeTask, draw) == offsetof(TaskRecord, draw),
               "FadeTask.draw must align with TaskRecord.draw");

static TaskRecord ov01TaskTable[OV01_TASK_COUNT];

/* Clears all 32 task records (ov01TaskClearAll), called by ov01ClearTables. */
void x2_ov01TaskClearAll(void) {
    int i;

    for (i = 0; i < OV01_TASK_COUNT; i++) {
        x2_ov01SlotClear(&ov01TaskTable[i]);
    }
}

/* Update sweep over the 32 task records (ov01TaskRunUpdate): runs each record's update unless flags & 2. */
void x2_ov01TaskRunUpdate(void) {
    void (*update)(TaskRecord *);
    TaskRecord *record;
    int i;

    record = ov01TaskTable;
    for (i = 0; i < OV01_TASK_COUNT; i++) {
        update = record->update;
        if (update != 0 && !(record->flags & OV01_SLOT_SKIP_UPDATE)) {
            update(record);
        }
        record++;
    }
}

/* Draw sweep over the 32 task records (ov01TaskRunDraw): runs each record's draw unless flags & 4. */
void x2_ov01TaskRunDraw(void) {
    void (*draw)(TaskRecord *);
    TaskRecord *record;
    int i;

    record = ov01TaskTable;
    for (i = 0; i < OV01_TASK_COUNT; i++) {
        draw = record->draw;
        if (draw != 0 && !(record->flags & OV01_SLOT_SKIP_DRAW)) {
            draw(record);
        }
        record++;
    }
}

/* Claims the first free task record: returns it, or 0 when all 32 records are claimed. */
void *x2_ov01TaskClaim(void) {
    int i;

    for (i = 0; i < OV01_TASK_COUNT; i++) {
        if (x2_ov01SlotClaim(&ov01TaskTable[i].flags)) {
            return &ov01TaskTable[i];
        }
    }
    return 0;
}

/* Ends a task (ov01TaskRelease): the fade steps, screenFlashTick, screenFillEnd and msgObjRelease call it. */
void x2_ov01TaskRelease(void *task) {
    x2_ov01SlotRelease(task);
}
