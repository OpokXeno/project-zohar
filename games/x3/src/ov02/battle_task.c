#include "common.h"
#include "shared.h"
#include "ov02/battle_slot.h"
#include "ov02/battle_task.h"
#include "ov02/unit_cmd_vanish.h"

/* Entries in the 32-record task table battleTaskTable. */
#define BATTLE_TASK_COUNT 32

/*
 * One task record of the 32-entry table battleTaskTable. The table holds the tasks that
 * battleTaskClaim claims for the fades (the map and unit fades), the screen flash and fill and the message
 * object (msgPutObject). Bit 0x1 of flags is the claim bit (battleSlotClaim); update runs unless flags & 2
 * (update sweep battleTaskRunUpdate), draw runs unless flags & 4 (draw sweep battleTaskRunDraw).
 * A finished task is ended by battleTaskRelease.
 */
typedef struct TaskRecord {
    int taskFlags;
    void (*update)(FadeTask *); /* the hooks as the tasks of this overlay declare them (FadeTask) */
    void (*draw)(void);
    /* The payload of the task kinds (the fade task is the largest one this overlay builds). */
    unsigned char payload[0x20];
} TaskRecord;

_Static_assert(sizeof(FadeTask) <= sizeof(TaskRecord), "a fade task must fit in a task record");

static TaskRecord battleTaskTable[BATTLE_TASK_COUNT];

/* Clears all 32 task records (battleTaskClearAll), called by battleClearTaskAndSlotTables. */
void x3_battleTaskClearAll(void) {
    int i;

    for (i = 0; i < BATTLE_TASK_COUNT; i++) {
        x3_battleSlotClear(&battleTaskTable[i]);
    }
}

/* Update sweep over the 32 task records (battleTaskRunUpdate): runs each record's update unless flags & 2. */
void x3_battleTaskRunUpdate(void) {
    void (*update)(FadeTask *);
    TaskRecord *taskRecord;
    int i;

    taskRecord = battleTaskTable;
    for (i = 0; i < BATTLE_TASK_COUNT; i++) {
        update = taskRecord->update;
        if (update != 0 && !(taskRecord->taskFlags & BATTLE_SLOT_SKIP_UPDATE)) {
            update((FadeTask *)taskRecord);
        }
        taskRecord++;
    }
}

/* Draw sweep over the 32 task records (battleTaskRunDraw): runs each record's draw unless flags & 4. */
void x3_battleTaskRunDraw(void) {
    void (*draw)(void);
    TaskRecord *taskRecord;
    int i;

    taskRecord = battleTaskTable;
    for (i = 0; i < BATTLE_TASK_COUNT; i++) {
        draw = taskRecord->draw;
        if (draw != 0 && !(taskRecord->taskFlags & BATTLE_SLOT_SKIP_DRAW)) {
            draw();
        }
        taskRecord++;
    }
}

/* Claims the first free task record: returns it, or 0 when all 32 records are claimed. */
void *x3_battleTaskClaim(void) {
    int i;

    for (i = 0; i < BATTLE_TASK_COUNT; i++) {
        if (x3_battleSlotClaim(&battleTaskTable[i].taskFlags)) {
            return &battleTaskTable[i];
        }
    }
    return 0;
}
