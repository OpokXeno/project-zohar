/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_SB_VM_H
#define INCLUDE_MAIN_SB_VM_H

/* Types owned by main/tu105 and shared with other TUs (unified 2026-11-20 from the TU-local copies; offsets measured
 * with the compiler). */

#include "shared.h"

/* One 0x10-byte message of a thread's queue (sbThreadEnqueue): the caller's
 * words, with sender replaced by the sending thread's value (-1 for none). */
typedef struct SbMessage SbMessage;

/* One native method record (12 bytes, the sbNativeOwnerAdd copy moves it whole): name, the function and the minimum
 * argument count that sbOpCallNative checks. */
typedef struct SbNativeMethod SbNativeMethod;

/* A thread's message queue (sbQueueGet, 0x114 bytes): a ring of message indices from
 * first to last, the read index head, the write index tail and the count used;
 * sbThreadEnqueue writes messages[tail], sbThreadDequeue reads messages[head]. */
typedef struct SbQueue SbQueue;

/* One 0x10-byte slot of a thread's slot table: key 0 marks a free slot.
 * sbThreadSlotStore copies whole slots; the rest of the slot is not read here. */
typedef struct SbSlot SbSlot;

/*
 * One 0x48-byte record of sbThreadTable: a script thread. image (+0x18) is its key
 * (0 marks a free record; sbFindThread matches it with value), pc is a byte offset
 * from the image's code, the operand stack (+0x20, stackLimit words) holds sp words
 * and the thread's locals, slots are its jump slots and queue (+0x30) its messages.
 */
typedef struct SbThread SbThread;

/* The SB image header (also the header of an SBL library image: the code table offset is then the offset of its entry
 * index array and the global section offset the offset of its entry data). Offsets count from the header: code table
 * +0x08, global section +0x0C (its first word is the offset of the values), string table +0x10 (read by vmStringGet),
 * name table +0x14, import section +0x18, keyed records +0x1C and the attached SBL library pointer +0x20. */
struct SbImageHeader {
    int magic;           /* +0x00: "SB  " (sbIsSbImage) or "SBL " (sbIsSblImage) */
    int flags;           /* +0x04 */
    int codeTableOffset; /* +0x08: offset of the code table (word 1 is the codeTableOffset position) */
    int globalSection;   /* +0x0C: offset of the global section (its first word is the offset of the values) */
    int stringTable;     /* +0x10: offset of the string table (read by vmStringGet) */
    int name_table;      /* +0x14: offset of the name table (sbNameTableFind) */
    int importSection;   /* +0x18: offset of the import section */
    int keyed_table;     /* +0x1C: offset of the keyed codeTableOffset table */
    /* +0x20: the SBL library image linked in (sbLibraryLink stores it). The header is file data with a 4-byte word
     * here, so the word holds the library's reference number (x3_sb_ref), read back with x3_sb_deref. */
    int library;
    unsigned char unmodeled_24[0x8]; /* +0x24 */
};

_Static_assert(sizeof(struct SbImageHeader) == 0x2C, "SbImageHeader is the 0x2C-byte header of the image file");

/* One 0x10-byte message of a thread's queue (sbThreadEnqueue): the caller's
 * words, with sender replaced by the sending thread's value (-1 for none). */
struct SbMessage {
    int kind;    /* +0x00 */
    int sender;  /* +0x04 */
    int args[2]; /* +0x08 */
};

/* A native method: it reads its arguments from the thread's stack (sb_natives.h) and returns its result, which
 * sbOpCallNative stores in the thread's result word. Setting *status to 1 makes the thread wait: the call repeats on
 * the next run with the arguments still on the stack. */
typedef int (*SbNativeFunc)(SbThread *thread, int *status);

/* One native method record (the sbNativeOwnerAdd copy moves it whole): name, the function and the minimum argument
 * count that sbOpCallNative checks. */
struct SbNativeMethod {
    const char *name;     /* a table ends with a null name */
    SbNativeFunc func;    /* the native */
    int minimumArguments; /* minimum argument count (checked by sbOpCallNative) */
};

/* A thread's message queue (sbQueueGet, 0x114 bytes): a ring of message indices from
 * first to last, the read index head, the write index tail and the count used;
 * sbThreadEnqueue writes messages[tail], sbThreadDequeue reads messages[head]. */
struct SbQueue {
    int ringFirstIndex;       /* +0x00 */
    int ringLastIndex;        /* +0x04 */
    int head;                 /* +0x08: read index */
    int tail;                 /* +0x0C: write index */
    int used;                 /* +0x10 */
    SbMessage messages[0x10]; /* +0x14: SB_QUEUE_LAST + 1 entries */
};

/* One 0x10-byte slot of a thread's slot table: key 0 marks a free slot.
 * sbThreadSlotStore copies whole slots; the rest of the slot is not read here. */
struct SbSlot {
    int key;    /* +0x00: 0 marks a free slot */
    int target; /* +0x04 */
    int low;    /* +0x08 */
    int high;   /* +0x0C */
};

/*
 * One 0x48-byte record of sbThreadTable: a script thread. image (+0x18) is its key
 * (0 marks a free record; sbFindThread matches it with value), pc is a byte offset
 * from the image's code, the operand stack (+0x20, stackLimit words) holds sp words
 * and the thread's locals, slots are its jump slots and queue (+0x30) its messages.
 */
struct SbThread {
    int pc;                      /* +0x00 */
    int sp;                      /* +0x04: stack words in use */
    int frame;                   /* +0x08: stack index of the local frame */
    int result;                  /* +0x0C: result word of the last native call (read by opcode 0x4B) */
    int jumpKey;                 /* +0x10: pending slot jump */
    int jumpPosition;            /* +0x14 */
    struct SbImageHeader *image; /* +0x18: key (0 marks a free record) */
    int entryPc;                 /* +0x1C */
    int *stack;                  /* +0x20 */
    unsigned char *tags;         /* +0x24: one byte per stack word */
    int stackLimit;              /* +0x28 */
    SbSlot *slots;               /* +0x2C */
    SbQueue *queue;              /* +0x30 */
    int status;                  /* +0x34: suspended bit 0x80000000 (not the image linked bit) */
    int wait[4];                 /* +0x38 */
};

/* One native owner record (12 bytes): owner name, its method table and the method count. */
typedef struct SbNativeOwner {
    const char *name;        /* +0x00 */
    SbNativeMethod *methods; /* +0x04 */
    int count;               /* +0x08 */
} SbNativeOwner;

extern SbNativeOwner x3_sbNativeOwners[];

/*
 * Registers a native owner: appends its methods (a table ending with a null name) to sbNativeMethodTable and
 * the owner to sbNativeOwners. Returns 0 when there are 128 owners or 1024 methods already.
 */
int x3_sbNativeOwnerAdd(const char *name, SbNativeMethod *methods);
int x3_sbThreadEnqueueByName(struct SbImageHeader *image, const char *name, SbMessage *message);

/* Address of the move script buffer of the robot battles (bat\robo_mvs.bin is read into it). */
u8 *x3_moveScriptBufferGet(void);

/* Runs one whole battle for the request in gBattleRequest (flag 1: E.S. battle, else normal battle; flag 0x10 is passed
   on): resets render and sound state, sets up the battle, runs it unless a soft reset was pressed, and returns when it
   is over. Not a soft reset. */
void x3_battleRequestRun(void);

#endif
