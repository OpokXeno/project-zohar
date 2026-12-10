/*
 * The SB script VM of overlay 01: thread records, operand stacks, image
 * headers ("SB  " / "SBL " magic), a 46-entry opcode table and a native
 * name table. A thread is one 0x40-byte SbThread record of sbThreadTable.
 */
#include "common.h"
#include "unaligned.h"
#include "shared.h"
#include "ov01/sb_vm.h"
#include "ov01/sb_natives.h"
#include "ov01/sb_push_const.h"
#include "x2_sb_ref.h"
#include "x2_original_defect.h"
#include "x2_release.h"
#include "x2_script_hooks.h"
#include "main/xgl_thread.h"

/*
 * The original stops for good in an empty endless loop where its script machine meets data it cannot run on (an image
 * of another kind, a library that is not one, a machine fault). Here the stop is reported and the game thread yields
 * every round instead, so the window, the overlay and the program's own turn go on and the problem can be read; the
 * game does not go on. The caller has reported the stop.
 */
static void sbStopForGood(void) {
    for (;;) {
        x2_xglSleep();
    }
}

static SbThread sbThreadTable[SB_THREAD_COUNT];

SbThread *x2_sbThreadTableGet(void) {
    return sbThreadTable;
}

static int sbFlags;
/* The per-thread areas: operand stack, slot table and message queue of thread index. */
static int sbStacks[SB_THREAD_COUNT][SB_STACK_WORDS];
static SbSlot sbSlotTables[SB_THREAD_COUNT][SB_SLOT_COUNT];
static SbQueue sbQueues[SB_THREAD_COUNT];

/* Frees every thread record and clears the per-thread areas and the native counts. */
void x2_sbInit(void) {
    int index;

    sbFlags = 0;
    for (index = SB_THREAD_COUNT - 1; index >= 0; index--) {
        sbThreadTable[index].image = 0;
    }
    memset(sbStacks, 0, sizeof(sbStacks));
    memset(sbSlotTables, 0, sizeof(sbSlotTables));
    memset(sbQueues, 0, sizeof(sbQueues));
    x2_sbResetNativeCounts();
}

/* A named table of native methods, registered by sbNativeOwnerAdd. */
typedef struct SbNativeOwner {
    const char *name;
    SbNativeMethod *methods;
    int count;
} SbNativeOwner;

#define SB_NATIVE_OWNER_MAX 0x600
#define SB_NATIVE_METHOD_MAX 0x800

static SbNativeOwner sbNativeOwners[SB_NATIVE_OWNER_MAX];
static int sbNativeOwnerCount;
static SbNativeMethod sbNativeMethods[SB_NATIVE_METHOD_MAX];
static int sbNativeMethodCount;

void x2_sbResetNativeCounts(void) {
    sbNativeMethodCount = 0;
    sbNativeOwnerCount = 0;
}

extern int (*x2_sbOpHandlers[])(SbThread *, int);
int x2_sbRun(SbThread *thread);
u16 x2_sbCodeU16(SbThread *thread, int index);
int x2_sbCodeS32(SbThread *thread, int index);
void x2_sbLocalSet(SbThread *thread, int index, int value);
int x2_sbStackPop(SbThread *thread);

void x2_sbRunAll(void) {
    int index;

    /* Debugger hook: where the pass starts (0, or the thread a stop inside the last pass left); -1 while the
     * machine is held, which runs no thread. */
    for (index = x2_script_hook_pass(); index >= 0 && index < SB_THREAD_COUNT; index++) {
        if (sbThreadTable[index].image != 0 && !(sbThreadTable[index].status & SB_THREAD_SUSPENDED)) {
            /* The debugger stopped the thread before an instruction: the pass ends here and goes on from this
             * thread when the machine is resumed. */
            if (x2_sbRun(&sbThreadTable[index]) != 0) {
                break;
            }
        }
    }
}

int x2_sbSlotJump(SbThread *thread);
int x2_sbStep(SbThread *thread);

/* Runs the thread until it yields or waits. Returns 1 when the debugger stopped it before an instruction. */
int x2_sbRun(SbThread *thread) {
    unsigned int available;

    available = (unsigned int)(thread->image->global_offset - thread->image->code_offset) >> 1;
    do {
        if ((int)available < thread->pc) {
            x2_sbFatal(thread);
        }
        x2_sbSlotJump(thread);
        /* Debugger hook: before the instruction at pc; nonzero holds the machine with it not yet run. */
        if (x2_script_hook_step(thread) != 0) {
            return 1;
        }
    } while (x2_sbStep(thread) == 0);
    return 0;
}

int x2_sbIsSbImage(struct SbImageHeader *header);
int x2_sbThreadStart(struct SbImageHeader *key, int entry);

/* Starts a thread at the image's entry; stops for good (sbStopForGood) on an image without the SB magic. The call sits
 * in a do/while(0) (as from a macro): the original calls sbThreadStart with jal, and gcc only builds a sibcall for a
 * call outside every loop statement, so each plain form gives a tail call. */
void x2_sbStartImage(struct SbImageHeader *image) {
    if (x2_sbIsSbImage(image) == 0) {
        X2_ORIGINAL_DEFECT(B2,
                           "sbStartImage: the image is not an SB image (a place without its script, or a damaged one)");
        sbStopForGood();
    }
    do {
        x2_sbThreadStart(image, image->entry);
    } while (0);
}

SbSlot *x2_sbSlotTableGet(int index) {
    return sbSlotTables[index];
}

/* The thread's slot with this key, or 0. */
SbSlot *x2_sbSlotFind(SbThread *thread, int key) {
    SbSlot *slot = thread->slots;
    int i;

    for (i = 0; i < SB_SLOT_COUNT; i++, slot++) {
        if (slot->key == key) {
            return slot;
        }
    }
    return 0;
}

/* Copies entry into the slot with its key, else into the first free slot;
 * returns 0 when the table is full. */
int x2_sbSlotStore(SbThread *thread, SbSlot *entry) {
    SbSlot *slot = x2_sbSlotFind(thread, entry->key);
    SbSlot *slots;
    int i;

    if (slot == 0) {
        slots = thread->slots;
        for (i = 0; i < SB_SLOT_COUNT; i++) {
            if (slots[i].key == 0) {
                slot = &slots[i];
                break;
            }
        }
    }
    if (slot != 0) {
        *slot = *entry;
        return 1;
    }
    return 0;
}

/* Frees the slot with this key; returns 0 when there is none. */
int x2_sbSlotRemove(SbThread *thread, int key) {
    SbSlot *slot = x2_sbSlotFind(thread, key);

    if (slot == 0) {
        return 0;
    }
    slot->key = 0;
    return 1;
}

/* Requests a jump to slot key at the current position (sbSlotJump runs it); natives
 * request SB_JUMP_ARGUMENTS when they get too few arguments. */
void x2_sbSlotJumpRequest(SbThread *thread, int key) {
    /* Detector hook: a request that the machine's guards raise (a division by zero, too few arguments). */
    x2_script_hook_jump_request(thread, key);
    thread->jumpKey = key;
    thread->jumpPosition = thread->pc;
}

void x2_sbSlotJumpUnhandledKey(SbThread *thread);

/* Runs the thread's pending slot jump (jumpKey at jumpPosition): an unknown key is
 * fatal; a position inside the slot's range jumps to its target. */
int x2_sbSlotJump(SbThread *thread) {
    int key;
    SbSlot *slot;
    int position;

    key = thread->jumpKey;
    if (key == 0) {
        return 0;
    }
    slot = x2_sbSlotFind(thread, key);
    if (slot == 0) {
        thread->pc = thread->jumpPosition;
        if (key < 3) {
            x2_sbSlotJumpUnhandledKey(thread);
        }
        x2_sbFatal(thread);
        return 1;
    }
    position = thread->jumpPosition;
    thread->jumpKey = 0;
    thread->jumpPosition = 0;
    if (position >= slot->low) {
        if (slot->high >= position) {
            thread->pc = slot->target;
            return 1;
        }
    }
    return 0;
}

void x2_sbSlotJumpUnhandledKey(SbThread *thread) {
    if (thread->jumpKey == 1) {
        return;
    }
    if (thread->jumpKey == 2) {
        x2_sbCodeS32(thread, thread->jumpPosition + 1);
    }
}

/* Fatal VM error (a pc past the code in sbRun, or a stack overflow or underflow): reports the thread, then
 * stops for good. */
void x2_sbFatal(SbThread *thread) {
    /* Debugger hook: the machine is about to stop for good; the hook reports where. */
    x2_script_hook_fatal(thread);
    x2_sbFatalReport(thread, thread->pc);
    sbStopForGood();
}

/* Registers the null-terminated method table methods under name: appends the methods to
 * sbNativeMethods and an owner record pointing at them. 0 when either table is full, else 1.
 * The counts are compared unsigned (sltiu); index carries the owner count into the last store. */
int x2_sbNativeOwnerAdd(const char *name, SbNativeMethod *methods) {
    int count;
    int index;

    if (!((unsigned int)sbNativeOwnerCount < SB_NATIVE_OWNER_MAX)) {
        return 0;
    }
    sbNativeOwners[sbNativeOwnerCount].name = name;
    sbNativeOwners[sbNativeOwnerCount].methods = &sbNativeMethods[sbNativeMethodCount];
    for (count = 0; methods[count].name != 0; count++) {
        if (!((unsigned int)sbNativeMethodCount < SB_NATIVE_METHOD_MAX)) {
            return 0;
        }
        sbNativeMethods[sbNativeMethodCount++] = methods[count];
    }
    index = sbNativeOwnerCount;
    sbNativeOwnerCount = index + 1;
    sbNativeOwners[index].count = count;
    return 1;
}

int x2_sbIsSbImage(struct SbImageHeader *header) {
    if (header == 0) {
        return 0;
    }
    return header->magic == 0x20204253;
}

int x2_sbIsSblImage(struct SbImageHeader *header) {
    if (header == 0) {
        return 0;
    }
    return header->magic == 0x204C4253;
}

/*
 * Links the library image (an SBL image) into image (sbLinkImage) and makes it the image's key table. Returns 0
 * when linking fails; stops for good on a library that is not an SBL image.
 */
int x2_sbLibraryLink(struct SbImageHeader *image, struct SbImageHeader *library) {
    if (x2_sbLinkImage(image, library) == 0) {
        return 0;
    }
    /* The Japanese release keeps script strings inline inside the SB image (no SBL files). */
    if (x2_release_is_japanese()) {
        return 1;
    }
    if (!x2_sbIsSblImage(library)) {
        X2_ORIGINAL_DEFECT(B2,
                           "sbLibraryLink: the library image is not an SBL image (a place without its language file)");
        sbStopForGood();
    }
    image->keys = x2_sb_ref(library);
    return 1;
}

/* Opcode whose operand is an import index until sbLinkImage replaces it with the native id. */
#define SB_OP_CALL_NATIVE 0x15
/* sbFlags bit: link an image even when natives are missing (their call opcodes are blanked out). */
#define SB_FLAG_ALLOW_MISSING_NATIVES 1
/* Native id stored for an import sbFindNative does not know (its own "not found" result). */
#define SB_NATIVE_MISSING (-1)

int x2_sbFlagsGet(void);

/*
 * Resolves the image's imports (owner name offset in the high half of each word, method name offset in the low
 * half, both into the name strings after the words) to native ids, then rewrites the import index of every
 * SB_OP_CALL_NATIVE in the code to the native id. Returns 0 when a native is missing and that is not allowed.
 */
/* An import word holds the offsets (from the name block) of its owner name in the high half and of its method
 * name in the low half. */
#define SB_IMPORT_OWNER_SHIFT 16
#define SB_IMPORT_METHOD_MASK 0xFFFF

int x2_sbLinkImage(struct SbImageHeader *image, struct SbImageHeader *library) {
    int operand;
    /* Taking the address up front puts operand on the stack before loop 1, so all its accesses share one form
     * and gcse keeps loop 1's value in the register of loop 2's sbOpLength argument ($5). */
    int *operandSlot = &operand;
    int *imports;
    char *names;
    u16 *code;
    u16 *arg;
    int count;
    int index;
    int length;
    u16 opcode;

    if (x2_sbIsSbImage(image) == 0) {
        X2_ORIGINAL_DEFECT(B2,
                           "sbLinkImage: the image is not an SB image (a place without its script, or a damaged one)");
        sbStopForGood();
    }
    if (image->flags & SB_IMAGE_LINKED) {
        return 1;
    }
    count = image->import_count;
    imports = (int *)((char *)image + image->import_offset);
    image->flags |= SB_IMAGE_LINKED;
    names = (char *)(imports + count);
    for (index = 0; index < count; index++) {
        int word = imports[index];

        operand = x2_sbFindNative(names + (word >> SB_IMPORT_OWNER_SHIFT), names + (word & SB_IMPORT_METHOD_MASK));
        if (operand < 0) {
            /* Detector hook: an import that no native table has. */
            x2_script_hook_native_missing(names + (word >> SB_IMPORT_OWNER_SHIFT), names + (word & SB_IMPORT_METHOD_MASK));
            /* if/else, not an early return: that form fills the delay slot of the return 0 branch with the -1 */
            if (x2_sbFlagsGet() & SB_FLAG_ALLOW_MISSING_NATIVES) {
                operand = SB_NATIVE_MISSING;
            } else {
                return 0;
            }
        }
        imports[index] = operand;
    }
    code = (u16 *)((char *)image + image->code_offset);
    length = (unsigned int)(image->global_offset - image->code_offset) / sizeof(u16);
    for (index = 0; index < length; index += x2_sbOpLength(opcode, operand)) {
        opcode = code[index];
        arg = &code[index + 1];
        UnalignedWordCopy(operandSlot, arg);
        if (opcode == SB_OP_CALL_NATIVE) {
            UnalignedWordCopy(arg, &imports[operand]);
            if (x2_sbFlagsGet() & SB_FLAG_ALLOW_MISSING_NATIVES) {
                if (imports[operand] == SB_NATIVE_MISSING) {
                    code[index] = 0;
                    arg[0] = 0;
                    code[index + 2] = 0;
                    code[index + 3] = 0;
                }
            }
        }
    }
    return 1;
}


/* The owner and the method name of a native id (the debugger's call record); 0 when the id names none. */
int x2_sbNativeName(int id, const char **owner, const char **method) {
    int owner_index = (int)((unsigned int)id >> 16);
    int method_index = id & 0xFFFF;

    if (owner_index >= sbNativeOwnerCount || method_index >= sbNativeOwners[owner_index].count) {
        return 0;
    }
    *owner = sbNativeOwners[owner_index].name;
    *method = sbNativeOwners[owner_index].methods[method_index].name;
    return 1;
}

/* Native id of a method: owner index in the high half, method index in the low
 * half; -1 when the owner or the method is not registered. */
int x2_sbFindNative(const char *ownerName, const char *methodName) {
    int owner;
    int method;

    for (owner = 0; owner < sbNativeOwnerCount; owner++) {
        if (strcmp(ownerName, sbNativeOwners[owner].name) == 0) {
            for (method = 0; method < sbNativeOwners[owner].count; method++) {
                if (strcmp(methodName, sbNativeOwners[owner].methods[method].name) == 0) {
                    return (owner << 16) + method;
                }
            }
        }
    }
    return -1;
}

int x2_sbFlagsGet(void) {
    return sbFlags;
}

void x2_sbFlagsSet(int bits) {
    sbFlags |= bits;
}

void x2_sbFlagsClear(int bits) {
    sbFlags &= ~bits;
}

int *x2_sbStackGet(int index);
SbSlot *x2_sbSlotTableGet(int index);
SbQueue *x2_sbQueueGet(int index);
void x2_sbQueueReset(SbThread *thread);

/* Starts a thread in the first free record: key and entry name it, the pc starts at entry. */
int x2_sbThreadStart(struct SbImageHeader *key, int entry) {
    SbThread *thread;
    int index;

    thread = sbThreadTable;
    for (index = 0; index < SB_THREAD_COUNT; index++) {
        if (thread->image == 0) {
            memset(thread->wait, 0, sizeof(thread->wait));
            thread->pc = entry;
            thread->frame = 3;
            thread->image = key;
            thread->value = entry;
            thread->sp = 0;
            thread->jumpKey = 0;
            thread->jumpPosition = 0;
            thread->stack = x2_sbStackGet(index);
            thread->stackLimit = SB_STACK_WORDS;
            thread->slots = x2_sbSlotTableGet(index);
            thread->queue = x2_sbQueueGet(index);
            memset(thread->slots, 0, sizeof(sbSlotTables[0]));
            x2_sbQueueReset(thread);
            thread->status = 0;
            /* Debugger hook: a thread record was filled. */
            x2_script_hook_thread_start(thread, index);
            return 1;
        }
        thread++;
    }
    return 0;
}

/* The thread record with this key and value, or 0. */
SbThread *x2_sbFindThread(struct SbImageHeader *key, int value) {
    int index;

    for (index = 0; index < SB_THREAD_COUNT; index++) {
        if (sbThreadTable[index].image == key && sbThreadTable[index].value == value) {
            return &sbThreadTable[index];
        }
    }
    return 0;
}

/* Frees the thread record with this key and value; 0 when there is none. */
int x2_sbThreadRelease(struct SbImageHeader *key, int value) {
    SbThread *thread = x2_sbFindThread(key, value);

    if (thread == 0) {
        return 0;
    }
    /* Debugger hook: the thread record is about to be freed. */
    x2_script_hook_thread_end(thread);
    thread->image = 0;
    return 1;
}

int x2_sbQueuePush(SbThread *thread);
SbMessage *x2_sbQueueEntryGet(SbThread *thread, int index);

/* Queues a copy of message on the thread with this key and value; sender, when
 * given, is named in the copy by its value. 0 when there is no such thread or
 * its queue is full. */
int x2_sbThreadEnqueue(struct SbImageHeader *key, int value, SbMessage *message, SbThread *sender) {
    SbThread *thread;
    SbMessage *entry;
    int index;

    thread = x2_sbFindThread(key, value);
    if (thread == 0) {
        return 0;
    }
    index = x2_sbQueuePush(thread);
    if (index == -1) {
        return 0;
    }
    entry = x2_sbQueueEntryGet(thread, index);
    *entry = *message;
    if (sender != 0) {
        entry->sender = sender->value;
    } else {
        entry->sender = -1;
    }
    return 1;
}

int x2_sbQueuePop(SbThread *thread);
int x2_sbQueueCountGet(SbThread *thread);

/* Dequeue side of sbThreadEnqueue: pops the next cursor index of the thread and takes its chain entry. */
SbMessage *x2_sbThreadDequeue(struct SbImageHeader *key, int value) {
    SbThread *thread;
    int index;

    thread = x2_sbFindThread(key, value);
    if (thread == 0) {
        return 0;
    }
    if (x2_sbQueueCountGet(thread) == 0) {
        return 0;
    }
    index = x2_sbQueuePop(thread);
    return x2_sbQueueEntryGet(thread, index);
}

/* The value of the image's name-table entry called name, or -1. */
int x2_sbNameTableFind(struct SbImageHeader *image, const char *name) {
    SbNameEntry *entries;
    char *base;
    int count;
    int index;

    index = 0;
    count = image->name_count;
    base = (char *)image + image->name_offset;
    entries = (SbNameEntry *)base;
    for (; index < count; index++) {
        if (strcmp(name, base + entries[index].name_offset) == 0) {
            return entries[index].value;
        }
    }
    return -1;
}

/* The name of the image's name-table entry with this value, or 0. */
char *x2_sbNameTableNameOf(struct SbImageHeader *image, int value) {
    SbNameEntry *entries;
    char *base;
    int count;
    int index;

    index = 0;
    count = image->name_count;
    base = (char *)image + image->name_offset;
    entries = (SbNameEntry *)base;
    for (; index < count; index++) {
        if (value == entries[index].value) {
            return base + entries[index].name_offset;
        }
    }
    return 0;
}

/* Enqueues a message on the thread at the entry the image's name table gives for name; 0 when
 * the name is not there. */
int x2_sbThreadEnqueueByName(struct SbImageHeader *image, const char *name, SbMessage *message) {
    int entry = x2_sbNameTableFind(image, name);

    if (entry == -1) {
        return 0;
    }
    return x2_sbThreadEnqueue(image, entry, message, 0);
}

void x2_sbThreadsRelease(struct SbImageHeader *key) {
    int index;

    for (index = 0; index < SB_THREAD_COUNT; index++) {
        if (sbThreadTable[index].image == key) {
            x2_sbThreadRelease(key, sbThreadTable[index].value);
        }
    }
}

/* Sets the suspended bit of the thread with this key and value; 0 when there is none. */
int x2_sbThreadSuspend(struct SbImageHeader *key, int value) {
    SbThread *thread = x2_sbFindThread(key, value);

    if (thread == 0) {
        return 0;
    }
    thread->status |= SB_THREAD_SUSPENDED;
    return 1;
}

void x2_sbThreadsSuspend(struct SbImageHeader *key) {
    int index;

    for (index = 0; index < SB_THREAD_COUNT; index++) {
        if (sbThreadTable[index].image == key) {
            x2_sbThreadSuspend(key, sbThreadTable[index].value);
        }
    }
}

/* Clears the suspended bit of the thread with this key and value; 0 when there is none. */
int x2_sbThreadResume(struct SbImageHeader *key, int value) {
    SbThread *thread = x2_sbFindThread(key, value);

    if (thread == 0) {
        return 0;
    }
    thread->status &= ~SB_THREAD_SUSPENDED;
    return 1;
}

void x2_sbThreadsResume(struct SbImageHeader *key) {
    int index;

    for (index = 0; index < SB_THREAD_COUNT; index++) {
        if (sbThreadTable[index].image == key) {
            x2_sbThreadResume(key, sbThreadTable[index].value);
        }
    }
}

SbQueue *x2_sbQueueGet(int index) {
    return &sbQueues[index];
}

void x2_sbQueueReset(SbThread *thread) {
    SbQueue *chain;

    chain = thread->queue;
    chain->last = SB_QUEUE_LAST;
    chain->first = 0;
    chain->tail = 0;
    chain->used = (chain->head = 0);
}

int x2_sbQueuePush(SbThread *thread) {
    SbQueue *cursor;
    int next;

    cursor = thread->queue;
    if (!(cursor->used < (cursor->last - cursor->first) + 1)) {
        return -1;
    }
    cursor->used = cursor->used + 1;
    next = cursor->tail + 1;
    cursor->tail = next;
    if (cursor->last < next) {
        cursor->tail = cursor->first;
    }
    return cursor->tail;
}

/* Takes the next index from the thread's cursor ring; -1 when it is empty. */
int x2_sbQueuePop(SbThread *thread) {
    SbQueue *cursor;
    int next;

    cursor = thread->queue;
    if (cursor->used <= 0) {
        return -1;
    }
    next = cursor->head + 1;
    cursor->used = cursor->used - 1;
    cursor->head = next;
    if (cursor->last < next) {
        cursor->head = cursor->first;
    }
    return cursor->head;
}

int x2_sbQueueCountGet(SbThread *thread) {
    return thread->queue->used;
}

SbMessage *x2_sbQueueEntryGet(SbThread *thread, int index) {
    return &thread->queue->messages[index];
}

int *x2_sbStackGet(int index) {
    return sbStacks[index];
}

u16 x2_sbCodeU16(SbThread *thread, int index) {
    struct SbImageHeader *layout;

    layout = thread->image;
    return ((u16 *)((unsigned char *)layout + layout->code_offset))[index];
}

/*
 * The 32-bit code word at halfword `index` of the code stream. It sits at a halfword position, so it is copied
 * bytewise (UnalignedWordCopy, see unaligned.h).
 */
int x2_sbCodeS32(SbThread *thread, int index) {
    struct SbImageHeader *layout;
    int value;

    layout = thread->image;
    UnalignedWordCopy(&value, (u16 *)((unsigned char *)layout + layout->code_offset) + index);
    return value;
}

int x2_sbGlobalGet(SbThread *thread, int index) {
    struct SbImageHeader *layout;

    layout = thread->image;
    return ((int *)((unsigned char *)layout + layout->global_offset))[index];
}

void x2_sbGlobalSet(SbThread *thread, int index, int value) {
    struct SbImageHeader *layout;

    layout = thread->image;
    ((int *)((unsigned char *)layout + layout->global_offset))[index] = value;
}

/* Local read: the locals sit in the operand stack, from word frame on. */
int x2_sbLocalGet(SbThread *thread, int index) {
    int *locals;

    locals = thread->stack + thread->frame;
    return locals[index];
}

/* Local write: word frame + index of the operand stack. */
void x2_sbLocalSet(SbThread *thread, int index, int value) {
    int *locals;

    locals = thread->stack + thread->frame;
    locals[index] = value;
}

/* Pushes value on the frame's operand stack; a full stack is fatal. */
void x2_sbStackPush(SbThread *thread, int value) {
    if (thread->sp >= thread->stackLimit) {
        x2_sbFatal(thread);
    }
    thread->stack[thread->sp++] = value;
}

int x2_sbStackPop(SbThread *thread) {
    int top;

    if (thread->sp <= 0) {
        x2_sbFatal(thread);
    }
    top = thread->sp - 1;
    thread->sp = top;
    return thread->stack[top];
}

/* Opcode with an operand list: one byte opcode word plus `count` words. */
#define SB_OP_SWITCH 0x25

extern signed char x2_sbOpLengths[];

/* Length of an instruction: from sbOpLengths, or 4 * count + 5 for SB_OP_SWITCH. */
int x2_sbOpLength(unsigned short opcode, int count) {
    if (opcode == SB_OP_SWITCH) {
        return count * 4 + 5;
    }
    return x2_sbOpLengths[opcode];
}

/* One step of the VM: fetch the opcode at pc and run its handler. */
int x2_sbStep(SbThread *thread) {
    unsigned int opcode;
    int saved_pc;
    int result;

    opcode = x2_sbCodeU16(thread, thread->pc);
    if (opcode < 0x2E) {
        saved_pc = thread->pc;
        result = x2_sbOpHandlers[opcode](thread, opcode);
        if (result == 1) {
            thread->status = result;
            thread->pc = saved_pc;
        } else {
            thread->status = 0;
        }
        if (result == 2) {
            thread->pc = thread->value;
        }
    } else {
        result = 2;
        x2_sbFatal(thread);
    }
    return result;
}

/* Opcode 0x00: no effect; advances past the opcode. */
int x2_sbOpNop(SbThread *thread, int opcode) {
    thread->pc += x2_sbOpLength(opcode & 0xFFFF, 0);
    return 0;
}

/* Operators of the sbOpBinary operand word. */
#define SB_BIN_ADD 1
#define SB_BIN_SUB 2
#define SB_BIN_MUL 3
#define SB_BIN_DIV 4
#define SB_BIN_MOD 5
#define SB_BIN_OR 6
#define SB_BIN_AND 7
#define SB_BIN_SHIFT_RIGHT 8
#define SB_BIN_SHIFT_LEFT 9
#define SB_BIN_NEG 10
#define SB_BIN_EQ 11
#define SB_BIN_GT 12
#define SB_BIN_LT 13
#define SB_BIN_GE 14
#define SB_BIN_LE 15
#define SB_BIN_NE 16
#define SB_BIN_LOGICAL_OR 17
#define SB_BIN_LOGICAL_AND 18

/* Opcode 0x01: pops the right and the left operand (only the right one for SB_BIN_NEG), applies the operator of
 * the operand word and pushes the result. A division or remainder by zero requests the SB_JUMP_ZERO_DIVIDE jump and
 * pushes 0; an unknown operator is fatal. */
int x2_sbOpBinary(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int right;
    int left;
    int result;
    int operation;

    opcode16 = opcode;
    operation = x2_sbCodeS32(thread, thread->pc + 1);
    if (operation == SB_BIN_NEG) {
        right = x2_sbStackPop(thread);
        left = 0;
    } else {
        right = x2_sbStackPop(thread);
        left = x2_sbStackPop(thread);
    }
    switch (operation) {
    case SB_BIN_ADD: result = left + right; break;
    case SB_BIN_SUB: result = left - right; break;
    case SB_BIN_MUL: result = left * right; break;
    case SB_BIN_DIV:
        if (right == 0) {
            result = 0;
            x2_sbSlotJumpRequest(thread, SB_JUMP_ZERO_DIVIDE);
            break;
        }
        result = left / right;
        break;
    case SB_BIN_MOD:
        if (right == 0) {
            result = 0;
            x2_sbSlotJumpRequest(thread, SB_JUMP_ZERO_DIVIDE);
            break;
        }
        result = left % right;
        break;
    case SB_BIN_OR: result = left | right; break;
    case SB_BIN_AND: result = left & right; break;
    case SB_BIN_SHIFT_RIGHT: result = left >> right; break;
    case SB_BIN_SHIFT_LEFT: result = left << right; break;
    case SB_BIN_NEG: result = -right; break;
    case SB_BIN_EQ: result = left == right; break;
    case SB_BIN_GT: result = left > right; break;
    case SB_BIN_LT: result = left < right; break;
    case SB_BIN_GE: result = left >= right; break;
    case SB_BIN_LE: result = left <= right; break;
    case SB_BIN_NE: result = left != right; break;
    case SB_BIN_LOGICAL_OR: result = left || right; break;
    case SB_BIN_LOGICAL_AND: result = left && right; break;
    default:
        x2_sbFatal(thread);
        result = 0;
        break;
    }
    x2_sbStackPush(thread, result);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

/* Opcode 0x02: no effect; skips the opcode and its operand word. */
int x2_sbOpNopOperand02(SbThread *thread, int opcode) {
    thread->pc += x2_sbOpLength(opcode & 0xFFFF, 0);
    return 0;
}

int x2_sbOpPushWord(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int operand;

    opcode16 = (unsigned short)opcode;
    operand = x2_sbCodeS32(thread, thread->pc + 1);
    x2_sbStackPush(thread, operand);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

/* Opcode 0x04: pushes the operand word after the opcode, as sbOpPushWord does. */
int x2_sbOpPushWord04(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int operand;

    opcode16 = (unsigned short)opcode;
    operand = x2_sbCodeS32(thread, thread->pc + 1);
    x2_sbStackPush(thread, operand);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

/* Opcode 0x05: no effect; skips the opcode and its operand word. */
int x2_sbOpNopOperand05(SbThread *thread, int opcode) {
    thread->pc += x2_sbOpLength(opcode & 0xFFFF, 0);
    return 0;
}

/* Opcode 0x06: pushes the operand word after the opcode, as sbOpPushWord does. */
int x2_sbOpPushWord06(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int operand;

    opcode16 = (unsigned short)opcode;
    operand = x2_sbCodeS32(thread, thread->pc + 1);
    x2_sbStackPush(thread, operand);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

/* Opcode 0x07: pushes the operand word after the opcode, as sbOpPushWord does. */
int x2_sbOpPushWord07(SbThread *thread, int opcode) {
    int opcode16;
    int operand;

    opcode16 = opcode & 0xFFFF;
    operand = x2_sbCodeS32(thread, thread->pc + 1);
    x2_sbStackPush(thread, operand);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

int x2_sbGlobalGet(SbThread *thread, int index);

int x2_sbOpPushGlobal(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int index;
    int value;

    opcode16 = (unsigned short)opcode;
    index = x2_sbCodeS32(thread, thread->pc + 1);
    value = x2_sbGlobalGet(thread, index);
    x2_sbStackPush(thread, value);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

int x2_sbLocalGet(SbThread *thread, int index);

int x2_sbOpPushLocal(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int index;
    int value;

    opcode16 = (unsigned short)opcode;
    index = x2_sbCodeS32(thread, thread->pc + 1);
    value = x2_sbLocalGet(thread, index);
    x2_sbStackPush(thread, value);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

void x2_sbGlobalSet(SbThread *thread, int index, int value);

int x2_sbOpStoreGlobal(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int index;
    int value;

    opcode16 = (unsigned short)opcode;
    index = x2_sbStackPop(thread);
    value = x2_sbStackPop(thread);
    x2_sbGlobalSet(thread, index, value);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

int x2_sbOpStoreLocal(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int index;
    int value;

    opcode16 = (unsigned short)opcode;
    index = x2_sbStackPop(thread);
    value = x2_sbStackPop(thread);
    x2_sbLocalSet(thread, index, value);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

/* Stores into a global like the plain store but leaves the value on the stack. */
int x2_sbOpStoreGlobalKeep(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int index;
    int value;

    opcode16 = (unsigned short)opcode;
    index = x2_sbStackPop(thread);
    value = x2_sbStackPop(thread);
    x2_sbGlobalSet(thread, index, value);
    thread->sp++;
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

/* Stores into a local like the plain store but leaves the value on the stack. */
int x2_sbOpStoreLocalKeep(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int index;
    int value;

    opcode16 = (unsigned short)opcode;
    index = x2_sbStackPop(thread);
    value = x2_sbStackPop(thread);
    x2_sbLocalSet(thread, index, value);
    thread->sp++;
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

int x2_sbOpJump(SbThread *thread, int opcode) {
    thread->pc = x2_sbCodeS32(thread, thread->pc + 1);
    return 0;
}

int x2_sbOpJumpIfZero(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int target;

    opcode16 = opcode;
    target = x2_sbCodeS32(thread, thread->pc + 1);
    if (x2_sbStackPop(thread) == 0) {
        thread->pc = target;
    } else {
        thread->pc += x2_sbOpLength(opcode16, 0);
    }
    return 0;
}

int x2_sbOpJumpIfNotZero(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int target;

    opcode16 = opcode;
    target = x2_sbCodeS32(thread, thread->pc + 1);
    if (x2_sbStackPop(thread) != 0) {
        thread->pc = target;
    } else {
        thread->pc += x2_sbOpLength(opcode16, 0);
    }
    return 0;
}

/*
 * Opcode 0x11: pushes a call frame header (return slot, saved frame, unused zero word)
 * and records the new frame index in the local at -1.
 */
int x2_sbOpEnterFrame(SbThread *thread, int opcode) {
    unsigned short opcode16;

    opcode16 = opcode;
    x2_sbStackPush(thread, 0);
    x2_sbStackPush(thread, thread->frame);
    x2_sbStackPush(thread, 0);
    x2_sbLocalSet(thread, -1, thread->sp);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

/* Opcode 0x12: call. Stores the return position in the frame's return slot and jumps to the operand. */
int x2_sbOpCall(SbThread *thread, int opcode) {
    thread->frame = x2_sbLocalGet(thread, -1);
    x2_sbLocalSet(thread, -3, thread->pc + 2);
    thread->pc = x2_sbCodeS32(thread, thread->pc + 1);
    return 0;
}

/* Opcode 0x13: return. Restores the stack depth, the saved frame and the pc from the frame header. */
int x2_sbOpReturn(SbThread *thread, int opcode) {
    unsigned short opcode16;

    opcode16 = opcode;
    if (thread->sp == 0) {
        x2_sbFatal(thread);
    }
    thread->sp = thread->frame;
    x2_sbStackPop(thread);
    thread->frame = x2_sbStackPop(thread);
    thread->pc = x2_sbStackPop(thread);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

/* Opcode 0x14: return with a value. The top of the stack survives the frame restore. */
int x2_sbOpReturnValue(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int returnValue;

    opcode16 = opcode;
    returnValue = x2_sbStackPop(thread);
    if (thread->sp == 0) {
        x2_sbFatal(thread);
    }
    thread->sp = thread->frame;
    x2_sbStackPop(thread);
    thread->frame = x2_sbStackPop(thread);
    thread->pc = x2_sbStackPop(thread);
    x2_sbStackPush(thread, returnValue);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

/* Native call opcode: the word after the opcode is the native id (sbFindNative).
 * Status 1 from the method repeats the opcode on the next run; otherwise the
 * arguments (a count word over two words per argument) are dropped and the
 * result is pushed. */
int x2_sbOpCallNative(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int id;
    int status;
    int result;
    int words;

    opcode16 = opcode;
    id = x2_sbCodeS32(thread, thread->pc + 1);
    status = 0;
    /* Debugger hook: the call record takes the native's name and arguments before the call. */
    x2_script_hook_native_begin(thread, id);
    result = sbNativeOwners[id >> 16].methods[id & 0xFFFF].func(thread, &status);
    /* Debugger hook: the call record takes the status and the result. */
    x2_script_hook_native_end(thread, status, result);
    if (status == 1) {
        return 1;
    }
    words = thread->stack[thread->sp - 1] * 2 + 1;
    thread->sp -= words;
    x2_sbStackPush(thread, result);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

int x2_sbOpSpawn(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int slot;

    opcode16 = (unsigned short)opcode;
    slot = x2_sbStackPop(thread);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return (x2_sbThreadStart(thread->image, slot) != 0) ? 0 : 2;
}

/* Kills the thread whose value is popped; 2 (stop) when the thread killed itself. */
int x2_sbOpKillThread(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int value;
    int result;

    opcode16 = (unsigned short)opcode;
    value = x2_sbStackPop(thread);
    thread->pc += x2_sbOpLength(opcode16, 0);
    result = x2_sbThreadRelease(thread->image, value);
    if (result != 0) {
        result = 2;
        if (thread->value != value) {
            result = 0;
        }
        return result;
    }
    return 2;
}

int x2_sbOpDup(SbThread *thread, int opcode) {
    int operand;

    operand = opcode & 0xFFFF;
    x2_sbStackPush(thread, thread->stack[thread->sp - 1]);
    thread->pc += x2_sbOpLength(operand, 0);
    return 0;
}

int x2_sbOpDrop(SbThread *thread, int opcode) {
    thread->sp -= 1;
    thread->pc += x2_sbOpLength(opcode & 0xFFFF, 0);
    return 0;
}

int x2_sbOpLoadGlobal(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int index;
    int value;

    opcode16 = (unsigned short)opcode;
    index = x2_sbStackPop(thread);
    value = x2_sbGlobalGet(thread, index);
    x2_sbStackPush(thread, value);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

int x2_sbOpLoadLocal(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int index;
    int value;

    opcode16 = (unsigned short)opcode;
    index = x2_sbStackPop(thread);
    value = x2_sbLocalGet(thread, index);
    x2_sbStackPush(thread, value);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

/* Opcode 0x1C: returns 2, which sbStep takes as a rewind of the pc to the thread entry. */
int x2_sbOpEnd(SbThread *thread, int opcode) {
    thread->pc += x2_sbOpLength(opcode & 0xFFFF, 0);
    return 2;
}

/* Opcode 0x1D: returns 3; sbStep keeps the advanced pc and the run stops for this frame. */
int x2_sbOpYield(SbThread *thread, int opcode) {
    thread->pc += x2_sbOpLength(opcode & 0xFFFF, 0);
    return 3;
}

int x2_sbOpWaitFrames(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int result;

    opcode16 = (unsigned short)opcode;
    if (thread->status == 0) {
        thread->wait[0] = x2_sbStackPop(thread);
        result = 1;
    } else {
        thread->wait[0] -= 1;
        if (thread->wait[0] <= 0) {
            result = 0;
            thread->pc += x2_sbOpLength(opcode16, 0);
        } else {
            result = 1;
        }
    }
    return result;
}

SbMessage *x2_sbThreadDequeue(struct SbImageHeader *key, int value);

/* Send opcode: pops a thread value and an entry index and queues that entry as a
 * message from this thread to the thread with the same key and the popped value. */
int x2_sbOpSend(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int value;
    SbMessage message;

    opcode16 = opcode;
    value = x2_sbStackPop(thread);
    /* The message is the four words from global index of the image (vmEntryGet). */
    message = *(SbMessage *)x2_vmEntryGet(thread, x2_sbStackPop(thread));
    x2_sbThreadEnqueue(thread->image, value, &message, thread);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

/* Receive opcode: pops a thread value and an entry index, takes the next message
 * of the thread with the same key and that value into the entry and pushes 1, or
 * pushes 0 when there is none. */
int x2_sbOpReceive(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int value;
    SbMessage *out;
    SbMessage *message;
    int found;

    opcode16 = opcode;
    value = x2_sbStackPop(thread);
    out = x2_vmEntryGet(thread, x2_sbStackPop(thread));
    message = x2_sbThreadDequeue(thread->image, value);
    if (message != 0) {
        *out = *message;
        found = 1;
    } else {
        found = 0;
    }
    x2_sbStackPush(thread, found);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

int x2_sbOpIncGlobal(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int index;
    int value;

    opcode16 = (unsigned short)opcode;
    index = x2_sbStackPop(thread);
    value = x2_sbGlobalGet(thread, index);
    x2_sbGlobalSet(thread, index, value + 1);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

int x2_sbOpIncLocal(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int index;
    int value;

    opcode16 = (unsigned short)opcode;
    index = x2_sbStackPop(thread);
    value = x2_sbLocalGet(thread, index);
    x2_sbLocalSet(thread, index, value + 1);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

int x2_sbOpDecGlobal(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int index;
    int value;

    opcode16 = (unsigned short)opcode;
    index = x2_sbStackPop(thread);
    value = x2_sbGlobalGet(thread, index);
    x2_sbGlobalSet(thread, index, value - 1);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

int x2_sbOpDecLocal(SbThread *thread, int opcode) {
    unsigned short opcode16;
    int index;
    int value;

    opcode16 = (unsigned short)opcode;
    index = x2_sbStackPop(thread);
    value = x2_sbLocalGet(thread, index);
    x2_sbLocalSet(thread, index, value - 1);
    thread->pc += x2_sbOpLength(opcode16, 0);
    return 0;
}

/* Switch opcode: pops a value and looks it up by binary search in the sorted
 * (value, target) pairs after the opcode (count at +1, default target at +3,
 * pair i at +5 + 4 * i); the pc moves to the matching or the default target. */
int x2_sbOpSwitch(SbThread *thread, int opcode) {
    int low;
    int high;
    int mid;
    int key;
    int value;

    low = 0;
    key = x2_sbStackPop(thread);
    high = x2_sbCodeS32(thread, thread->pc + 1);
    while (low < high) {
        mid = (low + high) / 2;
        value = x2_sbCodeS32(thread, thread->pc + mid * 4 + 5);
        if (value < key) {
            low = mid + 1;
        } else if (key < value) {
            high = mid;
        } else {
            thread->pc = x2_sbCodeS32(thread, thread->pc + mid * 4 + 7);
            return 0;
        }
    }
    thread->pc = x2_sbCodeS32(thread, thread->pc + 3);
    return 0;
}

/* Length in halfwords of each instruction, opcode included (sbOpLength); 0 for the variable-length switch. */
signed char x2_sbOpLengths[48] = {
    1, 3, 3, 3, 3, 3, 3, 3, 3, 3, 1, 1, 1, 1, 3, 3, 3, 1, 3, 1, 1, 3, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
};

/* Handler of each opcode, indexed by opcode (sbStep). */
int (*x2_sbOpHandlers[46])(SbThread *, int) = {
    x2_sbOpNop,
    x2_sbOpBinary,
    x2_sbOpNopOperand02,
    x2_sbOpPushWord,
    x2_sbOpPushWord04,
    x2_sbOpNopOperand05,
    x2_sbOpPushWord06,
    x2_sbOpPushWord07,
    x2_sbOpPushGlobal,
    x2_sbOpPushLocal,
    x2_sbOpStoreGlobal,
    x2_sbOpStoreLocal,
    x2_sbOpStoreGlobalKeep,
    x2_sbOpStoreLocalKeep,
    x2_sbOpJump,
    x2_sbOpJumpIfZero,
    x2_sbOpJumpIfNotZero,
    x2_sbOpEnterFrame,
    x2_sbOpCall,
    x2_sbOpReturn,
    x2_sbOpReturnValue,
    x2_sbOpCallNative,
    x2_sbOpSpawn,
    x2_sbOpKillThread,
    x2_sbOpDup,
    x2_sbOpDrop,
    x2_sbOpLoadGlobal,
    x2_sbOpLoadLocal,
    x2_sbOpEnd,
    x2_sbOpYield,
    x2_sbOpWaitFrames,
    x2_sbOpSend,
    x2_sbOpReceive,
    x2_sbOpIncGlobal,
    x2_sbOpIncLocal,
    x2_sbOpDecGlobal,
    x2_sbOpDecLocal,
    x2_sbOpSwitch,
    x2_sbPushConst0,
    x2_sbPushConst0Op27,
    x2_sbPushConst1,
    x2_sbPushConst2,
    x2_sbPushConst3,
    x2_sbPushConst4,
    x2_sbPushConst5,
    x2_sbPushConst6,
};
