/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_COMMAND_QUEUE_H
#define INCLUDE_OV02_COMMAND_QUEUE_H

/* One queue entry, in bytes. */
#define COMMAND_QUEUE_ENTRY_BYTES 0x14

/* Command queue header: the cursor at +4 walks COMMAND_QUEUE_ENTRY_BYTES entries from entryStorage up to the limit at
 * +8. The queue of a battle unit sits at its +0x10. */
typedef struct CommandQueue {
    void *entryStorage;    /* +0x00 */
    int cursor;            /* +0x04 */
    int limit;             /* +0x08 */
    int entryCapacity;     /* +0x0C */
    int commandSteps;      /* +0x10: steps the running command has taken, 0 until its one-shot start */
    int commandWaitFrames; /* +0x14: frames the running command has waited */
} CommandQueue;

void x3_commandQueueInit(CommandQueue *queue, void *entryStorage, int entryCapacity);
void x3_commandQueueReset(CommandQueue *queue);
/* True once the cursor has passed the limit. */
int x3_commandQueueDone(CommandQueue *queue);
/* Takes the next entry and copies COMMAND_QUEUE_ENTRY_BYTES of command into it; a full queue or no command copies
 * nothing. */
void x3_commandQueuePush(CommandQueue *queue, const void *command);
void *x3_commandQueueNext(CommandQueue *queue);
void *x3_commandQueueAdvance(CommandQueue *queue);

#endif /* INCLUDE_OV02_COMMAND_QUEUE_H */
