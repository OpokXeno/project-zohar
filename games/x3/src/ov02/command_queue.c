/*
 * The command queue of a battle unit: an array of command entries with a cursor and a limit, filled by the unit
 * commands and read one entry at a time.
 */
#include "common.h"
#include "shared.h"
#include "ov02/command_queue.h"
#include "ov02/unit_tbl.h"

/* Starts an empty queue over the caller's entry storage. */
void x3_commandQueueInit(CommandQueue *queue, void *entryStorage, int entryCapacity) {
    x3_commandQueueReset(queue);
    queue->entryStorage = entryStorage;
    queue->entryCapacity = entryCapacity;
    queue->entryBytes = sizeof(BattleUnitCommand);
}

/* Starts an empty queue over a table of entryBytes entries (the action session keeps its entries in tables of its own). */
void x3_commandQueueInitSized(CommandQueue *queue, void *entryStorage, int entryCapacity, int entryBytes) {
    x3_commandQueueReset(queue);
    queue->entryStorage = entryStorage;
    queue->entryCapacity = entryCapacity;
    queue->entryBytes = entryBytes;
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

/* Appends a copy of command as the next entry when there is room; a null command only advances the limit. */
void x3_commandQueuePush(CommandQueue *queue, const void *command) {
    if (++queue->limit < queue->entryCapacity && command != 0) {
        memcpy((u8 *)queue->entryStorage + (size_t)queue->limit * queue->entryBytes, command, queue->entryBytes);
    }
}

/* The entry at the cursor, or null after the reset of a finished queue. */
void *x3_commandQueueNext(CommandQueue *queue) {
    if (x3_commandQueueDone(queue) != 0) {
        x3_commandQueueReset(queue);
        return 0;
    }
    return (u8 *)queue->entryStorage + ((size_t)queue->cursor * queue->entryBytes);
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
