/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_COMMAND_QUEUE_H
#define INCLUDE_OV02_COMMAND_QUEUE_H

/* Command queue header: the cursor walks entries of entryBytes from entryStorage up to the limit. The queue of a battle
 * unit sits in the unit and its entries are BattleUnitCommand items. */
typedef struct CommandQueue {
    void *entryStorage;    /* the entries */
    int cursor;            /* the next entry to take */
    int limit;             /* the last entry stored, -1 for none */
    int entryCapacity;     /* the number of entries of the storage */
    int entryBytes;        /* the size of one entry */
    int commandSteps;      /* steps the running command has taken, 0 until its one-shot start */
    int commandWaitFrames; /* frames the running command has waited */
} CommandQueue;

/* Starts an empty queue of BattleUnitCommand entries over the caller's storage. */
void x3_commandQueueInit(CommandQueue *queue, void *entryStorage, int entryCapacity);
/* Starts an empty queue over a table of entryBytes entries. */
void x3_commandQueueInitSized(CommandQueue *queue, void *entryStorage, int entryCapacity, int entryBytes);
void x3_commandQueueReset(CommandQueue *queue);
/* True once the cursor has passed the limit. */
int x3_commandQueueDone(CommandQueue *queue);
/* Takes the next entry and copies one entry of command into it; a full queue or no command copies nothing. */
void x3_commandQueuePush(CommandQueue *queue, const void *command);
void *x3_commandQueueNext(CommandQueue *queue);
void *x3_commandQueueAdvance(CommandQueue *queue);

#endif /* INCLUDE_OV02_COMMAND_QUEUE_H */
