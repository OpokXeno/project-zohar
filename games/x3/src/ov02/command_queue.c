/*
 * The command queue of a battle unit: an array of command entries with a cursor and a limit, filled by the unit
 * commands and read one entry at a time.
 */
#include "common.h"
#include "shared.h"
#include "ov02/command_queue.h"

/* Starts an empty queue over the caller's entry storage. */
void x3_commandQueueInit(CommandQueue *queue, void *entryStorage, int entryCapacity) {
    x3_commandQueueReset(queue);
    queue->entryStorage = entryStorage;
    queue->entryCapacity = entryCapacity;
}

/* Empties the queue: no wait frames, no steps, cursor at 0, limit -1 (no entry yet). */
void x3_commandQueueReset(CommandQueue *queue) {
    queue->commandWaitFrames = 0;
    queue->cursor = 0;
    queue->commandSteps = 0;
    queue->limit = -1;
}

/* True once the cursor at +4 has passed the limit at +8. */
int x3_commandQueueDone(CommandQueue *queue) {
    return queue->cursor > queue->limit;
}

/* The part of a BattleUnitCommand the queue keeps. */
typedef struct CommandQueueEntry {
    int entryWords[COMMAND_QUEUE_ENTRY_BYTES / sizeof(int)];
} CommandQueueEntry;

/* Appends a copy of command as the next entry when there is room; a null command only advances the limit. */
void x3_commandQueuePush(CommandQueue *queue, const void *command) {
    if (++queue->limit < queue->entryCapacity && command != 0) {
        ((CommandQueueEntry *)queue->entryStorage)[queue->limit] = *(const CommandQueueEntry *)command;
    }
}

/* The entry at the cursor, or null after the reset of a finished queue. */
void *x3_commandQueueNext(CommandQueue *queue) {
    if (x3_commandQueueDone(queue) != 0) {
        x3_commandQueueReset(queue);
        return 0;
    }
    return (s8 *)queue->entryStorage + (queue->cursor * COMMAND_QUEUE_ENTRY_BYTES);
}

/* Returns the entry at the cursor and moves the cursor past it. */
void *x3_commandQueueAdvance(CommandQueue *queue) {
    void *entry;
    s32 cursor;

    entry = x3_commandQueueNext(queue);
    if (entry != 0) {
        cursor = queue->cursor + 1;
        queue->cursor = cursor;
    }
    return entry;
}
