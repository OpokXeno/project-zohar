/*
 * OV01 original TU 1: 0x00a00218..0x00a00d60 (30 functions)
 */
#include "common.h"
#include "shared.h"
#include "main/xgl_task.h"
#include "ov01/obj.h"
#include "obj.h"
#include "main/xgl_thread.h"

/* A transform arrives once each of its three axes (x, y, z) has reached its target. */
#define OBJ_AXIS_COUNT 3

/* objInit clears fifty 0x80-byte slots. ObjectTaskNode models each prefix. */
typedef union ObjectTaskStorage {
    ObjectTaskNode node;
    unsigned char bytes[OBJ_TASK_SLOT_SIZE];
} ObjectTaskStorage;

/* xglTaskInitial carves the task slots out of the memory that follows the scheduler, as
 * the original's taskBuf followed taskMan. One record keeps the two together. */
typedef struct ObjectTaskPool {
    XglTaskScheduler manager;
    ObjectTaskStorage slots[OBJ_TASK_CAPACITY];
} ObjectTaskPool;

_Static_assert(offsetof(ObjectTaskPool, slots) == sizeof(XglTaskScheduler), "the task slots must follow the scheduler");

static ObjectWork objWork[OBJ_WORK_COUNT];
static ObjectTaskPool taskPool;

/*
 * The objects' positions between two logic frames. The objects move in their steps, once per
 * logic frame (objStdMove and the like). A picture inside a logic frame draws each object that
 * moved in it at the part of its step that the picture reaches: x1_objShowBegin keeps the
 * positions as the logic frame finds them, and objExec2 draws with the position part of the way
 * from there to the logic's, then puts the logic's back. A picture at the end of a logic frame
 * draws the logic's positions. An object made in the logic frame, or one that moved further than
 * OBJ_SHOW_JUMP (placed, not moved), is drawn where the logic put it.
 */
#define OBJ_SHOW_JUMP 128.0f

typedef struct ObjectShowRecord {
    unsigned int serial; /* the slot's allocation it was kept for, 0 for none */
    Vector4 from;
    Vector4 logic; /* the logic's position while a draw shows another */
} ObjectShowRecord;

static unsigned int objSlotSerial[OBJ_TASK_CAPACITY];  /* allocations of each slot */
static unsigned char objSlotHasWork[OBJ_TASK_CAPACITY]; /* the slot's task has a work slot */
static ObjectShowRecord objShow[OBJ_TASK_CAPACITY];
static unsigned int objPlacedSerial[OBJ_TASK_CAPACITY]; /* allocation x1_objShowPlaced named a key for */
static unsigned int objPlacedKey[OBJ_TASK_CAPACITY];
static uint64_t objShowFrame; /* the logic frame, plus one, of the kept positions */

/* The slot of a task of the pool, or -1. */
static int objSlotOf(const void *task) {
    const ObjectTaskStorage *slot = (const ObjectTaskStorage *)task;

    if (slot < taskPool.slots || slot >= taskPool.slots + OBJ_TASK_CAPACITY) {
        return -1;
    }
    return (int)(slot - taskPool.slots);
}

/* The part of the logic frame that the picture being drawn reaches: 1 for a picture at the end of
 * one and in a loop of whole logic frames. */
static float objShowReached(void) {
    float reached = x1_StepPhase;

    if (!(reached > 0.0f && reached < 1.0f)) {
        return 1.0f;
    }
    return reached;
}

unsigned int x1_objSerialGet(const void *task) {
    int slot = objSlotOf(task);

    if (slot < 0 || !objSlotHasWork[slot]) {
        return 0;
    }
    return objSlotSerial[slot];
}

/* Names what an object is placed at. While the key stays the same the object follows it by
 * steps, and when the key changes the object was placed on something else: the picture shows it
 * there at once, not sliding across the logic frame. The key 0 and a fresh slot start a
 * following. Called after the logic put the object at its new place. */
void x1_objShowPlaced(const void *task, unsigned int key) {
    int slot = objSlotOf(task);
    ObjectShowRecord *record;

    if (slot < 0 || !objSlotHasWork[slot]) {
        return;
    }
    if (objPlacedSerial[slot] == objSlotSerial[slot] && objPlacedKey[slot] == key) {
        return;
    }
    objPlacedSerial[slot] = objSlotSerial[slot];
    objPlacedKey[slot] = key;
    record = &objShow[slot];
    if (record->serial != 0 && record->serial == objSlotSerial[slot]) {
        record->from = ((ObjectWork *)((ObjectTaskNode *)task)->base.work)->transform.homogeneousVector;
    }
}

void x1_objShowBegin(void) {
    ObjectTaskNode *task;
    int slot;

    for (slot = 0; slot < OBJ_TASK_CAPACITY; slot++) {
        objShow[slot].serial = 0;
    }
    for (task = (ObjectTaskNode *)taskPool.manager.active_head; task != 0;
         task = (ObjectTaskNode *)task->base.task.next) {
        slot = objSlotOf(task);
        if (slot < 0 || !objSlotHasWork[slot]) {
            continue;
        }
        objShow[slot].serial = objSlotSerial[slot];
        objShow[slot].from = ((ObjectWork *)task->base.work)->transform.homogeneousVector;
    }
    objShowFrame = x1_xglStepLogicFrame() + 1;
}

/* Puts every object that moved in this logic frame part of the way along its step, or back
 * where the logic put it. */
static void objShowApply(int show, float reached) {
    ObjectTaskNode *task;

    for (task = (ObjectTaskNode *)taskPool.manager.active_head; task != 0;
         task = (ObjectTaskNode *)task->base.task.next) {
        ObjectShowRecord *record;
        Vector4 *position;
        float dx;
        float dy;
        float dz;
        int slot = objSlotOf(task);

        if (slot < 0 || !objSlotHasWork[slot]) {
            continue;
        }
        record = &objShow[slot];
        if (record->serial == 0 || record->serial != objSlotSerial[slot]) {
            continue;
        }
        position = &((ObjectWork *)task->base.work)->transform.homogeneousVector;
        if (!show) {
            position->x = record->logic.x;
            position->y = record->logic.y;
            position->z = record->logic.z;
            continue;
        }
        record->logic = *position;
        dx = position->x - record->from.x;
        dy = position->y - record->from.y;
        dz = position->z - record->from.z;
        if (dx * dx + dy * dy + dz * dz > OBJ_SHOW_JUMP * OBJ_SHOW_JUMP) {
            continue;
        }
        position->x = record->from.x + dx * reached;
        position->y = record->from.y + dy * reached;
        position->z = record->from.z + dz * reached;
    }
}

const char x1_objRemoveError[24] = "** objRemove: Error\n";
const char x1_objEntryPureErrorText[24] = "** objEntryPure: Error\n";
const char x1_objRemovePureError[32] = "** objRemovePure: Error\n";
const char x1_objWorkGetErrorText[24] = "** objWorkGet: Error\n";
const char x1_objWorkFreeErrorText[32] = "** objWorkFree: Error %x\n";
const char x1_objCmdPushBuffOverText[32] = "** objCmdPush: buff over\n";
const char x1_objCmdPopBuffOverText[32] = "** objCmdPop: buff over\n";
const char x1_objFifoPushErrorText[24] = "** fifoPush error\n";
const char x1_objFifoPopErrorText[24] = "** fifoPop error\n";

/* Clears every task slot, then initializes the task scheduler and the work pool. */
void x1_objInit(void) {
    int index;
    unsigned char *slot;

    slot = taskPool.slots[0].bytes;
    for (index = 0; index < OBJ_TASK_CAPACITY; index++) {
        memset(slot, 0, OBJ_TASK_SLOT_SIZE);
        slot += OBJ_TASK_SLOT_SIZE;
    }
    x1_xglTaskInitial(&taskPool.manager, OBJ_TASK_CAPACITY, 0);
    x1_objWorkInit();
    memset(objSlotHasWork, 0, sizeof(objSlotHasWork));
    objShowFrame = 0;
}

void x1_objExec(void) {
    x1_objExecSub(&taskPool.manager);
}

void x1_objExecSub(XglTaskScheduler *manager) {
    x1_xglTaskExecute(manager);
}

/* Runs the exec callback of each active task. The next task is read from next_to_visit after each
 * callback. A picture inside a logic frame draws the objects part of the way along their steps. */
void x1_objExec2(void) {
    XglTaskScheduler *manager;
    ObjectTaskNode *task;
    const float reached = objShowReached();
    const int show = reached < 1.0f && objShowFrame == x1_xglStepDrawLogicFrame() + 1;

    if (show) {
        objShowApply(1, reached);
    }
    manager = &taskPool.manager;
    task = (ObjectTaskNode *)manager->active_head;
    while (task != 0) {
        XglTaskPrefix *next;
        ObjectTaskCallback callback;

        next = task->base.task.next;
        callback = task->exec;
        manager->next_to_visit = next;
        if (callback != 0) {
            callback(&task->base);
        }
        task = (ObjectTaskNode *)manager->next_to_visit;
    }
    if (show) {
        objShowApply(0, reached);
    }
}

/* Returns the new task, or 0 (the original returned objEntrySub's value through the tail call). */
ObjectTask *x1_objEntry(ObjectSchedulerCallback schedulerCallback) {
    return x1_objEntrySub(&taskPool.manager, schedulerCallback, 0);
}

ObjectTask *x1_objEntry2(ObjectSchedulerCallback schedulerCallback, ObjectTaskCallback callback) {
    ObjectTask *task;

    task = x1_objEntrySub(&taskPool.manager, schedulerCallback, 0);
    if (task != 0) {
        ((ObjectTaskNode *)task)->exec = callback;
    }
    return task;
}

/* Allocates a task at the tail of manager, or at the head when reverse is set, and gives it a work slot. Returns 0 on
 * failure. */
ObjectTask *x1_objEntrySub(XglTaskScheduler *manager, ObjectSchedulerCallback schedulerCallback, int reverse) {
    XglTaskPrefix *entry;
    XglTaskPrefix *allocated;
    ObjectWork *work;

    if (reverse == 0) {
        entry = manager ? manager->active_tail : 0;
        allocated = x1_xglTaskEntryNext(manager, schedulerCallback, entry);
    } else {
        entry = manager ? manager->active_head : 0;
        allocated = x1_xglTaskEntryPrev(manager, schedulerCallback, entry);
    }
    work = x1_objWorkGet();
    if (allocated == 0 || work == 0) {
        printf(x1_objEntryErrorText);
        return 0;
    }
    if (objSlotOf(allocated) >= 0) {
        objSlotSerial[objSlotOf(allocated)]++;
        objSlotHasWork[objSlotOf(allocated)] = 1;
    }
    ((ObjectTaskNode *)allocated)->exec = 0;
    ((ObjectTaskNode *)allocated)->base.work = work;
    return (ObjectTask *)allocated;
}

ObjectTask *x1_objEntryRev(ObjectSchedulerCallback schedulerCallback) {
    return x1_objEntrySub(&taskPool.manager, schedulerCallback, 1);
}

ObjectTask *x1_objEntry2Rev(ObjectSchedulerCallback schedulerCallback, ObjectTaskCallback callback) {
    ObjectTask *task;

    task = x1_objEntrySub(&taskPool.manager, schedulerCallback, 1);
    if (task != 0) {
        ((ObjectTaskNode *)task)->exec = callback;
    }
    return task;
}

/* Frees the task's work slot and removes the task from its scheduler. */
void x1_objRemove(ObjectTask *task) {
    if (task == 0) {
        printf(x1_objRemoveError);
        return;
    }

    ((ObjectTaskNode *)task)->exec = 0;
    if (objSlotOf(task) >= 0) {
        objSlotHasWork[objSlotOf(task)] = 0;
    }
    x1_objWorkFree(task->work);
    x1_xglTaskRemove(&task->task);
}

/* Allocates a task in the default scheduler without a work slot. Returns 0 on failure. */
ObjectTask *x1_objEntryPure(ObjectSchedulerCallback callback) {
    XglTaskScheduler *scheduler;
    XglTaskPrefix *entry;
    XglTaskPrefix *allocated;
    ObjectTask *task;

    /* The object callback is stored by the scheduler prefix, then later called
     * by objExec2 with its local type. */
    scheduler = &taskPool.manager;
    entry = 0;
    if (scheduler != 0) {
        entry = scheduler->active_tail;
    }
    allocated = x1_xglTaskEntryNext(scheduler, callback, entry);
    task = (ObjectTask *)allocated;
    if (task != 0) {
        if (objSlotOf(task) >= 0) {
            objSlotSerial[objSlotOf(task)]++;
            objSlotHasWork[objSlotOf(task)] = 0;
        }
        return task;
    }
    printf(x1_objEntryPureErrorText);
    return 0;
}

void x1_objRemovePure(ObjectTask *task) {
    if (task == 0) {
        printf(x1_objRemovePureError);
        return;
    }
    if (objSlotOf(task) >= 0) {
        objSlotHasWork[objSlotOf(task)] = 0;
    }
    x1_xglTaskRemove(&task->task);
}

void x1_objWorkInit(void) {
    int index;

    for (index = OBJ_WORK_COUNT - 1; index >= 0; index--) {
        objWork[index].used = 0;
    }
}

/* Returns the first free work slot and marks it in use, or 0 when all are in use. */
ObjectWork *x1_objWorkGet(void) {
    ObjectWork *slot;
    int count;

    count = 0;
    slot = objWork;
    do {
        if (!(slot->used & OBJ_WORK_IN_USE)) {
            slot->used = OBJ_WORK_IN_USE;
            return slot;
        }
        count++;
        slot++;
    } while (count < OBJ_WORK_COUNT);
    printf(x1_objWorkGetErrorText);
    return 0;
}

/* Marks a work slot as free. Prints an error when work is outside the pool. */
void x1_objWorkFree(ObjectWork *work) {
    if (work < objWork || &objWork[OBJ_WORK_COUNT] < work) {
        printf(x1_objWorkFreeErrorText, work);
        return;
    }
    work->used = 0;
}

/* Resets the task's transform to unit scale and zero translation, then clears its command queue. */
void x1_objStdInit(ObjectTask *task) {
    ObjectWork *work;
    ObjectWorkTransform *transform;

    work = task->work;
    transform = &work->transform;
    memset(transform, 0, sizeof(*transform));
    transform->scale.w = 1.0f;
    transform->scale.z = 1.0f;
    transform->scale.y = 1.0f;
    transform->scale.x = 1.0f;
    transform->homogeneousVector.w = 1.0f;
    x1_objCmdClear(task);
}

/*
 * Advance an object one update: accelerate, move, and snap each axis onto its
 * target once it reaches it, overshoots it in the direction of travel, or lies
 * within 1e-6 of it.  Returns nonzero when all three axes have arrived.
 * magnitude is |distance|; each side of the sign test compares its own copy,
 * which is the shape the original's duplicated compare comes from.
 */
int x1_objStdMove(ObjectTask *task) {
    ObjectWork *work;
    ObjectWorkTransform *transform;
    int arrived;

    work = task->work;
    transform = &work->transform;
    arrived = 0;

    /* One block per axis: advance velocity and position, then snap onto the target when it has arrived. */
    {
        float velocity;
        float position;
        float distance;
        float magnitude;

        velocity = transform->velocity.x + transform->acceleration.x;
        position = transform->homogeneousVector.x + velocity;
        transform->velocity.x = velocity;
        transform->homogeneousVector.x = position;
        if (position == transform->target.x) {
            arrived++;
        } else if ((velocity > 0.0f && transform->target.x < position) ||
                   (velocity < 0.0f && position < transform->target.x) ||
                   ((distance = transform->target.x - position) < 0.0f ? (magnitude = -distance, magnitude <= 1e-6f)
                                                                       : (magnitude = distance, magnitude <= 1e-6f))) {
            transform->homogeneousVector.x = transform->target.x;
            arrived++;
        }
    }

    {
        float velocity;
        float position;
        float distance;
        float magnitude;

        velocity = transform->velocity.y + transform->acceleration.y;
        position = transform->homogeneousVector.y + velocity;
        transform->velocity.y = velocity;
        transform->homogeneousVector.y = position;
        if (position == transform->target.y) {
            arrived++;
        } else if ((velocity > 0.0f && transform->target.y < position) ||
                   (velocity < 0.0f && position < transform->target.y) ||
                   ((distance = transform->target.y - position) < 0.0f ? (magnitude = -distance, magnitude <= 1e-6f)
                                                                       : (magnitude = distance, magnitude <= 1e-6f))) {
            transform->homogeneousVector.y = transform->target.y;
            arrived++;
        }
    }

    {
        float velocity;
        float position;
        float distance;
        float magnitude;

        velocity = transform->velocity.z + transform->acceleration.z;
        position = transform->homogeneousVector.z + velocity;
        transform->velocity.z = velocity;
        transform->homogeneousVector.z = position;
        if (position == transform->target.z) {
            arrived++;
        } else if ((velocity > 0.0f && transform->target.z < position) ||
                   (velocity < 0.0f && position < transform->target.z) ||
                   ((distance = transform->target.z - position) < 0.0f ? (magnitude = -distance, magnitude <= 1e-6f)
                                                                       : (magnitude = distance, magnitude <= 1e-6f))) {
            transform->homogeneousVector.z = transform->target.z;
            arrived++;
        }
    }

    return arrived == OBJ_AXIS_COUNT;
}

/*
 * Aim an object at its target: give each axis the velocity that closes the
 * distance still to go in `steps` updates, then put an axis already within half
 * a unit of its target straight onto it, so the next objStdMove steps report it
 * as arrived.  Each axis compares the magnitude of its own remaining distance,
 * which the two sides of the sign test reach by different values: the negative
 * side negates the distance, the positive side compares it as it stands.
 */
void x1_objHatoVec(ObjectTask *task, int steps) {
    ObjectWork *work;
    ObjectWorkTransform *transform;
    float deltaX;
    float deltaY;
    float deltaZ;
    float magnitudeX;
    float magnitudeY;
    float magnitudeZ;

    work = task->work;
    transform = &work->transform;
    deltaX = transform->target.x - transform->homogeneousVector.x;
    transform->velocity.x = zgs_console_div(deltaX, steps);
    transform->velocity.y = zgs_console_div(transform->target.y - transform->homogeneousVector.y, steps);
    transform->velocity.z = zgs_console_div(transform->target.z - transform->homogeneousVector.z, steps);

    if ((deltaX < 0.0f ? (magnitudeX = -deltaX) : deltaX) < 0.5f) {
        transform->homogeneousVector.x = transform->target.x;
    }

    if (((deltaY = transform->target.y - transform->homogeneousVector.y) < 0.0f ? (magnitudeY = -deltaY) : deltaY) <
        0.5f) {
        transform->homogeneousVector.y = transform->target.y;
    }

    if (((deltaZ = transform->target.z - transform->homogeneousVector.z) < 0.0f ? (magnitudeZ = -deltaZ) : deltaZ) <
        0.5f) {
        transform->homogeneousVector.z = transform->target.z;
    }
}

/* Empties the task's command queue. */
void x1_objCmdClear(ObjectTask *task) {
    ObjectCommandQueue *queue;

    queue = task->work;
    queue->entries[0].selector = 0;
    queue->writeIndex = 0;
    queue->readIndex = 0;
    queue->word70 = 0;
    queue->word74 = 0;
    queue->flags &= ~OBJCMD_QUEUE_PENDING;
}

ObjectCommandEntry *x1_objCmdPtrGet(ObjectTask *task) {
    ObjectCommandQueue *queue;

    queue = task->work;
    return &queue->entries[queue->writeIndex];
}

ObjectCommandEntry *x1_objCmdTailGet(ObjectTask *task) {
    ObjectCommandQueue *queue;

    queue = task->work;
    return &queue->entries[queue->readIndex];
}

/* Returns the entry at the read index and advances it. Returns 0 with an error when the queue is full. */
ObjectCommandEntry *x1_objCmdPush(ObjectTask *task) {
    ObjectCommandQueue *queue;
    int index;

    queue = task->work;
    index = queue->readIndex;
    queue->readIndex = index + 1;
    if (queue->readIndex >= OBJ_CMD_QUEUE_CAPACITY) {
        queue->readIndex = OBJ_CMD_QUEUE_CAPACITY - 1;
        printf(x1_objCmdPushBuffOverText);
        return 0;
    }
    return &queue->entries[index];
}

#define OBJ_DEBUG_PRINT(args)                                                                                          \
    do {                                                                                                               \
        printf args;                                                                                                   \
    } while (0)

/* Steps the read index back and returns the entry it passes. Returns 0 with an error at the bottom of the queue. */
ObjectCommandEntry *x1_objCmdPop(ObjectTask *task) {
    ObjectCommandQueue *queue;
    int index;

    queue = task->work;
    index = queue->readIndex;
    queue->readIndex = index - 1;
    if (queue->readIndex < 0) {
        queue->readIndex = 0;
        OBJ_DEBUG_PRINT((x1_objCmdPopBuffOverText, queue));
        return 0;
    }
    return &queue->entries[index];
}

/* Advances the write index and returns 1. Clears the queue and returns 0 when the write index reaches the read index.
 */
int x1_objCmdNext(ObjectTask *task) {
    ObjectCommandQueue *queue;
    int index;

    queue = task->work;
    index = queue->writeIndex + 1;
    queue->writeIndex = index;
    if (index >= queue->readIndex) {
        x1_objCmdClear(task);
        return 0;
    }
    queue->word70 = 0;
    queue->word74 = 0;
    return 1;
}

/* Empties a FIFO that holds capacity entries, with indices starting at base 0. */
void x1_fifoInit(Fifo *fifo, int capacity) {
    fifo->base = 0;
    fifo->maxIndex = capacity - 1;
    fifo->readIndex = 0;
    fifo->writeIndex = 0;
    fifo->count = 0;
}

/* Adds one entry at the write index and returns the new write index. Returns -1 when the FIFO is full. */
int x1_fifoPush(Fifo *fifo) {
    int count;
    int capacity;
    int writeIndex;

    count = fifo->count;
    capacity = (fifo->maxIndex - fifo->base) + 1;
    if (count >= capacity) {
        printf(x1_objFifoPushErrorText);
        return -1;
    }
    writeIndex = fifo->writeIndex + 1;
    fifo->count = count + 1;
    fifo->writeIndex = writeIndex;
    if (fifo->maxIndex < writeIndex) {
        fifo->writeIndex = fifo->base;
    }
    return fifo->writeIndex;
}

/* Removes one entry at the read index and returns the new read index. Returns -1 when the FIFO is empty. */
int x1_fifoPop(Fifo *fifo) {
    int count;
    int newCount;
    int readIndex;

    count = fifo->count;
    newCount = count - 1;
    if (count <= 0) {
        printf(x1_objFifoPopErrorText, newCount);
        return -1;
    }
    readIndex = fifo->readIndex + 1;
    fifo->count = newCount;
    fifo->readIndex = readIndex;
    if (fifo->maxIndex < readIndex) {
        fifo->readIndex = fifo->base;
    }
    return fifo->readIndex;
}

int x1_fifoEdGet(Fifo *fifo) {
    return fifo->writeIndex;
}

int x1_fifoStGet(Fifo *fifo) {
    return fifo->readIndex;
}

int x1_fifoNumGet(Fifo *fifo) {
    return fifo->count;
}

const char x1_objEntryErrorText[24] = "** objEntry: Error\n";
