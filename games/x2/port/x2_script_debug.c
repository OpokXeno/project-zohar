/* A debugger for the SB script machine. See x2_script_debug.h. */
#include "x2_script_debug.h"

#include "x2_detectors.h"
#include "x2_sb_ref.h"
#include "x2_script_flags.h"
#include "x2_script_hooks.h"
#include "ov01/sb_vm.h"

#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zlog.h"
#include "zohar/zrt.h"
#include "zohar/zscript_inspect.h"
#include "zohar/zstr.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* x2_sbNameTableFind (ov01/sb_vm.c): the value of an image's name-table entry called name, or -1. */
int x2_sbNameTableFind(struct SbImageHeader *image, const char *name);

#define OP_COUNT 46
#define OP_JUMP 14
#define OP_JUMP_IF_ZERO 15
#define OP_JUMP_IF_NOT_ZERO 16
#define OP_CALL 18
#define OP_CALL_NATIVE 21
#define OP_WAIT_FRAMES 30
#define OP_SWITCH 37
#define BREAK_MAX 8
#define IMAGE_MAX 48
#define FRAME_MAX 16
#define TRACE_TEXT 160
/* The most halfwords of code that a listing walks through. */
#define LISTING_MAX 65536

static const char *const kOpNames[OP_COUNT] = {
    "nop",        "binary",     "nop2",       "push",       "push4",    "nop5",      "push6",      "push7",
    "push_global", "push_local", "store_global", "store_local", "store_global_keep", "store_local_keep", "jump",
    "jump_if_zero", "jump_if_not_zero", "enter_frame", "call",   "return",  "return_value", "call_native",
    "spawn",      "kill_thread", "dup",       "drop",       "load_global", "load_local", "end",      "yield",
    "wait_frames", "send",      "receive",    "inc_global", "inc_local", "dec_global", "dec_local", "switch",
    "push_0",     "push_0b",    "push_1",     "push_2",     "push_3",   "push_4",    "push_5",     "push_6"};

/* ---- State ---- */

typedef enum BreakKind { BREAK_POSITION, BREAK_NATIVE, BREAK_NAME } BreakKind;

typedef struct Breakpoint {
    BreakKind kind;
    int image;      /* BREAK_POSITION: the image number, 0 for any */
    int position;   /* BREAK_POSITION */
    char owner[40]; /* BREAK_NATIVE */
    char name[64];  /* BREAK_NATIVE, BREAK_NAME */
} Breakpoint;

typedef struct TraceEntry {
    unsigned int serial;
    unsigned int frame;
    int thread;
    int image;
    int id;
    int status;
    int result;
    int done;
    char text[TRACE_TEXT];
} TraceEntry;

static char sBreakText[160];
static Breakpoint sBreaks[BREAK_MAX];
static int sBreakCount;
static int sStopped;
static int sStopThread = -1;
static int sResume;
static int sRelease; /* a step lets the next pass run while the machine stays stopped */
static int sBudget = -1; /* instructions the machine may still run after a step, -1 without a limit */
static int sIgnoreThread = -1;
static int sIgnorePosition = -1;
static unsigned int sHits, sPasses, sHeld;
static unsigned long sNativeCalls, sSteps;
static const struct SbImageHeader *sImages[IMAGE_MAX];
static unsigned int sImageUsed[IMAGE_MAX];
static unsigned int sImageClock;
static int sImageCount;
static const struct SbThread *sLastRun;
static unsigned long sRunSteps;

static TraceEntry sTrace[X2_SCRIPT_TRACE_SIZE];
static unsigned int sTraceTotal;
static int sTraceOn;
static TraceEntry sPending;
static int sPendingOpen;
static int sWaitPosition[SB_THREAD_COUNT];
static int sNativeRunning[SB_THREAD_COUNT]; /* the id + 1 of the native each thread is calling now, 0 for none */

static unsigned int sFaults;
static char sLastFault[200];

/* ---- Reading the machine ---- */

struct SbThread *x2_script_thread_next(const struct SbThread *after) {
    SbThread *table = x2_sbThreadTableGet();
    int i = after == 0 ? 0 : (int)(after - table) + 1;

    for (; i < SB_THREAD_COUNT; i++) {
        if (table[i].image != 0)
            return &table[i];
    }
    return 0;
}

int x2_script_thread_index(const struct SbThread *thread) {
    SbThread *table = x2_sbThreadTableGet();

    if (thread < table || thread >= table + SB_THREAD_COUNT)
        return -1;
    return (int)(thread - table);
}

int x2_script_thread_valid(const struct SbThread *thread) {
    return x2_script_thread_index(thread) >= 0 && thread->image != 0;
}

static int image_is_live(const struct SbImageHeader *image) {
    const SbThread *thread;

    if (image == 0)
        return 0;
    for (thread = x2_script_thread_next(0); thread != 0; thread = x2_script_thread_next(thread)) {
        if (thread->image == image)
            return 1;
    }
    return 0;
}

int x2_script_image_number(const struct SbImageHeader *image) {
    int i, free_slot = -1, dead_slot = -1, oldest_slot = 0;

    if (image == 0)
        return 0;
    for (i = 0; i < sImageCount; i++) {
        if (sImages[i] == image) {
            sImageUsed[i] = ++sImageClock;
            return i + 1;
        }
        if (sImages[i] == 0 && free_slot < 0)
            free_slot = i;
    }
    if (free_slot >= 0) {
        sImages[free_slot] = image;
        sImageUsed[free_slot] = ++sImageClock;
        return free_slot + 1;
    }
    if (sImageCount < IMAGE_MAX) {
        sImages[sImageCount] = image;
        sImageUsed[sImageCount] = ++sImageClock;
        return ++sImageCount;
    }
    /* Full: reclaim a slot whose image no live thread uses, or the oldest one. */
    for (i = 0; i < IMAGE_MAX; i++) {
        if (!image_is_live(sImages[i])) {
            sImages[i] = 0;
            if (dead_slot < 0)
                dead_slot = i;
        }
        if (sImageUsed[i] < sImageUsed[oldest_slot])
            oldest_slot = i;
    }
    i = dead_slot >= 0 ? dead_slot : oldest_slot;
    sImages[i] = image;
    sImageUsed[i] = ++sImageClock;
    return i + 1;
}

struct SbImageHeader *x2_script_image_by_number(int number) {
    if (number < 1 || number > sImageCount || sImages[number - 1] == 0)
        return 0;
    if (!image_is_live(sImages[number - 1])) {
        sImages[number - 1] = 0;
        return 0;
    }
    return (struct SbImageHeader *)sImages[number - 1];
}

static const unsigned char *code_of(const struct SbImageHeader *image) {
    return (const unsigned char *)image + image->code_offset;
}

/* The halfwords of code of an image. */
static int code_length(const struct SbImageHeader *image) {
    return (image->global_offset - image->code_offset) / 2;
}

static int code_halfword(const struct SbImageHeader *image, int position) {
    unsigned short value;

    memcpy(&value, code_of(image) + (size_t)position * 2, sizeof(value));
    return value;
}

static int code_word(const struct SbImageHeader *image, int position) {
    int value;

    memcpy(&value, code_of(image) + (size_t)position * 2, sizeof(value));
    return value;
}

int x2_script_opcode_at(const struct SbThread *thread, int position) {
    if (thread->image == 0 || position < 0 || position >= code_length(thread->image))
        return -1;
    return code_halfword(thread->image, position);
}

void x2_script_position_text(const struct SbImageHeader *image, int position, char *text, size_t size) {
    const SbNameEntry *entries;
    const char *base;
    int best = -1, i;

    if (text == 0 || size == 0)
        return;
    if (image == 0) {
        snprintf(text, size, "0x%x", (unsigned int)position);
        return;
    }
    entries = (const SbNameEntry *)((const char *)image + image->name_offset);
    base = (const char *)entries;

    for (i = 0; i < image->name_count; i++) {
        if (entries[i].value <= position && (best < 0 || entries[i].value > entries[best].value))
            best = i;
    }
    if (best < 0)
        snprintf(text, size, "0x%x", (unsigned int)position);
    else if (entries[best].value == position)
        snprintf(text, size, "%s", base + entries[best].name_offset);
    else
        snprintf(text, size, "%s+0x%x", base + entries[best].name_offset, (unsigned int)(position - entries[best].value));
}

int x2_script_native_at(const struct SbThread *thread, int position, const char **owner, const char **method) {
    if (x2_script_opcode_at(thread, position) != OP_CALL_NATIVE)
        return 0;
    return x2_sbNativeName(code_word(thread->image, position + 1), owner, method);
}

int x2_script_native_running(const struct SbThread *thread, const char **owner, const char **method) {
    int index = x2_script_thread_index(thread);

    return index >= 0 && sNativeRunning[index] != 0 && x2_sbNativeName(sNativeRunning[index] - 1, owner, method);
}

void x2_script_state_text(const struct SbThread *thread, char *text, size_t size) {
    const char *owner, *method;
    int op;

    if (thread->status & SB_THREAD_SUSPENDED) {
        snprintf(text, size, "suspended");
        return;
    }
    op = x2_script_opcode_at(thread, thread->pc);
    if (!(thread->status & 1)) {
        snprintf(text, size, "running");
    } else if (x2_script_native_at(thread, thread->pc, &owner, &method)) {
        snprintf(text, size, "waiting: %s.%s", owner, method);
    } else if (op == OP_WAIT_FRAMES) {
        snprintf(text, size, "sleeping %d frames", thread->wait[0]);
    } else {
        snprintf(text, size, "waiting");
    }
}

int x2_script_frames(const struct SbThread *thread, int *positions, int *bases, int max) {
    int count = 0;
    int frame = thread->frame;

    if (thread->stack == 0 || max <= 0)
        return 0;
    positions[count] = thread->pc;
    bases[count++] = frame;
    /* A frame's header lies in front of its locals: the position it returns to, the caller's frame. The
     * frame at 3 is the first one (its header holds the first call); it names itself as the caller. The walk is a
     * best effort: the code of the thread's own level, before its first call, has no frame of its own. */
    while (count < max && count < FRAME_MAX && frame >= 3 && frame <= thread->sp) {
        int returns = thread->stack[frame - 3];
        int caller = thread->stack[frame - 2];

        if (returns <= 0)
            break;
        positions[count] = returns;
        bases[count++] = caller;
        if (caller == frame || caller < 3 || caller > thread->sp)
            break;
        frame = caller;
    }
    return count;
}

static void operand_text(const struct SbThread *thread, int position, int op, char *out, size_t size) {
    const struct SbImageHeader *image = thread->image;
    char place[64];
    const char *owner, *method;
    int word;

    out[0] = 0;
    if (op == OP_SWITCH) {
        snprintf(out, size, "%d cases, default 0x%x", code_word(image, position + 1), (unsigned int)code_word(image, position + 3));
        return;
    }
    if (x2_sbOpLength((unsigned short)op, 0) < 3)
        return;
    word = code_word(image, position + 1);
    if (op == OP_CALL_NATIVE && x2_sbNativeName(word, &owner, &method)) {
        snprintf(out, size, "%s.%s", owner, method);
    } else if (op == OP_JUMP || op == OP_JUMP_IF_ZERO || op == OP_JUMP_IF_NOT_ZERO || op == OP_CALL) {
        x2_script_position_text(image, word, place, sizeof(place));
        snprintf(out, size, "0x%x (%s)", (unsigned int)word, place);
    } else {
        snprintf(out, size, "%d", word);
    }
}

int x2_script_instruction_text(const struct SbThread *thread, int position, char *name, size_t name_size,
                               char *operands, size_t operands_size) {
    int op = x2_script_opcode_at(thread, position);
    int length;

    name[0] = 0;
    operands[0] = 0;
    if (op < 0)
        return 0;
    snprintf(name, name_size, "%s", op < OP_COUNT ? kOpNames[op] : "??");
    if (op >= OP_COUNT)
        return 1;
    length = x2_sbOpLength((unsigned short)op, op == OP_SWITCH ? code_word(thread->image, position + 1) : 0);
    operand_text(thread, position, op, operands, operands_size);
    return length > 0 ? length : 1;
}

/* ---- The breakpoint ---- */

static int parse_number(const char *text, int *value) {
    char *end;
    long number = strtol(text, &end, 0);

    if (end == text || *end != 0)
        return 0;
    *value = (int)number;
    return 1;
}

/* One place of the list: false when it is not understood. */
static int parse_place(const char *word, Breakpoint *out) {
    const char *dot;
    const char *at;

    memset(out, 0, sizeof(*out));
    if (word[0] == 0)
        return 0;
    at = strchr(word, '@');
    if (at != 0) {
        int image = 0;

        out->kind = BREAK_POSITION;
        if (at != word) {
            if (strncmp(word, "img", 3) != 0)
                return 0;
            {
                char number[16];
                size_t length = (size_t)(at - word - 3);

                if (length == 0 || length >= sizeof(number))
                    return 0;
                memcpy(number, word + 3, length);
                number[length] = 0;
                if (!parse_number(number, &image) || image < 1)
                    return 0;
            }
        }
        out->image = image;
        return parse_number(at + 1, &out->position) && out->position >= 0;
    }
    dot = strchr(word, '.');
    if (dot != 0) {
        size_t owner_length = (size_t)(dot - word);

        if (owner_length == 0 || owner_length >= sizeof(out->owner) || dot[1] == 0 || strlen(dot + 1) >= sizeof(out->name))
            return 0;
        out->kind = BREAK_NATIVE;
        memcpy(out->owner, word, owner_length);
        snprintf(out->name, sizeof(out->name), "%s", dot + 1);
        return 1;
    }
    if (strlen(word) >= sizeof(out->name))
        return 0;
    out->kind = BREAK_NAME;
    snprintf(out->name, sizeof(out->name), "%s", word);
    return 1;
}

int x2_script_debug_set_break(const char *text) {
    Breakpoint list[BREAK_MAX];
    int count = 0;
    char copy[sizeof(sBreakText)];
    char *word;
    char *save = 0;

    if (text == 0)
        text = "";
    if (strlen(text) >= sizeof(copy))
        return -1;
    snprintf(copy, sizeof(copy), "%s", text);
    for (word = strtok_r(copy, ",", &save); word != 0; word = strtok_r(0, ",", &save)) {
        while (*word == ' ')
            word++;
        if (*word == 0)
            continue;
        if (count >= BREAK_MAX || !parse_place(word, &list[count]))
            return -1;
        count++;
    }
    memcpy(sBreaks, list, sizeof(Breakpoint) * (size_t)count);
    sBreakCount = count;
    snprintf(sBreakText, sizeof(sBreakText), "%s", count > 0 ? text : "");
    sIgnoreThread = -1;
    return count;
}

const char *x2_script_debug_break(void) {
    return sBreakText;
}

static int place_matches(const Breakpoint *place, const struct SbThread *thread) {
    const char *owner, *method;

    switch (place->kind) {
    case BREAK_POSITION:
        return thread->pc == place->position &&
               (place->image == 0 || place->image == x2_script_image_number(thread->image));
    case BREAK_NATIVE:
        return x2_script_native_at(thread, thread->pc, &owner, &method) && strcmp(owner, place->owner) == 0 &&
               strcmp(method, place->name) == 0;
    default:
        if (x2_script_native_at(thread, thread->pc, &owner, &method) && strcmp(method, place->name) == 0)
            return 1;
        return x2_sbNameTableFind(thread->image, place->name) == thread->pc;
    }
}

static int break_hit(const struct SbThread *thread) {
    int i;

    for (i = 0; i < sBreakCount; i++) {
        if (place_matches(&sBreaks[i], thread))
            return 1;
    }
    return 0;
}

/* ---- The stop ---- */

int x2_script_debug_stopped(void) {
    return sStopped;
}

void x2_script_debug_pause(void) {
    sStopped = 1;
    sStopThread = -1;
    sRelease = 0;
}

/* A thread that is still where the stop happened does not hit its breakpoint again. */
static void ignore_stop_place(void) {
    SbThread *table = x2_sbThreadTableGet();

    if (sStopThread >= 0 && table[sStopThread].image != 0) {
        sIgnoreThread = sStopThread;
        sIgnorePosition = table[sStopThread].pc;
    } else {
        sIgnoreThread = -1;
    }
}

void x2_script_debug_resume(void) {
    if (sStopped)
        ignore_stop_place();
    sStopped = 0;
    sRelease = 0;
    sBudget = -1;
}

void x2_script_debug_step_frame(void) {
    if (!sStopped)
        return;
    ignore_stop_place();
    sRelease = 1;
    sBudget = -1;
}

void x2_script_debug_step_instructions(int count) {
    if (!sStopped || count < 1)
        return;
    sRelease = 1;
    sBudget = count;
    sIgnoreThread = -1;
}

struct SbThread *x2_script_debug_stopped_thread(void) {
    SbThread *table = x2_sbThreadTableGet();

    if (!sStopped || sStopThread < 0 || table[sStopThread].image == 0)
        return 0;
    return &table[sStopThread];
}

unsigned int x2_script_debug_hit_count(void) {
    return sHits;
}

unsigned int x2_script_debug_pass_count(void) {
    return sPasses;
}

unsigned int x2_script_debug_held_count(void) {
    return sHeld;
}

unsigned long x2_script_native_calls(void) {
    return sNativeCalls;
}

unsigned long x2_script_steps(void) {
    return sSteps;
}

static void stop_before(const struct SbThread *thread) {
    sStopped = 1;
    sStopThread = x2_script_thread_index(thread);
    sResume = sStopThread;
    sRelease = 0;
    sBudget = -1;
}

/* ---- The hooks ---- */

int x2_script_hook_pass(void) {
    int first;

    if (sStopped) {
        if (!sRelease) {
            /* Held: the instructions of a step that the last pass did not use are dropped. */
            sBudget = -1;
            sHeld++;
            return -1;
        }
        /* A step: this pass runs, and the machine stays stopped. */
        sRelease = 0;
    }
    sPasses++;
    first = sResume;
    sResume = 0;
    sLastRun = 0;
    return first;
}

int x2_script_hook_step(struct SbThread *thread) {
    int index;

    sSteps++;
    if (thread != sLastRun) {
        sLastRun = thread;
        sRunSteps = 0;
    }
    if (++sRunSteps == X2_SCRIPT_NO_YIELD_STEPS)
        x2_detect_script_no_yield(x2_script_image_number(thread->image), thread->pc);
    if (sBreakCount == 0 && sBudget < 0 && sIgnoreThread < 0)
        return 0;
    index = x2_script_thread_index(thread);
    if (sBudget == 0) {
        stop_before(thread);
        return 1;
    }
    if (sBudget > 0) {
        sBudget--;
        return 0;
    }
    if (sIgnoreThread >= 0 && index == sIgnoreThread && thread->pc != sIgnorePosition)
        sIgnoreThread = -1;
    if (sBreakCount > 0 && break_hit(thread) && !(index == sIgnoreThread && thread->pc == sIgnorePosition)) {
        sHits++;
        stop_before(thread);
        return 1;
    }
    return 0;
}

/* ---- The record of native calls ---- */

void x2_script_trace_enable(int enabled) {
    sTraceOn = enabled != 0;
}

int x2_script_trace_enabled(void) {
    return sTraceOn;
}

void x2_script_trace_clear(void) {
    sTraceTotal = 0;
    memset(sTrace, 0, sizeof(sTrace));
}

unsigned int x2_script_trace_total(void) {
    return sTraceTotal;
}

int x2_script_trace_line(unsigned int serial, char *text, size_t size, unsigned int *frame, int *thread, int *image) {
    const TraceEntry *entry;

    if (serial >= sTraceTotal || sTraceTotal - serial > X2_SCRIPT_TRACE_SIZE)
        return 0;
    entry = &sTrace[serial % X2_SCRIPT_TRACE_SIZE];
    snprintf(text, size, "%s", entry->text);
    if (frame != 0)
        *frame = entry->frame;
    if (thread != 0)
        *thread = entry->thread;
    if (image != 0)
        *image = entry->image;
    return 1;
}

/* Appends formatted text to a buffer. */
static void append(char *text, size_t size, const char *format, ...) {
    size_t used = strlen(text);
    va_list args;

    if (used + 1 >= size)
        return;
    va_start(args, format);
    vsnprintf(text + used, size - used, format, args);
    va_end(args);
}

void x2_script_hook_native_begin(struct SbThread *thread, int id) {
    const char *owner = "?", *method = "?";
    int count, k, sp = thread->sp, index = x2_script_thread_index(thread);

    if (index >= 0)
        sNativeRunning[index] = id + 1;
    if (!sTraceOn) {
        sPendingOpen = 0;
        return;
    }
    memset(&sPending, 0, sizeof(sPending));
    sPending.frame = (unsigned int)zrt_clock_frame_count();
    sPending.thread = x2_script_thread_index(thread);
    sPending.image = x2_script_image_number(thread->image);
    sPending.id = id;
    sPendingOpen = 1;
    x2_sbNativeName(id, &owner, &method);
    snprintf(sPending.text, sizeof(sPending.text), "%s.%s(", owner, method);
    count = sp > 0 ? thread->stack[sp - 1] : 0;
    if (count < 0 || count > 16 || sp < 1 + 2 * count) {
        append(sPending.text, sizeof(sPending.text), "bad count %d", count);
        return;
    }
    for (k = 1; k <= count; k++) {
        int low = thread->stack[sp - 3 - 2 * (count - k)];
        int high = thread->stack[sp - 2 - 2 * (count - k)];

        if (k > 1)
            append(sPending.text, sizeof(sPending.text), ", ");
        if (low >= 0x10000 || low < -0x10000)
            append(sPending.text, sizeof(sPending.text), "0x%x", (unsigned int)low);
        else
            append(sPending.text, sizeof(sPending.text), "%d", low);
        if (high != 0)
            append(sPending.text, sizeof(sPending.text), ":0x%x", (unsigned int)high);
    }
}

void x2_script_hook_native_end(struct SbThread *thread, int status, int result) {
    int index = x2_script_thread_index(thread);
    TraceEntry *entry;
    int fresh = 1;

    /* A native that waits is called again every frame: the first call counts, not the repeats. */
    if (index >= 0) {
        sNativeRunning[index] = 0;
        if (status == 1) {
            fresh = sWaitPosition[index] != thread->pc;
            sWaitPosition[index] = thread->pc;
        } else {
            sWaitPosition[index] = -1;
        }
    }
    if (fresh)
        sNativeCalls++;
    if (!sPendingOpen)
        return;
    sPendingOpen = 0;
    if (!fresh)
        return;
    append(sPending.text, sizeof(sPending.text), status == 1 ? ") waits" : ") = %d", result);
    sPending.status = status;
    sPending.result = result;
    sPending.done = 1;
    entry = &sTrace[sTraceTotal % X2_SCRIPT_TRACE_SIZE];
    *entry = sPending;
    entry->serial = sTraceTotal++;
}

void x2_script_hook_thread_start(struct SbThread *thread, int index) {
    x2_script_image_number(thread->image);
    if (index >= 0 && index < SB_THREAD_COUNT) {
        sWaitPosition[index] = -1;
        sNativeRunning[index] = 0;
    }
}

void x2_script_hook_thread_end(struct SbThread *thread) {
    int index = x2_script_thread_index(thread);

    if (index >= 0) {
        sWaitPosition[index] = -1;
        sNativeRunning[index] = 0;
    }
}

/* ---- Faults ---- */

static void thread_place(const struct SbThread *thread, char *text, size_t size) {
    char place[64];

    if (thread->image != 0) {
        x2_script_position_text(thread->image, thread->pc, place, sizeof(place));
        snprintf(text, size, "thread %d, img%d at %s (0x%x)", x2_script_thread_index(thread),
                 x2_script_image_number(thread->image), place, (unsigned int)thread->pc);
    } else {
        snprintf(text, size, "thread %d", x2_script_thread_index(thread));
    }
}

static void note_fault(const char *what, const struct SbThread *thread) {
    char place[120];

    thread_place(thread, place, sizeof(place));
    sFaults++;
    snprintf(sLastFault, sizeof(sLastFault), "%s: %s", what, place);
}

void x2_script_hook_jump_request(struct SbThread *thread, int key) {
    const char *what = key == SB_JUMP_ZERO_DIVIDE ? "a division by zero" : key == SB_JUMP_ARGUMENTS ? "too few arguments for a native" : "a jump request";

    note_fault(what, thread);
    zlog_write(zlog_channel("x2.script"), ZLOG_WARN, "%s", sLastFault);
    x2_detect_script_guard(sLastFault);
}

void x2_script_hook_fatal(struct SbThread *thread) {
    note_fault("the machine stops", thread);
    zlog_write(zlog_channel("x2.script"), ZLOG_ERROR, "%s (sp %d of %d, frame %d)", sLastFault, thread->sp,
               thread->stackLimit, thread->frame);
    x2_detect_script_fatal(sLastFault);
}

void x2_script_hook_native_missing(const char *owner, const char *method) {
    x2_detect_native_missing(owner, method);
}

unsigned int x2_script_fault_count(void) {
    return sFaults;
}

const char *x2_script_last_fault(void) {
    return sLastFault;
}

void x2_script_debug_reset(void) {
    memset(sImages, 0, sizeof(sImages));
    memset(sImageUsed, 0, sizeof(sImageUsed));
    sImageClock = 0;
    sImageCount = 0;
    x2_sb_ref_reset();
    x2_script_trace_clear();
    sPendingOpen = 0;
    sStopped = 0;
    sStopThread = -1;
    sResume = 0;
    sRelease = 0;
    sBudget = -1;
    sIgnoreThread = -1;
    sBreakCount = 0;
    sBreakText[0] = 0;
    sHits = sPasses = sHeld = 0;
    sNativeCalls = sSteps = 0;
    sFaults = 0;
    sLastFault[0] = 0;
    sLastRun = 0;
    memset(sWaitPosition, 0xFF, sizeof(sWaitPosition));
    memset(sNativeRunning, 0, sizeof(sNativeRunning));
}

/* ---- The overlay's script panels (zohar/zscript_inspect.h) ---- */

static ZscriptThread inspect_first(void *user) {
    (void)user;
    return x2_script_thread_next(0);
}

static ZscriptThread inspect_next(void *user, ZscriptThread thread) {
    (void)user;
    return x2_script_thread_next((const struct SbThread *)thread);
}

static bool inspect_valid(void *user, ZscriptThread thread) {
    (void)user;
    return x2_script_thread_valid((const struct SbThread *)thread) != 0;
}

static bool inspect_info(void *user, ZscriptThread handle, ZscriptThreadInfo *out) {
    const SbThread *thread = (const SbThread *)handle;
    int positions[FRAME_MAX], bases[FRAME_MAX];
    char place[64];
    int image = x2_script_image_number(thread->image);
    int depth = x2_script_frames(thread, positions, bases, FRAME_MAX);

    (void)user;
    memset(out, 0, sizeof(*out));
    out->kind = "script";
    out->has_object = false;
    out->has_method = thread->image != 0;
    snprintf(out->object_class, sizeof(out->object_class), "img%d", image);
    snprintf(out->method_class, sizeof(out->method_class), "img%d", image);
    x2_script_position_text(thread->image, thread->value, place, sizeof(place));
    snprintf(out->method, sizeof(out->method), "%s", place);
    x2_script_state_text(thread, out->state_text, sizeof(out->state_text));
    out->state = (thread->status & SB_THREAD_SUSPENDED) ? ZSCRIPT_THREAD_IDLE
                 : (thread->status & 1)                 ? ZSCRIPT_THREAD_WAITING
                                                        : ZSCRIPT_THREAD_RUNNING;
    out->depth = depth;
    out->position = thread->pc;
    out->raw_flags = (unsigned)thread->status;
    {
        const char *owner, *method;

        if ((thread->status & 1) && x2_script_native_at(thread, thread->pc, &owner, &method))
            snprintf(out->callee, sizeof(out->callee), "%s.%s", owner, method);
    }
    return true;
}

static bool inspect_frame(void *user, ZscriptThread handle, int level, ZscriptFrameInfo *out) {
    const SbThread *thread = (const SbThread *)handle;
    int positions[FRAME_MAX], bases[FRAME_MAX];
    int depth = x2_script_frames(thread, positions, bases, FRAME_MAX);
    int image = x2_script_image_number(thread->image);
    char place[64];

    (void)user;
    if (level < 0 || level >= depth)
        return false;
    /* Level 0 is the outermost frame, the last one found. */
    out->position = positions[depth - 1 - level];
    x2_script_position_text(thread->image, out->position, place, sizeof(place));
    snprintf(out->method_class, sizeof(out->method_class), "img%d", image);
    snprintf(out->method, sizeof(out->method), "%s", place);
    return true;
}

static int inspect_disassemble(void *user, ZscriptThread handle, int before, int after, ZscriptLine *lines, int max,
                               char *note, size_t note_size) {
    static int starts[LISTING_MAX];
    const SbThread *thread = (const SbThread *)handle;
    int length, position, count = 0, current = 0, first, last, written = 0, i;

    (void)user;
    if (thread->image == 0) {
        snprintf(note, note_size, "the thread has no image");
        return 0;
    }
    length = code_length(thread->image);
    for (position = 0; position < length && count < LISTING_MAX;) {
        char name[32], operands[8];
        int step = x2_script_instruction_text(thread, position, name, sizeof(name), operands, sizeof(operands));

        starts[count] = position;
        if (position <= thread->pc)
            current = count;
        count++;
        position += step > 0 ? step : 1;
    }
    if (count == 0) {
        snprintf(note, note_size, "the image has no code");
        return 0;
    }
    first = current - before > 0 ? current - before : 0;
    last = current + after < count - 1 ? current + after : count - 1;
    for (i = first; i <= last && written < max; i++) {
        ZscriptLine *line = &lines[written++];

        line->position = (uint32_t)starts[i];
        line->current = i == current;
        x2_script_instruction_text(thread, starts[i], line->name, sizeof(line->name), line->operands,
                                   sizeof(line->operands));
    }
    return written;
}

static bool inspect_frame_slots(void *user, ZscriptThread handle, int *locals, int *stack) {
    const SbThread *thread = (const SbThread *)handle;

    (void)user;
    if (thread->stack == 0 || thread->frame < 0 || thread->frame > thread->sp)
        return false;
    *locals = thread->sp - thread->frame;
    *stack = thread->sp;
    return true;
}

static void inspect_slot_text(void *user, ZscriptThread handle, ZscriptSlots slots, int index, char *text, size_t size) {
    const SbThread *thread = (const SbThread *)handle;
    int at = slots == ZSCRIPT_LOCALS ? thread->frame + index : index;
    int value;
    float number;

    (void)user;
    text[0] = 0;
    if (thread->stack == 0 || at < 0 || at >= thread->stackLimit)
        return;
    value = thread->stack[at];
    memcpy(&number, &value, sizeof(number));
    snprintf(text, size, "%d  0x%08x  %g", value, (unsigned int)value, (double)number);
}

static unsigned inspect_error_count(void *user) {
    (void)user;
    return x2_script_fault_count();
}

static const char *inspect_last_error(void *user) {
    (void)user;
    return x2_script_last_fault();
}

static void inspect_set_break(void *user, const char *name) {
    (void)user;
    if (x2_script_debug_set_break(name) < 0)
        zlog_write(zlog_channel("x2.script"), ZLOG_WARN, "the breakpoint '%s' is not understood", name != 0 ? name : "");
}

static const char *inspect_break_name(void *user) {
    (void)user;
    return x2_script_debug_break();
}

static unsigned inspect_break_hits(void *user) {
    (void)user;
    return x2_script_debug_hit_count();
}

static bool inspect_stopped(void *user) {
    (void)user;
    return x2_script_debug_stopped() != 0;
}

static void inspect_stop(void *user) {
    (void)user;
    x2_script_debug_pause();
}

static void inspect_resume(void *user) {
    (void)user;
    x2_script_debug_resume();
}

static void inspect_step(void *user) {
    (void)user;
    x2_script_debug_step_frame();
}

static ZscriptThread inspect_stopped_thread(void *user) {
    (void)user;
    return x2_script_debug_stopped_thread();
}

static void inspect_trace_enable(void *user, bool on) {
    (void)user;
    x2_script_trace_enable(on ? 1 : 0);
}

static unsigned inspect_trace_total(void *user) {
    (void)user;
    return x2_script_trace_total();
}

static bool inspect_trace_line(void *user, unsigned serial, char *text, size_t size, bool *implemented) {
    (void)user;
    *implemented = true;
    return x2_script_trace_line(serial, text, size, 0, 0, 0) != 0;
}

static void inspect_trace_clear(void *user) {
    (void)user;
    x2_script_trace_clear();
}

/* ---- The memory panel: an image's globals and a thread's stack ---- */

static int sMemoryImage;
static int sMemoryThread;
static int sMemoryFirstRow;

static const char *text(const char *key) {
    return zstr_get(key);
}

/* Writes a sentence of the language file with {1} to {4} filled from numbers. */
static void say(const char *key, int a, int b, int c, int d) {
    const char *source = text(key);
    const int args[4] = {a, b, c, d};
    char out[256];
    size_t used = 0;

    while (*source && used + 12 < sizeof(out)) {
        if (source[0] == '{' && source[1] >= '1' && source[1] <= '4' && source[2] == '}') {
            used += (size_t)snprintf(out + used, sizeof(out) - used, "%d", args[source[1] - '1']);
            source += 3;
        } else {
            out[used++] = *source++;
        }
    }
    out[used] = 0;
    zdbg_text("%s", out);
}

/* The words of an image's global table: from its offset to the next table of the image. */
static int globals_end(const struct SbImageHeader *image) {
    int end = image->name_offset;

    if (image->import_offset > image->global_offset && (end <= image->global_offset || image->import_offset < end))
        end = image->import_offset;
    return end > image->global_offset ? end : image->global_offset;
}

static void draw_memory(void *user) {
    const struct SbImageHeader *image;
    const SbThread *thread;
    int words, i, shown = 0;

    (void)user;
    if (x2_script_thread_next(0) == 0) {
        zdbg_text("%s", text("x2.debug.script.no_machine"));
        return;
    }
    if (zdbg_collapsing_header(text("x2.debug.script.globals"), true)) {
        const SbThread *stopped = x2_script_debug_stopped_thread();

        zdbg_input_int(text("x2.debug.script.image"), &sMemoryImage);
        zdbg_same_line();
        zdbg_help_mark(text("x2.debug.script.image.help"));
        if (sMemoryImage < 1 && stopped != 0)
            sMemoryImage = x2_script_image_number(stopped->image);
        image = x2_script_image_by_number(sMemoryImage);
        if (image == 0 && x2_script_thread_next(0) != 0)
            image = x2_script_thread_next(0)->image;
        if (image == 0) {
            zdbg_text("%s", text("x2.debug.script.no_image"));
        } else {
            words = (globals_end(image) - image->global_offset) / 4;
            say("x2.debug.script.globals.sentence", x2_script_image_number(image), words, image->name_count,
                image->import_count);
            zdbg_input_int(text("x2.debug.script.first_row"), &sMemoryFirstRow);
            if (sMemoryFirstRow < 0)
                sMemoryFirstRow = 0;
            if (zdbg_begin_table("script_globals", 4, 220.0f)) {
                const int *table = (const int *)((const char *)image + image->global_offset);

                zdbg_table_column(text("x2.debug.script.col.index"));
                zdbg_table_column(text("x2.debug.script.col.int"));
                zdbg_table_column(text("x2.debug.script.col.hex"));
                zdbg_table_column(text("x2.debug.script.col.float"));
                zdbg_table_headers();
                for (i = sMemoryFirstRow; i < words && shown < 64; i++, shown++) {
                    float number;

                    memcpy(&number, &table[i], sizeof(number));
                    zdbg_table_next_row();
                    zdbg_table_next_column();
                    zdbg_text("%d", i);
                    zdbg_table_next_column();
                    zdbg_text("%d", table[i]);
                    zdbg_table_next_column();
                    zdbg_text("0x%08x", (unsigned int)table[i]);
                    zdbg_table_next_column();
                    zdbg_text("%g", (double)number);
                }
                zdbg_end_table();
            }
        }
    }
    if (zdbg_collapsing_header(text("x2.debug.script.stack"), true)) {
        zdbg_input_int(text("x2.debug.script.thread"), &sMemoryThread);
        if (sMemoryThread < 0 || sMemoryThread >= SB_THREAD_COUNT)
            sMemoryThread = 0;
        thread = &x2_sbThreadTableGet()[sMemoryThread];
        if (thread->image == 0) {
            zdbg_text("%s", text("x2.debug.script.no_thread"));
        } else {
            say("x2.debug.script.stack.sentence", sMemoryThread, thread->sp, thread->stackLimit, thread->frame);
            if (zdbg_begin_table("script_stack", 3, 220.0f)) {
                zdbg_table_column(text("x2.debug.script.col.index"));
                zdbg_table_column(text("x2.debug.script.col.int"));
                zdbg_table_column(text("x2.debug.script.col.hex"));
                zdbg_table_headers();
                for (i = 0; i < thread->sp && i < thread->stackLimit; i++) {
                    zdbg_table_next_row();
                    zdbg_table_next_column();
                    zdbg_text("%d%s", i, i == thread->frame ? " <" : "");
                    zdbg_table_next_column();
                    zdbg_text("%d", thread->stack[i]);
                    zdbg_table_next_column();
                    zdbg_text("0x%08x", (unsigned int)thread->stack[i]);
                }
                zdbg_end_table();
            }
        }
    }
}

/* ---- Actions ---- */

static int run_break(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int count = x2_script_debug_set_break(texts[0]);

    (void)user;
    (void)values;
    if (count < 0) {
        snprintf(result, size, "The breakpoint '%s' is not understood: use NAME, OWNER.NAME, @POS or imgN@POS, separated by commas.", texts[0]);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (count == 0)
        snprintf(result, size, "The breakpoint is cleared.");
    else
        snprintf(result, size, "%d breakpoint place(s) set: %s.", count, texts[0]);
    return Z_OK;
}

static int run_stop(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)values;
    (void)texts;
    x2_script_debug_pause();
    snprintf(result, size, "The script machine stops at its next pass.");
    return Z_OK;
}

static int run_resume(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)values;
    (void)texts;
    x2_script_debug_resume();
    snprintf(result, size, "The script machine runs.");
    return Z_OK;
}

static int run_step(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)texts;
    if (!x2_script_debug_stopped()) {
        snprintf(result, size, "The script machine is not stopped.");
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (values[0] == 0) {
        x2_script_debug_step_frame();
        snprintf(result, size, "The script machine runs one pass and stops.");
    } else {
        x2_script_debug_step_instructions(values[0]);
        snprintf(result, size, "The script machine runs %d instruction(s) and stops.", values[0]);
    }
    return Z_OK;
}

static int run_trace(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)texts;
    x2_script_trace_enable(values[0]);
    snprintf(result, size, "The record of native calls is %s.", values[0] ? "on" : "off");
    return Z_OK;
}

/* Writes the threads and the last native calls to the log. */
static int run_dump(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    const SbThread *thread;
    int count = 0;
    unsigned int serial, total = x2_script_trace_total();

    (void)user;
    (void)texts;
    for (thread = x2_script_thread_next(0); thread != 0; thread = x2_script_thread_next(thread)) {
        char state[96], place[64];

        x2_script_state_text(thread, state, sizeof(state));
        x2_script_position_text(thread->image, thread->pc, place, sizeof(place));
        zlog_write(zlog_channel("x2.script"), ZLOG_INFO, "thread %d img%d entry 0x%x pc 0x%x (%s) sp %d/%d frame %d: %s",
                   x2_script_thread_index(thread), x2_script_image_number(thread->image), (unsigned int)thread->value,
                   (unsigned int)thread->pc, place, thread->sp, thread->stackLimit, thread->frame, state);
        count++;
    }
    for (serial = total > (unsigned)values[0] ? total - (unsigned)values[0] : 0; serial < total; serial++) {
        char line[TRACE_TEXT];

        if (x2_script_trace_line(serial, line, sizeof(line), 0, 0, 0))
            zlog_write(zlog_channel("x2.script"), ZLOG_INFO, "call %u: %s", serial, line);
    }
    snprintf(result, size, "%d thread(s) written to the log, %u native call(s) recorded, the machine is %s.", count, total,
             x2_script_debug_stopped() ? "stopped" : "running");
    return Z_OK;
}

static void add_action(const char *id, const char *label, const char *help, const ZdbgParam *params, int count,
                       int (*run)(void *, const int *, const char *const *, char *, size_t)) {
    ZdbgActionDesc a;

    memset(&a, 0, sizeof(a));
    a.id = id;
    a.label_key = label;
    a.help_key = help;
    a.audience = ZDBG_FOR_DEVELOPER;
    a.params = params;
    a.param_count = count;
    a.safe_point = ZDBG_AT_ANY_FRAME;
    a.run = run;
    zdbg_add_action(&a);
}

void x2_script_debug_register(void) {
    static const ZdbgParam break_params[] = {{"places", ZDBG_PARAM_TEXT, 0, 0, 0, 0}};
    static const ZdbgParam step_params[] = {{"count", ZDBG_PARAM_INT, 0, 100000, 0, 0}};
    static const ZdbgParam trace_params[] = {{"on", ZDBG_PARAM_BOOL, 0, 0, 1, 0}};
    static const ZdbgParam dump_params[] = {{"calls", ZDBG_PARAM_INT, 0, X2_SCRIPT_TRACE_SIZE, 0, 0}};
    ZscriptInspect table;
    ZdbgPanelDesc panel;

    memset(&table, 0, sizeof(table));
    /* One logic frame every two fields of 59.94 a second. */
    table.frames_per_second = 30000.0 / 1001.0;
    table.first_thread = inspect_first;
    table.next_thread = inspect_next;
    table.thread_valid = inspect_valid;
    table.thread_info = inspect_info;
    table.frame_info = inspect_frame;
    table.disassemble = inspect_disassemble;
    table.frame_slots = inspect_frame_slots;
    table.slot_text = inspect_slot_text;
    table.error_count = inspect_error_count;
    table.last_error = inspect_last_error;
    table.set_break = inspect_set_break;
    table.break_name = inspect_break_name;
    table.break_hits = inspect_break_hits;
    table.stopped = inspect_stopped;
    table.stop = inspect_stop;
    table.resume = inspect_resume;
    table.step = inspect_step;
    table.stopped_thread = inspect_stopped_thread;
    table.trace_enable = inspect_trace_enable;
    table.trace_total = inspect_trace_total;
    table.trace_kept = X2_SCRIPT_TRACE_SIZE;
    table.trace_line = inspect_trace_line;
    table.trace_clear = inspect_trace_clear;
    zscript_inspect_register("x2", &table);
    x2_script_flags_register();

    memset(&panel, 0, sizeof(panel));
    panel.id = "x2.script_memory";
    panel.title_key = "x2.debug.panel.script_memory";
    panel.group = ZDBG_GROUP_SCRIPTS;
    panel.audience = ZDBG_FOR_DEVELOPER;
    panel.help_key = "x2.debug.panel.script_memory.help";
    panel.draw = draw_memory;
    zdbg_add_panel(&panel);

    add_action("x2.script_break", "Set the script breakpoint",
               "x2.script_break places=NAME,OWNER.NAME,@POS,imgN@POS: stops the script machine before the native, the entry or the code position; empty clears.",
               break_params, 1, run_break);
    add_action("x2.script_stop", "Stop the script machine", "Stops the script machine at its next pass; the rest of the game goes on.", 0, 0,
               run_stop);
    add_action("x2.script_resume", "Run the script machine", "Runs the stopped script machine again.", 0, 0, run_resume);
    add_action("x2.script_step", "Step the script machine",
               "While stopped: count 0 runs one pass (one frame), count N runs N instructions.", step_params, 1, run_step);
    add_action("x2.script_trace", "Record the native calls", "Switches the record of the scripts' native calls on or off.",
               trace_params, 1, run_trace);
    add_action("x2.script_dump", "Write the script threads to the log",
               "Writes every thread (image, entry, position, stack, state) and the last calls (calls=N) to the log.",
               dump_params, 1, run_dump);
}
