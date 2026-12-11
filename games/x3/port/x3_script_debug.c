/* A debugger for the SB script machine of Episode III. See x3_script_debug.h. */
#include "x3_script_debug.h"

#include "x3_detectors.h"
#include "x3_script_flags.h"
#include "x3_script_hooks.h"
#include "main/sb_vm.h"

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

/* x3_sbOpLength (main/sb_vm.c): the length in bytes of an instruction. Opcode 98, the switch, takes its case count. */
int x3_sbOpLength(unsigned char opcode, int operandCount);

#define OP_COUNT 99
#define OP_PUSH_STRING_WIDE 37
#define OP_PUSH_STRING 38
#define OP_PUSH_ENTRY_WIDE 34
#define OP_PUSH_ENTRY 35
#define OP_JUMP 65
#define OP_JUMP_IF_ZERO 66
#define OP_JUMP_IF_NOT_ZERO 67
#define OP_CALL_WIDE 69
#define OP_CALL 70
#define OP_CALL_NATIVE_WIDE 73
#define OP_CALL_NATIVE 74
#define OP_WAIT_FRAMES 91
#define OP_SWITCH 98
#define BREAK_MAX 8
#define IMAGE_MAX 48
#define FRAME_MAX 16
#define TRACE_TEXT 160
/* The image bit that sbImageLinkImports sets: the import words then hold native ids, not name offsets. */
#define IMAGE_LINKED 0x80000000u
#define SUSPENDED 0x80000000u

static const char *const kOpNames[OP_COUNT] = {
    "nop", "negate", "add", "sub", "mul", "div", "mod", "or", "and", "shr", "shl", "eq", "gt", "lt", "ge", "le", "ne",
    "lor", "land", "push32", "push8", "push16", "push_m1", "push_0", "push_1", "push_2", "push_3", "push_4", "push_5",
    "push_6", "push_7", "push_8", "push_u16", "push_u8", "push_entry16", "push_entry8", "push_null", "push_str16",
    "push_str8", "push_t3_16", "push_t3_8", "push_global16_t1", "push_global16_t2", "push_global16_t3",
    "push_global16_t4", "push_global16_t5", "push_global8_t1", "push_global8_t2", "push_global8_t3",
    "push_global8_t4", "push_global8_t5", "push_local16_t1", "push_local16_t2", "push_local16_t3", "push_local16_t4",
    "push_local16_t5", "push_local8_t1", "push_local8_t2", "push_local8_t3", "push_local8_t4", "push_local8_t5",
    "assign_global", "assign_local", "store_global_keep", "store_local_keep", "jump", "jump_if_zero",
    "jump_if_not_zero", "enter_frame", "call16", "call8", "return", "return_value", "call_native16", "call_native8",
    "push_result", "spawn", "kill_thread", "drop", "push_global_ix_t1", "push_global_ix_t2", "push_global_ix_t3",
    "push_global_ix_t4", "push_global_ix_t5", "push_local_ix_t1", "push_local_ix_t2", "push_local_ix_t3",
    "push_local_ix_t4", "push_local_ix_t5", "rewind", "yield", "wait_frames", "send", "receive", "inc_global",
    "inc_local", "dec_global", "dec_local", "switch",
};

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
static int sStopThread = -1; /* the table index of the thread the machine stopped in front of */
static int sResume;          /* the table index of the thread the next pass starts at */
static int sRelease;         /* a step lets the next pass run while the machine stays stopped */
static int sBudget = -1;     /* instructions the machine may still run after a step, -1 without a limit */
static int sIgnoreThread = -1;
static int sIgnorePosition = -1;
static unsigned int sHits, sPasses, sHeld;
static unsigned long sNativeCalls, sSteps;
static const struct SbImageHeader *sImages[IMAGE_MAX];
static unsigned int sImageSeen[IMAGE_MAX];
static unsigned int sImageTick;
static int sImageCount;
static const struct SbThread *sLastRun;
static unsigned long sRunSteps;

static TraceEntry sTrace[X3_SCRIPT_TRACE_SIZE];
static unsigned int sTraceTotal;
static int sTraceOn;
static TraceEntry sPending;
static int sPendingOpen;
static int sWaitPosition[X3_SB_THREAD_COUNT];
static int sNativeRunning[X3_SB_THREAD_COUNT]; /* the id + 1 of the native each thread is calling now, 0 for none */

static unsigned int sFaults;
static char sLastFault[200];

/* ---- Reading the image ----
 *
 * Every table of an image is addressed by an offset from the header. The code table has three words: the offset of
 * the code stream (from the code table), the position the first thread starts at and the highest position a thread
 * may reach. The name table has two: the offset of its entries (from the table) and their number, and an entry is
 * the offset of its name (from the first entry) and the code position. The import section has the offset of its
 * words and their number. The string table has the offset of its index words and the number of strings. */

typedef struct NameEntry {
    int name_offset;
    int position;
} NameEntry;

static const int *table_of(const struct SbImageHeader *image, int offset) {
    return offset > 0 ? (const int *)((const char *)image + offset) : 0;
}

static int name_count(const struct SbImageHeader *image) {
    const int *table = table_of(image, image->name_table);

    return table != 0 && table[1] > 0 ? table[1] : 0;
}

static const NameEntry *name_entries(const struct SbImageHeader *image) {
    const int *table = table_of(image, image->name_table);

    return table != 0 ? (const NameEntry *)((const char *)table + table[0]) : 0;
}

/* The name of entry i of the name table. */
static const char *name_text(const struct SbImageHeader *image, int i) {
    return (const char *)name_entries(image) + name_entries(image)[i].name_offset;
}

/* The position of the entry called name, -1 when there is none. */
static int name_find(const struct SbImageHeader *image, const char *name) {
    int count = name_count(image), i;

    for (i = 0; i < count; i++) {
        if (strcmp(name_text(image, i), name) == 0)
            return name_entries(image)[i].position;
    }
    return -1;
}

static const unsigned char *code_of(const struct SbImageHeader *image) {
    const int *table = table_of(image, image->codeTableOffset);

    return table != 0 ? (const unsigned char *)table + table[0] : 0;
}

const unsigned char *x3_script_code_base(const struct SbImageHeader *image) {
    return image != 0 ? code_of(image) : 0;
}

/* The third word of the code table is the highest position a thread may reach, so the last instruction starts at or
 * before it and its operands may lie after it. Operands are read without a bound, as the machine reads them. */
int x3_script_code_length(const struct SbImageHeader *image) {
    const int *table = image != 0 ? table_of(image, image->codeTableOffset) : 0;

    return table != 0 && table[2] >= 0 ? table[2] + 1 : 0;
}

/* count code bytes from a position, the first one the most significant. */
static int code_be(const struct SbImageHeader *image, int position, int count) {
    const unsigned char *code = code_of(image);
    unsigned int value = 0;
    int i;

    for (i = 0; i < count; i++)
        value = (value << 8) | code[position + i];
    return (int)value;
}

static int code_signed(const struct SbImageHeader *image, int position, int count) {
    int value = code_be(image, position, count);

    if (count == 1)
        return (signed char)value;
    if (count == 2)
        return (short)value;
    return value;
}

struct SbThread *x3_script_thread_next(const struct SbThread *after) {
    SbThread *table = x3_sbThreadTableGet();
    int i = after == 0 ? 0 : (int)(after - table) + 1;

    for (; i < X3_SB_THREAD_COUNT; i++) {
        if (table[i].image != 0)
            return &table[i];
    }
    return 0;
}

int x3_script_thread_index(const struct SbThread *thread) {
    SbThread *table = x3_sbThreadTableGet();

    if (thread < table || thread >= table + X3_SB_THREAD_COUNT)
        return -1;
    return (int)(thread - table);
}

int x3_script_thread_valid(const struct SbThread *thread) {
    return x3_script_thread_index(thread) >= 0 && thread->image != 0;
}

static int image_is_live(const struct SbImageHeader *image) {
    const SbThread *thread;

    if (image == 0)
        return 0;
    for (thread = x3_script_thread_next(0); thread != 0; thread = x3_script_thread_next(thread)) {
        if (thread->image == image)
            return 1;
    }
    return 0;
}

int x3_script_image_number(const struct SbImageHeader *image) {
    int i, victim = -1;

    if (image == 0)
        return 0;
    for (i = 0; i < sImageCount; i++) {
        if (sImages[i] == image) {
            sImageSeen[i] = ++sImageTick;
            return i + 1;
        }
    }
    if (sImageCount < IMAGE_MAX) {
        sImages[sImageCount] = image;
        sImageSeen[sImageCount] = ++sImageTick;
        return ++sImageCount;
    }
    for (i = 0; i < IMAGE_MAX; i++) {
        if (!image_is_live(sImages[i]) && (victim < 0 || sImageSeen[i] < sImageSeen[victim]))
            victim = i;
    }
    if (victim < 0) {
        victim = 0;
        for (i = 1; i < IMAGE_MAX; i++) {
            if (sImageSeen[i] < sImageSeen[victim])
                victim = i;
        }
    }
    sImages[victim] = image;
    sImageSeen[victim] = ++sImageTick;
    return victim + 1;
}

struct SbImageHeader *x3_script_image_by_number(int number) {
    if (number < 1 || number > sImageCount)
        return 0;
    if (!image_is_live(sImages[number - 1]))
        return 0;
    return (struct SbImageHeader *)sImages[number - 1];
}

int x3_script_opcode_at(const struct SbThread *thread, int position) {
    if (thread->image == 0 || position < 0 || position >= x3_script_code_length(thread->image))
        return -1;
    return code_of(thread->image)[position];
}

void x3_script_position_text(const struct SbImageHeader *image, int position, char *text, size_t size) {
    const NameEntry *entries = name_entries(image);
    int count = name_count(image);
    int best = -1, i;

    for (i = 0; i < count; i++) {
        if (entries[i].position <= position && (best < 0 || entries[i].position > entries[best].position))
            best = i;
    }
    if (best < 0)
        snprintf(text, size, "0x%x", (unsigned int)position);
    else if (entries[best].position == position)
        snprintf(text, size, "%s", name_text(image, best));
    else
        snprintf(text, size, "%s+0x%x", name_text(image, best), (unsigned int)(position - entries[best].position));
}

/* The owner and method of import number index of an image: by the native id once the image is linked, by the
 * names the import word points at before. 0 when it names no native. */
static int import_native(const struct SbImageHeader *image, int index, const char **owner, const char **method) {
    const int *section = table_of(image, image->importSection);
    const int *imports;
    int word;

    if (section == 0 || index < 0 || index >= section[1])
        return 0;
    imports = (const int *)((const char *)section + section[0]);
    word = imports[index];
    if ((unsigned int)image->flags & IMAGE_LINKED)
        return x3_sbNativeName(word, owner, method);
    *owner = (const char *)(imports + section[1]) + (word >> 16);
    *method = (const char *)(imports + section[1]) + (word & 0xFFFF);
    return 1;
}

int x3_script_image_native_at(const struct SbImageHeader *image, int position, const char **owner, const char **method) {
    int length = x3_script_code_length(image), op, width;

    if (position < 0 || position >= length)
        return 0;
    op = code_of(image)[position];
    if (op != OP_CALL_NATIVE && op != OP_CALL_NATIVE_WIDE)
        return 0;
    width = op == OP_CALL_NATIVE_WIDE ? 2 : 1;
    return import_native(image, code_be(image, position + 1, width), owner, method);
}

int x3_script_native_at(const struct SbThread *thread, int position, const char **owner, const char **method) {
    return thread->image != 0 && x3_script_image_native_at(thread->image, position, owner, method);
}

int x3_script_native_running(const struct SbThread *thread, const char **owner, const char **method) {
    int index = x3_script_thread_index(thread);

    return index >= 0 && sNativeRunning[index] != 0 && x3_sbNativeName(sNativeRunning[index] - 1, owner, method);
}

void x3_script_state_text(const struct SbThread *thread, char *text, size_t size) {
    const char *owner, *method;
    int op;

    if ((unsigned int)thread->status & SUSPENDED) {
        snprintf(text, size, "suspended");
        return;
    }
    op = x3_script_opcode_at(thread, thread->pc);
    if (!(thread->status & 1)) {
        snprintf(text, size, "running");
    } else if (x3_script_native_at(thread, thread->pc, &owner, &method)) {
        snprintf(text, size, "waiting: %s.%s", owner, method);
    } else if (op == OP_WAIT_FRAMES) {
        snprintf(text, size, "sleeping %d frames", thread->wait[0]);
    } else {
        snprintf(text, size, "waiting");
    }
}

int x3_script_frames(const struct SbThread *thread, int *positions, int *bases, int max) {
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

/* The text of string number key of an image's string table, cut to a few characters, with bytes that are no ASCII
 * (the Shift-JIS and EUC-JP debug labels of the places) as dots. */
static void string_text(const struct SbImageHeader *image, int key, char *out, size_t size) {
    const int *table = table_of(image, image->stringTable);
    const char *index, *text;
    size_t i;

    out[0] = 0;
    if (table == 0 || key < 0 || key >= table[1] || size < 2)
        return;
    index = (const char *)table + table[0];
    text = index + table[1] * 4 + ((const int *)index)[key];
    for (i = 0; i + 1 < size && i < 40 && text[i] != 0; i++)
        out[i] = (unsigned char)text[i] >= 0x20 && (unsigned char)text[i] < 0x7F ? text[i] : '.';
    out[i] = 0;
}

/* A jump target as "0x1c4 (main+0x14)". */
static void target_text(const struct SbImageHeader *image, int target, char *out, size_t size) {
    char place[64];

    x3_script_position_text(image, target, place, sizeof(place));
    snprintf(out, size, "0x%x (%s)", (unsigned int)target, place);
}

static void operand_text(const struct SbThread *thread, int position, int op, char *out, size_t size) {
    const struct SbImageHeader *image = thread->image;
    char place[96];
    const char *owner, *method;
    int width = 0, word;

    out[0] = 0;
    if (op == OP_SWITCH) {
        snprintf(out, size, "%d cases, default 0x%x", code_be(image, position + 1, 1),
                 (unsigned int)(position + code_signed(image, position + 2, 4)));
        return;
    }
    switch (op) {
    case 19: width = 4; break;
    case 20: case 33: case 35: case 38: case 40: case 70: case 74: width = 1; break;
    case 21: case 32: case 34: case 37: case 39: case 65: case 66: case 67: case 69: case 73: width = 2; break;
    default:
        if (op >= 41 && op <= 50)
            width = op <= 45 ? 2 : 1;
        else if (op >= 51 && op <= 60)
            width = op <= 55 ? 2 : 1;
        break;
    }
    if (width == 0)
        return;
    word = code_be(image, position + 1, width);
    if (op == 20 || op == 21)
        word = code_signed(image, position + 1, width);
    switch (op) {
    case OP_CALL_NATIVE: case OP_CALL_NATIVE_WIDE:
        if (import_native(image, word, &owner, &method))
            snprintf(out, size, "%s.%s", owner, method);
        else
            snprintf(out, size, "import %d", word);
        break;
    case OP_JUMP: case OP_JUMP_IF_ZERO: case OP_JUMP_IF_NOT_ZERO:
        target_text(image, position + code_signed(image, position + 1, 2), out, size);
        break;
    case OP_CALL: case OP_CALL_WIDE: case OP_PUSH_ENTRY: case OP_PUSH_ENTRY_WIDE:
        if (word >= 0 && word < name_count(image))
            snprintf(out, size, "%s (0x%x)", name_text(image, word), (unsigned int)name_entries(image)[word].position);
        else
            snprintf(out, size, "name %d", word);
        break;
    case OP_PUSH_STRING: case OP_PUSH_STRING_WIDE:
        string_text(image, word, place, sizeof(place));
        snprintf(out, size, "%d \"%s\"", word, place);
        break;
    default:
        snprintf(out, size, "%d", word);
        break;
    }
}

/* The length in bytes of the instruction at a position, 1 for an opcode that is none. */
static int instruction_length(const struct SbImageHeader *image, int position) {
    int op = code_of(image)[position], length;

    if (op >= OP_COUNT)
        return 1;
    length = x3_sbOpLength((unsigned char)op, op == OP_SWITCH ? code_be(image, position + 1, 1) : 0);
    return length > 0 ? length : 1;
}

int x3_script_instruction_text(const struct SbThread *thread, int position, char *name, size_t name_size,
                               char *operands, size_t operands_size) {
    int op = x3_script_opcode_at(thread, position);

    name[0] = 0;
    operands[0] = 0;
    if (op < 0)
        return 0;
    snprintf(name, name_size, "%s", op < OP_COUNT ? kOpNames[op] : "??");
    if (op >= OP_COUNT)
        return 1;
    operand_text(thread, position, op, operands, operands_size);
    return instruction_length(thread->image, position);
}

void x3_script_word_text(const struct SbThread *thread, int index, char *text, size_t size) {
    int value, tag;
    char part[96];

    text[0] = 0;
    if (thread->stack == 0 || index < 0 || index >= thread->stackLimit)
        return;
    value = thread->stack[index];
    tag = thread->tags != 0 ? thread->tags[index] : 1;
    switch (tag) {
    case 0: snprintf(text, size, "null"); break;
    case 2:
        string_text(thread->image, value, part, sizeof(part));
        snprintf(text, size, "\"%s\" (string %d)", part, value);
        break;
    case 4:
        x3_script_position_text(thread->image, value, part, sizeof(part));
        snprintf(text, size, "@%s (entry 0x%x)", part, (unsigned int)value);
        break;
    case 3: snprintf(text, size, "%d (operand)", value); break;
    case 5: snprintf(text, size, "%d (message)", value); break;
    default: snprintf(text, size, "%d (number)", value); break;
    }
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

int x3_script_debug_set_break(const char *text) {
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

const char *x3_script_debug_break(void) {
    return sBreakText;
}

static int place_matches(const Breakpoint *place, const struct SbThread *thread) {
    const char *owner, *method;

    switch (place->kind) {
    case BREAK_POSITION:
        return thread->pc == place->position &&
               (place->image == 0 || place->image == x3_script_image_number(thread->image));
    case BREAK_NATIVE:
        return x3_script_native_at(thread, thread->pc, &owner, &method) && strcmp(owner, place->owner) == 0 &&
               strcmp(method, place->name) == 0;
    default:
        if (x3_script_native_at(thread, thread->pc, &owner, &method) && strcmp(method, place->name) == 0)
            return 1;
        return name_find(thread->image, place->name) == thread->pc;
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

int x3_script_debug_stopped(void) {
    return sStopped;
}

void x3_script_debug_pause(void) {
    sStopped = 1;
    sStopThread = -1;
    sRelease = 0;
}

/* A thread that is still where the stop happened does not hit its breakpoint again. */
static void ignore_stop_place(void) {
    SbThread *table = x3_sbThreadTableGet();

    if (sStopThread >= 0 && table[sStopThread].image != 0) {
        sIgnoreThread = sStopThread;
        sIgnorePosition = table[sStopThread].pc;
    } else {
        sIgnoreThread = -1;
    }
}

void x3_script_debug_resume(void) {
    if (sStopped)
        ignore_stop_place();
    sStopped = 0;
    sRelease = 0;
    sBudget = -1;
}

void x3_script_debug_step_frame(void) {
    if (!sStopped)
        return;
    ignore_stop_place();
    sRelease = 1;
    sBudget = -1;
}

void x3_script_debug_step_instructions(int count) {
    if (!sStopped || count < 1)
        return;
    sRelease = 1;
    sBudget = count;
    sIgnoreThread = -1;
}

struct SbThread *x3_script_debug_stopped_thread(void) {
    SbThread *table = x3_sbThreadTableGet();

    if (!sStopped || sStopThread < 0 || table[sStopThread].image == 0)
        return 0;
    return &table[sStopThread];
}

unsigned int x3_script_debug_hit_count(void) {
    return sHits;
}

unsigned int x3_script_debug_pass_count(void) {
    return sPasses;
}

unsigned int x3_script_debug_held_count(void) {
    return sHeld;
}

unsigned long x3_script_native_calls(void) {
    return sNativeCalls;
}

unsigned long x3_script_steps(void) {
    return sSteps;
}

static void stop_before(const struct SbThread *thread) {
    sStopped = 1;
    sStopThread = x3_script_thread_index(thread);
    sResume = sStopThread;
    sRelease = 0;
    sBudget = -1;
}

/* ---- The hooks ---- */

/* The place of a table record in the ring of the pass: the ring holds the records that are in use, in table order, and
 * it is built again at the start of every pass. */
static int ring_index_of(int table_index) {
    const SbThread *table = x3_sbThreadTableGet();
    int i, ring = 0;

    for (i = 0; i < table_index && i < X3_SB_THREAD_COUNT; i++)
        ring += table[i].image != 0;
    return ring;
}

int x3_script_hook_pass(void) {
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
    first = ring_index_of(sResume);
    sResume = 0;
    sLastRun = 0;
    return first;
}

int x3_script_hook_step(struct SbThread *thread) {
    int index;

    sSteps++;
    if (thread != sLastRun) {
        sLastRun = thread;
        sRunSteps = 0;
    }
    if (++sRunSteps == X3_SCRIPT_NO_YIELD_STEPS)
        x3_detect_script_no_yield(x3_script_image_number(thread->image), thread->pc);
    if (sBreakCount == 0 && sBudget < 0 && sIgnoreThread < 0)
        return 0;
    index = x3_script_thread_index(thread);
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

void x3_script_trace_enable(int enabled) {
    sTraceOn = enabled != 0;
}

int x3_script_trace_enabled(void) {
    return sTraceOn;
}

void x3_script_trace_clear(void) {
    sTraceTotal = 0;
    memset(sTrace, 0, sizeof(sTrace));
}

unsigned int x3_script_trace_total(void) {
    return sTraceTotal;
}

int x3_script_trace_line(unsigned int serial, char *text, size_t size, unsigned int *frame, int *thread, int *image) {
    const TraceEntry *entry;

    if (serial >= sTraceTotal || sTraceTotal - serial > X3_SCRIPT_TRACE_SIZE)
        return 0;
    entry = &sTrace[serial % X3_SCRIPT_TRACE_SIZE];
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

void x3_script_hook_native_begin(struct SbThread *thread, int id) {
    const char *owner = "?", *method = "?";
    int count, k, sp = thread->sp, index = x3_script_thread_index(thread);

    if (index >= 0)
        sNativeRunning[index] = id + 1;
    if (!sTraceOn) {
        sPendingOpen = 0;
        return;
    }
    memset(&sPending, 0, sizeof(sPending));
    sPending.frame = (unsigned int)zrt_clock_frame_count();
    sPending.thread = x3_script_thread_index(thread);
    sPending.image = x3_script_image_number(thread->image);
    sPending.id = id;
    sPendingOpen = 1;
    x3_sbNativeName(id, &owner, &method);
    snprintf(sPending.text, sizeof(sPending.text), "%s.%s(", owner, method);
    /* The arguments lie under the count, one word each, the first one deepest. */
    count = sp > 0 ? thread->stack[sp - 1] : 0;
    if (count < 0 || count > 16 || sp < 1 + count) {
        append(sPending.text, sizeof(sPending.text), "bad count %d", count);
        return;
    }
    for (k = 1; k <= count; k++) {
        int at = sp - 2 - (count - k);
        int value = thread->stack[at];
        int tag = thread->tags != 0 ? thread->tags[at] : 1;

        if (k > 1)
            append(sPending.text, sizeof(sPending.text), ", ");
        if (tag == 0) {
            append(sPending.text, sizeof(sPending.text), "null");
        } else if (tag == 2) {
            char string[48];

            string_text(thread->image, value, string, sizeof(string));
            append(sPending.text, sizeof(sPending.text), "\"%s\"", string);
        } else if (tag == 4 || value >= 0x10000 || value < -0x10000) {
            append(sPending.text, sizeof(sPending.text), "0x%x", (unsigned int)value);
        } else {
            append(sPending.text, sizeof(sPending.text), "%d", value);
        }
    }
}

void x3_script_hook_native_end(struct SbThread *thread, int status, int result) {
    int index = x3_script_thread_index(thread);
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
    entry = &sTrace[sTraceTotal % X3_SCRIPT_TRACE_SIZE];
    *entry = sPending;
    entry->serial = sTraceTotal++;
}

void x3_script_hook_thread_start(struct SbThread *thread, int index) {
    x3_script_image_number(thread->image);
    if (index >= 0 && index < X3_SB_THREAD_COUNT) {
        sWaitPosition[index] = -1;
        sNativeRunning[index] = 0;
    }
}

void x3_script_hook_thread_end(struct SbThread *thread) {
    int index = x3_script_thread_index(thread);

    if (index >= 0) {
        sWaitPosition[index] = -1;
        sNativeRunning[index] = 0;
    }
}

/* ---- Faults ---- */

static void thread_place(const struct SbThread *thread, char *text, size_t size) {
    char place[64];

    if (thread->image != 0) {
        x3_script_position_text(thread->image, thread->pc, place, sizeof(place));
        snprintf(text, size, "thread %d, img%d at %s (0x%x)", x3_script_thread_index(thread),
                 x3_script_image_number(thread->image), place, (unsigned int)thread->pc);
    } else {
        snprintf(text, size, "thread %d", x3_script_thread_index(thread));
    }
}

static void note_fault(const char *what, const struct SbThread *thread) {
    char place[120];

    thread_place(thread, place, sizeof(place));
    sFaults++;
    snprintf(sLastFault, sizeof(sLastFault), "%s: %s", what, place);
}

void x3_script_hook_jump_request(struct SbThread *thread, int key) {
    const char *what = key == 1 ? "a division by zero" : key == 2 ? "too few arguments for a native" : "a jump request";

    note_fault(what, thread);
    zlog_write(zlog_channel("x3.script"), ZLOG_WARN, "%s", sLastFault);
    x3_detect_script_guard(sLastFault);
}

void x3_script_hook_fatal(struct SbThread *thread) {
    note_fault("the machine stops", thread);
    zlog_write(zlog_channel("x3.script"), ZLOG_ERROR, "%s (sp %d of %d, frame %d)", sLastFault, thread->sp,
               thread->stackLimit, thread->frame);
    x3_detect_script_fatal(sLastFault);
}

void x3_script_hook_native_missing(const char *owner, const char *method) {
    x3_detect_native_missing(owner, method);
}

unsigned int x3_script_fault_count(void) {
    return sFaults;
}

const char *x3_script_last_fault(void) {
    return sLastFault;
}

void x3_script_debug_reset(void) {
    memset(sImages, 0, sizeof(sImages));
    memset(sImageSeen, 0, sizeof(sImageSeen));
    sImageTick = 0;
    sImageCount = 0;
    x3_script_trace_clear();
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
    return x3_script_thread_next(0);
}

static ZscriptThread inspect_next(void *user, ZscriptThread thread) {
    (void)user;
    return x3_script_thread_next((const struct SbThread *)thread);
}

static bool inspect_valid(void *user, ZscriptThread thread) {
    (void)user;
    return x3_script_thread_valid((const struct SbThread *)thread) != 0;
}

static bool inspect_info(void *user, ZscriptThread handle, ZscriptThreadInfo *out) {
    const SbThread *thread = (const SbThread *)handle;
    int positions[FRAME_MAX], bases[FRAME_MAX];
    char place[64];
    int image = x3_script_image_number(thread->image);
    int depth = x3_script_frames(thread, positions, bases, FRAME_MAX);

    (void)user;
    memset(out, 0, sizeof(*out));
    out->kind = "script";
    out->has_object = false;
    out->has_method = thread->image != 0;
    snprintf(out->object_class, sizeof(out->object_class), "img%d", image);
    snprintf(out->method_class, sizeof(out->method_class), "img%d", image);
    x3_script_position_text(thread->image, thread->entryPc, place, sizeof(place));
    snprintf(out->method, sizeof(out->method), "%s", place);
    x3_script_state_text(thread, out->state_text, sizeof(out->state_text));
    out->state = ((unsigned int)thread->status & SUSPENDED) ? ZSCRIPT_THREAD_IDLE
                 : (thread->status & 1)                 ? ZSCRIPT_THREAD_WAITING
                                                        : ZSCRIPT_THREAD_RUNNING;
    out->depth = depth;
    out->position = thread->pc;
    out->raw_flags = (unsigned)thread->status;
    {
        const char *owner, *method;

        if ((thread->status & 1) && x3_script_native_at(thread, thread->pc, &owner, &method))
            snprintf(out->callee, sizeof(out->callee), "%s.%s", owner, method);
    }
    return true;
}

static bool inspect_frame(void *user, ZscriptThread handle, int level, ZscriptFrameInfo *out) {
    const SbThread *thread = (const SbThread *)handle;
    int positions[FRAME_MAX], bases[FRAME_MAX];
    int depth = x3_script_frames(thread, positions, bases, FRAME_MAX);
    int image = x3_script_image_number(thread->image);
    char place[64];

    (void)user;
    if (level < 0 || level >= depth)
        return false;
    /* Level 0 is the outermost frame, the last one found. */
    out->position = positions[depth - 1 - level];
    x3_script_position_text(thread->image, out->position, place, sizeof(place));
    snprintf(out->method_class, sizeof(out->method_class), "img%d", image);
    snprintf(out->method, sizeof(out->method), "%s", place);
    return true;
}

static int inspect_disassemble(void *user, ZscriptThread handle, int before, int after, ZscriptLine *lines, int max,
                               char *note, size_t note_size) {
    const SbThread *thread = (const SbThread *)handle;
    int length, position, count = 0, current = 0, first, last, written = 0, i;

    (void)user;
    if (thread->image == 0) {
        snprintf(note, note_size, "the thread has no image");
        return 0;
    }
    length = x3_script_code_length(thread->image);
    /* The first walk counts the instructions and finds the one the thread is at. The code is some kilobytes, and
     * an instruction starts where the one before it ends. */
    for (position = 0; position < length;) {
        if (position <= thread->pc)
            current = count;
        count++;
        position += instruction_length(thread->image, position);
    }
    if (count == 0) {
        snprintf(note, note_size, "the image has no code");
        return 0;
    }
    first = current - before > 0 ? current - before : 0;
    last = current + after < count - 1 ? current + after : count - 1;
    for (i = 0, position = 0; position < length && i <= last;) {
        int step = instruction_length(thread->image, position);

        if (i >= first && written < max) {
            ZscriptLine *line = &lines[written++];

            line->position = (uint32_t)position;
            line->current = i == current;
            x3_script_instruction_text(thread, position, line->name, sizeof(line->name), line->operands,
                                       sizeof(line->operands));
        }
        i++;
        position += step;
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
    char word[160];
    int value;

    (void)user;
    text[0] = 0;
    if (thread->stack == 0 || at < 0 || at >= thread->stackLimit)
        return;
    value = thread->stack[at];
    /* The scripts keep decimals as hundredths, and a native reads such an argument as the word times 0.01. */
    x3_script_word_text(thread, at, word, sizeof(word));
    snprintf(text, size, "%d  0x%08x  %.2f  %s", value, (unsigned int)value, (double)value * 0.01, word);
}

static unsigned inspect_error_count(void *user) {
    (void)user;
    return x3_script_fault_count();
}

static const char *inspect_last_error(void *user) {
    (void)user;
    return x3_script_last_fault();
}

static void inspect_set_break(void *user, const char *name) {
    (void)user;
    if (x3_script_debug_set_break(name) < 0)
        zlog_write(zlog_channel("x3.script"), ZLOG_WARN, "the breakpoint '%s' is not understood", name != 0 ? name : "");
}

static const char *inspect_break_name(void *user) {
    (void)user;
    return x3_script_debug_break();
}

static unsigned inspect_break_hits(void *user) {
    (void)user;
    return x3_script_debug_hit_count();
}

static bool inspect_stopped(void *user) {
    (void)user;
    return x3_script_debug_stopped() != 0;
}

static void inspect_stop(void *user) {
    (void)user;
    x3_script_debug_pause();
}

static void inspect_resume(void *user) {
    (void)user;
    x3_script_debug_resume();
}

static void inspect_step(void *user) {
    (void)user;
    x3_script_debug_step_frame();
}

static ZscriptThread inspect_stopped_thread(void *user) {
    (void)user;
    return x3_script_debug_stopped_thread();
}

static void inspect_trace_enable(void *user, bool on) {
    (void)user;
    x3_script_trace_enable(on ? 1 : 0);
}

static unsigned inspect_trace_total(void *user) {
    (void)user;
    return x3_script_trace_total();
}

static bool inspect_trace_line(void *user, unsigned serial, char *text, size_t size, bool *implemented) {
    (void)user;
    *implemented = true;
    return x3_script_trace_line(serial, text, size, 0, 0, 0) != 0;
}

static void inspect_trace_clear(void *user) {
    (void)user;
    x3_script_trace_clear();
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

/* The global words of an image: the section starts with the offset of the values and their number. */
static const int *globals_of(const struct SbImageHeader *image, int *words) {
    const int *section = table_of(image, image->globalSection);

    *words = 0;
    if (section == 0)
        return 0;
    *words = section[1] > 0 && section[1] < 0x100000 ? section[1] : 0;
    return (const int *)((const char *)section + section[0]);
}

static int import_count(const struct SbImageHeader *image) {
    const int *section = table_of(image, image->importSection);

    return section != 0 ? section[1] : 0;
}

static void draw_memory(void *user) {
    const struct SbImageHeader *image;
    const SbThread *thread;
    const int *table;
    int words, i, shown = 0;

    (void)user;
    if (x3_script_thread_next(0) == 0) {
        zdbg_text("%s", text("x3.debug.script.no_machine"));
        return;
    }
    if (zdbg_collapsing_header(text("x3.debug.script.globals"), true)) {
        const SbThread *stopped = x3_script_debug_stopped_thread();

        zdbg_input_int(text("x3.debug.script.image"), &sMemoryImage);
        zdbg_same_line();
        zdbg_help_mark(text("x3.debug.script.image.help"));
        if (sMemoryImage < 1 && stopped != 0)
            sMemoryImage = x3_script_image_number(stopped->image);
        image = x3_script_image_by_number(sMemoryImage);
        if (image == 0 && x3_script_thread_next(0) != 0)
            image = x3_script_thread_next(0)->image;
        if (image == 0) {
            zdbg_text("%s", text("x3.debug.script.no_image"));
        } else {
            table = globals_of(image, &words);
            say("x3.debug.script.globals.sentence", x3_script_image_number(image), words, name_count(image),
                import_count(image));
            zdbg_input_int(text("x3.debug.script.first_row"), &sMemoryFirstRow);
            if (sMemoryFirstRow < 0)
                sMemoryFirstRow = 0;
            if (table != 0 && zdbg_begin_table("script_globals", 4, 220.0f)) {
                zdbg_table_column(text("x3.debug.script.col.index"));
                zdbg_table_column(text("x3.debug.script.col.int"));
                zdbg_table_column(text("x3.debug.script.col.hex"));
                zdbg_table_column(text("x3.debug.script.col.float"));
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
    if (zdbg_collapsing_header(text("x3.debug.script.stack"), true)) {
        zdbg_input_int(text("x3.debug.script.thread"), &sMemoryThread);
        if (sMemoryThread < 0 || sMemoryThread >= X3_SB_THREAD_COUNT)
            sMemoryThread = 0;
        thread = &x3_sbThreadTableGet()[sMemoryThread];
        if (thread->image == 0) {
            zdbg_text("%s", text("x3.debug.script.no_thread"));
        } else {
            say("x3.debug.script.stack.sentence", sMemoryThread, thread->sp, thread->stackLimit, thread->frame);
            if (zdbg_begin_table("script_stack", 3, 220.0f)) {
                zdbg_table_column(text("x3.debug.script.col.index"));
                zdbg_table_column(text("x3.debug.script.col.int"));
                zdbg_table_column(text("x3.debug.script.col.hex"));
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
    int count = x3_script_debug_set_break(texts[0]);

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
    x3_script_debug_pause();
    snprintf(result, size, "The script machine stops at its next pass.");
    return Z_OK;
}

static int run_resume(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)values;
    (void)texts;
    x3_script_debug_resume();
    snprintf(result, size, "The script machine runs.");
    return Z_OK;
}

static int run_step(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)texts;
    if (!x3_script_debug_stopped()) {
        snprintf(result, size, "The script machine is not stopped.");
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (values[0] == 0) {
        x3_script_debug_step_frame();
        snprintf(result, size, "The script machine runs one pass and stops.");
    } else {
        x3_script_debug_step_instructions(values[0]);
        snprintf(result, size, "The script machine runs %d instruction(s) and stops.", values[0]);
    }
    return Z_OK;
}

static int run_trace(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)texts;
    x3_script_trace_enable(values[0]);
    snprintf(result, size, "The record of native calls is %s.", values[0] ? "on" : "off");
    return Z_OK;
}

/* Writes the threads and the last native calls to the log. */
static int run_dump(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    const SbThread *thread;
    int count = 0;
    unsigned int serial, total = x3_script_trace_total();

    (void)user;
    (void)texts;
    for (thread = x3_script_thread_next(0); thread != 0; thread = x3_script_thread_next(thread)) {
        char state[96], place[64];

        x3_script_state_text(thread, state, sizeof(state));
        x3_script_position_text(thread->image, thread->pc, place, sizeof(place));
        zlog_write(zlog_channel("x3.script"), ZLOG_INFO, "thread %d img%d entry 0x%x pc 0x%x (%s) sp %d/%d frame %d: %s",
                   x3_script_thread_index(thread), x3_script_image_number(thread->image), (unsigned int)thread->entryPc,
                   (unsigned int)thread->pc, place, thread->sp, thread->stackLimit, thread->frame, state);
        count++;
    }
    for (serial = total > (unsigned)values[0] ? total - (unsigned)values[0] : 0; serial < total; serial++) {
        char line[TRACE_TEXT];

        if (x3_script_trace_line(serial, line, sizeof(line), 0, 0, 0))
            zlog_write(zlog_channel("x3.script"), ZLOG_INFO, "call %u: %s", serial, line);
    }
    snprintf(result, size, "%d thread(s) written to the log, %u native call(s) recorded, the machine is %s.", count, total,
             x3_script_debug_stopped() ? "stopped" : "running");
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

void x3_script_debug_register(void) {
    static const ZdbgParam break_params[] = {{"places", ZDBG_PARAM_TEXT, 0, 0, 0, 0}};
    static const ZdbgParam step_params[] = {{"count", ZDBG_PARAM_INT, 0, 100000, 0, 0}};
    static const ZdbgParam trace_params[] = {{"on", ZDBG_PARAM_BOOL, 0, 0, 1, 0}};
    static const ZdbgParam dump_params[] = {{"calls", ZDBG_PARAM_INT, 0, X3_SCRIPT_TRACE_SIZE, 0, 0}};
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
    table.trace_kept = X3_SCRIPT_TRACE_SIZE;
    table.trace_line = inspect_trace_line;
    table.trace_clear = inspect_trace_clear;
    zscript_inspect_register("x3", &table);
    x3_script_flags_register();

    memset(&panel, 0, sizeof(panel));
    panel.id = "x3.script_memory";
    panel.title_key = "x3.debug.panel.script_memory";
    panel.group = ZDBG_GROUP_SCRIPTS;
    panel.audience = ZDBG_FOR_DEVELOPER;
    panel.help_key = "x3.debug.panel.script_memory.help";
    panel.draw = draw_memory;
    zdbg_add_panel(&panel);

    add_action("x3.script_break", "Set the script breakpoint",
               "x3.script_break places=NAME,OWNER.NAME,@POS,imgN@POS: stops the script machine before the native, the entry or the code position; empty clears.",
               break_params, 1, run_break);
    add_action("x3.script_stop", "Stop the script machine", "Stops the script machine at its next pass; the rest of the game goes on.", 0, 0,
               run_stop);
    add_action("x3.script_resume", "Run the script machine", "Runs the stopped script machine again.", 0, 0, run_resume);
    add_action("x3.script_step", "Step the script machine",
               "While stopped: count 0 runs one pass (one frame), count N runs N instructions.", step_params, 1, run_step);
    add_action("x3.script_trace", "Record the native calls", "Switches the record of the scripts' native calls on or off.",
               trace_params, 1, run_trace);
    add_action("x3.script_dump", "Write the script threads to the log",
               "Writes every thread (image, entry, position, stack, state) and the last calls (calls=N) to the log.",
               dump_params, 1, run_dump);
}
