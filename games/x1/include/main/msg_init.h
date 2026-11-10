#ifndef INCLUDE_MAIN_MSG_INIT_H
#define INCLUDE_MAIN_MSG_INIT_H

/* Message buffers: MSG_BUFFER_COUNT slots, each with a workspace of
 * MSG_BUFFER_WORKSPACE_SIZE bytes. MBUF_create keeps its table of entry pointers at
 * the start of the workspace, so the workspace follows a pointer in the record and
 * is aligned for one. */
#define MSG_BUFFER_COUNT 8
#define MSG_BUFFER_WORKSPACE_SIZE 0x800

typedef struct MsgBuffer {
    int active;
    unsigned int capacity;
    unsigned char **entry_table;
    unsigned char *x1_cursor;
    unsigned char workspace[MSG_BUFFER_WORKSPACE_SIZE];
} MsgBuffer;

/* The one word MSG_queuePop stores for a control code: the argument value for
 * codes 0x80, 0x82 and 0x83, or the text pointer for code 0x85. */
typedef union MsgQueueLabel {
    int value;
    const unsigned char *text;
} MsgQueueLabel;

typedef struct MsgQueue {
    unsigned char *buffer;
    unsigned char unmodeled_04[4];
    short head;
    short tail;
    short size;
    short count;
    short width;
    short last;
    short limit;
    unsigned char unmodeled_22[6];
    MsgQueueLabel label;
} MsgQueue;

typedef struct MsgQueueInfo {
    short count;
    short lines;
    short width;
} MsgQueueInfo;

struct TComponent;

/* Functions and data used by other translation units. */
void x1_MSG_init(void);
unsigned int x1_MSG_convert(unsigned char *destination, int capacity, const char *text, int length);
void x1_MSG_print2(struct TComponent *window, const char *text, int length);
int x1_MSG_getSize(const unsigned char *message);
void x1_MSG_queueGetInfo(MsgQueue *queue, MsgQueueInfo *info, unsigned char *x1_cursor);
int x1_MSG_queuePush(MsgQueue *queue, const unsigned char *text, int capacity, int length);
int x1_MSG_queuePop(MsgQueue *queue, unsigned char *destination, int limit);
void x1_MSG_queueReset(MsgQueue *queue, unsigned int flags);
int x1_MSG_copyln(char **destination, const char **source, int flags);

void x1_MBUF_init(void);
MsgBuffer *x1_MBUF_create(int entry_size, int entry_count);
MsgBuffer *x1_MBUF_create2(void);
void x1_MBUF_dispose(MsgBuffer *buffer);

/* Digit tables of the number formatting in main/twsys_init.c. */
extern char x1_digits[16];
extern char x1_radixTenTenths[100];
extern char x1_radixTenUnits[100];

#endif /* INCLUDE_MAIN_MSG_INIT_H */
