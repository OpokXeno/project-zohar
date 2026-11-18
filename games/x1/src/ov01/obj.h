/*
 * TU-local declarations of ov01/tu001 (src/ov01/obj.c).
 */

#ifndef SRC_OV01_OBJ_H
#define SRC_OV01_OBJ_H

#include "shared.h"
#include "ov01/obj.h"

/* The object task pool objInit clears: slot count and the 0x80-byte slot size. */
#define OBJ_TASK_CAPACITY 50
#define OBJ_TASK_SLOT_SIZE 0x80

/* The objWork pool: slot count, and the value ObjectWork.used holds while a slot is taken. */
#define OBJ_WORK_COUNT 60
#define OBJ_WORK_IN_USE 1

/* The scheduler callback xglTaskEntryNext stores in XglTaskPrefix.callback. */
typedef int (*ObjectSchedulerCallback)(XglTaskPrefix *task);

XglTaskPrefix *x1_xglTaskEntryPrev(XglTaskScheduler *scheduler, ObjectSchedulerCallback callback, XglTaskPrefix *entry);


/* The bit curCmdSet (src/ov01/battle_init.c) sets on the same object's flags
 * word when it installs a command whose selector is non-zero, and
 * objCmdClear clears. */
#define OBJCMD_QUEUE_PENDING 0x2


/*
 * A ring of indices fifoInit establishes and fifoPop/fifoEdGet/fifoStGet/
 * fifoNumGet read: base is the wraparound reset value (0 in every evidenced
 * call), maxIndex is the highest valid cursor value (capacity - 1),
 * readIndex/writeIndex are the cursors fifoStGet/fifoEdGet return, and count
 * is the element count fifoNumGet returns.  No element storage is modelled:
 * this unit only tracks the cursors into a buffer its callers own.
 */
typedef struct {
    int base;       /* +0x00 */
    int maxIndex;   /* +0x04 */
    int readIndex;  /* +0x08 */
    int writeIndex; /* +0x0C */
    int count;      /* +0x10 */
} Fifo;


void x1_objInit(void);

void x1_objExec(void);

extern void x1_objExecSub(XglTaskScheduler *manager);

void x1_objExec2(void);
/* Keeps the objects' positions as a logic frame finds them, for the pictures inside it. */
void x1_objShowBegin(void);
/* The allocation count of the task's slot while the task holds a work slot, else 0: what keeps a
 * record of an object from being applied to the next object of the same slot. */
unsigned int x1_objSerialGet(const void *task);

ObjectTask *x1_objEntry(ObjectSchedulerCallback schedulerCallback);

ObjectTask *x1_objEntry2(ObjectSchedulerCallback schedulerCallback, ObjectTaskCallback callback);

extern ObjectTask *x1_objEntrySub(XglTaskScheduler *manager, ObjectSchedulerCallback schedulerCallback, int reverse);

ObjectTask *x1_objEntryRev(ObjectSchedulerCallback schedulerCallback);

ObjectTask *x1_objEntry2Rev(ObjectSchedulerCallback schedulerCallback, ObjectTaskCallback callback);

void x1_objRemove(ObjectTask *task);

void x1_objWorkInit(void);

extern void x1_objWorkFree(ObjectWork *work);

extern ObjectWork *x1_objWorkGet(void);

extern const char x1_objEntryErrorText[];

extern const char x1_objEntryPureErrorText[];
extern const char x1_objWorkGetErrorText[];
extern const char x1_objCmdPushBuffOverText[];
extern const char x1_objFifoPushErrorText[];

extern const char x1_objWorkFreeErrorText[];

void x1_objStdInit(ObjectTask *task);


extern const char x1_objRemoveError[];

extern const char x1_objRemovePureError[];

void x1_objCmdClear(ObjectTask *task);

ObjectCommandEntry *x1_objCmdPtrGet(ObjectTask *task);

ObjectCommandEntry *x1_objCmdTailGet(ObjectTask *task);

extern const char x1_objCmdPopBuffOverText[];

ObjectCommandEntry *x1_objCmdPush(ObjectTask *task);

ObjectCommandEntry *x1_objCmdPop(ObjectTask *task);

int x1_objCmdNext(ObjectTask *task);

ObjectTask *x1_objEntryPure(ObjectSchedulerCallback callback);

int x1_objStdMove(ObjectTask *task);

void x1_objHatoVec(ObjectTask *task, int steps);

void x1_fifoInit(Fifo *fifo, int capacity);

extern const char x1_objFifoPopErrorText[];

int x1_fifoPush(Fifo *fifo);

int x1_fifoPop(Fifo *fifo);

int x1_fifoEdGet(Fifo *fifo);

int x1_fifoStGet(Fifo *fifo);

int x1_fifoNumGet(Fifo *fifo);

#endif /* SRC_OV01_OBJ_H */
